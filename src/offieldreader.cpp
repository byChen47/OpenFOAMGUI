#include "offieldreader.h"
#include "ofcasesource.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QRegularExpression>
#include <QSet>
#include <algorithm>
#include <cmath>

namespace
{
const QStringList &preferredFieldOrder()
{
    static const QStringList order = {
        QStringLiteral("alpha.water"), QStringLiteral("alpha.air"), QStringLiteral("alpha.gas"),
        QStringLiteral("alpha"), QStringLiteral("p_rgh"), QStringLiteral("p"), QStringLiteral("U"),
        QStringLiteral("T"), QStringLiteral("k"), QStringLiteral("epsilon"), QStringLiteral("omega"),
        QStringLiteral("nut"), QStringLiteral("alphat"), QStringLiteral("nuTilda"), QStringLiteral("rho")
    };
    return order;
}

QString stripComments(const QString &text)
{
    static const QRegularExpression block(QStringLiteral(R"(/\*.*?\*/)"),
                                          QRegularExpression::DotMatchesEverythingOption);
    static const QRegularExpression line(QStringLiteral(R"(//[^\r\n]*)"));
    QString out = text;
    out.remove(block);
    out.remove(line);
    return out;
}

QString fieldClassOf(const QString &text)
{
    static const QRegularExpression cls(QStringLiteral(R"(\bclass\s+(volScalarField|volVectorField)\s*;)"));
    const auto m = cls.match(text);
    return m.hasMatch() ? m.captured(1) : QString();
}

bool parseNumber(const QString &token, double &value)
{
    bool ok = false;
    value = token.toDouble(&ok);
    return ok && std::isfinite(value);
}

// Number of cells in one processor mesh, from the owner list.  Needed to
// expand a uniform field on a processor when other processors store the same
// field as a non-uniform list (decomposePar writes uniform 0 for blocks that
// are entirely zero, e.g. alpha.water at t = 0 in a partially filled domain).
// The result is cached per processor directory keyed by the owner file's size
// and modification time.
int processorCellCount(const QString &procDir)
{
    struct CacheEntry
    {
        qint64 size = -1;
        qint64 modified = -1;
        int cells = 0;
    };
    static QHash<QString, CacheEntry> cache;
    const QString ownerPath = QDir(procDir).filePath(QStringLiteral("constant/polyMesh/owner"));
    const QFileInfo ownerInfo(ownerPath);
    const qint64 size = ownerInfo.exists() ? ownerInfo.size() : -1;
    const qint64 modified = ownerInfo.exists() ? ownerInfo.lastModified().toMSecsSinceEpoch() : -1;
    const auto cached = cache.constFind(procDir);
    if (cached != cache.constEnd() && cached->size == size && cached->modified == modified)
        return cached->cells;

    int cells = 0;
    QFile file(ownerPath);
    if (file.open(QIODevice::ReadOnly) && file.size() <= 1024LL * 1024 * 1024) {
        QString text = QString::fromUtf8(file.readAll());
        static const QRegularExpression block(QStringLiteral(R"(/\*.*?\*/)"),
                                              QRegularExpression::DotMatchesEverythingOption);
        static const QRegularExpression line(QStringLiteral(R"(//[^\r\n]*)"));
        text.remove(block);
        text.remove(line);
        const int foamFile = text.indexOf(QStringLiteral("FoamFile"));
        if (foamFile >= 0) {
            const int open = text.indexOf(QLatin1Char('{'), foamFile);
            if (open >= 0) {
                int depth = 0;
                int i = open;
                for (; i < text.size(); ++i) {
                    if (text.at(i) == QLatin1Char('{')) {
                        ++depth;
                    } else if (text.at(i) == QLatin1Char('}')) {
                        --depth;
                        if (depth == 0) {
                            ++i;
                            break;
                        }
                    }
                }
                text.remove(foamFile, i - foamFile);
            }
        }
        // Only the parenthesised list body holds cell indices; the count in
        // front of it is the number of faces and must not be mistaken for an
        // owner index.
        const int open = text.indexOf(QLatin1Char('('));
        const int close = text.lastIndexOf(QLatin1Char(')'));
        if (open >= 0 && close > open) {
            const QString body = text.mid(open + 1, close - open - 1);
            static const QRegularExpression intRe(QStringLiteral(R"((?:^|\s)(\d+)(?=\s|$))"));
            auto it = intRe.globalMatch(body);
            int maxOwner = -1;
            while (it.hasNext()) {
                bool ok = false;
                const int value = it.next().captured(1).toInt(&ok);
                if (ok)
                    maxOwner = qMax(maxOwner, value);
            }
            if (maxOwner >= 0)
                cells = maxOwner + 1;
        }
    }
    cache.insert(procDir, CacheEntry{ size, modified, cells });
    return cells;
}

// Parses one ASCII field file (internalField only) into `out`.
bool readFieldFile(const QString &path, const QString &fieldName, const QString &time,
                   OFFieldData &out, QString *error)
{
    out = OFFieldData();
    out.name = fieldName;
    out.time = time;
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        if (error) *error = QStringLiteral("Cannot open %1").arg(QDir::toNativeSeparators(path));
        return false;
    }
    if (file.size() > 256LL * 1024 * 1024) {
        if (error) *error = QStringLiteral("Field file is larger than the 256 MB preview limit.");
        return false;
    }
    const QByteArray raw = file.readAll();
    if (raw.contains('\0') || raw.left(4096).contains("format binary")) {
        if (error) *error = QStringLiteral("Binary fields are not supported by the preview. Convert with foamFormatConvert -ascii.");
        return false;
    }
    const QString original = QString::fromUtf8(raw);
    out.className = fieldClassOf(original);
    out.isVector = (out.className == QLatin1String("volVectorField"));
    if (out.className.isEmpty())
        out.isVector = original.contains(QStringLiteral("List<vector>"));

    const QString clean = stripComments(original);
    const int marker = clean.indexOf(QStringLiteral("internalField"));
    if (marker < 0) {
        if (error) *error = QStringLiteral("%1 has no internalField entry.").arg(fieldName);
        return false;
    }
    const QString rest = clean.mid(marker + QStringLiteral("internalField").size()).trimmed();
    static const QRegularExpression numberRe(
        QStringLiteral(R"([-+]?(?:\d+\.?\d*|\.\d+)(?:[eE][-+]?\d+)?)"));
    static const QRegularExpression vectorRe(
        QStringLiteral(R"(\(\s*([-+0-9.eE]+)\s+([-+0-9.eE]+)\s+([-+0-9.eE]+)\s*\))"));

    if (rest.startsWith(QStringLiteral("uniform"))) {
        QString value = rest.mid(7).trimmed();
        const int semi = value.indexOf(QLatin1Char(';'));
        if (semi >= 0)
            value = value.left(semi);
        out.uniform = true;
        if (out.isVector) {
            const auto vm = vectorRe.match(value);
            if (!vm.hasMatch()) {
                if (error) *error = QStringLiteral("Cannot parse uniform vector in %1.").arg(fieldName);
                return false;
            }
            double x = 0, y = 0, z = 0;
            if (!parseNumber(vm.captured(1), x) || !parseNumber(vm.captured(2), y)
                || !parseNumber(vm.captured(3), z)) {
                if (error) *error = QStringLiteral("Invalid uniform vector in %1.").arg(fieldName);
                return false;
            }
            out.vectors.append(QVector3D(float(x), float(y), float(z)));
        } else {
            const auto nm = numberRe.match(value);
            double v = 0.0;
            if (!nm.hasMatch() || !parseNumber(nm.captured(0), v)) {
                if (error) *error = QStringLiteral("Cannot parse uniform scalar in %1.").arg(fieldName);
                return false;
            }
            out.scalars.append(v);
        }
        return true;
    }

    static const QRegularExpression headerRe(
        QStringLiteral(R"(nonuniform\s+List\s*<\s*(\w+)\s*>\s*(\d+))"));
    const auto hm = headerRe.match(rest);
    if (!hm.hasMatch()) {
        if (error) *error = QStringLiteral("Unsupported internalField layout in %1.").arg(fieldName);
        return false;
    }
    const QString listType = hm.captured(1).toLower();
    const int declared = hm.captured(2).toInt();
    const int open = rest.indexOf(QLatin1Char('('), hm.capturedEnd());
    if (open < 0) {
        if (error) *error = QStringLiteral("Missing value list in %1.").arg(fieldName);
        return false;
    }
    int depth = 0;
    int close = -1;
    for (int i = open; i < rest.size(); ++i) {
        const QChar c = rest.at(i);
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
        if (error) *error = QStringLiteral("Unterminated value list in %1.").arg(fieldName);
        return false;
    }
    const QString body = rest.mid(open + 1, close - open - 1);

    if (listType == QLatin1String("vector") || out.isVector) {
        auto it = vectorRe.globalMatch(body);
        while (it.hasNext()) {
            const auto vm = it.next();
            double x = 0, y = 0, z = 0;
            if (!parseNumber(vm.captured(1), x) || !parseNumber(vm.captured(2), y)
                || !parseNumber(vm.captured(3), z)) {
                if (error) *error = QStringLiteral("Invalid vector value in %1.").arg(fieldName);
                return false;
            }
            out.vectors.append(QVector3D(float(x), float(y), float(z)));
        }
        if (declared > 0 && out.vectors.size() < declared) {
            if (error) *error = QStringLiteral("Expected %1 vectors in %2, found %3.")
                                    .arg(declared).arg(fieldName).arg(out.vectors.size());
            return false;
        }
        if (declared > 0 && out.vectors.size() > declared)
            out.vectors.resize(declared);
        return true;
    }

    auto it = numberRe.globalMatch(body);
    while (it.hasNext()) {
        double v = 0.0;
        if (!parseNumber(it.next().captured(0), v)) {
            if (error) *error = QStringLiteral("Invalid scalar value in %1.").arg(fieldName);
            return false;
        }
        out.scalars.append(v);
    }
    if (declared > 0 && out.scalars.size() < declared) {
        if (error) *error = QStringLiteral("Expected %1 scalars in %2, found %3.")
                                .arg(declared).arg(fieldName).arg(out.scalars.size());
        return false;
    }
    if (declared > 0 && out.scalars.size() > declared)
        out.scalars.resize(declared);
    return true;
}
}

QList<OFFieldInfo> OFFieldReader::discoverFields(const QString &casePath)
{
    QList<OFFieldInfo> result;
    QHash<QString, int> indexByName;
    const OFCaseSource source = OFCaseSourceUtil::resolve(casePath);
    const QStringList times = OFCaseSourceUtil::numericalTimeDirectories(source.timeRoot);
    for (const QString &time : times) {
        const QDir timeDir(QDir(source.timeRoot).filePath(time));
        const QFileInfoList files = timeDir.entryInfoList(QDir::Files | QDir::NoDotAndDotDot, QDir::Name);
        for (const QFileInfo &fi : files) {
            const QString name = fi.fileName();
            if (name.startsWith(QLatin1Char('.')))
                continue;
            QFile file(fi.absoluteFilePath());
            if (!file.open(QIODevice::ReadOnly))
                continue;
            const QByteArray head = file.read(6000);
            const QString text = QString::fromUtf8(head);
            const QString cls = fieldClassOf(text);
            if (cls.isEmpty())
                continue;
            // Binary fields cannot be read by the preview; skip them rather
            // than offering a field that always fails.
            if (text.contains(QStringLiteral("format binary"), Qt::CaseInsensitive))
                continue;
            // In a decomposed case every processor must hold the field at
            // this time; otherwise reading the merged field fails later.
            if (source.parallel) {
                bool complete = true;
                for (const QString &procDir : source.processorDirs) {
                    if (!QFileInfo::exists(QDir(procDir).filePath(time + QLatin1Char('/') + name))) {
                        complete = false;
                        break;
                    }
                }
                if (!complete)
                    continue;
            }
            auto it = indexByName.find(name);
            if (it == indexByName.end()) {
                OFFieldInfo info;
                info.name = name;
                info.className = cls;
                info.times.append(time);
                indexByName.insert(name, result.size());
                result.append(info);
            } else {
                result[it.value()].times.append(time);
            }
        }
    }

    const QStringList &preferred = preferredFieldOrder();
    std::sort(result.begin(), result.end(), [&preferred](const OFFieldInfo &a, const OFFieldInfo &b) {
        int ia = preferred.indexOf(a.name);
        int ib = preferred.indexOf(b.name);
        if (ia < 0) ia = 1000;
        if (ib < 0) ib = 1000;
        if (ia != ib)
            return ia < ib;
        return QString::compare(a.name, b.name, Qt::CaseInsensitive) < 0;
    });
    return result;
}

bool OFFieldReader::readField(const QString &casePath, const QString &fieldName,
                              const QString &time, OFFieldData &out, QString *error)
{
    const OFCaseSource source = OFCaseSourceUtil::resolve(casePath);
    if (!source.parallel) {
        const QString path = QDir(casePath).filePath(time + QLatin1Char('/') + fieldName);
        return readFieldFile(path, fieldName, time, out, error);
    }

    // Parallel case: concatenate the internalField values of every processor
    // in processor order — the same order in which OFMeshReader merged cells.
    out = OFFieldData();
    out.name = fieldName;
    out.time = time;
    QVector<OFFieldData> parts;
    parts.reserve(source.processorDirs.size());
    bool allUniform = true;
    for (int p = 0; p < source.processorDirs.size(); ++p) {
        const QString path = QDir(source.processorDirs.at(p))
                                 .filePath(time + QLatin1Char('/') + fieldName);
        OFFieldData part;
        QString partError;
        if (!readFieldFile(path, fieldName, time, part, &partError)) {
            if (error)
                *error = QStringLiteral("processor%1: %2").arg(p).arg(partError);
            out = OFFieldData();
            return false;
        }
        if (parts.isEmpty()) {
            out.className = part.className;
            out.isVector = part.isVector;
        } else if (part.isVector != out.isVector || part.className != out.className) {
            if (error)
                *error = QStringLiteral("processor%1 has a different field class (%2) than processor0 (%3).")
                             .arg(p).arg(part.className, out.className);
            out = OFFieldData();
            return false;
        }
        allUniform = allUniform && part.uniform;
        parts.append(part);
    }
    if (parts.isEmpty()) {
        if (error) *error = QStringLiteral("No processor data found for %1 at t = %2.").arg(fieldName, time);
        return false;
    }
    if (allUniform) {
        out.uniform = true;
        out.scalars = parts.first().scalars;
        out.vectors = parts.first().vectors;
        return true;
    }
    // OpenFOAM may write a uniform field on a processor where every value is
    // identical (for example alpha.water = 0 in the dry blocks at t = 0) while
    // other processors hold a non-uniform list.  Expand the uniform part to
    // that processor's cell count so the merged field stays aligned with the
    // merged cells.
    out.uniform = false;
    for (int p = 0; p < parts.size(); ++p) {
        const OFFieldData &part = parts.at(p);
        if (!part.uniform) {
            out.scalars += part.scalars;
            out.vectors += part.vectors;
            continue;
        }
        const int cells = processorCellCount(source.processorDirs.at(p));
        if (cells <= 0) {
            if (error)
                *error = QStringLiteral(
                             "processor%1: cannot determine the cell count needed to expand the uniform %2 field.")
                             .arg(p).arg(fieldName);
            out = OFFieldData();
            return false;
        }
        if (out.isVector) {
            const QVector3D value = part.vectors.value(0);
            for (int i = 0; i < cells; ++i)
                out.vectors.append(value);
        } else {
            const double value = part.scalars.value(0);
            for (int i = 0; i < cells; ++i)
                out.scalars.append(value);
        }
    }
    return true;
}
