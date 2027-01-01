#ifndef WBCASE_H
#define WBCASE_H

#include <QString>
#include <QStringList>
#include <QVector>

// Lightweight, read-only inspection of an OpenFOAM case plus a handful of
// explicit dictionary writers used by the workbench run setup panel.
namespace WbCase
{
    struct PatchInfo
    {
        QString name;
        QString type;
        int nFaces = 0;
        int startFace = 0;
    };

    struct FieldInfo
    {
        QString name;
        QString classType;
        QString filePath;
    };

    struct CaseInfo
    {
        QString casePath;
        QString name;
        bool valid = false;
        bool hasControlDict = false;
        bool hasBlockMeshDict = false;
        bool hasSnappyDict = false;
        bool hasPolyMesh = false;
        bool hasDecomposeDict = false;
        bool hasTurbulence = false;
        bool hasTransport = false;
        QString meshError;

        QString application;
        QString startFrom = "startTime";
        double startTime = 0.0;
        double endTime = 0.0;
        double deltaT = 0.0;
        int writeInterval = 1;

        int cells = 0;
        int faces = 0;
        int points = 0;
        int processors = 1;
        QString turbulence;
        QString turbulenceModel;
        QString transportModel;
        QString nu;

        QVector<PatchInfo> patches;
        QVector<FieldInfo> fields;
        QStringList timeDirs;
        QString latestTime;
        QStringList logFiles;
        QStringList files;
    };

    // One-level case detection and helpers.
    bool isCaseDir(const QString &path);
    bool scanCase(const QString &casePath, CaseInfo &info, QString *error = nullptr);

    QString readTextFile(const QString &filePath, qint64 maxBytes = -1);
    QString stripComments(const QString &text);
    // Explicit user-triggered dictionary writes (Run Setup -> Apply).
    bool writeControlSettings(const QString &casePath,
                              const QString &application,
                              const QString &startFrom,
                              double endTime,
                              double deltaT,
                              int writeInterval,
                              QString *error = nullptr);
    bool writeDecomposeSettings(const QString &casePath, int cores, QString *error = nullptr);

    // Removes top-level numeric time directories except 0 (and never touches
    // non-numeric directories or anything outside the case).
    QStringList removeTimeDirs(const QString &casePath, QString *error = nullptr);
}

#endif // WBCASE_H
