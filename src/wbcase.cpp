#include "wbcase.h"
#include "ofcasesource.h"

#include <QDir>
#include <QDirIterator>
#include <QDateTime>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSet>
#include <QTextStream>
#include <QtMath>

#include <algorithm>

namespace
{
QString scalarEntry(const QString &content, const QString &key, const QString &fallback = QString())
{
    const QRegularExpression re(QStringLiteral("\\b%1\\s+([^;]+);").arg(QRegularExpression::escape(key)));
    const auto m = re.match(content);
    return m.hasMatch() ? m.captured(1).trimmed() : fallback;
}

double numberEntry(const QString &content, const QString &key, double fallback = 0.0)
{
    bool ok = false;
    const double v = scalarEntry(content, key).toDouble(&ok);
    return ok ? v : fallback;
}

int intEntry(const QString &content, const QString &key, int fallback = 0)
{
    bool ok = false;
    const int v = scalarEntry(content, key).toInt(&ok);
    return ok ? v : fallback;
}

QString afterFoamFile(const QString &content)
{
    QString text = WbCase::stripComments(content);
    const int foam = text.indexOf(QStringLiteral("FoamFile"));
    if (foam >= 0) {
        const int open = text.indexOf('{', foam);
        if (open >= 0) {
            int depth = 0;
            for (int i = open; i < text.size(); ++i) {
                if (text.at(i) == '{') ++depth;
                else if (text.at(i) == '}') {
                    --depth;
                    if (depth == 0) return text.mid(i + 1);
                }
            }
        }
    }
    return text;
}

bool replaceEntry(QString &content, const QString &key, const QString &value)
{
    const QRegularExpression re(
        QStringLiteral("(?m)^(\\s*%1\\s+)[^;\\r\\n]+(;.*)$").arg(QRegularExpression::escape(key)));
    QRegularExpressionMatch m = re.match(content);
    if (m.hasMatch()) {
        content.replace(m.capturedStart(), m.capturedLength(),
                        m.captured(1) + value + m.captured(2));
        return true;
    }
    // Fall back to replacing a later occurrence, then append before the end.
    QRegularExpression any(QStringLiteral("\\b%1\\s+[^;]+;").arg(QRegularExpression::escape(key)));
    m = any.match(content);
    if (m.hasMatch()) {
        content.replace(m.capturedStart(), m.capturedLength(),
                        key + QLatin1Char(' ') + value + QLatin1Char(';'));
        return true;
    }
    return false;
}

bool writeWithBackup(const QString &path, const QString &content, QString *error)
{
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Text)) {
        if (error) *error = QStringLiteral("Cannot write %1: %2").arg(path, f.errorString());
        return false;
    }
    f.write(content.toUtf8());
    if (!f.commit()) {
        if (error) *error = QStringLiteral("Cannot save %1: %2").arg(path, f.errorString());
        return false;
    }
    return true;
}

QString formatFloat(double v)
{
    return QString::number(v, 'g', 10);
}
}

namespace WbCase
{
QString readTextFile(const QString &filePath, qint64 maxBytes)
{
    QFile f(filePath);
    if (!f.open(QIODevice::ReadOnly)) return QString();
    QString s;
    if (maxBytes > 0 && f.size() > maxBytes) {
        s = QString::fromUtf8(f.read(maxBytes));
    } else {
        s = QString::fromUtf8(f.readAll());
    }
    return s;
}

QString stripComments(const QString &text)
{
    QString out;
    out.reserve(text.size());
    bool inLine = false;
    bool inBlock = false;
    bool inString = false;
    for (int i = 0; i < text.size(); ++i) {
        const QChar c = text.at(i);
        const QChar n = (i + 1 < text.size()) ? text.at(i + 1) : QChar();
        if (inLine) {
            if (c == '\n') { inLine = false; out.append(c); }
            continue;
        }
        if (inBlock) {
            if (c == '*' && n == '/') { inBlock = false; ++i; }
            else if (c == '\n') out.append(c);
            continue;
        }
        if (inString) {
            out.append(c);
            if (c == '\\' && i + 1 < text.size()) { out.append(n); ++i; }
            else if (c == '"') inString = false;
            continue;
        }
        if (c == '"') { inString = true; out.append(c); continue; }
        if (c == '/' && n == '/') { inLine = true; ++i; continue; }
        if (c == '/' && n == '*') { inBlock = true; ++i; continue; }
        out.append(c);
    }
    return out;
}

bool isCaseDir(const QString &path)
{
    QFileInfo fi(path);
    if (!fi.isDir()) return false;
    QDir d(path);
    const bool hasSystem = d.exists(QStringLiteral("system"));
    const bool hasConstant = d.exists(QStringLiteral("constant"));
    const bool hasZero = d.exists(QStringLiteral("0")) || d.exists(QStringLiteral("0.orig"));
    const bool hasControl = QFileInfo::exists(d.filePath(QStringLiteral("system/controlDict")));
    return hasControl || ((hasSystem || hasConstant) && (hasZero || hasSystem));
}

bool scanCase(const QString &casePath, CaseInfo &info, QString *error)
{
    info = CaseInfo();
    QDir dir(casePath);
    info.casePath = dir.absolutePath();
    info.name = QDir(casePath).dirName();
    if (info.name.isEmpty()) info.name = QFileInfo(casePath).fileName();
    info.valid = isCaseDir(casePath);
    if (!info.valid) {
        if (error) *error = QStringLiteral("Not an OpenFOAM case directory (expected system/, constant/ and 0/).");
        return false;
    }

    const QString controlPath = dir.filePath(QStringLiteral("system/controlDict"));
    info.hasControlDict = QFileInfo::exists(controlPath);
    info.hasBlockMeshDict = QFileInfo::exists(dir.filePath(QStringLiteral("system/blockMeshDict")));
    info.hasSnappyDict = QFileInfo::exists(dir.filePath(QStringLiteral("system/snappyHexMeshDict")));
    info.hasDecomposeDict = QFileInfo::exists(dir.filePath(QStringLiteral("system/decomposeParDict")));
    info.hasTurbulence = QFileInfo::exists(dir.filePath(QStringLiteral("constant/turbulenceProperties")))
        || QFileInfo::exists(dir.filePath(QStringLiteral("constant/momentumTransport")));
    info.hasTransport = QFileInfo::exists(dir.filePath(QStringLiteral("constant/transportProperties")))
        || QFileInfo::exists(dir.filePath(QStringLiteral("constant/physicalProperties")));

    if (info.hasControlDict) {
        const QString raw = readTextFile(controlPath);
        const QString text = stripComments(raw);
        info.application = scalarEntry(text, QStringLiteral("application"));
        info.startFrom = scalarEntry(text, QStringLiteral("startFrom"), QStringLiteral("startTime"));
        info.startTime = numberEntry(text, QStringLiteral("startTime"), 0.0);
        info.endTime = numberEntry(text, QStringLiteral("endTime"), 0.0);
        info.deltaT = numberEntry(text, QStringLiteral("deltaT"), 0.0);
        info.writeInterval = qMax(1, intEntry(text, QStringLiteral("writeInterval"), 1));
    }

    // ── Mesh ─────────────────────────────────────────────────────────
    const QDir poly(dir.filePath(QStringLiteral("constant/polyMesh")));
    const bool havePoints = QFileInfo::exists(poly.filePath(QStringLiteral("points")));
    const bool haveFaces = QFileInfo::exists(poly.filePath(QStringLiteral("faces")));
    const bool haveOwner = QFileInfo::exists(poly.filePath(QStringLiteral("owner")));
    const bool haveBoundary = QFileInfo::exists(poly.filePath(QStringLiteral("boundary")));
    if (havePoints && haveFaces && haveOwner && haveBoundary) {
        info.hasPolyMesh = true;
        const QString boundaryRaw = readTextFile(poly.filePath(QStringLiteral("boundary")));
        const QString boundary = stripComments(boundaryRaw);
        QRegularExpression patchRe(QStringLiteral("([A-Za-z0-9_.\\-]+)\\s*\\{([^{}]*)\\}"));
        auto it = patchRe.globalMatch(boundary);
        while (it.hasNext()) {
            const auto m = it.next();
            const QString body = m.captured(2);
            if (!body.contains(QStringLiteral("nFaces")) || !body.contains(QStringLiteral("startFace")))
                continue;
            PatchInfo p;
            p.name = m.captured(1);
            QRegularExpression typeRe(QStringLiteral("\\btype\\s+([^;\\s]+)\\s*;"));
            auto tm = typeRe.match(body);
            if (tm.hasMatch()) p.type = tm.captured(1);
            p.nFaces = intEntry(body, QStringLiteral("nFaces"), 0);
            p.startFace = intEntry(body, QStringLiteral("startFace"), 0);
            info.patches.append(p);
        }

        // Owner list: one label per face; max(owner)+1 is the cell count.
        const QFileInfo ownerInfo(poly.filePath(QStringLiteral("owner")));
        if (ownerInfo.size() <= 64LL * 1024 * 1024) {
            const QString ownerRaw = readTextFile(poly.filePath(QStringLiteral("owner")));
            const QString after = afterFoamFile(ownerRaw);
            const int open = after.indexOf('(');
            const int close = open >= 0 ? after.indexOf(')', open) : -1;
            if (open >= 0 && close > open) {
                const QString list = after.mid(open + 1, close - open - 1);
                QRegularExpression numRe(QStringLiteral("-?\\d+"));
                auto nit = numRe.globalMatch(list);
                int maxOwner = -1;
                int count = 0;
                bool ok = true;
                while (nit.hasNext()) {
                    bool nOk = false;
                    const int v = nit.next().captured(0).toInt(&nOk);
                    if (!nOk) continue;
                    ++count;
                    maxOwner = qMax(maxOwner, v);
                }
                if (count > 0 && maxOwner >= 0) {
                    info.faces = count;
                    info.cells = maxOwner + 1;
                } else {
                    ok = false;
                }
                if (!ok) info.meshError = QStringLiteral("Could not parse the owner list (binary polyMesh is not supported by the preview).");
            } else {
                info.meshError = QStringLiteral("Could not find the owner list in constant/polyMesh/owner.");
            }
        } else {
            info.meshError = QStringLiteral("Mesh is very large; cell statistics were skipped.");
        }

        const QFileInfo pointInfo(poly.filePath(QStringLiteral("points")));
        if (pointInfo.size() <= 12LL * 1024 * 1024) {
            const QString pointsRaw = readTextFile(poly.filePath(QStringLiteral("points")));
            const QString after = afterFoamFile(pointsRaw);
            const int open = after.indexOf('(');
            if (open >= 0) {
                QRegularExpression ptRe(QStringLiteral("\\(\\s*[-+0-9.eE]+\\s+[-+0-9.eE]+\\s+[-+0-9.eE]+\\s*\\)"));
                int pointCount = 0;
                auto pit = ptRe.globalMatch(after.mid(open));
                while (pit.hasNext()) { pit.next(); ++pointCount; }
                info.points = pointCount;
            }
        }
    } else if (havePoints || haveFaces || haveOwner || haveBoundary) {
        info.meshError = QStringLiteral("Incomplete polyMesh directory.");
    } else {
        info.meshError = QStringLiteral("No generated mesh (constant/polyMesh is missing).");
    }

    // ── Physics ───────────────────────────────────────────────────────
    QString turbPath = dir.filePath(QStringLiteral("constant/turbulenceProperties"));
    if (!QFileInfo::exists(turbPath))
        turbPath = dir.filePath(QStringLiteral("constant/momentumTransport"));
    if (QFileInfo::exists(turbPath)) {
        const QString text = stripComments(readTextFile(turbPath));
        const QString sim = scalarEntry(text, QStringLiteral("simulationType"), QStringLiteral("laminar"));
        QString model;
        if (sim.compare(QStringLiteral("RAS"), Qt::CaseInsensitive) == 0)
            model = scalarEntry(text, QStringLiteral("RASModel"));
        else if (sim.compare(QStringLiteral("LES"), Qt::CaseInsensitive) == 0)
            model = scalarEntry(text, QStringLiteral("LESModel"));
        info.turbulenceModel = model;
        if (model.isEmpty())
            info.turbulence = sim.toLower();
        else
            info.turbulence = sim.toUpper() + QStringLiteral(" · ") + model;
    } else {
        info.turbulence = QStringLiteral("laminar");
    }

    QString transPath = dir.filePath(QStringLiteral("constant/transportProperties"));
    if (!QFileInfo::exists(transPath))
        transPath = dir.filePath(QStringLiteral("constant/physicalProperties"));
    if (QFileInfo::exists(transPath)) {
        const QString text = stripComments(readTextFile(transPath));
        info.transportModel = scalarEntry(text, QStringLiteral("transportModel"));
        if (info.transportModel.isEmpty())
            info.transportModel = scalarEntry(text, QStringLiteral("viscosityModel"));
        info.nu = scalarEntry(text, QStringLiteral("nu"));
        if (info.nu.isEmpty()) info.nu = scalarEntry(text, QStringLiteral("nu0"));
    }

    if (info.hasDecomposeDict) {
        const QString text = stripComments(readTextFile(dir.filePath(QStringLiteral("system/decomposeParDict"))));
        info.processors = qMax(1, intEntry(text, QStringLiteral("numberOfSubdomains"), 1));
    }

    // A case that was decomposed and run in parallel keeps its results in
    // processor0 … processorN; read the field list and time directories from
    // the same source the Mesh Scene uses, otherwise the tree would report the
    // stale root state.
    const OFCaseSource source = OFCaseSourceUtil::resolve(casePath);

    // ── 0/ fields ─────────────────────────────────────────────────────
    QString zeroDir = QDir(source.timeRoot).filePath(QStringLiteral("0"));
    if (!QDir(zeroDir).exists()) zeroDir = QDir(source.timeRoot).filePath(QStringLiteral("0.orig"));
    QDir zd(zeroDir);
    if (zd.exists()) {
        const QFileInfoList entries = zd.entryInfoList(QDir::Files | QDir::NoDotAndDotDot, QDir::Name);
        for (const QFileInfo &fi : entries) {
            const QString head = readTextFile(fi.absoluteFilePath(), 8192);
            QRegularExpression classRe(QStringLiteral("\\bclass\\s+([^;\\s]+)\\s*;"));
            auto cm = classRe.match(head);
            if (!cm.hasMatch()) continue;
            FieldInfo f;
            f.name = fi.fileName();
            f.classType = cm.captured(1);
            f.filePath = fi.absoluteFilePath();
            info.fields.append(f);
        }
    }

    // ── Time directories and logs ─────────────────────────────────────
    const QFileInfoList subDirs =
        QDir(source.timeRoot).entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
    for (const QFileInfo &fi : subDirs) {
        bool isNumber = false;
        fi.fileName().toDouble(&isNumber);
        if (isNumber) info.timeDirs.append(fi.fileName());
    }
    std::sort(info.timeDirs.begin(), info.timeDirs.end(), [](const QString &a, const QString &b) {
        return a.toDouble() > b.toDouble();
    });
    if (!info.timeDirs.isEmpty()) info.latestTime = info.timeDirs.first();

    const QFileInfoList topFiles = dir.entryInfoList(QDir::Files | QDir::NoDotAndDotDot, QDir::Name);
    struct LogEntry { QString name; QDateTime modified; };
    QVector<LogEntry> logs;
    for (const QFileInfo &fi : topFiles) {
        if (fi.fileName().startsWith(QStringLiteral("log.")) || fi.fileName() == QStringLiteral("log")) {
            logs.append({ fi.fileName(), fi.lastModified() });
        }
    }
    std::sort(logs.begin(), logs.end(), [](const LogEntry &a, const LogEntry &b) {
        return a.modified > b.modified;
    });
    for (const LogEntry &l : logs) info.logFiles.append(l.name);

    // Compact file inventory for the command palette.
    QStringList files;
    QDirIterator it(info.casePath, QDir::Files | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
    while (it.hasNext() && files.size() < 600) {
        const QString abs = it.next();
        const QString rel = QDir(info.casePath).relativeFilePath(abs);
        if (rel.startsWith(QStringLiteral(".git/")) || rel.contains(QStringLiteral("/."))) continue;
        if (rel.startsWith(QStringLiteral("processor"))) continue;
        files.append(rel);
    }
    files.sort(Qt::CaseInsensitive);
    info.files = files;

    return true;
}

bool writeControlSettings(const QString &casePath,
                          const QString &application,
                          const QString &startFrom,
                          double endTime,
                          double deltaT,
                          int writeInterval,
                          QString *error)
{
    if (application.trimmed().isEmpty()) {
        if (error) *error = QStringLiteral("Select a solver application first.");
        return false;
    }
    if (!(deltaT > 0.0) || !qIsFinite(deltaT)) {
        if (error) *error = QStringLiteral("Time step must be greater than zero.");
        return false;
    }
    if (!(endTime > 0.0) || !qIsFinite(endTime)) {
        if (error) *error = QStringLiteral("End time must be greater than zero.");
        return false;
    }
    if (writeInterval < 1) writeInterval = 1;
    const QString path = QDir(casePath).filePath(QStringLiteral("system/controlDict"));
    if (!QFileInfo::exists(path)) {
        if (error) *error = QStringLiteral("system/controlDict was not found.");
        return false;
    }
    QString content = readTextFile(path);
    if (content.isEmpty()) {
        if (error) *error = QStringLiteral("system/controlDict is empty or unreadable.");
        return false;
    }
    bool ok = true;
    ok = replaceEntry(content, QStringLiteral("application"), application.trimmed()) && ok;
    ok = replaceEntry(content, QStringLiteral("startFrom"), startFrom.trimmed()) && ok;
    ok = replaceEntry(content, QStringLiteral("endTime"), formatFloat(endTime)) && ok;
    ok = replaceEntry(content, QStringLiteral("deltaT"), formatFloat(deltaT)) && ok;
    ok = replaceEntry(content, QStringLiteral("writeInterval"), QString::number(writeInterval)) && ok;
    if (!ok) {
        if (error) *error = QStringLiteral("controlDict is missing one or more standard entries (application, startFrom, endTime, deltaT, writeInterval).");
        return false;
    }
    return writeWithBackup(path, content, error);
}

bool writeDecomposeSettings(const QString &casePath, int cores, QString *error)
{
    if (cores < 1) cores = 1;
    const QString path = QDir(casePath).filePath(QStringLiteral("system/decomposeParDict"));
    if (QFileInfo::exists(path)) {
        const QString content = readTextFile(path);
        if (content.isEmpty()) {
            if (error) *error = QStringLiteral("system/decomposeParDict is empty or unreadable.");
            return false;
        }
        QString updated = content;
        if (!replaceEntry(updated, QStringLiteral("numberOfSubdomains"), QString::number(cores))) {
            updated += QStringLiteral("\nnumberOfSubdomains %1;\n").arg(cores);
        }
        if (!updated.contains(QStringLiteral("method"))) {
            updated += QStringLiteral("method scotch;\n");
        }
        return writeWithBackup(path, updated, error);
    }
    QString content = QStringLiteral(
        "/*--------------------------------*- C++ -*----------------------------------*\\\n"
        "| =========                 |                                                 |\n"
        "| \\\\      /  F ield         | OpenFOAM: The Open Source CFD Toolbox           |\n"
        "|  \\\\    /   O peration     | Version:  v2606                                 |\n"
        "|   \\\\  /    A nd           | Website:  www.openfoam.com                      |\n"
        "|    \\\\/     M anipulation  |                                                 |\n"
        "\\*---------------------------------------------------------------------------*/\n"
        "FoamFile\n"
        "{\n"
        "    version     2.0;\n"
        "    format      ascii;\n"
        "    class       dictionary;\n"
        "    object      decomposeParDict;\n"
        "}\n"
        "// * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * //\n\n"
        "numberOfSubdomains %1;\n\n"
        "method          scotch;\n\n"
        "// ************************************************************************* //\n");
    content = content.arg(cores);
    QDir(casePath).mkpath(QStringLiteral("system"));
    return writeWithBackup(path, content, error);
}

QStringList removeTimeDirs(const QString &casePath, QString *error)
{
    QStringList removed;
    QDir dir(casePath);
    if (!dir.exists()) {
        if (error) *error = QStringLiteral("Case directory does not exist.");
        return removed;
    }
    const QFileInfoList dirs = dir.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
    const QString rootAbs = dir.absolutePath();
    for (const QFileInfo &fi : dirs) {
        bool numeric = false;
        const double t = fi.fileName().toDouble(&numeric);
        if (!numeric) continue;
        if (qFuzzyIsNull(t)) continue; // keep 0/ and 0.orig
        if (fi.fileName() == QStringLiteral("0")) continue;
        const QString abs = fi.absoluteFilePath();
        if (!QDir::cleanPath(abs).startsWith(rootAbs + QLatin1Char('/'))) continue;
        if (QDir(abs).removeRecursively()) removed.append(fi.fileName());
    }
    if (!removed.isEmpty()) removed.sort();
    return removed;
}
}
