#include "ofcasesource.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QVector>
#include <algorithm>
#include <cmath>

namespace
{
struct TimeEntry
{
    QString name;
    double value = 0.0;
};

QStringList timeNames(const QString &rootPath)
{
    QDir dir(rootPath);
    const QFileInfoList entries = dir.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
    static const QRegularExpression numeric(QStringLiteral(R"(^\d+(?:\.\d+)?$)"));
    QVector<TimeEntry> list;
    for (const QFileInfo &fi : entries) {
        const QString name = fi.fileName();
        bool isTime = false;
        double value = 0.0;
        if (name == QLatin1String("0.orig")) {
            isTime = true;
            value = 0.0;
        } else if (numeric.match(name).hasMatch()) {
            isTime = true;
            value = name.toDouble();
        }
        if (isTime)
            list.append(TimeEntry{ name, value });
    }
    std::sort(list.begin(), list.end(), [](const TimeEntry &a, const TimeEntry &b) {
        if (a.value != b.value)
            return a.value < b.value;
        // Prefer the active 0/ over its 0.orig backup when both exist.
        if (a.name == QLatin1String("0") && b.name == QLatin1String("0.orig"))
            return false;
        if (a.name == QLatin1String("0.orig") && b.name == QLatin1String("0"))
            return true;
        return a.name < b.name;
    });
    QStringList names;
    for (const TimeEntry &e : list)
        names.append(e.name);
    // 0.orig is the backup of the initial state; when an active 0/ exists it
    // would duplicate the first frame of a playback/time series, so hide it.
    if (names.contains(QStringLiteral("0")) && names.contains(QStringLiteral("0.orig")))
        names.removeAll(QStringLiteral("0.orig"));
    return names;
}

bool isAsciiFieldFile(const QFileInfo &fi)
{
    QFile file(fi.absoluteFilePath());
    if (!file.open(QIODevice::ReadOnly))
        return false;
    const QByteArray head = file.read(6000);
    if (QString::fromUtf8(head.left(4096)).contains(QStringLiteral("format binary"), Qt::CaseInsensitive))
        return false;
    const QString text = QString::fromUtf8(head);
    static const QRegularExpression cls(
        QStringLiteral(R"(\bclass\s+(volScalarField|volVectorField)\s*;)"));
    return cls.match(text).hasMatch();
}

bool timeDirHasField(const QString &dirPath)
{
    const QFileInfoList files =
        QDir(dirPath).entryInfoList(QDir::Files | QDir::NoDotAndDotDot, QDir::Name);
    for (const QFileInfo &fi : files) {
        if (fi.fileName().startsWith(QLatin1Char('.')))
            continue;
        if (isAsciiFieldFile(fi))
            return true;
    }
    return false;
}

// Largest time that contains at least one readable ASCII vol*Field.  -1 when
// the directory has no result fields at all.
double latestFieldTime(const QString &rootPath)
{
    double best = -1.0;
    const QStringList times = timeNames(rootPath);
    const QDir root(rootPath);
    for (const QString &name : times) {
        const double v = (name == QLatin1String("0.orig")) ? 0.0 : name.toDouble();
        if (v < best)
            continue;
        if (timeDirHasField(root.filePath(name)))
            best = qMax(best, v);
    }
    return best;
}

bool meshPresent(const QString &rootPath)
{
    const QDir meshDir(QDir(rootPath).filePath(QStringLiteral("constant/polyMesh")));
    return QFileInfo::exists(meshDir.filePath(QStringLiteral("points")))
           && QFileInfo::exists(meshDir.filePath(QStringLiteral("faces")));
}
}

QStringList OFCaseSourceUtil::numericalTimeDirectories(const QString &rootPath)
{
    return timeNames(rootPath);
}

OFCaseSource OFCaseSourceUtil::resolve(const QString &casePath)
{
    OFCaseSource src;
    const QDir caseDir(casePath);
    const QString root = caseDir.absolutePath();
    src.meshRoot = root;
    src.timeRoot = root;
    src.parallel = false;
    src.processors = 0;

    static const QRegularExpression processorRe(QStringLiteral(R"(^processor(\d+)$)"));
    QVector<QPair<int, QString>> procs;
    const QFileInfoList dirs =
        caseDir.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
    for (const QFileInfo &fi : dirs) {
        const auto m = processorRe.match(fi.fileName());
        if (m.hasMatch())
            procs.append(qMakePair(m.captured(1).toInt(), fi.absoluteFilePath()));
    }
    std::sort(procs.begin(), procs.end(), [](const QPair<int, QString> &a, const QPair<int, QString> &b) {
        if (a.first != b.first)
            return a.first < b.first;
        return a.second < b.second;
    });
    for (const auto &p : procs)
        src.processorDirs.append(p.second);
    if (src.processorDirs.isEmpty())
        return src;

    const bool rootMesh = meshPresent(root);
    const bool procMesh = meshPresent(src.processorDirs.first());
    const double rootLatest = latestFieldTime(root);
    const double procLatest = latestFieldTime(src.processorDirs.first());

    bool parallel = false;
    if (!rootMesh && procMesh) {
        parallel = true;
    } else if (procLatest >= 0.0 && (rootLatest < 0.0 || procLatest > rootLatest + 1e-9)) {
        // The processors hold newer results than the root: the case is being
        // (or was last) run in parallel and has not been reconstructed yet.
        parallel = true;
    } else if (!rootMesh && procLatest >= 0.0) {
        parallel = true;
    }

    if (parallel) {
        src.parallel = true;
        src.processors = src.processorDirs.size();
        src.meshRoot = src.processorDirs.first();
        src.timeRoot = src.processorDirs.first();
    }
    return src;
}
