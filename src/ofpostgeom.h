#ifndef OFPOSTGEOM_H
#define OFPOSTGEOM_H

#include <QVector>
#include <QVector3D>

#include "ofmeshreader.h"

// How one vertex of a Slice / Clip polygon relates to an edge of the source
// cell: its scalar value for Point Data display is
//     lerp(pointValue[a], pointValue[b], t)   (or pointValue[a] when b < 0).
struct OFPostSample
{
    int a = -1;
    int b = -1;
    float t = 0.0f;
};

// One polygon of the Mesh Scene's Slice / Clip geometry in world coordinates.
struct OFPostPolygon
{
    QVector<QVector3D> points;
    QVector<OFPostSample> samples; // parallel to points; used for Point Data
    int cell = -1;   // owner cell, used to pick the field colour
    bool cut = false; // true when the polygon lies on the cutting plane
};

// Cell topology cache for ParaView-style Slice and Clip post-processing.
//
// The workbench only reads boundary faces for its normal mesh view; slice and
// clip need the cells behind them.  OFPostGeometry derives cell→faces, cell
// bounds and cell centres from owner/neighbour once per mesh and produces:
//
//   slice(axis, position)  — the cross-section of every cell intersected by
//                            the plane, ordered around each cell's centroid
//                            (cells are convex in OpenFOAM, so the planar
//                            section is a convex polygon);
//   clip(axis, position)   — the geometric clip: boundary faces of the kept
//                            cells clipped by the plane plus the cut surface
//                            (the slice polygons).  Hidden patches can be
//                            excluded through `visibleFace`.
//
// Both are approximations of ParaView's plane/cell intersection for convex
// cells: a cut polygon is coloured with the value of its cell (cell-centred
// data, no interpolation or subdivision at the plane).
class OFPostGeometry
{
public:
    bool build(const OFMeshData &mesh);
    bool isValid() const { return m_valid; }
    int cellCount() const { return m_cellCount; }
    QVector3D cellMin(int cell) const { return m_cellMin.value(cell); }
    QVector3D cellMax(int cell) const { return m_cellMax.value(cell); }

    // axis: 0 = X, 1 = Y, 2 = Z; position in mesh coordinates.
    QVector<OFPostPolygon> slice(int axis, double position) const;

    // clip keeps the side where coordinate(axis) <= position, or >= position
    // when `invert` is true.  `visibleFace[f]` must be true for boundary faces
    // of visible patches; internal faces are never used as clip boundary.
    QVector<OFPostPolygon> clip(int axis, double position, bool invert,
                                const QVector<bool> &visibleFace) const;

private:
    bool m_valid = false;
    int m_cellCount = 0;
    const OFMeshData *m_mesh = nullptr;
    QVector<QVector<int>> m_cellFaces;
    QVector<QVector3D> m_cellMin;
    QVector<QVector3D> m_cellMax;
    QVector<QVector3D> m_cellCentre;
    double m_eps = 1e-6;
};

#endif // OFPOSTGEOM_H
