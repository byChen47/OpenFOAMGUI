#ifndef OFFIELDDISPLAY_H
#define OFFIELDDISPLAY_H

#include <QVector>
#include <QVector3D>

#include "ofmeshreader.h"

// ─────────────────────────────────────────────────────────────────────────────
// Field display geometry for the Mesh Scene: Contour (iso-surfaces) and
// Vectors (arrow glyphs), ParaView style.
//
// This module is deliberately free of any UI / OpenGL / Widgets dependency:
// it only needs QtCore / QtGui (QVector, QVector3D) and the plain OFMeshData
// struct from ofmeshreader.h.  Everything is returned in world coordinates in
// the same frame as mesh.vertices; the scene is responsible for colouring,
// camera projection and z-buffering.  Triangle winding is unspecified (the
// renderer draws both sides); no normals are produced.
//
// Mesh conventions
//   * A cell is the set of faces referencing it through owner / neighbour:
//       - mesh.owner[f]      owns face f
//       - mesh.neighbour[f]  is the other cell of an internal face, or -1
//     Faces must be listed once (OpenFOAM layout); a face shared by two cells
//     is seen by both cells with the same vertex list (possibly reversed
//     orientation, which does not matter here).
//   * Cells may be arbitrary polyhedra (any number of faces, arbitrary vertex
//     order, non-planar faces): no hexahedral vertex ordering is assumed.
//   * The mesh is "valid" when cellCount > 0, vertices / faces are non-empty
//     and owner covers every face.  Invalid meshes produce empty geometry.
//   * Vector field inputs (`cellVectors`) are per-cell; a single-element array
//     is accepted as a uniform vector field.  A short array is treated as
//     "no vector" for the missing tail.
// ─────────────────────────────────────────────────────────────────────────────

// One triangle of an iso-surface, in world coordinates.
struct OFIsoTriangle
{
    QVector3D a, b, c;
};

// One iso-surface level: the requested value plus the triangles that cross it.
struct OFIsoSurface
{
    double value = 0.0;
    QVector<OFIsoTriangle> triangles;
};

// Mean of the unique vertices of each cell; size == mesh.cellCount (empty if
// mesh invalid).  Vertices are deduplicated per cell across all its faces, so
// the result is the geometric centre of a hexahedron / tetrahedron / wedge and
// the vertex average of an arbitrary polyhedron.  Non-finite vertex positions
// are ignored; cells without any usable vertex get (0,0,0).
QVector<QVector3D> ofCellCenters(const OFMeshData &mesh);

// Build iso-surfaces for each value in isoValues using marching tetrahedra.
// - vertexValues: scalar at each mesh vertex (size == vertices.size(); may be
//   empty or contain NaN for vertices without a value -> fall back to the owning
//   cell value).
// - cellValues: scalar per cell (size == cellCount; or size 1 for a uniform
//   field).  A non-finite / missing cell value makes the cell centroid fall
//   back to the mean of the cell's finite vertex values; if that is unavailable
//   too, the cell is skipped.  Every finite vertex value is used as-is; only a
//   non-finite or missing vertex value falls back to the cell value.
// - Each cell is decomposed into tetrahedra: cell centroid + every cell face
//   triangulated as a fan.  A face shared by two cells uses the same vertex
//   values/positions, and the centroid value is cellValues[cell], so the surface
//   is watertight across cell faces (cut points are canonicalised by vertex id).
// - Only tets whose closed [min, max] range contains the iso value are cut, and
//   constant tets are skipped; a node is "inside" when its value is >= iso.
//   Values strictly outside the global data range, or equal to the global min
//   or max, produce no triangles (so the field extremes never degenerate into
//   boundary shells).  Nodes inside the range that happen to equal the iso
//   value place the cut point exactly on that node, which is what makes an iso
//   plane coinciding with a grid face (f = x, iso = 0.5 on a 2^n hex grid)
//   come out as the full tiling of that plane.  Zero-area / non-finite
//   triangles are never emitted and no division by zero can occur.
// - Returns one OFIsoSurface per requested value (same order; empty triangles
//   when nothing crosses).  The returned `value` equals the requested value
//   even for non-finite requests (which produce no triangles).  NaN/Inf inputs
//   and degenerate tets are skipped safely; invalid meshes return one empty
//   surface per requested value.
QVector<OFIsoSurface> ofIsoSurfaces(const OFMeshData &mesh,
                                    const QVector<float> &vertexValues,
                                    const QVector<double> &cellValues,
                                    const QVector<double> &isoValues);

// Pick about targetCount cells spread over the domain for vector arrows.
// - Spatial binning: 2D bins when the mesh is thin (min bbox extent <
//   0.08 * max extent), else 3D bins; one cell per occupied bin, preferring
//   the largest |v| (ties: lower cell index).  The active bin counts are
//   proportional to the domain extents and their product is tuned to
//   targetCount; the thin axis is not binned.  Deterministic.  Returned cell
//   indices are sorted ascending and unique.
// - Returns empty for targetCount <= 0, no cells, no vectors with non-zero
//   magnitude, or non-finite vector/centre data.  `centers` may be empty (or
//   sized differently from cellCount) to use ofCellCenters(mesh).
// - `cellVectors` is per cell; a single-element array is a uniform field.
QVector<int> ofGlyphCells(const OFMeshData &mesh,
                          const QVector<QVector3D> &cellVectors,
                          const QVector<QVector3D> &centers,
                          int targetCount);

// One arrow glyph: centred on the cell centre.  `tip = center + dir * L / 2`
// where the total arrow length is
//     L = typicalSpacing * 1.6 * lengthScale * (|v| / maxMagnitude)
// so |tip - center| == L / 2 and base == center - dir * L / 2.
struct OFGlyphArrow
{
    int cell = -1;
    QVector3D center;
    QVector3D tip;
    double magnitude = 0.0;
};

// One triangle of the glyph geometry; `arrow` indexes into OFGlyphMesh::arrows.
struct OFGlyphTriangle
{
    QVector3D a, b, c;
    int arrow = -1;
};

struct OFGlyphMesh
{
    QVector<OFGlyphArrow> arrows;
    QVector<OFGlyphTriangle> triangles;
};

// Build centered arrow glyphs for the selected cells (see ofGlyphCells; if
// cellIndices is empty, select with ofGlyphCells(targetCount)).
// - Arrow direction = normalized cell vector; arrows are centered on the cell
//   centre.  A single-element cellVectors array is treated as a uniform field;
//   missing entries count as zero vectors.
// - maxMagnitude is the largest |v| over all cells of the mesh (finite
//   vectors); it is the normalisation used for every arrow, so lengths are
//   independent of targetCount and of an explicit cellIndices subset.
// - Length = typicalSpacing * 1.6 * lengthScale * (|v| / maxMagnitude), where
//   typicalSpacing = sqrt(area/cellCount) for 2D (thin) meshes, else
//   cbrt(volume/cellCount) using the bounding box; skip |v| < 1e-9 * maxMagnitude.
//   An arrow whose length would fall below 1e-5 * max(|center|, spacing) is
//   also skipped: at that size float world coordinates collapse the cross
//   section to zero-area triangles (and the arrow is sub-pixel anyway).
// - Geometry per arrow: 3-sided prism shaft (2 caps + 3 quad sides = 8 tris) +
//   8-segment cone head (8 sides + 8-triangle base fan = 16 tris) = 24 triangles
//   per arrow, fixed.  Radius scales with typicalSpacing:
//       head radius  = min(0.26 * spacing, 0.55 * L)
//       shaft radius = min(0.085 * spacing, 0.45 * headRadius)
//       head length  = 0.35 * L
//   For a longest arrow (L = 1.6 * spacing) that is head 0.26*spacing, shaft
//   0.085*spacing.  Shorter arrows shrink their radii proportionally (0.55*L
//   and 0.45*head) so they stay arrow-shaped instead of becoming blobs or
//   sub-pixel-thin spikes.  On a damBreak-like 2D layer (spacing ~0.01226 m)
//   this is a 3.2 mm head radius / 1.04 mm shaft radius and ~6.4 mm head
//   diameter for the longest arrows, 24 triangles per arrow unchanged.
// - All coordinates are world space.  OFGlyphTriangle.arrow indexes into
//   OFGlyphMesh::arrows.  Explicit cellIndices are de-duplicated (first
//   occurrence wins), out-of-range cells are ignored, and targetCount is
//   ignored when cellIndices is non-empty.  Returns empty geometry when the
//   mesh is invalid, maxMagnitude is zero, lengthScale is not positive/finite,
//   or the cell spacing degenerates.
OFGlyphMesh ofVectorGlyphs(const OFMeshData &mesh,
                           const QVector<QVector3D> &cellVectors,
                           int targetCount,
                           double lengthScale = 1.0,
                           const QVector<int> &cellIndices = {});

// Bounding-box diagonal / typical cell spacing (2D-aware) for scene auto-scaling.
// ofBoundsDiagonal: diagonal of the bounding box of mesh.vertices (falls back
// to mesh.bounds when there are no vertices); 0 for an empty / degenerate mesh.
// ofTypicalSpacing: sqrt(area / cellCount) for thin meshes (min extent < 0.08 *
// max extent, area = product of the two largest extents), else
// cbrt(volume / cellCount) from the bounding box; 0 when undefined.
double ofTypicalSpacing(const OFMeshData &mesh);
double ofBoundsDiagonal(const OFMeshData &mesh);

#endif // OFFIELDDISPLAY_H
