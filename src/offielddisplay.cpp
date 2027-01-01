#include "offielddisplay.h"

#include <QHash>
#include <QSet>

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

namespace
{
// ── Small double-precision geometry helpers ─────────────────────────────────
// Interpolation and tetrahedron tests run in double; only the final world
// coordinates are narrowed to the float QVector3D used by the mesh.
struct V3
{
    double x = 0.0;
    double y = 0.0;
    double z = 0.0;
};

inline V3 fromQ(const QVector3D &p)
{
    return V3{ double(p.x()), double(p.y()), double(p.z()) };
}

inline QVector3D toQ(const V3 &p)
{
    return QVector3D(float(p.x), float(p.y), float(p.z));
}

inline bool finiteD(double v)
{
    return std::isfinite(v);
}

inline bool finiteV3(const V3 &p)
{
    return finiteD(p.x) && finiteD(p.y) && finiteD(p.z);
}

inline bool finiteQ(const QVector3D &p)
{
    return finiteD(double(p.x())) && finiteD(double(p.y())) && finiteD(double(p.z()));
}

inline V3 operator+(const V3 &a, const V3 &b)
{
    return V3{ a.x + b.x, a.y + b.y, a.z + b.z };
}

inline V3 operator-(const V3 &a, const V3 &b)
{
    return V3{ a.x - b.x, a.y - b.y, a.z - b.z };
}

inline V3 operator*(const V3 &a, double s)
{
    return V3{ a.x * s, a.y * s, a.z * s };
}

inline double dot(const V3 &a, const V3 &b)
{
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

inline V3 cross(const V3 &a, const V3 &b)
{
    return V3{ a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x };
}

inline double length(const V3 &a)
{
    return std::sqrt(dot(a, a));
}

inline double component(const V3 &a, int axis)
{
    return axis == 0 ? a.x : (axis == 1 ? a.y : a.z);
}

// ── Mesh helpers ────────────────────────────────────────────────────────────
struct Bounds
{
    double lo[3] = { 0.0, 0.0, 0.0 };
    double hi[3] = { 0.0, 0.0, 0.0 };
    bool valid = false;
};

inline double extentOf(const Bounds &b, int axis)
{
    return b.hi[axis] - b.lo[axis];
}

// Bounding box of the finite mesh vertices; falls back to mesh.bounds when the
// vertex array is empty (or contains no finite point) but bounds are usable.
Bounds computeBounds(const OFMeshData &mesh)
{
    Bounds b;
    for (const QVector3D &q : mesh.vertices) {
        if (!finiteQ(q))
            continue;
        const V3 p = fromQ(q);
        if (!b.valid) {
            b.lo[0] = b.hi[0] = p.x;
            b.lo[1] = b.hi[1] = p.y;
            b.lo[2] = b.hi[2] = p.z;
            b.valid = true;
        } else {
            for (int a = 0; a < 3; ++a) {
                const double v = component(p, a);
                if (v < b.lo[a])
                    b.lo[a] = v;
                if (v > b.hi[a])
                    b.hi[a] = v;
            }
        }
    }
    if (!b.valid) {
        const double lo[3] = { mesh.bounds[0], mesh.bounds[2], mesh.bounds[4] };
        const double hi[3] = { mesh.bounds[1], mesh.bounds[3], mesh.bounds[5] };
        bool ok = true;
        bool anyExtent = false;
        for (int a = 0; a < 3; ++a) {
            if (!finiteD(lo[a]) || !finiteD(hi[a]) || hi[a] < lo[a]) {
                ok = false;
                break;
            }
            if (hi[a] > lo[a])
                anyExtent = true;
        }
        if (ok && anyExtent) {
            for (int a = 0; a < 3; ++a) {
                b.lo[a] = lo[a];
                b.hi[a] = hi[a];
            }
            b.valid = true;
        }
    }
    return b;
}

// A mesh is usable for topology when it has cells, vertices, faces and an
// owner array that covers every face.  neighbour may be shorter (boundary).
bool meshIsValid(const OFMeshData &mesh)
{
    return mesh.cellCount > 0 && !mesh.vertices.isEmpty() && !mesh.faces.isEmpty()
           && mesh.owner.size() >= mesh.faces.size();
}

// Cell → face incidence built once from owner / neighbour.  The same face can
// be referenced by two cells; faces listed with owner == neighbour count once.
bool buildCellFaces(const OFMeshData &mesh, QVector<QVector<int>> &cellFaces)
{
    cellFaces.clear();
    if (!meshIsValid(mesh))
        return false;
    const int nFaces = int(mesh.faces.size());
    cellFaces.resize(mesh.cellCount);
    for (int f = 0; f < nFaces; ++f) {
        const int own = mesh.owner.at(f);
        if (own >= 0 && own < mesh.cellCount)
            cellFaces[own].append(f);
        const int nb = (f < mesh.neighbour.size()) ? mesh.neighbour.at(f) : -1;
        if (nb >= 0 && nb < mesh.cellCount && nb != own)
            cellFaces[nb].append(f);
    }
    return true;
}

// Vector lookup for glyph routines: per-cell array, or a single uniform vector.
// Missing entries of a short array are reported as "no vector".
inline bool vectorAtCell(const QVector<QVector3D> &cellVectors, int cell, QVector3D &out)
{
    if (cell < 0 || cellVectors.isEmpty())
        return false;
    if (cellVectors.size() == 1) {
        out = cellVectors.at(0);
        return true;
    }
    if (cell < int(cellVectors.size())) {
        out = cellVectors.at(cell);
        return true;
    }
    return false;
}

inline double magnitudeOf(const QVector3D &q)
{
    const V3 v = fromQ(q);
    return length(v);
}

QVector<QVector3D> glyphCenters(const OFMeshData &mesh, const QVector<QVector3D> &centers)
{
    if (mesh.cellCount > 0 && centers.size() == mesh.cellCount)
        return centers;
    return ofCellCenters(mesh);
}

// 2D (thin) when the smallest bounding-box extent is below 8 % of the largest.
inline bool isThinBox(const Bounds &b)
{
    const double ex = extentOf(b, 0);
    const double ey = extentOf(b, 1);
    const double ez = extentOf(b, 2);
    const double emax = std::max(ex, std::max(ey, ez));
    const double emin = std::min(ex, std::min(ey, ez));
    return emax > 0.0 && emin < 0.08 * emax;
}

// Distribute `target` bins over the active axes.  The bin counts are
// proportional to the extents and their product is tuned to `target`; axes
// whose proportional share falls below one bin are pinned to one and the other
// axes absorb the remaining product.  Returns nothing; bins[] holds the counts.
void chooseBinCounts(const double *ext, int dim, int target, int *bins)
{
    for (int a = 0; a < 3; ++a)
        bins[a] = 1;
    if (dim <= 0 || target <= 0)
        return;
    const int effTarget = std::min(target, 20000);

    bool fixed[3] = { false, false, false };
    double raw[3] = { 1.0, 1.0, 1.0 };
    double remaining = double(effTarget);

    // Proportional (product-constrained) allocation with clamping at 1 bin.
    for (int pass = 0; pass <= dim + 1; ++pass) {
        double prodE = 1.0;
        int nFree = 0;
        for (int a = 0; a < dim; ++a) {
            if (fixed[a])
                continue;
            prodE *= ext[a];
            ++nFree;
        }
        if (nFree == 0)
            break;
        double vals[3] = { 1.0, 1.0, 1.0 };
        bool clamped = false;
        for (int a = 0; a < dim; ++a) {
            if (fixed[a])
                continue;
            double v = 0.0;
            if (prodE > 0.0 && remaining > 0.0) {
                const double numerator = remaining * std::pow(ext[a], nFree);
                v = std::pow(numerator / prodE, 1.0 / double(nFree));
            }
            vals[a] = v;
            if (!(v >= 1.0) || !std::isfinite(v)) {
                raw[a] = 1.0;
                fixed[a] = true;
                clamped = true;
            }
        }
        if (clamped)
            continue;
        for (int a = 0; a < dim; ++a) {
            if (!fixed[a])
                raw[a] = vals[a];
        }
        break;
    }

    for (int a = 0; a < dim; ++a) {
        if (fixed[a]) {
            bins[a] = 1;
            continue;
        }
        long long r = 1;
        if (std::isfinite(raw[a]))
            r = std::llround(raw[a]);
        bins[a] = int(std::max<long long>(1, std::min<long long>(r, 512)));
    }

    // Local search: nudge single axes by ±1 while that brings the product
    // closer to the requested count (deterministic: axes in order, -1 first).
    long long prod = 1;
    for (int a = 0; a < dim; ++a)
        prod *= bins[a];
    for (int iter = 0; iter < 256; ++iter) {
        double bestErr = std::fabs(std::log(double(prod) / double(effTarget)));
        if (prod == effTarget)
            break;
        int bestAxis = -1;
        int bestDelta = 0;
        long long bestProd = prod;
        for (int a = 0; a < dim; ++a) {
            for (int delta : { -1, 1 }) {
                const int next = bins[a] + delta;
                if (next < 1 || next > 512)
                    continue;
                const long long np = prod / bins[a] * next;
                const double err = std::fabs(std::log(double(np) / double(effTarget)));
                if (err < bestErr - 1e-12) {
                    bestErr = err;
                    bestAxis = a;
                    bestDelta = delta;
                    bestProd = np;
                }
            }
        }
        if (bestAxis < 0)
            break;
        bins[bestAxis] += bestDelta;
        prod = bestProd;
    }
}

} // namespace

// ─────────────────────────────────────────────────────────────────────────────
// Cell centres
// ─────────────────────────────────────────────────────────────────────────────
QVector<QVector3D> ofCellCenters(const OFMeshData &mesh)
{
    QVector<QVector3D> centers;
    if (!meshIsValid(mesh))
        return centers;
    QVector<QVector<int>> cellFaces;
    if (!buildCellFaces(mesh, cellFaces))
        return centers;

    const int nVerts = int(mesh.vertices.size());
    centers.resize(mesh.cellCount);
    QSet<int> seen;
    for (int cell = 0; cell < mesh.cellCount; ++cell) {
        seen.clear();
        double sx = 0.0, sy = 0.0, sz = 0.0;
        int count = 0;
        for (const int f : std::as_const(cellFaces.at(cell))) {
            for (const uint vi : mesh.faces.at(f)) {
                if (vi >= static_cast<uint>(nVerts))
                    continue;
                const int idx = int(vi);
                if (seen.contains(idx))
                    continue;
                seen.insert(idx);
                const QVector3D &p = mesh.vertices.at(idx);
                if (!finiteQ(p))
                    continue;
                sx += double(p.x());
                sy += double(p.y());
                sz += double(p.z());
                ++count;
            }
        }
        centers[cell] = count > 0
                            ? QVector3D(float(sx / double(count)), float(sy / double(count)),
                                        float(sz / double(count)))
                            : QVector3D(0.0f, 0.0f, 0.0f);
    }
    return centers;
}

// ─────────────────────────────────────────────────────────────────────────────
// Iso-surfaces (marching tetrahedra on centroid + face-fan tets)
// ─────────────────────────────────────────────────────────────────────────────
namespace
{
struct IsoNode
{
    V3 p;          // world position
    double v = 0.0; // scalar value
    int key = -1;  // global vertex id, or nVerts + cell for the cell centroid
};

// Cut point on the segment [na, nb] at `iso`.  The interpolation always runs
// from the lower key to the higher key, so the same mesh edge produces the
// bit-identical point in every cell / tetrahedron that uses it.
inline V3 cutPoint(const IsoNode &na, const IsoNode &nb, double iso)
{
    const IsoNode *a = &na;
    const IsoNode *b = &nb;
    if (a->key > b->key)
        std::swap(a, b);
    const double dv = b->v - a->v;
    double t = 0.0;
    if (dv != 0.0 && std::isfinite(dv)) {
        t = (iso - a->v) / dv;
        if (!std::isfinite(t))
            t = 0.0;
        t = std::max(0.0, std::min(1.0, t));
    }
    // Snap cuts that land within 1e-7 of an endpoint onto the node itself.
    // This keeps near-equal scalar values (e.g. iso == centroid value to
    // float rounding) from producing sub-ULP slivers that vanish when the
    // world coordinates are narrowed to float.
    if (t <= 1.0e-7)
        return a->p;
    if (t >= 1.0 - 1.0e-7)
        return b->p;
    return V3{ a->p.x + (b->p.x - a->p.x) * t, a->p.y + (b->p.y - a->p.y) * t,
               a->p.z + (b->p.z - a->p.z) * t };
}

inline void emitIsoTriangle(QVector<OFIsoTriangle> &tris, const V3 &a, const V3 &b, const V3 &c,
                            double areaEps)
{
    if (!finiteV3(a) || !finiteV3(b) || !finiteV3(c))
        return;
    // Validate the *float* output geometry: a double-precision sliver can
    // collapse to a zero-area triangle when narrowed to QVector3D, and such
    // triangles must never be emitted.
    const QVector3D qa = toQ(a);
    const QVector3D qb = toQ(b);
    const QVector3D qc = toQ(c);
    if (!finiteQ(qa) || !finiteQ(qb) || !finiteQ(qc))
        return;
    const V3 fa = fromQ(qa);
    const V3 fb = fromQ(qb);
    const V3 fc = fromQ(qc);
    const V3 cr = cross(fb - fa, fc - fa);
    const double twiceArea = length(cr);
    if (!std::isfinite(twiceArea) || !(twiceArea > 2.0 * areaEps))
        return;
    tris.append(OFIsoTriangle{ qa, qb, qc });
}
} // namespace

QVector<OFIsoSurface> ofIsoSurfaces(const OFMeshData &mesh, const QVector<float> &vertexValues,
                                    const QVector<double> &cellValues,
                                    const QVector<double> &isoValues)
{
    QVector<OFIsoSurface> surfaces;
    surfaces.reserve(isoValues.size());
    for (const double iso : isoValues) {
        OFIsoSurface s;
        s.value = iso;
        surfaces.append(s);
    }
    if (isoValues.isEmpty() || !meshIsValid(mesh))
        return surfaces;

    const Bounds box = computeBounds(mesh);
    if (!box.valid)
        return surfaces;
    const double dx = extentOf(box, 0);
    const double dy = extentOf(box, 1);
    const double dz = extentOf(box, 2);
    const double diag = std::sqrt(dx * dx + dy * dy + dz * dz);
    if (!(diag > 0.0) || !std::isfinite(diag))
        return surfaces;

    QVector<QVector<int>> cellFaces;
    if (!buildCellFaces(mesh, cellFaces))
        return surfaces;

    const int nVerts = int(mesh.vertices.size());
    const int nIso = int(isoValues.size());
    // Scale-aware robustness thresholds.  Both are far below the size of a
    // legitimate tet / triangle on any mesh that resolves the domain.
    const double volume6Eps = 6.0e-13 * diag * diag * diag;
    const double areaEps = 1.0e-12 * diag * diag;

    // Data range over all finite vertex / cell values.  Iso values outside the
    // open interval (globalMin, globalMax) cannot produce geometry; in
    // particular iso == global min or iso == global max returns nothing, so
    // the surface does not degenerate into a boundary shell at the field
    // extremes.  (This is the range of the inputs; every emitted node value is
    // one of these inputs or their average, so it lies inside the same range.)
    double dataMin = std::numeric_limits<double>::infinity();
    double dataMax = -std::numeric_limits<double>::infinity();
    bool haveData = false;
    auto noteValue = [&dataMin, &dataMax, &haveData](double v) {
        if (!finiteD(v))
            return;
        if (v < dataMin)
            dataMin = v;
        if (v > dataMax)
            dataMax = v;
        haveData = true;
    };
    for (const float fv : vertexValues)
        noteValue(double(fv));
    for (const double cv : cellValues)
        noteValue(cv);
    if (!haveData || !(dataMax > dataMin))
        return surfaces;

    QVector<double> iso(nIso);
    QVector<char> isoUsable(nIso, 0);
    for (int k = 0; k < nIso; ++k) {
        iso[k] = isoValues.at(k);
        isoUsable[k] = (finiteD(iso[k]) && iso[k] > dataMin && iso[k] < dataMax) ? 1 : 0;
    }

    // Cell-value layout: size 1 → uniform; size == cellCount → per cell.
    // Anything else is treated as "no cell values" (vertex-only fallback).
    const bool uniformCell = cellValues.size() == 1;
    const bool perCell = cellValues.size() == mesh.cellCount;
    const bool haveCellValues = uniformCell || perCell;

    QHash<int, int> localOf; // global vertex id → index in `nodes`
    QVector<int> uniq;       // unique valid vertex ids of the current cell
    QVector<IsoNode> nodes;  // node 0 = cell centroid, then the unique vertices
    QVector<int> faceLoc;    // per-face node indices
    QVector<int> inIdx, outIdx;

    for (int cell = 0; cell < mesh.cellCount; ++cell) {
        const QVector<int> &faces = cellFaces.at(cell);
        if (faces.isEmpty())
            continue;

        const double rawCell = haveCellValues
                                   ? (uniformCell ? cellValues.at(0) : cellValues.at(cell))
                                   : std::numeric_limits<double>::quiet_NaN();

        // ── Collect the cell's unique, finite vertices ──────────────────────
        localOf.clear();
        uniq.clear();
        for (const int f : faces) {
            for (const uint vi : mesh.faces.at(f)) {
                if (vi >= static_cast<uint>(nVerts))
                    continue;
                const int v = int(vi);
                if (localOf.contains(v))
                    continue;
                localOf.insert(v, -1);
                if (finiteQ(mesh.vertices.at(v)))
                    uniq.append(v);
            }
        }
        if (uniq.isEmpty())
            continue;

        // ── Cell centroid (mean of the unique vertices) and its value ───────
        double sx = 0.0, sy = 0.0, sz = 0.0;
        for (const int v : std::as_const(uniq)) {
            const QVector3D &p = mesh.vertices.at(v);
            sx += double(p.x());
            sy += double(p.y());
            sz += double(p.z());
        }
        const double invCount = 1.0 / double(uniq.size());
        const V3 centroid{ sx * invCount, sy * invCount, sz * invCount };

        double centroidValue = rawCell;
        if (!finiteD(centroidValue)) {
            // Missing / non-finite cell value: average the finite vertex values.
            double sum = 0.0;
            int n = 0;
            for (const int v : std::as_const(uniq)) {
                if (v < int(vertexValues.size()) && finiteD(double(vertexValues.at(v)))) {
                    sum += double(vertexValues.at(v));
                    ++n;
                }
            }
            centroidValue = n > 0 ? sum / double(n) : std::numeric_limits<double>::quiet_NaN();
        }
        if (!finiteD(centroidValue))
            continue;

        // ── Nodes: centroid first, then the unique vertices ─────────────────
        nodes.clear();
        nodes.reserve(uniq.size() + 1);
        nodes.append(IsoNode{ centroid, centroidValue, nVerts + cell });
        double cellMin = centroidValue;
        double cellMax = centroidValue;
        for (const int v : std::as_const(uniq)) {
            double value = std::numeric_limits<double>::quiet_NaN();
            if (v < int(vertexValues.size()) && finiteD(double(vertexValues.at(v))))
                value = double(vertexValues.at(v));
            else if (finiteD(rawCell))
                value = rawCell; // NaN/missing vertex value → owning cell value
            int idx = -1;
            if (finiteD(value)) {
                idx = nodes.size();
                nodes.append(IsoNode{ fromQ(mesh.vertices.at(v)), value, v });
                if (value < cellMin)
                    cellMin = value;
                if (value > cellMax)
                    cellMax = value;
            }
            localOf.insert(v, idx);
        }

        // Cheap cell-level reject: no iso value strictly inside the cell range.
        bool cellRelevant = false;
        for (int k = 0; k < nIso; ++k) {
            if (isoUsable[k] && iso[k] >= cellMin && iso[k] <= cellMax) {
                cellRelevant = true;
                break;
            }
        }
        if (!cellRelevant)
            continue;

        // ── Centroid + face-fan tetrahedra ──────────────────────────────────
        for (const int f : faces) {
            const QVector<uint> &face = mesh.faces.at(f);
            faceLoc.clear();
            faceLoc.reserve(face.size());
            bool faceOk = true;
            for (const uint vi : face) {
                if (vi >= static_cast<uint>(nVerts)) {
                    faceOk = false;
                    break;
                }
                const int loc = localOf.value(int(vi), -1);
                if (loc < 0) {
                    faceOk = false; // vertex without a usable value/position
                    break;
                }
                faceLoc.append(loc);
            }
            if (!faceOk || faceLoc.size() < 3)
                continue;

            for (int t = 1; t + 1 < faceLoc.size(); ++t) {
                const int tetIdx[4] = { 0, faceLoc.at(0), faceLoc.at(t), faceLoc.at(t + 1) };
                const IsoNode &n0 = nodes.at(tetIdx[0]);
                const IsoNode &n1 = nodes.at(tetIdx[1]);
                const IsoNode &n2 = nodes.at(tetIdx[2]);
                const IsoNode &n3 = nodes.at(tetIdx[3]);

                // Degenerate tet (collinear / duplicate nodes, zero volume).
                const double vol6 = std::fabs(dot(n1.p - n0.p, cross(n2.p - n0.p, n3.p - n0.p)));
                if (!std::isfinite(vol6) || vol6 <= volume6Eps)
                    continue;

                double tmin = n0.v;
                double tmax = n0.v;
                for (int q = 1; q < 4; ++q) {
                    const double v = nodes.at(tetIdx[q]).v;
                    if (v < tmin)
                        tmin = v;
                    if (v > tmax)
                        tmax = v;
                }
                if (!(tmax > tmin))
                    continue;

                const IsoNode *tn[4] = { &n0, &n1, &n2, &n3 };
                for (int k = 0; k < nIso; ++k) {
                    if (!isoUsable[k])
                        continue;
                    const double isoV = iso[k];
                    // The iso value must lie inside the closed tet range.  A
                    // constant tet (tmax == tmin) was rejected above.
                    if (!(isoV >= tmin) || !(isoV <= tmax))
                        continue;

                    // Inside = value greater than or equal to iso.  An inside
                    // node whose value equals iso places the cut exactly on
                    // that node.  This is what lets an iso plane that coincides
                    // with a grid face (e.g. f = x, iso = 0.5 on a 2^n grid) be
                    // extracted as the set of grid-face triangles: the tets with
                    // three iso-valued face nodes and a centroid on the lower
                    // side cut directly into that face triangle.  Cut points on
                    // the crossing edges never require a zero denominator
                    // because an outside node is strictly below iso.
                    inIdx.clear();
                    outIdx.clear();
                    for (int q = 0; q < 4; ++q) {
                        if (tn[q]->v >= isoV)
                            inIdx.append(q);
                        else
                            outIdx.append(q);
                    }
                    if (inIdx.isEmpty() || outIdx.isEmpty())
                        continue;

                    QVector<OFIsoTriangle> &tris = surfaces[k].triangles;
                    if (inIdx.size() == 1 || outIdx.size() == 1) {
                        // One node on one side, three on the other: one triangle.
                        const IsoNode *apex = nullptr;
                        const IsoNode *others[3] = { nullptr, nullptr, nullptr };
                        if (inIdx.size() == 1) {
                            apex = tn[inIdx.at(0)];
                            for (int q = 0; q < 3; ++q)
                                others[q] = tn[outIdx.at(q)];
                        } else {
                            apex = tn[outIdx.at(0)];
                            for (int q = 0; q < 3; ++q)
                                others[q] = tn[inIdx.at(q)];
                        }
                        const V3 p0 = cutPoint(*apex, *others[0], isoV);
                        const V3 p1 = cutPoint(*apex, *others[1], isoV);
                        const V3 p2 = cutPoint(*apex, *others[2], isoV);
                        emitIsoTriangle(tris, p0, p1, p2, areaEps);
                    } else {
                        // Two nodes on each side: a quad.  p(i0,o0) - p(i0,o1) -
                        // p(i1,o1) - p(i1,o0) is the cycle around the cut face.
                        const IsoNode *i0 = tn[inIdx.at(0)];
                        const IsoNode *i1 = tn[inIdx.at(1)];
                        const IsoNode *o0 = tn[outIdx.at(0)];
                        const IsoNode *o1 = tn[outIdx.at(1)];
                        const V3 p00 = cutPoint(*i0, *o0, isoV);
                        const V3 p01 = cutPoint(*i0, *o1, isoV);
                        const V3 p11 = cutPoint(*i1, *o1, isoV);
                        const V3 p10 = cutPoint(*i1, *o0, isoV);
                        emitIsoTriangle(tris, p00, p01, p11, areaEps);
                        emitIsoTriangle(tris, p00, p11, p10, areaEps);
                    }
                }
            }
        }
    }
    return surfaces;
}

// ─────────────────────────────────────────────────────────────────────────────
// Vector glyph cell selection (spatial binning)
// ─────────────────────────────────────────────────────────────────────────────
QVector<int> ofGlyphCells(const OFMeshData &mesh, const QVector<QVector3D> &cellVectors,
                          const QVector<QVector3D> &centers, int targetCount)
{
    QVector<int> selected;
    if (targetCount <= 0 || mesh.cellCount <= 0 || cellVectors.isEmpty())
        return selected;
    const QVector<QVector3D> useCenters = glyphCenters(mesh, centers);
    if (useCenters.size() != mesh.cellCount)
        return selected;

    // Domain box: mesh vertices (or mesh.bounds); fall back to the centres.
    Bounds box = computeBounds(mesh);
    if (!box.valid) {
        for (const QVector3D &q : useCenters) {
            if (!finiteQ(q))
                continue;
            const V3 p = fromQ(q);
            if (!box.valid) {
                box.lo[0] = box.hi[0] = p.x;
                box.lo[1] = box.hi[1] = p.y;
                box.lo[2] = box.hi[2] = p.z;
                box.valid = true;
            } else {
                for (int a = 0; a < 3; ++a) {
                    const double v = component(p, a);
                    if (v < box.lo[a])
                        box.lo[a] = v;
                    if (v > box.hi[a])
                        box.hi[a] = v;
                }
            }
        }
    }
    if (!box.valid)
        return selected;

    const double ext[3] = { extentOf(box, 0), extentOf(box, 1), extentOf(box, 2) };
    int order[3] = { 0, 1, 2 };
    std::stable_sort(order, order + 3, [&ext](int a, int b) { return ext[a] > ext[b]; });
    const bool thin = isThinBox(box);
    const int dim = thin ? 2 : 3;

    double activeExt[3] = { 0.0, 0.0, 0.0 };
    for (int d = 0; d < dim; ++d)
        activeExt[d] = ext[order[d]];

    int activeBins[3] = { 1, 1, 1 };
    chooseBinCounts(activeExt, dim, targetCount, activeBins);

    int binsByAxis[3] = { 1, 1, 1 };
    for (int d = 0; d < dim; ++d)
        binsByAxis[order[d]] = activeBins[d];

    auto binIndex = [&box](double coord, int axis, int nb) -> int {
        if (nb <= 1)
            return 0;
        const double lo = box.lo[axis];
        const double hi = box.hi[axis];
        const double span = hi - lo;
        if (!(span > 0.0))
            return 0;
        double t = (coord - lo) / span;
        t = std::max(0.0, std::min(1.0, t));
        int idx = int(t * double(nb));
        if (idx < 0)
            idx = 0;
        if (idx >= nb)
            idx = nb - 1;
        return idx;
    };

    struct BinBest
    {
        int cell = -1;
        double mag = 0.0;
    };
    QHash<quint64, BinBest> bins;
    bins.reserve(std::min<long long>(std::max(1, targetCount), 20000));

    for (int c = 0; c < mesh.cellCount; ++c) {
        QVector3D qv;
        if (!vectorAtCell(cellVectors, c, qv) || !finiteQ(qv))
            continue;
        const double mag = magnitudeOf(qv);
        if (!(mag > 0.0) || !std::isfinite(mag))
            continue;
        const QVector3D &qc = useCenters.at(c);
        if (!finiteQ(qc))
            continue;
        const V3 p = fromQ(qc);
        const int ix = binIndex(p.x, 0, binsByAxis[0]);
        const int iy = binIndex(p.y, 1, binsByAxis[1]);
        const int iz = binIndex(p.z, 2, binsByAxis[2]);
        const quint64 key = quint64(ix) | (quint64(iy) << 10) | (quint64(iz) << 20);
        auto it = bins.find(key);
        if (it == bins.end()) {
            bins.insert(key, BinBest{ c, mag });
        } else if (mag > it.value().mag) {
            // Strictly larger |v| wins; ties keep the lower cell index, which
            // is visited first because cells are scanned in ascending order.
            it.value().cell = c;
            it.value().mag = mag;
        }
    }

    selected.reserve(bins.size());
    for (auto it = bins.constBegin(); it != bins.constEnd(); ++it)
        selected.append(it.value().cell);
    std::sort(selected.begin(), selected.end());
    return selected;
}

// ─────────────────────────────────────────────────────────────────────────────
// Vector arrows
// ─────────────────────────────────────────────────────────────────────────────
namespace
{
// Orthonormal basis (u, w) perpendicular to the unit direction d.  For an
// in-plane direction the first basis vector stays in that plane and the second
// is the plane normal, so 2D arrows keep their axis inside the x-y plane.
bool arrowBasis(const V3 &d, V3 &u, V3 &w)
{
    const V3 helper = (std::fabs(d.z) < 0.9) ? V3{ 0.0, 0.0, 1.0 } : V3{ 1.0, 0.0, 0.0 };
    u = cross(helper, d);
    const double ul = length(u);
    if (!(ul > 0.0) || !std::isfinite(ul))
        return false;
    u = u * (1.0 / ul);
    w = cross(d, u);
    const double wl = length(w);
    if (!(wl > 0.0) || !std::isfinite(wl))
        return false;
    w = w * (1.0 / wl);
    return true;
}
} // namespace

OFGlyphMesh ofVectorGlyphs(const OFMeshData &mesh, const QVector<QVector3D> &cellVectors,
                           int targetCount, double lengthScale, const QVector<int> &cellIndices)
{
    OFGlyphMesh out;
    const int cellCount = mesh.cellCount;
    if (cellCount <= 0 || cellVectors.isEmpty() || !finiteD(lengthScale) || !(lengthScale > 0.0))
        return out;

    const QVector<QVector3D> centers = ofCellCenters(mesh);
    if (centers.size() != cellCount)
        return out;

    // Normalisation: largest |v| over all cells of the mesh (finite vectors).
    double maxMagnitude = 0.0;
    for (int c = 0; c < cellCount; ++c) {
        QVector3D qv;
        if (!vectorAtCell(cellVectors, c, qv) || !finiteQ(qv))
            continue;
        const double mag = magnitudeOf(qv);
        if (mag > maxMagnitude)
            maxMagnitude = mag;
    }
    if (!(maxMagnitude > 0.0) || !std::isfinite(maxMagnitude))
        return out;

    const double spacing = ofTypicalSpacing(mesh);
    if (!(spacing > 0.0) || !std::isfinite(spacing))
        return out;

    QVector<int> cells;
    if (cellIndices.isEmpty()) {
        cells = ofGlyphCells(mesh, cellVectors, centers, targetCount);
    } else {
        QSet<int> seen;
        cells.reserve(cellIndices.size());
        for (const int c : cellIndices) {
            if (c < 0 || c >= cellCount || seen.contains(c))
                continue;
            seen.insert(c);
            cells.append(c);
        }
    }
    if (cells.isEmpty())
        return out;

    out.arrows.reserve(cells.size());
    out.triangles.reserve(cells.size() * 24);

    const double magThreshold = 1.0e-9 * maxMagnitude;
    const double twoPi = 6.283185307179586476925286766559;

    for (const int c : cells) {
        QVector3D qv;
        if (!vectorAtCell(cellVectors, c, qv) || !finiteQ(qv))
            continue;
        const V3 v = fromQ(qv);
        const double mag = length(v);
        if (!(mag > 0.0) || !std::isfinite(mag) || mag < magThreshold)
            continue;
        const QVector3D qCenter = centers.at(c);
        if (!finiteQ(qCenter))
            continue;
        const V3 ctr = fromQ(qCenter);

        // Total arrow length; the arrow is centred on the cell centre, so its
        // tip is L/2 ahead and its base L/2 behind the centre.
        const double L = spacing * 1.6 * lengthScale * (mag / maxMagnitude);
        if (!(L > 0.0) || !std::isfinite(L))
            continue;

        // Float-precision guard: an arrow far shorter than the float ULP of its
        // world position would collapse to degenerate triangles.  Such arrows
        // are visually sub-pixel anyway.  (This is in addition to the
        // |v| < 1e-9 * maxMagnitude rule above.)
        const double coordScale = std::max(
            { spacing, std::fabs(ctr.x), std::fabs(ctr.y), std::fabs(ctr.z) });
        if (L < 1.0e-5 * coordScale)
            continue;

        const V3 dir = v * (1.0 / mag);
        const V3 tip = ctr + dir * (0.5 * L);
        const V3 base = ctr - dir * (0.5 * L);
        const double headLen = 0.35 * L; // 0.35 < 1 → never exceeds L
        const V3 neck = tip - dir * headLen;
        // Radius scales with typicalSpacing; short arrows shrink their radii
        // proportionally so they stay arrow-shaped instead of becoming blobs.
        // (v3.8 tuning: head 0.26*spacing / shaft 0.085*spacing for visibility
        // on damBreak-like fields; short arrows clamp to 0.55*L / 0.45*head.)
        const double headRadius = std::min(0.26 * spacing, 0.55 * L);
        const double shaftRadius = std::min(0.085 * spacing, 0.45 * headRadius);
        if (!(headRadius > 0.0) || !(shaftRadius > 0.0))
            continue;

        V3 u, w;
        if (!arrowBasis(dir, u, w))
            continue;

        OFGlyphArrow arrow;
        arrow.cell = c;
        arrow.center = qCenter;
        arrow.tip = toQ(tip);
        arrow.magnitude = mag;
        out.arrows.append(arrow);
        const int arrowIndex = int(out.arrows.size()) - 1;

        auto ringPoint = [&u, &w](const V3 &axisPoint, double radius, double angle) -> V3 {
            return axisPoint + u * (radius * std::cos(angle)) + w * (radius * std::sin(angle));
        };
        auto pushTri = [&out, arrowIndex](const V3 &a, const V3 &b, const V3 &c3) {
            if (!finiteV3(a) || !finiteV3(b) || !finiteV3(c3))
                return;
            const QVector3D qa = toQ(a);
            const QVector3D qb = toQ(b);
            const QVector3D qc = toQ(c3);
            if (!finiteQ(qa) || !finiteQ(qb) || !finiteQ(qc))
                return;
            out.triangles.append(OFGlyphTriangle{ qa, qb, qc, arrowIndex });
        };

        // Shaft: 3-sided prism (2 caps + 3 quad sides → 8 triangles).
        V3 sb[3];
        V3 sn[3];
        for (int i = 0; i < 3; ++i) {
            const double ang = twoPi * double(i) / 3.0;
            sb[i] = ringPoint(base, shaftRadius, ang);
            sn[i] = ringPoint(neck, shaftRadius, ang);
        }
        for (int i = 0; i < 3; ++i) {
            const int j = (i + 1) % 3;
            pushTri(sb[i], sb[j], sn[j]);
            pushTri(sb[i], sn[j], sn[i]);
        }
        pushTri(sb[0], sb[1], sb[2]);
        pushTri(sn[0], sn[1], sn[2]);

        // Cone head: 8 side triangles + 8-triangle base fan → 16 triangles.
        V3 hb[8];
        for (int i = 0; i < 8; ++i)
            hb[i] = ringPoint(neck, headRadius, twoPi * double(i) / 8.0);
        for (int i = 0; i < 8; ++i) {
            const int j = (i + 1) % 8;
            pushTri(hb[i], hb[j], tip);
            pushTri(neck, hb[i], hb[j]);
        }
    }
    return out;
}

// ─────────────────────────────────────────────────────────────────────────────
// Scene auto-scaling helpers
// ─────────────────────────────────────────────────────────────────────────────
double ofTypicalSpacing(const OFMeshData &mesh)
{
    if (mesh.cellCount <= 0)
        return 0.0;
    const Bounds box = computeBounds(mesh);
    if (!box.valid)
        return 0.0;
    double e[3] = { extentOf(box, 0), extentOf(box, 1), extentOf(box, 2) };
    if (!finiteD(e[0]) || !finiteD(e[1]) || !finiteD(e[2]))
        return 0.0;
    std::sort(e, e + 3); // ascending
    const double emax = e[2];
    if (!(emax > 0.0))
        return 0.0;
    double spacing = 0.0;
    if (e[0] < 0.08 * emax) {
        // Thin (2D) mesh: drop the thinnest axis, spacing = sqrt(area / cells).
        const double area = e[1] * e[2];
        if (!(area > 0.0))
            return 0.0;
        spacing = std::sqrt(area / double(mesh.cellCount));
    } else {
        const double volume = e[0] * e[1] * e[2];
        if (!(volume > 0.0))
            return 0.0;
        spacing = std::cbrt(volume / double(mesh.cellCount));
    }
    return (std::isfinite(spacing) && spacing > 0.0) ? spacing : 0.0;
}

double ofBoundsDiagonal(const OFMeshData &mesh)
{
    const Bounds box = computeBounds(mesh);
    if (!box.valid)
        return 0.0;
    const double dx = extentOf(box, 0);
    const double dy = extentOf(box, 1);
    const double dz = extentOf(box, 2);
    const double diag = std::sqrt(dx * dx + dy * dy + dz * dz);
    return (std::isfinite(diag) && diag > 0.0) ? diag : 0.0;
}
