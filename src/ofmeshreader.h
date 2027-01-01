#ifndef OFMESHREADER_H
#define OFMESHREADER_H

#include <QString>
#include <QVector>
#include <QVector3D>
#include <QMap>

struct OFCaseSource;

// Plain ASCII subset of an OpenFOAM polyMesh together with a little bit of
// metadata that the visualisation layer needs.
//
// The original fields (vertices / faces / faceColors / patches / bounds /
// cellValues / fieldName) keep their meaning so existing callers continue to
// work unchanged.  The extra fields are additive.
struct OFMeshData {
    QVector<QVector3D>     vertices;     // Point coordinates
    QVector<QVector<uint>> faces;        // Face connectivity (indices into vertices)
    QVector<QVector3D>     faceColors;   // Color per face (based on patch)
    QMap<QString, QVector<uint>> patches; // Patch name → face indices

    // ── Added for the OpenFOAM Workbench scene ──────────────────────────
    QMap<QString, QString> patchTypes;   // Patch name → OpenFOAM patch type
    QVector<QString>       patchOrder;   // Boundary declaration order
    int                    cellCount = 0; // From owner (max(owner) + 1); 0 if unknown
    QVector<int>           owner;        // Owner cell per face (internal + boundary)
    QVector<int>           neighbour;    // Neighbour cell per face; -1 for boundary faces
    // True when the mesh was reconstructed from processor0 … processorN.  The
    // cells of all processors are concatenated in processor order; processor
    // boundary faces are drawn as internal geometry (not as patches).
    bool                   parallel = false;
    int                    processorCount = 0;
    // ────────────────────────────────────────────────────────────────────

    double bounds[6] = {0, 0, 0, 0, 0, 0}; // xmin, xmax, ymin, ymax, zmin, zmax
    QVector<double>        cellValues;   // Field values per cell (from readField)
    QString                fieldName;    // Name of the loaded field
};

// Reads ASCII OpenFOAM polyMesh directories (constant/polyMesh/{points,faces,
// boundary,owner}).  Binary/gzip meshes are deliberately rejected with a clear
// message instead of producing meaningless geometry.
class OFMeshReader
{
public:
    OFMeshReader();

    // Parse OpenFOAM polyMesh directory.  On failure lastError() explains why.
    bool readMesh(const QString &casePath, OFMeshData &mesh);

    // Parse a single field for cell/point data coloring
    bool readField(const QString &fieldPath, OFMeshData &mesh);

    QString lastError() const { return m_error; }

    // Stable palette shared with the visualisation layer.  Both patch name and
    // OpenFOAM type are considered (e.g. movingWall gets the amber lid colour
    // even though its type is "wall").
    static QVector3D colorForPatch(const QString &patchName, const QString &patchType);

private:
    bool readMeshData(const QString &polyMeshDir, OFMeshData &mesh);
    bool readParallelMesh(const OFCaseSource &source, OFMeshData &mesh);
    bool readPoints(const QString &filePath, QVector<QVector3D> &points);
    bool readFaces(const QString &filePath, QVector<QVector<uint>> &faces);
    bool readBoundary(const QString &filePath,
                      const QVector<QVector<uint>> &faces,
                      QVector<QVector3D> &colors,
                      QMap<QString, QVector<uint>> &patches,
                      QMap<QString, QString> &patchTypes,
                      QVector<QString> &patchOrder);
    bool readIndexList(const QString &filePath, QVector<int> &values);

    void computeBounds(OFMeshData &mesh);

    QString m_error;
};

#endif // OFMESHREADER_H
