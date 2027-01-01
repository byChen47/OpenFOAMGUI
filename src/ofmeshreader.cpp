#include "ofmeshreader.h"
#include "ofcasesource.h"

#include <QColor>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QTextStream>
#include <QtMath>
#include <utility>

namespace {

constexpr qint64 kMaxMeshFileBytes = 512LL * 1024 * 1024;

// Processor-boundary patches are internal interfaces of the decomposed mesh.
// After merging all processors they must not be drawn as physical boundaries.
bool isProcessorPatch(const QString &name, const QString &type)
{
    return type.startsWith(QStringLiteral("processor"), Qt::CaseInsensitive)
           || name.startsWith(QStringLiteral("procBoundary"), Qt::CaseInsensitive)
           || name.startsWith(QStringLiteral("processor"), Qt::CaseInsensitive);
}

// A parsed OpenFOAM list: optional leading count plus the text inside the
// outermost parentheses.
struct OfList
{
    int declared = -1;
    QString body;
};

QVector3D fromHex(const char *hex)
{
    const QColor c(QString::fromLatin1(hex));
    return QVector3D(c.redF(), c.greenF(), c.blueF());
}

// Reads an ASCII text file.  Binary polyMesh files start with the same header
// but contain NUL bytes / "format binary"; fail early with an actionable hint.
QString readAsciiFile(const QString &path, QString *error)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        *error = QStringLiteral("Cannot open %1: %2")
                     .arg(QDir::toNativeSeparators(path), f.errorString());
        return {};
    }
    if (f.size() > kMaxMeshFileBytes) {
        *error = QStringLiteral("Mesh file is larger than the 512 MB preview limit: %1")
                     .arg(QDir::toNativeSeparators(path));
        return {};
    }

    const QByteArray raw = f.readAll();
    const QString head = QString::fromLatin1(raw.left(8192));
    const bool headerSaysBinary =
        QRegularExpression(QStringLiteral(R"(format\s+binary\s*;)"),
                           QRegularExpression::CaseInsensitiveOption)
            .match(head)
            .hasMatch();
    if (headerSaysBinary || raw.contains('\0')) {
        *error = QStringLiteral(
                     "Binary polyMesh data is not supported by the preview. "
                     "Convert the case to ASCII first (foamFormatConvert) and reload.");
        return {};
    }
    return QString::fromUtf8(raw);
}

// Removes C/C++ comments and the FoamFile header block, leaving only the list
// payload.  Header comments in OpenFOAM contain URLs and version numbers, so
// stripping them before any numeric parsing is essential.
QString stripCommentsAndHeader(QString text)
{
    static const QRegularExpression blockComments(
        QStringLiteral(R"(/\*.*?\*/)"), QRegularExpression::DotMatchesEverythingOption);
    static const QRegularExpression lineComments(QStringLiteral(R"(//[^\r\n]*)"));
    text.remove(blockComments);
    text.remove(lineComments);

    const QRegularExpression foamFile(QStringLiteral(R"(\bFoamFile\b)"));
    const QRegularExpressionMatch fm = foamFile.match(text);
    if (fm.hasMatch()) {
        const int open = text.indexOf(QLatin1Char('{'), fm.capturedEnd());
        if (open >= 0) {
            int depth = 0;
            int i = open;
            for (; i < text.size(); ++i) {
                const QChar c = text.at(i);
                if (c == QLatin1Char('{')) {
                    ++depth;
                } else if (c == QLatin1Char('}')) {
                    --depth;
                    if (depth == 0) {
                        ++i;
                        break;
                    }
                }
            }
            text.remove(fm.capturedStart(), i - fm.capturedStart());
        }
    }
    return text;
}

// Finds the first parenthesised list (matching nested parentheses) after the
// header and parses the optional count that precedes it.
bool extractList(const QString &text, OfList &list, QString *error)
{
    int open = -1;
    for (int i = 0; i < text.size(); ++i) {
        if (text.at(i) == QLatin1Char('(')) {
            open = i;
            break;
        }
    }
    if (open < 0) {
        *error = QStringLiteral("Malformed OpenFOAM list: opening '(' not found.");
        return false;
    }

    int depth = 0;
    int close = -1;
    for (int i = open; i < text.size(); ++i) {
        const QChar c = text.at(i);
        if (c == QLatin1Char('(')) {
            ++depth;
        } else if (c == QLatin1Char(')')) {
            --depth;
            if (depth == 0) {
                close = i;
                break;
            }
        }
    }
    if (close < 0) {
        *error = QStringLiteral("Malformed OpenFOAM list: closing ')' not found.");
        return false;
    }

    list.body = text.mid(open + 1, close - open - 1);

    // The count is the last integer in the text preceding the opening bracket.
    const QString prefix = text.left(open).trimmed();
    const QRegularExpression countRe(QStringLiteral(R"((\d+)\s*$)"));
    const auto m = countRe.match(prefix);
    if (m.hasMatch()) {
        list.declared = m.captured(1).toInt();
    }
    return true;
}

// Reads the body of a `{ ... }` block, assuming body[open] == '{'.  Comments
// have already been stripped, so simple depth counting is safe.
bool extractBraceBlock(const QString &body, int open, int &close)
{
    if (open < 0 || open >= body.size() || body.at(open) != QLatin1Char('{')) {
        return false;
    }
    int depth = 0;
    for (int i = open; i < body.size(); ++i) {
        const QChar c = body.at(i);
        if (c == QLatin1Char('{')) {
            ++depth;
        } else if (c == QLatin1Char('}')) {
            --depth;
            if (depth == 0) {
                close = i;
                return true;
            }
        }
    }
    return false;
}

} // namespace

OFMeshReader::OFMeshReader() = default;

// ── Main entry: read polyMesh directory ─────────────────────────────────────
bool OFMeshReader::readMesh(const QString &casePath, OFMeshData &mesh)
{
    m_error.clear();
    mesh = OFMeshData();

    // A case that was decomposed and run in parallel keeps its results and
    // meshes in processor0 … processorN.  Reconstruct the global mesh from
    // all of them, exactly like ParaView's OpenFOAM reader does.
    const OFCaseSource source = OFCaseSourceUtil::resolve(casePath);
    if (source.parallel)
        return readParallelMesh(source, mesh);

    const QDir caseDir(casePath);
    const QString polyMeshDir = caseDir.filePath(QStringLiteral("constant/polyMesh"));
    if (!QFileInfo::exists(polyMeshDir)) {
        m_error = QStringLiteral("constant/polyMesh not found in %1")
                      .arg(QDir::toNativeSeparators(caseDir.absolutePath()));
        return false;
    }
    return readMeshData(polyMeshDir, mesh);
}

// Reads one ASCII polyMesh directory (root or a single processor) into `mesh`.
bool OFMeshReader::readMeshData(const QString &polyMeshDir, OFMeshData &mesh)
{
    m_error.clear();
    mesh = OFMeshData();

    const QString pointsPath = QDir(polyMeshDir).filePath(QStringLiteral("points"));
    const QString facesPath = QDir(polyMeshDir).filePath(QStringLiteral("faces"));
    const QString boundaryPath = QDir(polyMeshDir).filePath(QStringLiteral("boundary"));

    if (!QFileInfo::exists(pointsPath)) {
        m_error = QStringLiteral("constant/polyMesh/points is missing.");
        return false;
    }
    if (!QFileInfo::exists(facesPath)) {
        m_error = QStringLiteral("constant/polyMesh/faces is missing.");
        return false;
    }
    if (!QFileInfo::exists(boundaryPath)) {
        m_error = QStringLiteral("constant/polyMesh/boundary is missing.");
        return false;
    }

    if (!readPoints(pointsPath, mesh.vertices)) {
        return false;
    }
    if (!readFaces(facesPath, mesh.faces)) {
        return false;
    }

    // Guard against corrupt face connectivity before it reaches the renderer.
    uint maxIndex = 0;
    for (const auto &face : std::as_const(mesh.faces)) {
        for (const uint idx : face) {
            maxIndex = qMax(maxIndex, idx);
        }
    }
    if (!mesh.faces.isEmpty() && maxIndex >= static_cast<uint>(mesh.vertices.size())) {
        m_error = QStringLiteral("faces references point index %1 but points only has %2 entries.")
                      .arg(maxIndex)
                      .arg(mesh.vertices.size());
        return false;
    }

    if (!readBoundary(boundaryPath, mesh.faces, mesh.faceColors, mesh.patches,
                      mesh.patchTypes, mesh.patchOrder)) {
        return false;
    }

    // Owner and neighbour are needed for field colouring, slices, clips and
    // parallel reconstruction.  A missing/binary owner degrades gracefully:
    // the geometry still renders, only cell-based features are unavailable.
    mesh.owner.clear();
    mesh.neighbour.clear();
    mesh.cellCount = 0;
    QVector<int> owner;
    if (readIndexList(QDir(polyMeshDir).filePath(QStringLiteral("owner")), owner)) {
        if (owner.size() < mesh.faces.size()) {
            const int oldSize = owner.size();
            owner.resize(mesh.faces.size());
            for (int i = oldSize; i < owner.size(); ++i)
                owner[i] = -1;
        } else if (owner.size() > mesh.faces.size()) {
            owner.resize(mesh.faces.size());
        }
        mesh.owner = owner;
    }
    QVector<int> neighbour;
    if (readIndexList(QDir(polyMeshDir).filePath(QStringLiteral("neighbour")), neighbour)) {
        neighbour.resize(qMin(neighbour.size(), mesh.faces.size()));
        mesh.neighbour = QVector<int>(mesh.faces.size(), -1);
        for (int i = 0; i < neighbour.size(); ++i)
            mesh.neighbour[i] = neighbour.at(i);
    } else if (!mesh.owner.isEmpty()) {
        mesh.neighbour = QVector<int>(mesh.faces.size(), -1);
    }
    if (!mesh.owner.isEmpty()) {
        int maxCell = -1;
        for (const int cell : std::as_const(mesh.owner))
            maxCell = qMax(maxCell, cell);
        for (const int cell : std::as_const(mesh.neighbour))
            maxCell = qMax(maxCell, cell);
        if (maxCell >= 0)
            mesh.cellCount = maxCell + 1;
    }

    computeBounds(mesh);
    return true;
}

// Reconstructs a global mesh from processor0 … processorN.  Cells, faces and
// points are concatenated in processor order (the same order the field reader
// uses for cell values); processor-boundary patches are dropped.
bool OFMeshReader::readParallelMesh(const OFCaseSource &source, OFMeshData &mesh)
{
    m_error.clear();
    mesh = OFMeshData();
    if (source.processorDirs.isEmpty()) {
        m_error = QStringLiteral("No processor* directories were found.");
        return false;
    }

    int cellOffset = 0;
    for (int p = 0; p < source.processorDirs.size(); ++p) {
        const QString polyMeshDir =
            QDir(source.processorDirs.at(p)).filePath(QStringLiteral("constant/polyMesh"));
        OFMeshData part;
        if (!readMeshData(polyMeshDir, part)) {
            m_error = QStringLiteral("processor%1: %2").arg(p).arg(m_error);
            return false;
        }
        if (part.cellCount <= 0 || part.owner.isEmpty()) {
            m_error = QStringLiteral(
                          "processor%1: owner data is missing or binary; the parallel mesh cannot be reconstructed.")
                          .arg(p);
            return false;
        }

        const int vertexOffset = mesh.vertices.size();
        const int faceOffset = mesh.faces.size();
        mesh.vertices += part.vertices;
        mesh.faceColors += part.faceColors;
        for (const QVector<uint> &face : std::as_const(part.faces)) {
            QVector<uint> shifted;
            shifted.reserve(face.size());
            for (const uint index : face)
                shifted.append(index + static_cast<uint>(vertexOffset));
            mesh.faces.append(shifted);
        }
        for (const int cell : std::as_const(part.owner))
            mesh.owner.append(cell >= 0 ? cell + cellOffset : -1);
        for (const int cell : std::as_const(part.neighbour))
            mesh.neighbour.append(cell >= 0 ? cell + cellOffset : -1);

        for (const QString &name : std::as_const(part.patchOrder)) {
            const QString type = part.patchTypes.value(name, QStringLiteral("patch"));
            if (isProcessorPatch(name, type))
                continue;
            const auto it = part.patches.constFind(name);
            if (it == part.patches.constEnd())
                continue;
            QVector<uint> &dst = mesh.patches[name];
            for (const uint faceIndex : it.value())
                dst.append(faceIndex + static_cast<uint>(faceOffset));
            if (!mesh.patchTypes.contains(name)) {
                mesh.patchTypes.insert(name, type);
                mesh.patchOrder.append(name);
            }
        }
        cellOffset += part.cellCount;
    }

    if (mesh.patchOrder.isEmpty()) {
        m_error = QStringLiteral("No physical boundary patches were found in the processor meshes.");
        return false;
    }
    mesh.cellCount = cellOffset;
    mesh.parallel = true;
    mesh.processorCount = source.processors;
    computeBounds(mesh);
    return true;
}

// ── Read points file ─────────────────────────────────────────────────────────
bool OFMeshReader::readPoints(const QString &filePath, QVector<QVector3D> &points)
{
    QString error;
    const QString content = readAsciiFile(filePath, &error);
    if (content.isEmpty()) {
        m_error = error;
        return false;
    }

    const QString clean = stripCommentsAndHeader(content);
    OfList list;
    if (!extractList(clean, list, &error)) {
        m_error = QStringLiteral("points: %1").arg(error);
        return false;
    }

    // Each point entry is an inner "(x y z)" tuple.
    static const QRegularExpression pointRe(
        QStringLiteral(R"(\(\s*([-+0-9.eE]+)\s+([-+0-9.eE]+)\s+([-+0-9.eE]+)\s*\))"));
    auto it = pointRe.globalMatch(list.body);
    while (it.hasNext()) {
        const auto m = it.next();
        bool okX = false, okY = false, okZ = false;
        const double x = m.captured(1).toDouble(&okX);
        const double y = m.captured(2).toDouble(&okY);
        const double z = m.captured(3).toDouble(&okZ);
        if (!okX || !okY || !okZ || !qIsFinite(x) || !qIsFinite(y) || !qIsFinite(z)) {
            m_error = QStringLiteral("points: invalid coordinate near '%1'.").arg(m.captured(0));
            return false;
        }
        points.append(QVector3D(float(x), float(y), float(z)));
    }

    if (points.isEmpty()) {
        m_error = QStringLiteral("points: no coordinate tuples found in %1")
                      .arg(QDir::toNativeSeparators(filePath));
        return false;
    }
    if (list.declared >= 0 && list.declared != points.size()) {
        m_error = QStringLiteral("points: header declares %1 points but %2 were parsed.")
                      .arg(list.declared)
                      .arg(points.size());
        return false;
    }
    return true;
}

// ── Read faces file ──────────────────────────────────────────────────────────
bool OFMeshReader::readFaces(const QString &filePath, QVector<QVector<uint>> &faces)
{
    QString error;
    const QString content = readAsciiFile(filePath, &error);
    if (content.isEmpty()) {
        m_error = error;
        return false;
    }

    const QString clean = stripCommentsAndHeader(content);
    OfList list;
    if (!extractList(clean, list, &error)) {
        m_error = QStringLiteral("faces: %1").arg(error);
        return false;
    }

    // Face entries look like "4(0 1 5 4)" (or 3(...) for triangles).
    static const QRegularExpression faceRe(QStringLiteral(R"((\d+)\s*\(([^()]*)\))"));
    static const QRegularExpression whitespace(QStringLiteral(R"(\s+)"));
    auto it = faceRe.globalMatch(list.body);
    while (it.hasNext()) {
        const auto m = it.next();
        bool okCount = false;
        const int nVerts = m.captured(1).toInt(&okCount);
        if (!okCount || nVerts < 3) {
            m_error = QStringLiteral("faces: invalid vertex count near '%1'.").arg(m.captured(0));
            return false;
        }
        const QStringList tokens =
            m.captured(2).trimmed().split(whitespace, Qt::SkipEmptyParts);
        if (tokens.size() != nVerts) {
            m_error = QStringLiteral("faces: entry declares %1 vertices but lists %2 indices.")
                          .arg(nVerts)
                          .arg(tokens.size());
            return false;
        }
        QVector<uint> face;
        face.reserve(nVerts);
        for (const QString &token : tokens) {
            bool ok = false;
            const uint idx = token.toUInt(&ok);
            if (!ok) {
                m_error = QStringLiteral("faces: invalid vertex index '%1'.").arg(token);
                return false;
            }
            face.append(idx);
        }
        faces.append(face);
    }

    if (faces.isEmpty()) {
        m_error = QStringLiteral("faces: no face entries found in %1")
                      .arg(QDir::toNativeSeparators(filePath));
        return false;
    }
    if (list.declared >= 0 && list.declared != faces.size()) {
        m_error = QStringLiteral("faces: header declares %1 faces but %2 were parsed.")
                      .arg(list.declared)
                      .arg(faces.size());
        return false;
    }
    return true;
}

// ── Read boundary file ───────────────────────────────────────────────────────
bool OFMeshReader::readBoundary(const QString &filePath,
                                const QVector<QVector<uint>> &faces,
                                QVector<QVector3D> &colors,
                                QMap<QString, QVector<uint>> &patches,
                                QMap<QString, QString> &patchTypes,
                                QVector<QString> &patchOrder)
{
    QString error;
    const QString content = readAsciiFile(filePath, &error);
    if (content.isEmpty()) {
        m_error = error;
        return false;
    }

    const QString clean = stripCommentsAndHeader(content);
    OfList list;
    if (!extractList(clean, list, &error)) {
        m_error = QStringLiteral("boundary: %1").arg(error);
        return false;
    }

    colors.resize(faces.size());
    for (auto &c : colors) {
        c = fromHex("#5E7694"); // calm default for unknown/internal faces
    }

    static const QRegularExpression typeRe(QStringLiteral(R"(\btype\s+([^\s;]+)\s*;)"));
    static const QRegularExpression nFacesRe(QStringLiteral(R"(\bnFaces\s+(\d+)\s*;)"));
    static const QRegularExpression startFaceRe(QStringLiteral(R"(\bstartFace\s+(\d+)\s*;)"));

    // Hand-written scanner rather than a regex for the whole patch block:
    // patch names may contain '-', '.', ':', digits or be quoted, and blocks
    // may contain arbitrary extra entries such as inGroups/physicalType.
    const QString &body = list.body;
    int pos = 0;
    while (pos < body.size()) {
        while (pos < body.size() && body.at(pos).isSpace()) {
            ++pos;
        }
        if (pos >= body.size()) {
            break;
        }

        // Patch name — either quoted or a bare token up to whitespace / '{'.
        QString name;
        if (body.at(pos) == QLatin1Char('"')) {
            const int start = ++pos;
            while (pos < body.size() && body.at(pos) != QLatin1Char('"')) {
                ++pos;
            }
            name = body.mid(start, pos - start);
            if (pos < body.size()) {
                ++pos;
            }
        } else {
            const int start = pos;
            while (pos < body.size() && !body.at(pos).isSpace()
                   && body.at(pos) != QLatin1Char('{')
                   && body.at(pos) != QLatin1Char('}')
                   && body.at(pos) != QLatin1Char(';')) {
                ++pos;
            }
            name = body.mid(start, pos - start);
        }

        while (pos < body.size() && body.at(pos).isSpace()) {
            ++pos;
        }
        if (pos >= body.size() || body.at(pos) != QLatin1Char('{')) {
            // Not a patch block (stray token or directive) — skip its line.
            const int lineEnd = body.indexOf(QLatin1Char('\n'), pos);
            if (lineEnd < 0) {
                break;
            }
            pos = lineEnd + 1;
            continue;
        }

        const int openBrace = pos;
        int closeBrace = -1;
        if (!extractBraceBlock(body, openBrace, closeBrace)) {
            m_error = QStringLiteral("boundary: unbalanced braces in patch '%1'.").arg(name);
            return false;
        }
        const QString block = body.mid(openBrace + 1, closeBrace - openBrace - 1);
        pos = closeBrace + 1;

        if (name.isEmpty()) {
            m_error = QStringLiteral("boundary: encountered a patch block without a name.");
            return false;
        }
        if (patches.contains(name)) {
            m_error = QStringLiteral("boundary: duplicate patch name '%1'.").arg(name);
            return false;
        }

        QString patchType = QStringLiteral("patch");
        const auto tm = typeRe.match(block);
        if (tm.hasMatch()) {
            patchType = tm.captured(1);
        }

        int nFaces = 0;
        const auto nm = nFacesRe.match(block);
        if (nm.hasMatch()) {
            nFaces = nm.captured(1).toInt();
        } else {
            m_error = QStringLiteral("boundary: patch '%1' is missing a valid nFaces entry.").arg(name);
            return false;
        }
        int startFace = 0;
        const auto sm = startFaceRe.match(block);
        if (sm.hasMatch()) {
            startFace = sm.captured(1).toInt();
        } else {
            m_error = QStringLiteral("boundary: patch '%1' is missing a valid startFace entry.").arg(name);
            return false;
        }
        if (nFaces < 0 || startFace < 0 || startFace + nFaces > faces.size()) {
            m_error = QStringLiteral(
                          "boundary: patch '%1' range [%2, %3) is outside the %4 faces in the mesh.")
                          .arg(name)
                          .arg(startFace)
                          .arg(startFace + nFaces)
                          .arg(faces.size());
            return false;
        }

        const QVector3D color = colorForPatch(name, patchType);
        QVector<uint> patchFaces;
        patchFaces.reserve(nFaces);
        for (int i = 0; i < nFaces; ++i) {
            const int faceIndex = startFace + i;
            patchFaces.append(static_cast<uint>(faceIndex));
            if (faceIndex < colors.size()) {
                colors[faceIndex] = color;
            }
        }
        patches.insert(name, patchFaces);
        patchTypes.insert(name, patchType);
        patchOrder.append(name);
    }

    if (patchOrder.isEmpty()) {
        m_error = QStringLiteral("boundary: no patches were parsed from %1")
                      .arg(QDir::toNativeSeparators(filePath));
        return false;
    }
    if (list.declared >= 0 && list.declared != patchOrder.size()) {
        m_error = QStringLiteral("boundary: header declares %1 patches but %2 were parsed.")
                      .arg(list.declared)
                      .arg(patchOrder.size());
        return false;
    }
    return true;
}

// ── Owner / neighbour lists ──────────────────────────────────────────────────
bool OFMeshReader::readIndexList(const QString &filePath, QVector<int> &values)
{
    values.clear();
    if (!QFileInfo::exists(filePath))
        return false;

    QString error;
    const QString content = readAsciiFile(filePath, &error);
    if (content.isEmpty())
        return false;
    const QString clean = stripCommentsAndHeader(content);
    OfList list;
    if (!extractList(clean, list, &error))
        return false;

    // Owner and neighbour lists are one non-negative integer per face.
    static const QRegularExpression intRe(QStringLiteral(R"((?:^|\s)(\d+)(?=\s|$))"));
    auto it = intRe.globalMatch(list.body);
    while (it.hasNext()) {
        const auto m = it.next();
        bool ok = false;
        const int value = m.captured(1).toInt(&ok);
        if (ok)
            values.append(value);
    }
    return !values.isEmpty();
}

// ── Stable patch colour palette ──────────────────────────────────────────────
QVector3D OFMeshReader::colorForPatch(const QString &patchName, const QString &patchType)
{
    const QString n = patchName.toLower();
    const QString t = patchType.toLower();

    // Look at the name first: a "movingWall" is a wall by type, but it is the
    // lid in the classic cavity and deserves the warm highlight colour.
    if (n.contains(QStringLiteral("moving")) || n == QStringLiteral("lid")
        || n.contains(QStringLiteral("movingwall")) || n.contains(QStringLiteral("topwall"))) {
        return fromHex("#F2B84B");
    }
    if (t == QStringLiteral("empty") || n == QStringLiteral("frontandback")
        || n == QStringLiteral("front") || n == QStringLiteral("back")
        || n == QStringLiteral("frontandbackempty")) {
        return fromHex("#5E7694");
    }
    if (n.contains(QStringLiteral("inlet")) || n.contains(QStringLiteral("inflow"))
        || t == QStringLiteral("inlet")) {
        return fromHex("#38B6FF");
    }
    if (n.contains(QStringLiteral("outlet")) || n.contains(QStringLiteral("outflow"))
        || t == QStringLiteral("outlet")) {
        return fromHex("#F08A4B");
    }
    if (n.contains(QStringLiteral("wall")) || t == QStringLiteral("wall")
        || t == QStringLiteral("wallfunction")) {
        return fromHex("#8FA8C4");
    }
    if (t.startsWith(QStringLiteral("symmetry")) || n.contains(QStringLiteral("symmetry"))) {
        return fromHex("#8B7CF6");
    }
    if (t == QStringLiteral("cyclic") || t.startsWith(QStringLiteral("cyclic"))
        || t == QStringLiteral("processor") || t.startsWith(QStringLiteral("processor"))) {
        return fromHex("#45B8A8");
    }

    // Deterministic palette fallback (no qHash seed dependence).
    static const char *palette[] = {
        "#4FA3D9", "#E6A23C", "#7BC96F", "#C678DD", "#56B6C2", "#E06C8A", "#D8B26E"
    };
    uint h = 0;
    for (const QChar c : n) {
        h = h * 131u + c.unicode();
    }
    constexpr int count = int(sizeof(palette) / sizeof(palette[0]));
    return fromHex(palette[h % count]);
}

// Backwards-compatible type-only lookup (kept for any old callers).
// ── Read field file (e.g. U, p, k, nut) ─────────────────────────────────────
bool OFMeshReader::readField(const QString &fieldPath, OFMeshData &mesh)
{
    QFile f(fieldPath);
    if (!f.open(QFile::ReadOnly | QFile::Text)) {
        m_error = "Cannot open field: " + fieldPath;
        return false;
    }
    const QString content = QString::fromUtf8(f.readAll());
    f.close();

    mesh.fieldName = QFileInfo(fieldPath).fileName();
    mesh.cellValues.clear();

    // Try nonuniform list first
    const QRegularExpression nonunif(
        QStringLiteral(R"(nonuniform\s+List\w*\s+(\d+)\s*\(([^)]*)\))"));
    const QRegularExpression unif(QStringLiteral(R"(uniform\s+\(?\s*([-\d.eE+]+))"));
    const QRegularExpression unifVec(QStringLiteral(R"(uniform\s+\(([-\d.eE+\s]+)\))"));

    const auto nm = nonunif.match(content);
    if (nm.hasMatch()) {
        QString vals = nm.captured(2);
        QTextStream ts(&vals);
        double v;
        while (!ts.atEnd()) {
            ts >> v;
            if (ts.status()) {
                break;
            }
            mesh.cellValues.append(v);
        }
        return true;
    }

    const auto um = unif.match(content);
    if (um.hasMatch()) {
        mesh.cellValues.append(um.captured(1).toDouble());
        return true;
    }

    const auto uvm = unifVec.match(content);
    if (uvm.hasMatch()) {
        const QStringList parts =
            uvm.captured(1).split(QRegularExpression(QStringLiteral(R"(\s+)")),
                                  Qt::SkipEmptyParts);
        for (const auto &p : parts) {
            mesh.cellValues.append(p.toDouble());
        }
        return true;
    }

    m_error = "Could not parse field data in: " + fieldPath;
    return false;
}

// ── Compute bounding box ────────────────────────────────────────────────────
void OFMeshReader::computeBounds(OFMeshData &mesh)
{
    if (mesh.vertices.isEmpty()) {
        return;
    }
    float xmin = mesh.vertices[0].x(), xmax = xmin;
    float ymin = mesh.vertices[0].y(), ymax = ymin;
    float zmin = mesh.vertices[0].z(), zmax = zmin;

    for (const auto &v : mesh.vertices) {
        xmin = qMin(xmin, v.x());
        xmax = qMax(xmax, v.x());
        ymin = qMin(ymin, v.y());
        ymax = qMax(ymax, v.y());
        zmin = qMin(zmin, v.z());
        zmax = qMax(zmax, v.z());
    }
    mesh.bounds[0] = xmin;
    mesh.bounds[1] = xmax;
    mesh.bounds[2] = ymin;
    mesh.bounds[3] = ymax;
    mesh.bounds[4] = zmin;
    mesh.bounds[5] = zmax;
}
