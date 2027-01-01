#include "ofpostgeom.h"

#include <QSet>
#include <algorithm>
#include <cmath>
#include <numeric>

namespace
{
inline double axisCoord(const QVector3D &p, int axis)
{
    return axis == 0 ? double(p.x()) : (axis == 1 ? double(p.y()) : double(p.z()));
}

// A polygon vertex together with the source-cell edge it lies on.  The edge
// record lets the scene evaluate Point Data (interpolated vertex values) at
// cut/clipped polygon vertices without re-deriving the geometry.
struct PostPoint
{
    QVector3D p;
    OFPostSample s;
};

void addUnique(QVector<PostPoint> &points, const QVector3D &p, const OFPostSample &sample, double tol)
{
    const double tol2 = tol * tol;
    for (const PostPoint &existing : std::as_const(points)) {
        if ((existing.p - p).lengthSquared() <= float(tol2))
            return;
    }
    points.append(PostPoint{ p, sample });
}

// Orders coplanar points around their centroid; basis is the two in-plane
// coordinates of the slice axis.
QVector<PostPoint> orderInPlane(QVector<PostPoint> pts, int axis)
{
    if (pts.size() < 3)
        return {};
    const int ua = (axis == 0) ? 1 : 0;
    const int va = (axis == 0) ? 2 : (axis == 1 ? 2 : 1);
    QVector3D centroid;
    for (const PostPoint &p : std::as_const(pts))
        centroid += p.p;
    centroid /= float(pts.size());
    const double cu = axisCoord(centroid, ua);
    const double cv = axisCoord(centroid, va);
    std::sort(pts.begin(), pts.end(), [&](const PostPoint &a, const PostPoint &b) {
        const double aa = std::atan2(axisCoord(a.p, va) - cv, axisCoord(a.p, ua) - cu);
        const double ab = std::atan2(axisCoord(b.p, va) - cv, axisCoord(b.p, ua) - cu);
        return aa < ab;
    });
    return pts;
}

double polygonArea2D(const QVector<PostPoint> &pts, int axis)
{
    const int ua = (axis == 0) ? 1 : 0;
    const int va = (axis == 0) ? 2 : (axis == 1 ? 2 : 1);
    double area = 0.0;
    for (int i = 0; i < pts.size(); ++i) {
        const PostPoint &a = pts.at(i);
        const PostPoint &b = pts.at((i + 1) % pts.size());
        area += axisCoord(a.p, ua) * axisCoord(b.p, va) - axisCoord(b.p, ua) * axisCoord(a.p, va);
    }
    return std::abs(area) * 0.5;
}
}

bool OFPostGeometry::build(const OFMeshData &mesh)
{
    m_valid = false;
    m_mesh = &mesh;
    m_cellFaces.clear();
    m_cellMin.clear();
    m_cellMax.clear();
    m_cellCentre.clear();
    m_cellCount = mesh.cellCount;
    if (m_cellCount <= 0 || mesh.faces.isEmpty() || mesh.owner.isEmpty())
        return false;
    const int nFaces = mesh.faces.size();
    if (mesh.owner.size() < nFaces)
        return false;

    double dx = double(mesh.bounds[1] - mesh.bounds[0]);
    double dy = double(mesh.bounds[3] - mesh.bounds[2]);
    double dz = double(mesh.bounds[5] - mesh.bounds[4]);
    const double diag = std::sqrt(dx * dx + dy * dy + dz * dz);
    m_eps = std::max(diag * 1e-6, 1e-12);

    m_cellFaces.resize(m_cellCount);
    for (int f = 0; f < nFaces; ++f) {
        const int own = mesh.owner.at(f);
        const int nb = (f < mesh.neighbour.size()) ? mesh.neighbour.at(f) : -1;
        if (own >= 0 && own < m_cellCount)
            m_cellFaces[own].append(f);
        if (nb >= 0 && nb < m_cellCount && nb != own)
            m_cellFaces[nb].append(f);
    }

    m_cellMin.resize(m_cellCount);
    m_cellMax.resize(m_cellCount);
    m_cellCentre.resize(m_cellCount);
    for (int cell = 0; cell < m_cellCount; ++cell) {
        QSet<int> seen;
        QVector3D lo, hi, sum;
        bool any = false;
        for (const int f : std::as_const(m_cellFaces.at(cell))) {
            const QVector<uint> &face = mesh.faces.at(f);
            for (const uint vi : face) {
                if (vi >= static_cast<uint>(mesh.vertices.size()))
                    continue;
                const int idx = int(vi);
                if (seen.contains(idx))
                    continue;
                seen.insert(idx);
                const QVector3D &p = mesh.vertices.at(idx);
                if (!any) {
                    lo = p;
                    hi = p;
                    any = true;
                } else {
                    lo.setX(qMin(lo.x(), p.x()));
                    lo.setY(qMin(lo.y(), p.y()));
                    lo.setZ(qMin(lo.z(), p.z()));
                    hi.setX(qMax(hi.x(), p.x()));
                    hi.setY(qMax(hi.y(), p.y()));
                    hi.setZ(qMax(hi.z(), p.z()));
                }
                sum += p;
            }
        }
        if (any) {
            m_cellMin[cell] = lo;
            m_cellMax[cell] = hi;
            m_cellCentre[cell] = sum / float(seen.size());
        }
    }
    m_valid = true;
    return true;
}

QVector<OFPostPolygon> OFPostGeometry::slice(int axis, double position) const
{
    if (!m_valid || !m_mesh || axis < 0 || axis > 2)
        return {};
    const OFMeshData &mesh = *m_mesh;
    const double eps = m_eps;
    const double tol = std::max(eps * 8.0, 1e-12);

    // A plane that coincides with a mesh face touches the cells on both sides,
    // which would emit the same cut polygon twice.  Keep only the cell on the
    // lower side in that case; fall back to the upper side when the plane is
    // exactly at the lower bound of the whole domain (nothing below it).
    auto collect = [&](bool skipUpperTouchingCells) {
        QVector<OFPostPolygon> out;
        for (int cell = 0; cell < m_cellCount; ++cell) {
            const QVector<int> &faces = m_cellFaces.at(cell);
            if (faces.isEmpty())
                continue;
            const double lo = axisCoord(m_cellMin.at(cell), axis);
            const double hi = axisCoord(m_cellMax.at(cell), axis);
            if (position < lo - eps || position > hi + eps)
                continue;
            if (skipUpperTouchingCells && lo >= position - eps && hi > position + eps)
                continue;

            QVector<PostPoint> pts;
            for (const int f : faces) {
                const QVector<uint> &face = mesh.faces.at(f);
                const int n = face.size();
                if (n < 3)
                    continue;
                for (int j = 0; j < n; ++j) {
                    const uint ia = face.at(j);
                    const uint ib = face.at((j + 1) % n);
                    if (ia >= static_cast<uint>(mesh.vertices.size())
                        || ib >= static_cast<uint>(mesh.vertices.size()))
                        continue;
                    const QVector3D &a = mesh.vertices.at(int(ia));
                    const QVector3D &b = mesh.vertices.at(int(ib));
                    const double da = axisCoord(a, axis) - position;
                    const double db = axisCoord(b, axis) - position;
                    if (std::abs(da) <= eps)
                        addUnique(pts, a, OFPostSample{ int(ia), -1, 0.0f }, tol);
                    if (std::abs(db) <= eps)
                        addUnique(pts, b, OFPostSample{ int(ib), -1, 0.0f }, tol);
                    if ((da < -eps && db > eps) || (da > eps && db < -eps)) {
                        const double t = da / (da - db);
                        addUnique(pts, a + (b - a) * float(t),
                                  OFPostSample{ int(ia), int(ib), float(t) }, tol);
                    }
                }
            }
            if (pts.size() < 3)
                continue;
            QVector<PostPoint> ordered = orderInPlane(pts, axis);
            if (ordered.size() < 3)
                continue;
            if (polygonArea2D(ordered, axis) < tol * tol)
                continue;
            OFPostPolygon poly;
            poly.points.reserve(ordered.size());
            poly.samples.reserve(ordered.size());
            for (const PostPoint &pp : std::as_const(ordered)) {
                poly.points.append(pp.p);
                poly.samples.append(pp.s);
            }
            poly.cell = cell;
            poly.cut = true;
            out.append(poly);
        }
        return out;
    };
    QVector<OFPostPolygon> result = collect(true);
    if (result.isEmpty())
        result = collect(false);
    return result;
}

QVector<OFPostPolygon> OFPostGeometry::clip(int axis, double position, bool invert,
                                            const QVector<bool> &visibleFace) const
{
    QVector<OFPostPolygon> out;
    if (!m_valid || !m_mesh || axis < 0 || axis > 2)
        return out;
    const OFMeshData &mesh = *m_mesh;
    const double eps = m_eps;
    const double tol = std::max(eps * 8.0, 1e-12);

    // The cut surface itself (identical to a slice at the plane).
    out += slice(axis, position);

    const int nFaces = mesh.faces.size();
    for (int f = 0; f < nFaces; ++f) {
        if (f >= visibleFace.size() || !visibleFace.at(f))
            continue;
        const int own = (f < mesh.owner.size()) ? mesh.owner.at(f) : -1;
        const int nb = (f < mesh.neighbour.size()) ? mesh.neighbour.at(f) : -1;
        if (own < 0 || own >= m_cellCount || nb >= 0)
            continue;
        // Keep a boundary face only when its owner cell is on the kept side.
        const double centre = axisCoord(m_cellCentre.at(own), axis);
        const bool keep = invert ? (centre >= position) : (centre <= position);
        if (!keep)
            continue;
        const QVector<uint> &face = mesh.faces.at(f);
        const int n = face.size();
        if (n < 3)
            continue;
        QVector<PostPoint> poly;
        for (int j = 0; j < n; ++j) {
            const uint ia = face.at(j);
            const uint ib = face.at((j + 1) % n);
            if (ia >= static_cast<uint>(mesh.vertices.size())
                || ib >= static_cast<uint>(mesh.vertices.size()))
                continue;
            const QVector3D &a = mesh.vertices.at(int(ia));
            const QVector3D &b = mesh.vertices.at(int(ib));
            const double da = axisCoord(a, axis) - position;
            const double db = axisCoord(b, axis) - position;
            const bool ina = invert ? (da >= -eps) : (da <= eps);
            const bool inb = invert ? (db >= -eps) : (db <= eps);
            if (ina)
                addUnique(poly, a, OFPostSample{ int(ia), -1, 0.0f }, tol);
            if (ina != inb) {
                const double t = da / (da - db);
                addUnique(poly, a + (b - a) * float(t),
                          OFPostSample{ int(ia), int(ib), float(t) }, tol);
            }
        }
        if (poly.size() < 3)
            continue;
        OFPostPolygon p;
        p.points.reserve(poly.size());
        p.samples.reserve(poly.size());
        for (const PostPoint &pp : std::as_const(poly)) {
            p.points.append(pp.p);
            p.samples.append(pp.s);
        }
        p.cell = own;
        p.cut = false;
        out.append(p);
    }
    return out;
}
