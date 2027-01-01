#ifndef OFFIELDREADER_H
#define OFFIELDREADER_H

#include <QList>
#include <QString>
#include <QStringList>
#include <QVector>
#include <QVector3D>

// One physical field discovered in a case's time directories.
struct OFFieldInfo
{
    QString name;
    QString className;   // volScalarField / volVectorField
    QStringList times;   // time directories that contain this field
};

// Cell values read from an ASCII volScalarField / volVectorField.
struct OFFieldData
{
    QString name;
    QString className;
    QString time;
    bool isVector = false;
    bool uniform = false;
    QVector<double> scalars;       // size 1 for uniform, cellCount otherwise
    QVector<QVector3D> vectors;    // size 1 for uniform, cellCount otherwise
};

// Lightweight ASCII reader used by the Mesh Scene field display.  It reads
// internalField values only (what ParaView shows on a cell-centred surface);
// binary fields are rejected with an actionable hint.
class OFFieldReader
{
public:
    static QList<OFFieldInfo> discoverFields(const QString &casePath);
    static bool readField(const QString &casePath, const QString &fieldName,
                          const QString &time, OFFieldData &out,
                          QString *error = nullptr);
};

#endif // OFFIELDREADER_H
