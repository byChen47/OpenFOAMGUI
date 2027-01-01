// Self-test and preview generator for src/offielddisplay.{h,cpp}
// (Contour / iso-surface and Vectors / glyph geometry of the Mesh Scene).
//
// Run:  field_display_check [--selftest] [--case DIR] [--out DIR]
//                          [--no-real] [--no-preview]
//
// The test is pure computation plus offscreen QImage previews; it never opens
// a window.  Synthetic hex grids cover every API rule; if the sample
// examples/damBreak case is reachable through OFMeshReader, the real 2,268-cell
// mesh is additionally used as a benchmark and for a real-data preview.

#include "offielddisplay.h"
#include "ofmeshreader.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QFontDatabase>
#include <QGuiApplication>
#include <QHash>
#include <QImage>
#include <QPainter>
#include <QPair>
#include <QRegularExpression>
#include <QSet>
#include <QStringList>
#include <QTextStream>
#include <QVector>

#include <algorithm>
#include <cmath>
#include <functional>
#include <limits>
#include <set>
#include <tuple>

// ─────────────────────────────────────────────────────────────────────────────
// Check framework
// ─────────────────────────────────────────────────────────────────────────────
namespace
{
QTextStream &out()
{
    static QTextStream s(stdout);
    return s;
}

int g_total = 0;
int g_failed = 0;
int g_skipped = 0;
QStringList g_failures;
constexpr double kPi = 3.14159265358979323846;
QtMessageHandler g_previousHandler = nullptr;

// The offscreen platform scans the system font directory for the preview
// labels; FreeType rejects a few non-font files in C:/Windows/Fonts and Qt
// prints a one-line warning.  Those messages are harmless: keep stdout/stderr
// clean for the self-test log and forward everything else unchanged.
void quietFontNoise(QtMsgType type, const QMessageLogContext &ctx, const QString &msg)
{
    if (msg.contains(QStringLiteral("QFontDatabase")) || msg.contains(QStringLiteral("FT_New_Face"))
        || msg.contains(QStringLiteral("Qt no longer ships fonts")))
        return;
    if (g_previousHandler)
        g_previousHandler(type, ctx, msg);
}

QString fmt(double v, int prec = 8)
{
    return QString::number(v, 'g', prec);
}

void section(const QString &title)
{
    out() << "\n=== " << title << " ===\n";
    out().flush();
}

bool check(bool ok, const QString &name)
{
    ++g_total;
    if (!ok) {
        ++g_failed;
        g_failures << name;
        out() << "  FAIL  " << name << "\n";
    } else {
        out() << "  PASS  " << name << "\n";
    }
    return ok;
}

bool checkNear(const QString &name, double got, double expected, double tol)
{
    const bool ok = std::isfinite(got) && std::fabs(got - expected) <= tol;
    ++g_total;
    if (!ok) {
        ++g_failed;
        g_failures << name;
        out() << "  FAIL  " << name << "  [got " << fmt(got, 10) << ", expected " << fmt(expected, 10)
               << ", tol " << fmt(tol, 4) << "]\n";
    } else {
        out() << "  PASS  " << name << "  [got " << fmt(got, 10) << ", expected " << fmt(expected, 10)
               << ", tol " << fmt(tol, 4) << "]\n";
    }
    return ok;
}

bool checkRel(const QString &name, double got, double expected, double relTol, double absTol = 1e-12)
{
    return checkNear(name, got, expected, std::max(absTol, std::fabs(expected) * relTol));
}

bool checkRange(const QString &name, double got, double lo, double hi)
{
    const bool ok = std::isfinite(got) && got >= lo && got <= hi;
    ++g_total;
    if (!ok) {
        ++g_failed;
        g_failures << name;
        out() << "  FAIL  " << name << "  [got " << fmt(got, 10) << ", expected range [" << fmt(lo, 8)
               << ", " << fmt(hi, 8) << "]]\n";
    } else {
        out() << "  PASS  " << name << "  [got " << fmt(got, 10) << ", range [" << fmt(lo, 8) << ", "
               << fmt(hi, 8) << "]]\n";
    }
    return ok;
}

bool checkInt(const QString &name, qint64 got, qint64 expected)
{
    const bool ok = got == expected;
    ++g_total;
    if (!ok) {
        ++g_failed;
        g_failures << name;
        out() << "  FAIL  " << name << "  [got " << got << ", expected " << expected << "]\n";
    } else {
        out() << "  PASS  " << name << "  [got " << got << "]\n";
    }
    return ok;
}

void skipNote(const QString &msg)
{
    ++g_skipped;
    out() << "  SKIP  " << msg << "\n";
}

// ─────────────────────────────────────────────────────────────────────────────
// Synthetic mesh builders
// ─────────────────────────────────────────────────────────────────────────────
struct GridSpec
{
    int nx = 1, ny = 1, nz = 1;
    double lx = 1.0, ly = 1.0, lz = 1.0;
    double ox = 0.0, oy = 0.0, oz = 0.0;
};

// Structured hexahedral grid.  Cells are ordered i + nx * (j + ny * k); every
// face is stored once with owner = lower cell, neighbour = upper cell (-1 on
// the outer boundary).  Quad faces are listed in cyclic order.
OFMeshData makeGrid(const GridSpec &g)
{
    OFMeshData m;
    m.cellCount = g.nx * g.ny * g.nz;
    const int npx = g.nx + 1, npy = g.ny + 1, npz = g.nz + 1;
    auto pid = [npx, npy](int i, int j, int k) { return i + npx * (j + npy * k); };
    auto cid = [&g](int i, int j, int k) { return i + g.nx * (j + g.ny * k); };
    m.vertices.resize(npx * npy * npz);
    for (int k = 0; k < npz; ++k) {
        for (int j = 0; j < npy; ++j) {
            for (int i = 0; i < npx; ++i) {
                m.vertices[pid(i, j, k)] = QVector3D(
                    float(g.ox + g.lx * double(i) / double(g.nx)),
                    float(g.oy + g.ly * double(j) / double(g.ny)),
                    float(g.oz + g.lz * double(k) / double(g.nz)));
            }
        }
    }
    auto addFace = [&m](std::initializer_list<int> verts, int own, int nb) {
        QVector<uint> f;
        f.reserve(int(verts.size()));
        for (const int v : verts)
            f.append(uint(v));
        m.faces.append(f);
        m.owner.append(own);
        m.neighbour.append(nb);
    };
    // x-normal faces
    for (int i = 0; i <= g.nx; ++i) {
        for (int j = 0; j < g.ny; ++j) {
            for (int k = 0; k < g.nz; ++k) {
                int own = -1, nb = -1;
                if (i == 0) {
                    own = cid(0, j, k);
                } else if (i == g.nx) {
                    own = cid(g.nx - 1, j, k);
                } else {
                    own = cid(i - 1, j, k);
                    nb = cid(i, j, k);
                }
                addFace({ pid(i, j, k), pid(i, j + 1, k), pid(i, j + 1, k + 1), pid(i, j, k + 1) }, own,
                        nb);
            }
        }
    }
    // y-normal faces
    for (int j = 0; j <= g.ny; ++j) {
        for (int i = 0; i < g.nx; ++i) {
            for (int k = 0; k < g.nz; ++k) {
                int own = -1, nb = -1;
                if (j == 0) {
                    own = cid(i, 0, k);
                } else if (j == g.ny) {
                    own = cid(i, g.ny - 1, k);
                } else {
                    own = cid(i, j - 1, k);
                    nb = cid(i, j, k);
                }
                addFace({ pid(i, j, k), pid(i + 1, j, k), pid(i + 1, j, k + 1), pid(i, j, k + 1) }, own,
                        nb);
            }
        }
    }
    // z-normal faces
    for (int k = 0; k <= g.nz; ++k) {
        for (int i = 0; i < g.nx; ++i) {
            for (int j = 0; j < g.ny; ++j) {
                int own = -1, nb = -1;
                if (k == 0) {
                    own = cid(i, j, 0);
                } else if (k == g.nz) {
                    own = cid(i, j, g.nz - 1);
                } else {
                    own = cid(i, j, k - 1);
                    nb = cid(i, j, k);
                }
                addFace({ pid(i, j, k), pid(i + 1, j, k), pid(i + 1, j + 1, k), pid(i, j + 1, k) }, own,
                        nb);
            }
        }
    }
    m.bounds[0] = g.ox;
    m.bounds[1] = g.ox + g.lx;
    m.bounds[2] = g.oy;
    m.bounds[3] = g.oy + g.ly;
    m.bounds[4] = g.oz;
    m.bounds[5] = g.oz + g.lz;
    return m;
}

int gridFaceCount(const GridSpec &g)
{
    return (g.nx + 1) * g.ny * g.nz + g.nx * (g.ny + 1) * g.nz + g.nx * g.ny * (g.nz + 1);
}

// Single hexahedron with a non-symmetric origin/size.
OFMeshData makeSingleHex(const QVector3D &origin, const QVector3D &size)
{
    OFMeshData m;
    m.cellCount = 1;
    const float ox = origin.x(), oy = origin.y(), oz = origin.z();
    const float lx = size.x(), ly = size.y(), lz = size.z();
    m.vertices = {
        QVector3D(ox, oy, oz),         QVector3D(ox + lx, oy, oz),         QVector3D(ox + lx, oy + ly, oz),
        QVector3D(ox, oy + ly, oz),    QVector3D(ox, oy, oz + lz),         QVector3D(ox + lx, oy, oz + lz),
        QVector3D(ox + lx, oy + ly, oz + lz), QVector3D(ox, oy + ly, oz + lz)
    };
    const int quads[6][4] = {
        { 0, 3, 2, 1 }, // z-
        { 4, 5, 6, 7 }, // z+
        { 0, 1, 5, 4 }, // y-
        { 3, 7, 6, 2 }, // y+
        { 0, 4, 7, 3 }, // x-
        { 1, 2, 6, 5 }  // x+
    };
    for (const auto &q : quads) {
        QVector<uint> f;
        for (const int v : q)
            f.append(uint(v));
        m.faces.append(f);
        m.owner.append(0);
        m.neighbour.append(-1);
    }
    m.bounds[0] = ox;
    m.bounds[1] = ox + lx;
    m.bounds[2] = oy;
    m.bounds[3] = oy + ly;
    m.bounds[4] = oz;
    m.bounds[5] = oz + lz;
    return m;
}

// Triangular prism (wedge): 2 triangular faces + 3 quad faces, 6 unique vertices.
OFMeshData makeTriangularPrism()
{
    OFMeshData m;
    m.cellCount = 1;
    m.vertices = {
        QVector3D(0.0f, 0.0f, 0.0f), QVector3D(1.0f, 0.0f, 0.0f), QVector3D(0.0f, 1.0f, 0.0f),
        QVector3D(0.0f, 0.0f, 1.0f), QVector3D(1.0f, 0.0f, 1.0f), QVector3D(0.0f, 1.0f, 1.0f)
    };
    const int faces[5][4] = {
        { 0, 1, 2, -1 }, { 3, 5, 4, -1 }, { 0, 3, 4, 1 }, { 1, 4, 5, 2 }, { 2, 5, 3, 0 }
    };
    for (const auto &q : faces) {
        QVector<uint> f;
        for (const int v : q) {
            if (v >= 0)
                f.append(uint(v));
        }
        m.faces.append(f);
        m.owner.append(0);
        m.neighbour.append(-1);
    }
    m.bounds[0] = 0.0;
    m.bounds[1] = 1.0;
    m.bounds[2] = 0.0;
    m.bounds[3] = 1.0;
    m.bounds[4] = 0.0;
    m.bounds[5] = 1.0;
    return m;
}

// ─────────────────────────────────────────────────────────────────────────────
// Field / triangle statistics helpers
// ─────────────────────────────────────────────────────────────────────────────
using FieldFn = std::function<double(const QVector3D &)>;

QVector<float> vertexValuesAt(const OFMeshData &mesh, const FieldFn &f)
{
    QVector<float> v;
    v.reserve(mesh.vertices.size());
    for (const QVector3D &p : mesh.vertices)
        v.append(float(f(p)));
    return v;
}

QVector<double> cellValuesAtCenters(const OFMeshData &mesh, const FieldFn &f)
{
    const QVector<QVector3D> c = ofCellCenters(mesh);
    QVector<double> v;
    v.reserve(c.size());
    for (const QVector3D &p : c)
        v.append(f(p));
    return v;
}

// Same vertex averaging as WbMeshScene::computePointValues (one contribution
// per incident cell face); vertices without any adjacent cell get NaN.
QVector<float> pointValuesFromCells(const OFMeshData &mesh, const QVector<double> &cellValues)
{
    QVector<float> pointValues;
    const int nVerts = int(mesh.vertices.size());
    const int nFaces = int(mesh.faces.size());
    if (nVerts <= 0 || nFaces <= 0 || mesh.owner.isEmpty() || cellValues.isEmpty())
        return pointValues;
    QVector<float> sums(nVerts, 0.0f);
    QVector<int> counts(nVerts, 0);
    for (int f = 0; f < nFaces; ++f) {
        const int own = f < mesh.owner.size() ? mesh.owner.at(f) : -1;
        const int nb = f < mesh.neighbour.size() ? mesh.neighbour.at(f) : -1;
        const bool ownOk = own >= 0 && own < cellValues.size();
        const bool nbOk = nb >= 0 && nb < cellValues.size();
        if (!ownOk && !nbOk)
            continue;
        const float ownValue = ownOk ? float(cellValues.at(own)) : 0.0f;
        const float nbValue = nbOk ? float(cellValues.at(nb)) : 0.0f;
        for (const uint vi : mesh.faces.at(f)) {
            if (vi >= static_cast<uint>(nVerts))
                continue;
            const int v = int(vi);
            if (ownOk) {
                sums[v] += ownValue;
                ++counts[v];
            }
            if (nbOk) {
                sums[v] += nbValue;
                ++counts[v];
            }
        }
    }
    pointValues.resize(nVerts);
    for (int v = 0; v < nVerts; ++v)
        pointValues[v] = counts[v] > 0 ? sums[v] / float(counts[v])
                                       : std::numeric_limits<float>::quiet_NaN();
    return pointValues;
}

double triAreaD(const QVector3D &a, const QVector3D &b, const QVector3D &c)
{
    const double ux = double(b.x()) - double(a.x());
    const double uy = double(b.y()) - double(a.y());
    const double uz = double(b.z()) - double(a.z());
    const double vx = double(c.x()) - double(a.x());
    const double vy = double(c.y()) - double(a.y());
    const double vz = double(c.z()) - double(a.z());
    const double nx = uy * vz - uz * vy;
    const double ny = uz * vx - ux * vz;
    const double nz = ux * vy - uy * vx;
    return 0.5 * std::sqrt(nx * nx + ny * ny + nz * nz);
}

bool finiteVec(const QVector3D &p)
{
    return std::isfinite(double(p.x())) && std::isfinite(double(p.y())) && std::isfinite(double(p.z()));
}

struct TriAccum
{
    int count = 0;
    int nonFinite = 0;
    int degenerate = 0;
    double area = 0.0;
    double minArea = 1e300;
    double maxArea = 0.0;
    bool haveBox = false;
    QVector3D lo;
    QVector3D hi;

    void add(const QVector3D &a, const QVector3D &b, const QVector3D &c, double areaEps = 1e-13)
    {
        ++count;
        if (!finiteVec(a) || !finiteVec(b) || !finiteVec(c)) {
            ++nonFinite;
            return;
        }
        const double ar = triAreaD(a, b, c);
        if (!(ar > areaEps))
            ++degenerate;
        area += ar;
        minArea = std::min(minArea, ar);
        maxArea = std::max(maxArea, ar);
        const QVector3D *ps[3] = { &a, &b, &c };
        for (const QVector3D *p : ps) {
            if (!haveBox) {
                lo = *p;
                hi = *p;
                haveBox = true;
            } else {
                lo.setX(std::min(lo.x(), p->x()));
                lo.setY(std::min(lo.y(), p->y()));
                lo.setZ(std::min(lo.z(), p->z()));
                hi.setX(std::max(hi.x(), p->x()));
                hi.setY(std::max(hi.y(), p->y()));
                hi.setZ(std::max(hi.z(), p->z()));
            }
        }
    }
};

template <typename Tri> void accumulateTris(const QVector<Tri> &tris, TriAccum &acc, double areaEps = 1e-13)
{
    for (const Tri &t : tris)
        acc.add(t.a, t.b, t.c, areaEps);
}

bool trisInBox(const QVector<OFIsoTriangle> &tris, const double box[6], double tol)
{
    for (const OFIsoTriangle &t : tris) {
        const QVector3D *ps[3] = { &t.a, &t.b, &t.c };
        for (const QVector3D *p : ps) {
            if (double(p->x()) < box[0] - tol || double(p->x()) > box[1] + tol
                || double(p->y()) < box[2] - tol || double(p->y()) > box[3] + tol
                || double(p->z()) < box[4] - tol || double(p->z()) > box[5] + tol)
                return false;
        }
    }
    return true;
}

double maxVertexFieldDeviation(const QVector<OFIsoTriangle> &tris, const FieldFn &f, double iso)
{
    double m = 0.0;
    for (const OFIsoTriangle &t : tris) {
        const QVector3D *ps[3] = { &t.a, &t.b, &t.c };
        for (const QVector3D *p : ps) {
            if (!finiteVec(*p))
                return std::numeric_limits<double>::infinity();
            m = std::max(m, std::fabs(f(*p) - iso));
        }
    }
    return m;
}

double maxCentroidFieldDeviation(const QVector<OFIsoTriangle> &tris, const FieldFn &f, double iso)
{
    double m = 0.0;
    for (const OFIsoTriangle &t : tris) {
        const QVector3D c((t.a.x() + t.b.x() + t.c.x()) / 3.0f, (t.a.y() + t.b.y() + t.c.y()) / 3.0f,
                          (t.a.z() + t.b.z() + t.c.z()) / 3.0f);
        m = std::max(m, std::fabs(f(c) - iso));
    }
    return m;
}

// Smallest |cos| between a triangle normal and a unit gradient direction
// (1 = every triangle is parallel to the gradient / perpendicular to the iso plane).
double minNormalAlignment(const QVector<OFIsoTriangle> &tris, const QVector3D &gradUnit)
{
    double minCos = 1.0;
    for (const OFIsoTriangle &t : tris) {
        const double ux = double(t.b.x()) - double(t.a.x());
        const double uy = double(t.b.y()) - double(t.a.y());
        const double uz = double(t.b.z()) - double(t.a.z());
        const double vx = double(t.c.x()) - double(t.a.x());
        const double vy = double(t.c.y()) - double(t.a.y());
        const double vz = double(t.c.z()) - double(t.a.z());
        const double nx = uy * vz - uz * vy;
        const double ny = uz * vx - ux * vz;
        const double nz = ux * vy - uy * vx;
        const double nl = std::sqrt(nx * nx + ny * ny + nz * nz);
        if (!(nl > 0.0))
            return 0.0;
        const double c = std::fabs((nx * double(gradUnit.x()) + ny * double(gradUnit.y())
                                    + nz * double(gradUnit.z()))
                                   / nl);
        minCos = std::min(minCos, c);
    }
    return minCos;
}

// ── Closed-manifold / watertightness analysis (edge use counts) ─────────────
qint64 quantKey(const QVector3D &p, double q = 1e-5)
{
    auto qi = [q](double v) -> qint64 { return qint64(std::llround(v / q)); };
    const qint64 x = qi(double(p.x())) + (qint64(1) << 20);
    const qint64 y = qi(double(p.y())) + (qint64(1) << 20);
    const qint64 z = qi(double(p.z())) + (qint64(1) << 20);
    return (x << 42) | (y << 21) | z;
}

struct EdgeKey
{
    qint64 a = 0;
    qint64 b = 0;
    bool operator==(const EdgeKey &o) const { return a == o.a && b == o.b; }
};

size_t qHash(const EdgeKey &k, size_t seed = 0)
{
    size_t h = size_t(k.a) * size_t(1099511628211ull) + seed;
    h ^= size_t(k.b) * size_t(0x9e3779b97f4a7c15ull) + (h << 6) + (h >> 2);
    return h;
}

struct ManifoldStats
{
    int uniqueVerts = 0;
    int uniqueEdges = 0;
    int badEdges = 0;
    int maxEdgeUse = 0;
    int openEdges = 0;
};

ManifoldStats analyzeManifold(const QVector<OFIsoTriangle> &tris)
{
    ManifoldStats st;
    QSet<qint64> verts;
    QHash<EdgeKey, int> edges;
    for (const OFIsoTriangle &t : tris) {
        const qint64 k[3] = { quantKey(t.a), quantKey(t.b), quantKey(t.c) };
        verts.insert(k[0]);
        verts.insert(k[1]);
        verts.insert(k[2]);
        for (int e = 0; e < 3; ++e) {
            qint64 a = k[e];
            qint64 b = k[(e + 1) % 3];
            if (a > b)
                std::swap(a, b);
            ++edges[EdgeKey{ a, b }];
        }
    }
    st.uniqueVerts = verts.size();
    st.uniqueEdges = edges.size();
    for (auto it = edges.constBegin(); it != edges.constEnd(); ++it) {
        st.maxEdgeUse = std::max(st.maxEdgeUse, it.value());
        if (it.value() != 2)
            ++st.badEdges;
        if (it.value() == 1)
            ++st.openEdges;
    }
    return st;
}

// ─────────────────────────────────────────────────────────────────────────────
// Glyph analysis helpers
// ─────────────────────────────────────────────────────────────────────────────
QVector3D vecAtTest(const QVector<QVector3D> &vecs, int cell)
{
    if (vecs.isEmpty() || cell < 0)
        return QVector3D();
    if (vecs.size() == 1)
        return vecs.at(0);
    if (cell < vecs.size())
        return vecs.at(cell);
    return QVector3D();
}

double magD(const QVector3D &v)
{
    return std::sqrt(double(v.x()) * double(v.x()) + double(v.y()) * double(v.y())
                     + double(v.z()) * double(v.z()));
}

double maxMagnitudeOf(const QVector<QVector3D> &vecs, int cellCount)
{
    double m = 0.0;
    if (vecs.size() == 1) {
        if (finiteVec(vecs.at(0)))
            m = magD(vecs.at(0));
        return m;
    }
    for (int c = 0; c < cellCount && c < vecs.size(); ++c) {
        if (finiteVec(vecs.at(c)))
            m = std::max(m, magD(vecs.at(c)));
    }
    return m;
}

struct GlyphStats
{
    int arrows = 0;
    int triangles = 0;
    int badArrowIndex = 0;
    int nonFinite = 0;
    int degenerate = 0;
    int perArrowMin = 0;
    int perArrowMax = 0;
    int arrowsWithBadCount = 0;
    double minArea = 1e300;
    double maxHalfLengthErr = 0.0; // | |tip-center| - L/2 |
    double maxDirCosErr = 0.0;     // 1 - |cos(tip-center, unit vector)|
    double maxAxialExcess = 0.0;   // how far a vertex lies outside [-L/2, +L/2] on the axis
    double maxLateral = 0.0;       // max distance of a vertex from the arrow axis
    double maxZOffset = 0.0;       // |vertex.z - centre.z| (2D in-plane vectors)
    double maxTipZOffset = 0.0;    // |tip.z - centre.z|
    double maxTipLength = 0.0;     // max |tip - center| over all arrows
    double minTipLength = 1e300;   // min |tip - center| over all arrows
};

// Checks every geometric promise in the ofVectorGlyphs contract.
GlyphStats analyzeGlyphs(const QVector<QVector3D> &cellVectors, double maxMagnitude, double spacing,
                         double lengthScale, const OFGlyphMesh &g, int expectedPerArrow = 24)
{
    GlyphStats st;
    st.arrows = int(g.arrows.size());
    st.triangles = int(g.triangles.size());
    QVector<int> counts(st.arrows, 0);
    QVector<QVector3D> dirs(st.arrows);
    QVector<double> halves(st.arrows, 0.0);
    for (int i = 0; i < st.arrows; ++i) {
        const OFGlyphArrow &a = g.arrows.at(i);
        if (a.cell < 0) {
            ++st.badArrowIndex;
            continue;
        }
        const QVector3D v = vecAtTest(cellVectors, a.cell);
        const double mag = magD(v);
        const double expectedMag = mag;
        const double L = spacing * 1.6 * lengthScale * (mag / maxMagnitude);
        const double half = 0.5 * L;
        halves[i] = half;
        if (mag > 0.0) {
            const QVector3D dir(v.x() / float(mag), v.y() / float(mag), v.z() / float(mag));
            dirs[i] = dir;
            const QVector3D tipExpected(a.center.x() + dir.x() * float(half),
                                        a.center.y() + dir.y() * float(half),
                                        a.center.z() + dir.z() * float(half));
            const QVector3D dt = a.tip - tipExpected;
            const double tipErr = std::sqrt(double(dt.x()) * double(dt.x()) + double(dt.y()) * double(dt.y())
                                            + double(dt.z()) * double(dt.z()));
            const double scale = 1.0 + L + magD(a.center);
            st.maxHalfLengthErr = std::max(st.maxHalfLengthErr, tipErr / scale);
            const double tipLen = magD(a.tip - a.center);
            st.maxHalfLengthErr = std::max(st.maxHalfLengthErr, std::fabs(tipLen - half) / scale);
            st.maxTipLength = std::max(st.maxTipLength, tipLen);
            st.minTipLength = std::min(st.minTipLength, tipLen);
            const QVector3D tc = a.tip - a.center;
            const double cosv = (double(tc.x()) * double(dir.x()) + double(tc.y()) * double(dir.y())
                                 + double(tc.z()) * double(dir.z()))
                                / std::max(1e-300, magD(tc));
            st.maxDirCosErr = std::max(st.maxDirCosErr, 1.0 - cosv);
            st.maxTipZOffset = std::max(st.maxTipZOffset, std::fabs(double(a.tip.z()) - double(a.center.z())));
            if (std::fabs(a.magnitude - expectedMag) > 1e-6 * std::max(1.0, expectedMag))
                ++st.badArrowIndex;
        }
    }
    double minArea = 1e300;
    for (const OFGlyphTriangle &t : g.triangles) {
        if (t.arrow < 0 || t.arrow >= st.arrows) {
            ++st.badArrowIndex;
            continue;
        }
        ++counts[t.arrow];
        if (!finiteVec(t.a) || !finiteVec(t.b) || !finiteVec(t.c)) {
            ++st.nonFinite;
            continue;
        }
        const double ar = triAreaD(t.a, t.b, t.c);
        minArea = std::min(minArea, ar);
        if (!(ar > 1e-14))
            ++st.degenerate;
        const OFGlyphArrow &a = g.arrows.at(t.arrow);
        const QVector3D dir = dirs.at(t.arrow);
        const double half = halves.at(t.arrow);
        const QVector3D *ps[3] = { &t.a, &t.b, &t.c };
        for (const QVector3D *p : ps) {
            const QVector3D d = *p - a.center;
            const double axial = double(d.x()) * double(dir.x()) + double(d.y()) * double(dir.y())
                                 + double(d.z()) * double(dir.z());
            const double d2 = double(d.x()) * double(d.x()) + double(d.y()) * double(d.y())
                              + double(d.z()) * double(d.z());
            const double lateral = std::sqrt(std::max(0.0, d2 - axial * axial));
            st.maxLateral = std::max(st.maxLateral, lateral);
            st.maxAxialExcess = std::max(st.maxAxialExcess, std::max(axial - half, -half - axial));
            st.maxZOffset = std::max(st.maxZOffset, std::fabs(double(p->z()) - double(a.center.z())));
        }
    }
    st.minArea = minArea;
    st.perArrowMin = counts.isEmpty() ? 0 : *std::min_element(counts.begin(), counts.end());
    st.perArrowMax = counts.isEmpty() ? 0 : *std::max_element(counts.begin(), counts.end());
    for (const int c : counts) {
        if (c != expectedPerArrow)
            ++st.arrowsWithBadCount;
    }
    return st;
}

// ─────────────────────────────────────────────────────────────────────────────
// Parser for ASCII OpenFOAM vector fields (U) — test-local, not part of the API
// ─────────────────────────────────────────────────────────────────────────────
QVector<QVector3D> parseVectorField(const QString &path, int maxCount)
{
    QVector<QVector3D> out;
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text))
        return out;
    const QString text = QString::fromUtf8(f.readAll());
    const int pos = text.indexOf(QStringLiteral("internalField"));
    if (pos < 0)
        return out;
    static const QRegularExpression re(
        QStringLiteral(R"(\(\s*([-+0-9.eE]+)\s+([-+0-9.eE]+)\s+([-+0-9.eE]+)\s*\))"));
    auto it = re.globalMatch(text, pos);
    while (it.hasNext() && out.size() < maxCount) {
        const QRegularExpressionMatch m = it.next();
        out.append(QVector3D(m.captured(1).toFloat(), m.captured(2).toFloat(), m.captured(3).toFloat()));
    }
    return out;
}

// Test-local scalar field parser (uniform / nonuniform List<scalar>).  Used
// instead of OFMeshReader::readField because that reader's `List\w*` regex does
// not match `List<scalar>` in this sample case (reported to the lead; the
// reader is outside this module's write scope).
QVector<double> parseScalarField(const QString &path, int maxCount)
{
    QVector<double> out;
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text))
        return out;
    const QString text = QString::fromUtf8(f.readAll());
    const int pos = text.indexOf(QStringLiteral("internalField"));
    if (pos < 0)
        return out;
    const int nonuni = text.indexOf(QStringLiteral("nonuniform"), pos);
    if (nonuni >= 0) {
        const int open = text.indexOf(QLatin1Char('('), nonuni);
        const int close = open >= 0 ? text.indexOf(QLatin1Char(')'), open) : -1;
        if (open < 0 || close < 0)
            return out;
        const QStringList parts =
            text.mid(open + 1, close - open - 1).split(QRegularExpression(QStringLiteral("\\s+")),
                                                       Qt::SkipEmptyParts);
        for (const QString &p : parts) {
            if (out.size() >= maxCount)
                break;
            out.append(p.toDouble());
        }
        return out;
    }
    static const QRegularExpression uni(QStringLiteral(R"(internalField\s+uniform\s+([-+0-9.eE]+))"));
    const QRegularExpressionMatch m = uni.match(text, pos);
    if (m.hasMatch())
        out.append(m.captured(1).toDouble());
    return out;
}

// ─────────────────────────────────────────────────────────────────────────────
// Section 1 — cell centres, bounds diagonal, typical spacing
// ─────────────────────────────────────────────────────────────────────────────
void testCellCentersAndScaling()
{
    section("1. Cell centres, bounds diagonal, typical spacing");

    // Single hexahedron with a non-symmetric origin/size.
    const OFMeshData hex = makeSingleHex(QVector3D(0.25f, -0.5f, 1.0f), QVector3D(2.0f, 1.0f, 0.5f));
    check(hex.cellCount == 1 && hex.vertices.size() == 8 && hex.faces.size() == 6,
          "single hex: cellCount 1, 8 vertices, 6 quad faces");
    check(hex.owner.size() == 6 && hex.neighbour.size() == 6 && hex.neighbour.count(-1) == 6,
          "single hex: 6 boundary faces (owner 0, neighbour -1)");
    const QVector<QVector3D> hc = ofCellCenters(hex);
    checkInt("single hex: ofCellCenters size", hc.size(), 1);
    if (hc.size() == 1) {
        checkNear("single hex: centre.x == 1.25", hc[0].x(), 1.25, 1e-6);
        checkNear("single hex: centre.y == 0.0", hc[0].y(), 0.0, 1e-6);
        checkNear("single hex: centre.z == 1.25", hc[0].z(), 1.25, 1e-6);
    }
    checkNear("single hex: ofBoundsDiagonal == sqrt(5.25)", ofBoundsDiagonal(hex), std::sqrt(5.25), 1e-6);
    checkNear("single hex: ofTypicalSpacing == cbrt(volume/1) == 1", ofTypicalSpacing(hex), 1.0, 1e-6);

    // Triangular prism: arbitrary polyhedron, centre is the mean of the 6 unique vertices.
    const OFMeshData prism = makeTriangularPrism();
    const QVector<QVector3D> pc = ofCellCenters(prism);
    checkInt("triangular prism (non-hex): ofCellCenters size", pc.size(), 1);
    if (pc.size() == 1) {
        checkNear("triangular prism: centre.x == mean of 6 unique vertices (1/3)", pc[0].x(), 1.0 / 3.0, 1e-6);
        checkNear("triangular prism: centre.y == 1/3", pc[0].y(), 1.0 / 3.0, 1e-6);
        checkNear("triangular prism: centre.z == 0.5", pc[0].z(), 0.5, 1e-6);
    }

    // Multi-cell cuboid 3 x 2 x 4.
    const GridSpec gs{ 3, 2, 4, 1.5, 0.6, 2.4, -1.0, 2.0, 0.5 };
    const OFMeshData cub = makeGrid(gs);
    checkInt("cuboid 3x2x4: cellCount", cub.cellCount, 24);
    checkInt("cuboid 3x2x4: face count (all faces listed once)", cub.faces.size(), gridFaceCount(gs));
    check(cub.owner.size() == cub.faces.size() && cub.neighbour.size() == cub.faces.size(),
          "cuboid 3x2x4: owner/neighbour cover all faces");
    const QVector<QVector3D> cc = ofCellCenters(cub);
    checkInt("cuboid 3x2x4: ofCellCenters size == cellCount", cc.size(), 24);
    double maxErr = 0.0;
    std::set<std::tuple<float, float, float>> uniqueCenters;
    for (int k = 0; k < gs.nz; ++k) {
        for (int j = 0; j < gs.ny; ++j) {
            for (int i = 0; i < gs.nx; ++i) {
                const int c = i + gs.nx * (j + gs.ny * k);
                const QVector3D expected(float(gs.ox + gs.lx * (i + 0.5) / gs.nx),
                                         float(gs.oy + gs.ly * (j + 0.5) / gs.ny),
                                         float(gs.oz + gs.lz * (k + 0.5) / gs.nz));
                maxErr = std::max(maxErr, double((cc[c] - expected).length()));
                uniqueCenters.insert(std::make_tuple(cc[c].x(), cc[c].y(), cc[c].z()));
            }
        }
    }
    checkNear("cuboid 3x2x4: max |cell centre - expected centre|", maxErr, 0.0, 1e-5);
    checkInt("cuboid 3x2x4: 24 distinct centres", qint64(uniqueCenters.size()), 24);
    checkNear("cuboid 3x2x4: ofBoundsDiagonal == sqrt(1.5^2+0.6^2+2.4^2)",
              ofBoundsDiagonal(cub), std::sqrt(1.5 * 1.5 + 0.6 * 0.6 + 2.4 * 2.4), 1e-6);
    checkNear("cuboid 3x2x4: ofTypicalSpacing == cbrt(2.16/24)", ofTypicalSpacing(cub),
              std::cbrt(1.5 * 0.6 * 2.4 / 24.0), 1e-6);

    // Invalid / empty meshes.
    const OFMeshData empty;
    check(ofCellCenters(empty).isEmpty(), "empty mesh: ofCellCenters is empty");
    checkNear("empty mesh: ofBoundsDiagonal == 0", ofBoundsDiagonal(empty), 0.0, 0.0);
    checkNear("empty mesh: ofTypicalSpacing == 0", ofTypicalSpacing(empty), 0.0, 0.0);
    OFMeshData noFaces = hex;
    noFaces.faces.clear();
    check(ofCellCenters(noFaces).isEmpty(), "mesh with cells but no faces: ofCellCenters is empty");
    OFMeshData shortOwner = hex;
    shortOwner.owner.removeLast();
    check(ofCellCenters(shortOwner).isEmpty(), "mesh with owner shorter than faces: invalid -> empty centres");
}

// ─────────────────────────────────────────────────────────────────────────────
// Section 2 — iso-surfaces of linear fields
// ─────────────────────────────────────────────────────────────────────────────
void testIsoLinear()
{
    section("2. Iso-surfaces of linear fields (marching tetrahedra)");
    const double box[6] = { 0.0, 1.0, 0.0, 1.0, 0.0, 1.0 };

    // ── f = x on a 4x4x4 grid: iso = 0.5 lies exactly on a grid plane ──────
    const OFMeshData g4 = makeGrid(GridSpec{ 4, 4, 4, 1.0, 1.0, 1.0, 0.0, 0.0, 0.0 });
    const FieldFn fx = [](const QVector3D &p) { return double(p.x()); };
    const QVector<float> vx = vertexValuesAt(g4, fx);
    const QVector<double> cx = cellValuesAtCenters(g4, fx);
    {
        const QVector<OFIsoSurface> s = ofIsoSurfaces(g4, vx, cx, { 0.5 });
        checkInt("f=x, iso=0.5 (grid plane): one surface returned", s.size(), 1);
        checkNear("f=x, iso=0.5: surface.value == 0.5", s.value(0).value, 0.5, 0.0);
        const QVector<OFIsoTriangle> &tris = s.value(0).triangles;
        checkInt("f=x, iso=0.5: 32 triangles tile the 4x4 grid faces on x=0.5", tris.size(), 32);
        TriAccum acc;
        accumulateTris(tris, acc);
        checkInt("f=x, iso=0.5: no non-finite triangles", acc.nonFinite, 0);
        checkInt("f=x, iso=0.5: no zero-area triangles", acc.degenerate, 0);
        checkRel("f=x, iso=0.5: triangle area sum == Ly*Lz = 1.0", acc.area, 1.0, 1e-4);
        check(trisInBox(tris, box, 1e-5), "f=x, iso=0.5: all vertices inside the bbox");
        const double dev = maxVertexFieldDeviation(tris, fx, 0.5);
        checkNear("f=x, iso=0.5: max |vertex.x - iso|", dev, 0.0, 1e-5);
        const double cdev = maxCentroidFieldDeviation(tris, fx, 0.5);
        checkNear("f=x, iso=0.5: max |centroid.x - iso|", cdev, 0.0, 1e-5);
        const double align = minNormalAlignment(tris, QVector3D(1.0f, 0.0f, 0.0f));
        checkRange("f=x, iso=0.5: min |normal . x_hat| (1 = parallel to gradient)", align, 0.999, 1.0001);
    }

    // ── f = x on 2x2x2: iso = 0.5 again on a grid plane ─────────────────────
    {
        const OFMeshData g2 = makeGrid(GridSpec{ 2, 2, 2, 1.0, 1.0, 1.0, 0.0, 0.0, 0.0 });
        const QVector<float> v = vertexValuesAt(g2, fx);
        const QVector<double> c = cellValuesAtCenters(g2, fx);
        const QVector<OFIsoSurface> s = ofIsoSurfaces(g2, v, c, { 0.5 });
        const QVector<OFIsoTriangle> &tris = s.value(0).triangles;
        TriAccum acc;
        accumulateTris(tris, acc);
        checkInt("2x2x2 f=x, iso=0.5 (grid plane): 8 triangles", tris.size(), 8);
        checkRel("2x2x2 f=x, iso=0.5: area sum == 1.0", acc.area, 1.0, 1e-4);
        checkNear("2x2x2 f=x, iso=0.5: max |vertex.x - 0.5|", maxVertexFieldDeviation(tris, fx, 0.5), 0.0,
                  1e-5);
        check(acc.nonFinite == 0 && acc.degenerate == 0, "2x2x2 f=x, iso=0.5: finite, non-degenerate");
    }

    // ── f = x, iso = 0.4: cuts through cell interiors ───────────────────────
    {
        const QVector<OFIsoSurface> s = ofIsoSurfaces(g4, vx, cx, { 0.4 });
        const QVector<OFIsoTriangle> &tris = s.value(0).triangles;
        TriAccum acc;
        accumulateTris(tris, acc);
        check(tris.size() >= 100, "f=x, iso=0.4 (cuts cells): surface present (n=" + QString::number(tris.size()) + ")");
        checkRel("f=x, iso=0.4: area sum == Ly*Lz = 1.0", acc.area, 1.0, 1e-4);
        checkNear("f=x, iso=0.4: max |vertex.x - iso|", maxVertexFieldDeviation(tris, fx, 0.4), 0.0, 1e-5);
        checkNear("f=x, iso=0.4: max |centroid.x - iso|", maxCentroidFieldDeviation(tris, fx, 0.4), 0.0, 1e-5);
        check(trisInBox(tris, box, 1e-5), "f=x, iso=0.4: all vertices inside the bbox");
        check(acc.nonFinite == 0 && acc.degenerate == 0, "f=x, iso=0.4: finite, non-degenerate");
        checkRange("f=x, iso=0.4: min |normal . x_hat|", minNormalAlignment(tris, QVector3D(1.0f, 0.0f, 0.0f)),
                   0.999, 1.0001);
    }

    // ── f = x + y + z, iso = 1.5: regular hexagon cross-section of the cube ─
    const FieldFn fsum = [](const QVector3D &p) {
        return double(p.x()) + double(p.y()) + double(p.z());
    };
    const QVector<float> vsum = vertexValuesAt(g4, fsum);
    const QVector<double> csum = cellValuesAtCenters(g4, fsum);
    const double gradLen = std::sqrt(3.0);
    const QVector3D gradUnit(1.0f / float(gradLen), 1.0f / float(gradLen), 1.0f / float(gradLen));
    {
        const QVector<OFIsoSurface> s = ofIsoSurfaces(g4, vsum, csum, { 1.5 });
        const QVector<OFIsoTriangle> &tris = s.value(0).triangles;
        TriAccum acc;
        accumulateTris(tris, acc);
        const double expectedArea = 3.0 * std::sqrt(3.0) / 2.0 * 0.5; // regular hexagon, side sqrt(1/2)
        check(tris.size() >= 32, "4x4x4 f=x+y+z, iso=1.5: surface present (n=" + QString::number(tris.size()) + ")");
        checkRel("4x4x4 f=x+y+z, iso=1.5: area == regular hexagon 3*sqrt(3)/4", acc.area, expectedArea, 2e-3);
        checkNear("4x4x4 f=x+y+z, iso=1.5: max |x+y+z - iso| over vertices",
                  maxVertexFieldDeviation(tris, fsum, 1.5), 0.0, 1e-5);
        checkNear("4x4x4 f=x+y+z, iso=1.5: max |x+y+z - iso| over triangle centroids",
                  maxCentroidFieldDeviation(tris, fsum, 1.5), 0.0, 1e-5);
        check(trisInBox(tris, box, 1e-5), "4x4x4 f=x+y+z, iso=1.5: vertices inside bbox");
        check(acc.nonFinite == 0 && acc.degenerate == 0, "4x4x4 f=x+y+z, iso=1.5: finite, non-degenerate");
        const double align = minNormalAlignment(tris, gradUnit);
        checkRange("4x4x4 f=x+y+z, iso=1.5: min |normal . gradient| (planes parallel to iso plane)", align,
                   0.995, 1.0001);
    }
    {
        // Plane x+y+z = 0.75 cuts off the corner at the origin: equilateral triangle side 0.75*sqrt(2).
        const QVector<OFIsoSurface> s = ofIsoSurfaces(g4, vsum, csum, { 0.75 });
        const QVector<OFIsoTriangle> &tris = s.value(0).triangles;
        TriAccum acc;
        accumulateTris(tris, acc);
        const double expectedArea = std::sqrt(3.0) / 4.0 * (0.75 * std::sqrt(2.0)) * (0.75 * std::sqrt(2.0));
        check(tris.size() >= 8, "4x4x4 f=x+y+z, iso=0.75: surface present (n=" + QString::number(tris.size()) + ")");
        checkRel("4x4x4 f=x+y+z, iso=0.75: area == equilateral triangle 9*sqrt(3)/32", acc.area, expectedArea,
                 2e-3);
        checkNear("4x4x4 f=x+y+z, iso=0.75: max |x+y+z - 0.75| over vertices",
                  maxVertexFieldDeviation(tris, fsum, 0.75), 0.0, 1e-5);
        check(trisInBox(tris, box, 1e-5), "4x4x4 f=x+y+z, iso=0.75: vertices inside bbox");
        check(acc.nonFinite == 0 && acc.degenerate == 0, "4x4x4 f=x+y+z, iso=0.75: finite, non-degenerate");
    }
    {
        // Coarse 2x2x2 grid: the plane passes through grid vertices and the cube centre.
        const OFMeshData g2 = makeGrid(GridSpec{ 2, 2, 2, 1.0, 1.0, 1.0, 0.0, 0.0, 0.0 });
        const QVector<OFIsoSurface> s =
            ofIsoSurfaces(g2, vertexValuesAt(g2, fsum), cellValuesAtCenters(g2, fsum), { 1.5 });
        const QVector<OFIsoTriangle> &tris = s.value(0).triangles;
        TriAccum acc;
        accumulateTris(tris, acc);
        const double expectedArea = 3.0 * std::sqrt(3.0) / 4.0;
        check(tris.size() >= 6, "2x2x2 f=x+y+z, iso=1.5 (plane through grid vertices): surface present (n="
                                    + QString::number(tris.size()) + ")");
        checkRel("2x2x2 f=x+y+z, iso=1.5: area ~= 3*sqrt(3)/4", acc.area, expectedArea, 2e-2);
        checkNear("2x2x2 f=x+y+z, iso=1.5: max |x+y+z - 1.5| over vertices",
                  maxVertexFieldDeviation(tris, fsum, 1.5), 0.0, 1e-5);
        check(trisInBox(tris, box, 1e-5), "2x2x2 f=x+y+z, iso=1.5: vertices inside bbox");
        check(acc.nonFinite == 0 && acc.degenerate == 0, "2x2x2 f=x+y+z, iso=1.5: finite, non-degenerate");
    }

    // ── Watertightness: closed sphere-like surface inside the domain ─────────
    {
        const OFMeshData g6 = makeGrid(GridSpec{ 6, 6, 6, 1.0, 1.0, 1.0, 0.0, 0.0, 0.0 });
        const FieldFn fsph = [](const QVector3D &p) {
            const double dx = double(p.x()) - 0.5;
            const double dy = double(p.y()) - 0.5;
            const double dz = double(p.z()) - 0.5;
            return dx * dx + dy * dy + dz * dz;
        };
        const QVector<OFIsoSurface> s =
            ofIsoSurfaces(g6, vertexValuesAt(g6, fsph), cellValuesAtCenters(g6, fsph), { 0.06 });
        const QVector<OFIsoTriangle> &tris = s.value(0).triangles;
        TriAccum acc;
        accumulateTris(tris, acc);
        check(tris.size() >= 200, "closed interior iso-surface (6x6x6, iso=0.06): triangles present (n="
                                      + QString::number(tris.size()) + ")");
        check(acc.nonFinite == 0 && acc.degenerate == 0, "closed iso-surface: finite, non-degenerate");
        const ManifoldStats ms = analyzeManifold(tris);
        checkInt("closed iso-surface: every edge shared by exactly 2 triangles (bad edges)", ms.badEdges, 0);
        checkInt("closed iso-surface: no open (count 1) edges", ms.openEdges, 0);
        checkInt("closed iso-surface: max edge use == 2", ms.maxEdgeUse, 2);
        const int euler = ms.uniqueVerts - ms.uniqueEdges + int(tris.size());
        checkInt("closed iso-surface: Euler characteristic V - E + F == 2", euler, 2);
        checkInt("closed iso-surface: all vertices strictly inside the domain (no boundary seams)",
                 trisInBox(tris, box, -1e-4) ? 0 : 1, 0);
    }
}

// ─────────────────────────────────────────────────────────────────────────────
// Section 3 — multi-level, ordering, extremes and robustness
// ─────────────────────────────────────────────────────────────────────────────
void testIsoRobustness()
{
    section("3. Multi-level ordering, field extremes, invalid / NaN inputs, cell data fallback");
    const OFMeshData g4 = makeGrid(GridSpec{ 4, 4, 4, 1.0, 1.0, 1.0, 0.0, 0.0, 0.0 });
    const FieldFn fx = [](const QVector3D &p) { return double(p.x()); };
    const QVector<float> vx = vertexValuesAt(g4, fx);
    const QVector<double> cx = cellValuesAtCenters(g4, fx);
    const double nan = std::numeric_limits<double>::quiet_NaN();
    const double inf = std::numeric_limits<double>::infinity();

    // ── Order, values, extremes and non-finite iso requests ─────────────────
    {
        const QVector<double> levels = { 0.75, 0.25, 0.5, 1.25, -0.1, nan, inf, 0.0, 1.0 };
        const QVector<OFIsoSurface> s = ofIsoSurfaces(g4, vx, cx, levels);
        checkInt("multi-iso: one OFIsoSurface per requested value", s.size(), int(levels.size()));
        bool orderOk = s.size() == levels.size();
        for (int i = 0; i < s.size() && orderOk; ++i) {
            if (std::isnan(levels[i]))
                orderOk = std::isnan(s[i].value);
            else
                orderOk = (s[i].value == levels[i]);
        }
        check(orderOk, "multi-iso: values returned in request order (0.75, 0.25, 0.5, 1.25, -0.1, NaN, Inf, 0, 1)");
        checkInt("multi-iso: iso=0.75 triangles present", s.value(0).triangles.size() > 0 ? 1 : 0, 1);
        checkInt("multi-iso: iso=0.25 triangles present", s.value(1).triangles.size() > 0 ? 1 : 0, 1);
        checkInt("multi-iso: iso=0.5 (grid plane) triangles present", s.value(2).triangles.size() > 0 ? 1 : 0, 1);
        checkInt("multi-iso: iso=1.25 (above max) -> empty", s.value(3).triangles.size(), 0);
        checkInt("multi-iso: iso=-0.1 (below min) -> empty", s.value(4).triangles.size(), 0);
        checkInt("multi-iso: iso=NaN -> empty", s.value(5).triangles.size(), 0);
        checkInt("multi-iso: iso=+Inf -> empty", s.value(6).triangles.size(), 0);
        checkInt("multi-iso: iso=0.0 (global min) -> empty", s.value(7).triangles.size(), 0);
        checkInt("multi-iso: iso=1.0 (global max) -> empty", s.value(8).triangles.size(), 0);
        for (int i : { 0, 1, 2 }) {
            const double expected = levels.at(i);
            TriAccum acc;
            accumulateTris(s.value(i).triangles, acc);
            checkRel(QString("multi-iso: iso=%1 area == 1.0").arg(expected), acc.area, 1.0, 1e-4);
            checkNear(QString("multi-iso: iso=%1 max |vertex.x - iso|").arg(expected),
                      maxVertexFieldDeviation(s.value(i).triangles, fx, expected), 0.0, 1e-5);
            check(acc.nonFinite == 0 && acc.degenerate == 0,
                  QString("multi-iso: iso=%1 finite, non-degenerate").arg(expected));
        }
    }

    // ── Constant fields and empty request list ──────────────────────────────
    {
        const QVector<float> constantV(g4.vertices.size(), 0.3f);
        const QVector<double> constantC(g4.cellCount, 0.3);
        const QVector<OFIsoSurface> s = ofIsoSurfaces(g4, constantV, constantC, { 0.3, 0.0, 0.6 });
        check(s.size() == 3 && s[0].triangles.isEmpty() && s[1].triangles.isEmpty() && s[2].triangles.isEmpty(),
              "constant field (all 0.3): iso 0.3 / 0.0 / 0.6 all return empty triangles");
        const QVector<OFIsoSurface> su = ofIsoSurfaces(g4, {}, { 0.5 }, { 0.5, 0.2 });
        check(su.size() == 2 && su[0].triangles.isEmpty() && su[1].triangles.isEmpty(),
              "uniform constant field (size-1 cellValues, no vertex values): empty triangles");
        const QVector<OFIsoSurface> sn = ofIsoSurfaces(g4, vx, cx, {});
        check(sn.isEmpty(), "empty isoValues list -> empty result vector");
    }

    // ── Uniform (size 1) cellValues array == expanded per-cell array ────────
    {
        const QVector<double> expanded(g4.cellCount, 0.3);
        const QVector<OFIsoSurface> su = ofIsoSurfaces(g4, vx, { 0.3 }, { 0.4, 0.5 });
        const QVector<OFIsoSurface> se = ofIsoSurfaces(g4, vx, expanded, { 0.4, 0.5 });
        bool same = su.size() == se.size();
        for (int k = 0; k < su.size() && same; ++k) {
            if (su[k].triangles.size() != se[k].triangles.size()) {
                same = false;
                break;
            }
            for (int i = 0; i < su[k].triangles.size() && same; ++i) {
                const OFIsoTriangle &a = su[k].triangles.at(i);
                const OFIsoTriangle &b = se[k].triangles.at(i);
                same = a.a == b.a && a.b == b.b && a.c == b.c;
            }
        }
        check(same && su[0].triangles.size() > 0 && su[1].triangles.size() > 0,
              "uniform size-1 cellValues: identical triangles to the expanded per-cell array (non-empty)");
        TriAccum acc;
        accumulateTris(su[0].triangles, acc);
        accumulateTris(su[1].triangles, acc);
        check(acc.nonFinite == 0 && acc.degenerate == 0 && acc.area > 0.0,
              "uniform size-1 cellValues: finite, non-degenerate geometry");
    }

    // ── Missing vertex values fall back to the owning cell value ────────────
    {
        // NaN for every vertex at x == 0; those vertices fall back to the cell
        // value.  For the grid-plane iso x=0.5 the result must be unchanged.
        QVector<float> vn = vx;
        for (int i = 0; i < g4.vertices.size(); ++i) {
            if (std::fabs(double(g4.vertices.at(i).x())) < 1e-6f)
                vn[i] = std::numeric_limits<float>::quiet_NaN();
        }
        const QVector<OFIsoSurface> s = ofIsoSurfaces(g4, vn, cx, { 0.5, 0.4 });
        TriAccum a0, a1;
        accumulateTris(s.value(0).triangles, a0);
        accumulateTris(s.value(1).triangles, a1);
        checkRel("NaN vertex values fall back to cell value: iso=0.5 area == 1.0", a0.area, 1.0, 1e-4);
        checkRel("NaN vertex values fall back to cell value: iso=0.4 area == 1.0", a1.area, 1.0, 1e-4);
        checkNear("NaN fallback: iso=0.4 max |vertex.x - 0.4|", maxVertexFieldDeviation(s.value(1).triangles, fx, 0.4),
                  0.0, 1e-5);
        check(a0.nonFinite == 0 && a1.nonFinite == 0, "NaN vertex values: no non-finite output");
    }

    // ── NaN cell values fall back to the mean of finite vertex values ───────
    {
        QVector<double> cn = cx;
        for (int c = 0; c < cn.size(); c += 3)
            cn[c] = nan;
        const QVector<OFIsoSurface> s = ofIsoSurfaces(g4, vx, cn, { 0.4, 0.5 });
        TriAccum a0, a1;
        accumulateTris(s.value(0).triangles, a0);
        accumulateTris(s.value(1).triangles, a1);
        checkRel("NaN cell values (f=x linear): centroid falls back to mean vertex value; iso=0.4 area == 1.0",
                 a0.area, 1.0, 1e-4);
        checkRel("NaN cell values: iso=0.5 area == 1.0", a1.area, 1.0, 1e-4);
        checkNear("NaN cell values: iso=0.4 max |vertex.x - 0.4|", maxVertexFieldDeviation(s.value(0).triangles, fx, 0.4),
                  0.0, 1e-5);
    }

    // ── Cell-only data: cellValues per cell, vertexValues empty -> constant per cell ─
    {
        const QVector<OFIsoSurface> s = ofIsoSurfaces(g4, {}, cx, { 0.4, 0.5 });
        check(s.size() == 2 && s[0].triangles.isEmpty() && s[1].triangles.isEmpty(),
              "cell-only data (vertexValues empty) is constant inside each cell -> no iso triangles "
              "(expected: caller supplies vertexValues for cell-centred contours)");
    }

    // ── Missing / wrong-sized cellValues with valid vertex data ─────────────
    {
        const QVector<OFIsoSurface> s = ofIsoSurfaces(g4, vx, { 1.0, 2.0, 3.0 }, { 0.4 });
        TriAccum acc;
        accumulateTris(s.value(0).triangles, acc);
        checkRel("wrong-sized cellValues (size 3): falls back to vertex-average centroids; iso=0.4 area == 1.0",
                 acc.area, 1.0, 1e-4);
        const QVector<OFIsoSurface> se = ofIsoSurfaces(g4, vx, {}, { 0.4 });
        TriAccum acce;
        accumulateTris(se.value(0).triangles, acce);
        checkRel("empty cellValues with valid vertex data: iso=0.4 area == 1.0", acce.area, 1.0, 1e-4);
    }

    // ── Invalid meshes and malformed connectivity ───────────────────────────
    {
        OFMeshData empty;
        const QVector<OFIsoSurface> s = ofIsoSurfaces(empty, {}, {}, { 0.5, 1.5 });
        check(s.size() == 2 && s[0].triangles.isEmpty() && s[1].triangles.isEmpty(),
              "empty mesh: one empty surface per requested iso value");
        OFMeshData noOwner = g4;
        noOwner.owner.clear();
        const QVector<OFIsoSurface> s2 = ofIsoSurfaces(noOwner, vx, cx, { 0.5 });
        check(s2.size() == 1 && s2[0].triangles.isEmpty(), "owner shorter than faces: invalid -> empty surface");

        // Corrupt: out-of-range vertex indices, a face with 2 vertices, a
        // fully NaN cell vector, an extra degenerate cell.  Must not crash and
        // must not emit non-finite geometry.
        OFMeshData corrupt = g4;
        corrupt.faces.append(QVector<uint>{ 0u, 999999u, 1u });
        corrupt.owner.append(0);
        corrupt.neighbour.append(-1);
        corrupt.faces.append(QVector<uint>{ 2u, 3u });
        corrupt.owner.append(0);
        corrupt.neighbour.append(-1);
        QVector<float> vc = vx;
        vc[5] = std::numeric_limits<float>::quiet_NaN();
        QVector<double> cc = cx;
        cc[0] = nan;
        cc[7] = inf;
        const QVector<OFIsoSurface> s3 = ofIsoSurfaces(corrupt, vc, cc, { 0.4, 0.5, 0.6 });
        int nonFinite = 0, degenerate = 0;
        double area = 0.0;
        for (const OFIsoSurface &sf : s3) {
            TriAccum acc;
            accumulateTris(sf.triangles, acc);
            nonFinite += acc.nonFinite;
            degenerate += acc.degenerate;
            area += acc.area;
        }
        checkInt("corrupt mesh / NaN / Inf cell values: no non-finite triangles", nonFinite, 0);
        checkInt("corrupt mesh / NaN / Inf cell values: no zero-area triangles", degenerate, 0);
        check(area > 0.0, "corrupt mesh: still extracts valid geometry from the intact cells");
    }

    // ── Degenerate cell (collinear vertices) is skipped safely ──────────────
    {
        OFMeshData deg;
        deg.cellCount = 2;
        // Cell 0: real hex (0..1)^3.  Cell 1: collinear "hex" at x=2.
        deg.vertices = {
            QVector3D(0, 0, 0), QVector3D(1, 0, 0), QVector3D(1, 1, 0), QVector3D(0, 1, 0),
            QVector3D(0, 0, 1), QVector3D(1, 0, 1), QVector3D(1, 1, 1), QVector3D(0, 1, 1),
            QVector3D(2, 0, 0), QVector3D(3, 0, 0), QVector3D(4, 0, 0), QVector3D(5, 0, 0),
            QVector3D(6, 0, 0), QVector3D(7, 0, 0), QVector3D(8, 0, 0), QVector3D(9, 0, 0)
        };
        const int quads[6][4] = { { 0, 3, 2, 1 }, { 4, 5, 6, 7 }, { 0, 1, 5, 4 },
                                  { 3, 7, 6, 2 }, { 0, 4, 7, 3 }, { 1, 2, 6, 5 } };
        for (const auto &q : quads) {
            QVector<uint> f;
            for (const int v : q)
                f.append(uint(v));
            deg.faces.append(f);
            deg.owner.append(0);
            deg.neighbour.append(-1);
        }
        for (const auto &q : quads) {
            QVector<uint> f;
            for (const int v : q)
                f.append(uint(8 + v));
            deg.faces.append(f);
            deg.owner.append(1);
            deg.neighbour.append(-1);
        }
        deg.vertices[8] = QVector3D(2, 0, 0);
        deg.vertices[9] = QVector3D(2.2f, 0, 0);
        deg.bounds[0] = 0;
        deg.bounds[1] = 3;
        deg.bounds[2] = -0.5;
        deg.bounds[3] = 1;
        deg.bounds[4] = 0;
        deg.bounds[5] = 1;
        QVector<float> vv(16, 0.0f);
        for (int i = 0; i < 8; ++i)
            vv[i] = deg.vertices.at(i).x();
        for (int i = 8; i < 16; ++i)
            vv[i] = 0.5f;
        // Cell 0 centroid is at (0.5, 0.5, 0.5) and both cell values are 0.5:
        // the plane x = 0.5 passes through the centroid, so every cut vertex
        // lies exactly on x = 0.5.  Cell 1 (collinear) must contribute nothing.
        const QVector<OFIsoSurface> s = ofIsoSurfaces(deg, vv, { 0.5, 0.5 }, { 0.5 });
        TriAccum acc;
        accumulateTris(s.value(0).triangles, acc);
        check(acc.count > 0, "degenerate neighbouring cell: intact hex still yields iso geometry");
        check(acc.nonFinite == 0 && acc.degenerate == 0, "degenerate neighbouring cell: no non-finite/degenerate output");
        checkRel("degenerate neighbouring cell: area == 1.0 (only the intact hex contributes)", acc.area, 1.0, 1e-4);
        checkNear("degenerate neighbouring cell: max |vertex.x - 0.5|", maxVertexFieldDeviation(s.value(0).triangles, fx, 0.5),
                  0.0, 1e-5);
    }
}

// ─────────────────────────────────────────────────────────────────────────────
// Section 4 — 2D thin layer (z thickness 0.01, x/y 1 x 0.5)
// ─────────────────────────────────────────────────────────────────────────────
void testIsoThinLayer()
{
    section("4. Iso-surfaces on a 2D thin layer (20x10x1, 1 x 0.5 x 0.01)");
    const GridSpec gs{ 20, 10, 1, 1.0, 0.5, 0.01, 0.0, 0.0, 0.0 };
    const OFMeshData thin = makeGrid(gs);
    const double box[6] = { 0.0, 1.0, 0.0, 0.5, 0.0, 0.01 };
    checkInt("thin layer: cellCount == 200", thin.cellCount, 200);
    checkNear("thin layer: ofTypicalSpacing == sqrt(area/cells) == 0.05", ofTypicalSpacing(thin), 0.05, 1e-6);
    checkNear("thin layer: ofBoundsDiagonal == sqrt(1 + 0.25 + 0.0001)", ofBoundsDiagonal(thin),
              std::sqrt(1.25 + 0.0001), 1e-6);

    // ── Slanted iso line f = x + 0.4 y = 0.45: a vertical ribbon across z ───
    {
        const FieldFn f2 = [](const QVector3D &p) { return double(p.x()) + 0.4 * double(p.y()); };
        const QVector<float> vv = vertexValuesAt(thin, f2);
        const QVector<double> cv = cellValuesAtCenters(thin, f2);
        const QVector<OFIsoSurface> s = ofIsoSurfaces(thin, vv, cv, { 0.45 });
        const QVector<OFIsoTriangle> &tris = s.value(0).triangles;
        TriAccum acc;
        accumulateTris(tris, acc);
        // x + 0.4 y = 0.45 cuts the rectangle in the segment (0.25, 0.5) -> (0.45, 0).
        const double lineLen = std::sqrt(0.2 * 0.2 + 0.5 * 0.5);
        const double expectedArea = lineLen * 0.01;
        check(tris.size() >= 20, "thin f=x+0.4y, iso=0.45: triangles present (n=" + QString::number(tris.size()) + ")");
        checkRel("thin f=x+0.4y, iso=0.45: 3D ribbon area ~= line length * thickness", acc.area, expectedArea, 0.08);
        check(acc.nonFinite == 0 && acc.degenerate == 0,
              QString("thin f=x+0.4y: finite, non-degenerate (nonFinite=%1, degenerate=%2, minArea=%3)")
                  .arg(acc.nonFinite)
                  .arg(acc.degenerate)
                  .arg(fmt(acc.minArea, 5)));
        check(trisInBox(tris, box, 1e-5), "thin f=x+0.4y: all vertices inside the thin bbox");
        checkNear("thin f=x+0.4y: max |f(x,y) - iso| over vertices",
                  maxVertexFieldDeviation(tris, f2, 0.45), 0.0, 2e-5);
        checkNear("thin f=x+0.4y: max |f(x,y) - iso| over triangle centroids",
                  maxCentroidFieldDeviation(tris, f2, 0.45), 0.0, 2e-5);
        double xmin = 1e9, xmax = -1e9, ymin = 1e9, ymax = -1e9, zmin = 1e9, zmax = -1e9;
        double projXZ = 0.0, projYZ = 0.0, projXY = 0.0;
        for (const OFIsoTriangle &t : tris) {
            const QVector3D *ps[3] = { &t.a, &t.b, &t.c };
            for (const QVector3D *p : ps) {
                xmin = std::min(xmin, double(p->x()));
                xmax = std::max(xmax, double(p->x()));
                ymin = std::min(ymin, double(p->y()));
                ymax = std::max(ymax, double(p->y()));
                zmin = std::min(zmin, double(p->z()));
                zmax = std::max(zmax, double(p->z()));
            }
            projXZ += 0.5 * std::fabs((double(t.b.x()) - double(t.a.x())) * (double(t.c.z()) - double(t.a.z()))
                                      - (double(t.c.x()) - double(t.a.x())) * (double(t.b.z()) - double(t.a.z())));
            projYZ += 0.5 * std::fabs((double(t.b.y()) - double(t.a.y())) * (double(t.c.z()) - double(t.a.z()))
                                      - (double(t.c.y()) - double(t.a.y())) * (double(t.b.z()) - double(t.a.z())));
            projXY += 0.5 * std::fabs((double(t.b.x()) - double(t.a.x())) * (double(t.c.y()) - double(t.a.y()))
                                      - (double(t.c.x()) - double(t.a.x())) * (double(t.b.y()) - double(t.a.y())));
        }
        checkRange("thin f=x+0.4y: projected x range [0.25, 0.45]", xmin, 0.2495, 0.2505);
        checkRange("thin f=x+0.4y: projected x max [0.25, 0.45]", xmax, 0.4495, 0.4505);
        checkRange("thin f=x+0.4y: projected y min near 0", ymin, -1e-5, 0.02);
        checkRange("thin f=x+0.4y: projected y max near 0.5", ymax, 0.48, 0.5001);
        checkRange("thin f=x+0.4y: z spans the layer bottom", zmin, -1e-6, 1e-6);
        checkRange("thin f=x+0.4y: z spans the layer top", zmax, 0.009999, 0.010001);
        checkRange("thin f=x+0.4y: x-z side projection ~= length_x * thickness (0.002)", projXZ, 0.0017, 0.0022);
        checkRange("thin f=x+0.4y: y-z side projection ~= length_y * thickness (0.005)", projYZ, 0.0046, 0.0055);
        checkRange("thin f=x+0.4y: x-y top projection (ribbon is vertical) ~= 0", projXY, 0.0, 1e-4);
    }

    // ── f = x, iso = 0.5: grid-aligned vertical sheet ───────────────────────
    {
        const FieldFn fx = [](const QVector3D &p) { return double(p.x()); };
        const QVector<OFIsoSurface> s =
            ofIsoSurfaces(thin, vertexValuesAt(thin, fx), cellValuesAtCenters(thin, fx), { 0.5 });
        const QVector<OFIsoTriangle> &tris = s.value(0).triangles;
        TriAccum acc;
        accumulateTris(tris, acc);
        checkInt("thin f=x, iso=0.5 (grid plane): 20 triangles tile the 10 x 1 quads", tris.size(), 20);
        checkRel("thin f=x, iso=0.5: area == Ly*Lz = 0.005", acc.area, 0.005, 1e-3);
        checkNear("thin f=x, iso=0.5: max |vertex.x - 0.5|", maxVertexFieldDeviation(tris, fx, 0.5), 0.0, 1e-5);
        check(trisInBox(tris, box, 1e-5), "thin f=x, iso=0.5: all vertices inside the thin bbox");
        check(acc.nonFinite == 0 && acc.degenerate == 0, "thin f=x, iso=0.5: finite, non-degenerate");
    }

    // ── f = z, iso = 0.005: mid-plane sheet through the slab (centroid == iso) ─
    {
        const FieldFn fz = [](const QVector3D &p) { return double(p.z()); };
        const QVector<OFIsoSurface> s =
            ofIsoSurfaces(thin, vertexValuesAt(thin, fz), cellValuesAtCenters(thin, fz), { 0.005 });
        const QVector<OFIsoTriangle> &tris = s.value(0).triangles;
        TriAccum acc;
        accumulateTris(tris, acc);
        check(tris.size() >= 100, "thin f=z, iso=0.005 (centroid == iso): triangles present (n="
                                      + QString::number(tris.size()) + ")");
        checkRel("thin f=z, iso=0.005: mid-plane area == 1.0 * 0.5 = 0.5", acc.area, 0.5, 2e-3);
        checkNear("thin f=z, iso=0.005: max |vertex.z - 0.005|", maxVertexFieldDeviation(tris, fz, 0.005), 0.0, 2e-6);
        check(trisInBox(tris, box, 1e-5), "thin f=z, iso=0.005: all vertices inside the thin bbox");
        check(acc.nonFinite == 0 && acc.degenerate == 0,
              QString("thin f=z, iso=0.005: finite, non-degenerate (nonFinite=%1, degenerate=%2, minArea=%3)")
                  .arg(acc.nonFinite)
                  .arg(acc.degenerate)
                  .arg(fmt(acc.minArea, 5)));
    }
}

// ─────────────────────────────────────────────────────────────────────────────
// Section 5a — glyph cell selection (spatial binning)
// ─────────────────────────────────────────────────────────────────────────────
void testGlyphSelection()
{
    section("5a. Glyph cell selection (spatial binning)");
    const OFMeshData cube = makeGrid(GridSpec{ 10, 10, 10, 1.0, 1.0, 1.0, 0.0, 0.0, 0.0 });
    const QVector<QVector3D> centers = ofCellCenters(cube);
    checkInt("cube 10x10x10: 1000 cell centres", centers.size(), 1000);
    double centerErr = 0.0;
    for (int k = 0; k < 10; ++k) {
        for (int j = 0; j < 10; ++j) {
            for (int i = 0; i < 10; ++i) {
                const int c = i + 10 * (j + 10 * k);
                const QVector3D expected((i + 0.5f) * 0.1f, (j + 0.5f) * 0.1f, (k + 0.5f) * 0.1f);
                centerErr = std::max(centerErr, double((centers[c] - expected).length()));
            }
        }
    }
    checkNear("cube 10x10x10: max |centre - expected grid centre|", centerErr, 0.0, 1e-5);
    checkNear("cube 10x10x10: ofTypicalSpacing == cbrt(1/1000) == 0.1", ofTypicalSpacing(cube), 0.1, 1e-7);
    checkNear("cube 10x10x10: ofBoundsDiagonal == sqrt(3)", ofBoundsDiagonal(cube), std::sqrt(3.0), 1e-6);

    const QVector<QVector3D> uniform(1000, QVector3D(1.0f, 0.0f, 0.0f));
    QVector<int> sel100;
    QVector<int> sel50, sel200, sel600;
    {
        sel50 = ofGlyphCells(cube, uniform, centers, 50);
        sel100 = ofGlyphCells(cube, uniform, centers, 100);
        sel200 = ofGlyphCells(cube, uniform, centers, 200);
        sel600 = ofGlyphCells(cube, uniform, centers, 600);
        auto dupFreeAndValid = [&](const QVector<int> &v) {
            QSet<int> s;
            for (int c : v) {
                if (c < 0 || c >= 1000 || s.contains(c))
                    return false;
                s.insert(c);
            }
            return true;
        };
        checkInt("ofGlyphCells(target 50): count == 48 (within +-40% of 50)", sel50.size(), 48);
        checkInt("ofGlyphCells(target 100): count == 100", sel100.size(), 100);
        checkInt("ofGlyphCells(target 200): count == 216 (within +-40% of 200)", sel200.size(), 216);
        checkInt("ofGlyphCells(target 600): count == 576 (within +-40% of 600)", sel600.size(), 576);
        check(sel50.size() >= 30 && sel50.size() <= 70, "ofGlyphCells(50): count within +-40% of target");
        check(sel100.size() >= 60 && sel100.size() <= 140, "ofGlyphCells(100): count within +-40% of target");
        check(sel200.size() >= 120 && sel200.size() <= 280, "ofGlyphCells(200): count within +-40% of target");
        check(sel600.size() >= 360 && sel600.size() <= 840, "ofGlyphCells(600): count within +-40% of target");
        check(sel50.size() < sel100.size() && sel100.size() < sel200.size() && sel200.size() < sel600.size(),
              "ofGlyphCells: counts increase monotonically for targets 50 < 100 < 200 < 600");
        check(dupFreeAndValid(sel50) && dupFreeAndValid(sel100) && dupFreeAndValid(sel200)
                  && dupFreeAndValid(sel600),
              "ofGlyphCells: valid indices, no duplicates (50/100/200/600)");
        check(std::is_sorted(sel100.begin(), sel100.end()), "ofGlyphCells: result sorted ascending");
        const QVector<int> again = ofGlyphCells(cube, uniform, centers, 200);
        check(again == sel200, "ofGlyphCells: deterministic (repeat target 200 gives identical cells)");
    }

    // Target edge cases.
    {
        check(ofGlyphCells(cube, uniform, centers, 0).isEmpty(), "ofGlyphCells(0) -> empty");
        check(ofGlyphCells(cube, uniform, centers, -7).isEmpty(), "ofGlyphCells(-7) -> empty");
        const QVector<int> one = ofGlyphCells(cube, uniform, centers, 1);
        check(one.size() == 1 && one[0] == 0, "ofGlyphCells(1) with uniform |v|: one bin -> lowest cell index 0");
        const QVector<QVector3D> zero(1000, QVector3D(0, 0, 0));
        check(ofGlyphCells(cube, zero, centers, 100).isEmpty(), "zero vector field -> empty selection");
        check(ofGlyphCells(cube, { QVector3D(0, 0, 0) }, centers, 100).isEmpty(),
              "uniform zero vector (size 1) -> empty selection");
        QVector<QVector3D> nanField = uniform;
        nanField[42] = QVector3D(std::numeric_limits<float>::quiet_NaN(), 0.0f, 0.0f);
        check(ofGlyphCells(cube, nanField, centers, 100).size() >= 60,
              "NaN vector in one cell: skipped, other cells still selected");
        OFMeshData empty;
        check(ofGlyphCells(empty, uniform, {}, 100).isEmpty(), "empty mesh -> empty selection");
        check(ofGlyphCells(cube, {}, centers, 100).isEmpty(), "empty vector array -> empty selection");
    }

    // Uniform size-1 vector array and automatic centres.
    {
        const QVector<int> uni = ofGlyphCells(cube, { QVector3D(1, 0, 0) }, centers, 100);
        check(uni == sel100, "uniform size-1 cellVectors: same 100 cells as the expanded array");
        const QVector<int> autoCenters = ofGlyphCells(cube, uniform, {}, 100);
        check(autoCenters == sel100, "empty centers argument: falls back to ofCellCenters(mesh)");
        QVector<QVector3D> wrongCenters(7, QVector3D(0.5f, 0.5f, 0.5f));
        check(ofGlyphCells(cube, uniform, wrongCenters, 100) == sel100,
              "wrong-sized centers argument: falls back to ofCellCenters(mesh)");
    }

    // Short vector array: missing tail = no vector.
    {
        QVector<QVector3D> shortVecs(5, QVector3D(1, 0, 0));
        const QVector<int> s = ofGlyphCells(cube, shortVecs, centers, 100);
        // target 100 -> 4x5x5 bins: cells 0,1 share bin x=0; cells 2,3,4 share bin x=1.
        const QVector<int> expected = { 0, 2 };
        check(s == expected, "short cellVectors (5 entries): missing tail ignored; one cell per occupied bin -> {0,2}");
    }

    // ── Prefer the largest |v| per bin; deterministic tie-break ─────────────
    {
        QVector<QVector3D> vecs(1000, QVector3D(1.0f, 0.0f, 0.0f));
        const int bigCell = 7 + 10 * (3 + 10 * 6); // cell (7,3,6) = 637 in octant (1,0,1)
        vecs[bigCell] = QVector3D(10.0f, 0.0f, 0.0f);
        const QVector<int> s = ofGlyphCells(cube, vecs, centers, 8);
        // target 8 -> 2x2x2 bins; one cell per octant: the lowest cell index in
        // each octant, except octant (1,0,1) which holds the |v|=10 cell.
        const QVector<int> expected = { 0, 5, 50, 55, 500, 550, 555, bigCell };
        check(s == expected, "target 8 -> 2x2x2 bins: largest |v| cell (637) wins its octant; ties pick lowest index");
        checkInt("target 8: one cell per octant -> 8 cells", s.size(), 8);
        check(s.contains(bigCell), "largest |v| cell is included in the selection");
        // Equal-magnitude ties in the other octants pick the lowest cell index.
        bool tieOk = true;
        for (int c : s) {
            if (c == bigCell)
                continue;
            const int i = c % 10, j = (c / 10) % 10, k = c / 100;
            const int bx = i / 5, by = j / 5, bz = k / 5;
            if (i != bx * 5 || j != by * 5 || k != bz * 5)
                tieOk = false;
        }
        check(tieOk, "tie-break: uniform cells select the lowest cell index of each bin");
    }
}

// ─────────────────────────────────────────────────────────────────────────────
// Section 5b — glyph geometry (3D cube)
// ─────────────────────────────────────────────────────────────────────────────
void testGlyphGeometry()
{
    section("5b. Vector glyph geometry (10x10x10 cube, 24 triangles per arrow)");
    const OFMeshData cube = makeGrid(GridSpec{ 10, 10, 10, 1.0, 1.0, 1.0, 0.0, 0.0, 0.0 });
    const QVector<QVector3D> centers = ofCellCenters(cube);
    const double spacing = 0.1;

    // ── Uniform (1,0,0): direction, length, centering, counts ───────────────
    {
        const QVector<QVector3D> vecs(1000, QVector3D(1.0f, 0.0f, 0.0f));
        const OFGlyphMesh g = ofVectorGlyphs(cube, vecs, 100);
        const QVector<int> expectedCells = ofGlyphCells(cube, vecs, centers, 100);
        checkInt("uniform (1,0,0), target 100: arrows == ofGlyphCells count", g.arrows.size(), expectedCells.size());
        checkInt("uniform (1,0,0), target 100: 100 arrows", g.arrows.size(), 100);
        checkInt("uniform (1,0,0): triangles == 24 * arrows", g.triangles.size(), g.arrows.size() * 24);
        bool cellsMatch = g.arrows.size() == expectedCells.size();
        for (int i = 0; i < g.arrows.size() && cellsMatch; ++i)
            cellsMatch = g.arrows.at(i).cell == expectedCells.at(i);
        check(cellsMatch, "arrows are generated for exactly the selected cells, in selection order");

        const double L = spacing * 1.6 * 1.0; // 0.16
        bool dirOk = true, centerOk = true, halfOk = true, magOk = true;
        double maxCenterErr = 0.0;
        for (const OFGlyphArrow &a : g.arrows) {
            if (!(a.tip.x() > a.center.x()))
                dirOk = false;
            if (std::fabs(double(a.tip.y()) - double(a.center.y())) > 1e-6
                || std::fabs(double(a.tip.z()) - double(a.center.z())) > 1e-6)
                dirOk = false;
            const double hl = magD(a.tip - a.center);
            if (std::fabs(hl - 0.5 * L) > 1e-5)
                halfOk = false;
            if (std::fabs(a.magnitude - 1.0) > 1e-6)
                magOk = false;
            const QVector3D c = centers.at(a.cell);
            maxCenterErr = std::max(maxCenterErr, double((a.center - c).length()));
            if (a.center != c)
                centerOk = false;
        }
        check(dirOk, "uniform (1,0,0): every arrow tip is +x of its centre (in-plane y/z unchanged)");
        check(halfOk, "uniform (1,0,0): |tip - center| == 0.5 * spacing * 1.6 (0.08) for every arrow");
        check(magOk, "uniform (1,0,0): arrow.magnitude == 1.0");
        check(centerOk, "uniform (1,0,0): arrow.center equals the cell centre exactly");
        checkNear("uniform (1,0,0): max |arrow.center - ofCellCenters[cell]|", maxCenterErr, 0.0, 0.0);
        checkRange("max arrow half-length == 0.5 * spacing * 1.6 = 0.08", magD(g.arrows.at(0).tip - g.arrows.at(0).center),
                   0.07999, 0.08001);

        const GlyphStats st = analyzeGlyphs(vecs, 1.0, spacing, 1.0, g);
        checkInt("uniform: bad arrow index / magnitude mismatches", st.badArrowIndex, 0);
        checkInt("uniform: non-finite glyph triangles", st.nonFinite, 0);
        checkInt("uniform: degenerate glyph triangles", st.degenerate, 0);
        checkInt("uniform: every arrow has exactly 24 triangles (min)", st.perArrowMin, 24);
        checkInt("uniform: every arrow has exactly 24 triangles (max)", st.perArrowMax, 24);
        checkInt("uniform: arrows with wrong triangle count", st.arrowsWithBadCount, 0);
        checkNear("uniform: max | |tip-center| - L/2 | (relative)", st.maxHalfLengthErr, 0.0, 1e-5);
        checkNear("uniform: max direction error 1 - cos(tip-center, +x)", st.maxDirCosErr, 0.0, 1e-6);
        checkRange("uniform: max vertex axial excess outside [-L/2, +L/2]", st.maxAxialExcess, -1e-6, 1e-5);
        checkRange("uniform: max vertex lateral distance <= head radius 0.26*spacing = 0.026", st.maxLateral, 0.0,
                   0.026 + 1e-5);
        checkRange("uniform: max vertex offset from centre <= 0.5*L + 0.026 + 1e-5", st.maxLateral + 0.08, 0.0,
                   0.5 * L + 0.026 + 2e-5);
        checkRange("uniform: max lateral distance uses the thick radius (~0.026, > 0.02)", st.maxLateral, 0.0255,
                   0.026 + 1e-5);
        checkNear("uniform: min glyph triangle area > 0", st.minArea > 1e-9 ? 1.0 : 0.0, 1.0, 0.0);
    }

    // ── lengthScale = 2 doubles the arrow length ─────────────────────────────
    {
        const QVector<QVector3D> vecs(1000, QVector3D(1.0f, 0.0f, 0.0f));
        const OFGlyphMesh g1 = ofVectorGlyphs(cube, vecs, 100, 1.0);
        const OFGlyphMesh g2 = ofVectorGlyphs(cube, vecs, 100, 2.0);
        checkInt("lengthScale 2: same number of arrows", g2.arrows.size(), g1.arrows.size());
        bool doubled = g2.arrows.size() == g1.arrows.size();
        double ratio = 0.0;
        for (int i = 0; i < g1.arrows.size() && doubled; ++i) {
            const double l1 = magD(g1.arrows.at(i).tip - g1.arrows.at(i).center);
            const double l2 = magD(g2.arrows.at(i).tip - g2.arrows.at(i).center);
            ratio = l2 / std::max(l1, 1e-12);
            if (std::fabs(l2 - 2.0 * l1) > 1e-5 || g1.arrows.at(i).cell != g2.arrows.at(i).cell)
                doubled = false;
        }
        check(doubled, "lengthScale 2: |tip - center| doubles for every arrow (0.08 -> 0.16)");
        checkNear("lengthScale 2: ratio |tip-center|(2.0) / |tip-center|(1.0)", ratio, 2.0, 1e-5);
        checkInt("lengthScale 2: triangles still 24 per arrow", g2.triangles.size(), g2.arrows.size() * 24);
        checkNear("lengthScale 2: max |tip-center| == 0.16", magD(g2.arrows.at(0).tip - g2.arrows.at(0).center),
                  0.16, 1e-5);
        const GlyphStats st = analyzeGlyphs(vecs, 1.0, spacing, 2.0, g2);
        check(st.nonFinite == 0 && st.degenerate == 0 && st.arrowsWithBadCount == 0 && st.maxHalfLengthErr < 1e-5,
              "lengthScale 2: geometry valid (centering, 24 tris/arrow, length formula)");
    }

    // ── Non-uniform magnitudes: lengths proportional to |v| / max|v| ────────
    {
        // Clustered magnitudes: i < 5 -> 1.0, i >= 5 -> 2.5.  Bins on the low-x
        // side select magnitude 1.0, bins on the high-x side select 2.5, so the
        // auto selection contains both short and long arrows.
        QVector<QVector3D> vecs(1000);
        for (int c = 0; c < 1000; ++c)
            vecs[c] = QVector3D((c % 10 < 5) ? 1.0f : 2.5f, 0.0f, 0.0f);
        const double maxMag = 2.5;
        const OFGlyphMesh g = ofVectorGlyphs(cube, vecs, 100, 1.0);
        checkInt("non-uniform: 100 arrows", g.arrows.size(), 100);
        int maxMagArrows = 0;
        double maxHalf = 0.0, minHalf = 1e9, maxLenErr = 0.0;
        for (const OFGlyphArrow &a : g.arrows) {
            const double mag = magD(vecAtTest(vecs, a.cell));
            const double expectedHalf = 0.5 * spacing * 1.6 * (mag / maxMag);
            const double half = magD(a.tip - a.center);
            maxLenErr = std::max(maxLenErr, std::fabs(half - expectedHalf));
            maxHalf = std::max(maxHalf, half);
            minHalf = std::min(minHalf, half);
            if (std::fabs(mag - maxMag) < 1e-6)
                ++maxMagArrows;
            if (std::fabs(a.magnitude - mag) > 1e-6)
                maxLenErr = 1e9;
        }
        checkNear("non-uniform: max | |tip-center| - 0.5*spacing*1.6*|v|/max|v| | over all arrows", maxLenErr, 0.0,
                  1e-5);
        checkNear("non-uniform: longest arrow half-length == 0.5*spacing*1.6 == 0.08", maxHalf, 0.08, 1e-5);
        checkRange("non-uniform: shortest selected arrow half-length == 0.4 * 0.08 = 0.032", minHalf, 0.0319, 0.0321);
        check(maxMagArrows > 0, "non-uniform: at least one arrow reaches |v| = maxMagnitude");
        int shortArrows = 0;
        for (const OFGlyphArrow &a : g.arrows) {
            if (magD(vecAtTest(vecs, a.cell)) < 1.5)
                ++shortArrows;
        }
        check(shortArrows > 0 && shortArrows < g.arrows.size(),
              QString("non-uniform: selection mixes short (|v|=1.0: %1) and long (|v|=2.5: %2) arrows")
                  .arg(shortArrows)
                  .arg(g.arrows.size() - shortArrows));
        const GlyphStats st = analyzeGlyphs(vecs, maxMag, spacing, 1.0, g);
        check(st.nonFinite == 0 && st.degenerate == 0 && st.arrowsWithBadCount == 0 && st.maxHalfLengthErr < 1e-5,
              "non-uniform: geometry valid (24 tris/arrow, length proportional to |v|)");
    }

    // ── Target-count invariance of the length normalisation ──────────────────
    {
        QVector<QVector3D> vecs(1000);
        for (int c = 0; c < 1000; ++c)
            vecs[c] = QVector3D(float(1.0 + 0.25 * (c % 7)), 0.0f, 0.0f);
        const double maxMag = 2.5;
        const OFGlyphMesh g200 = ofVectorGlyphs(cube, vecs, 200);
        const OFGlyphMesh g600 = ofVectorGlyphs(cube, vecs, 600);
        checkInt("target 200: 216 arrows", g200.arrows.size(), 216);
        checkInt("target 600: 576 arrows", g600.arrows.size(), 576);
        double longest200 = 0.0, longest600 = 0.0;
        for (const OFGlyphArrow &a : g200.arrows)
            longest200 = std::max(longest200, magD(a.tip - a.center));
        for (const OFGlyphArrow &a : g600.arrows)
            longest600 = std::max(longest600, magD(a.tip - a.center));
        checkNear("target 200: longest |tip-center| == 0.08 (global maxMagnitude normalisation)", longest200, 0.08, 1e-5);
        checkNear("target 600: longest |tip-center| == 0.08 (global maxMagnitude normalisation)", longest600, 0.08, 1e-5);
        const GlyphStats s200 = analyzeGlyphs(vecs, maxMag, spacing, 1.0, g200);
        check(s200.nonFinite == 0 && s200.degenerate == 0 && s200.arrowsWithBadCount == 0,
              "target 200: all 216 arrows have 24 valid triangles");
    }

    // ── Threshold |v| < 1e-9 * maxMagnitude (and float-precision guard) ──────
    {
        const OFMeshData g4 = makeGrid(GridSpec{ 4, 4, 4, 1.0, 1.0, 1.0, 0.0, 0.0, 0.0 });
        const double sp4 = 0.25;
        QVector<QVector3D> vecs(64, QVector3D(1e-10f, 0.0f, 0.0f));
        vecs[37] = QVector3D(1.0f, 0.0f, 0.0f);  // max
        vecs[5] = QVector3D(0.5f, 0.0f, 0.0f);
        vecs[10] = QVector3D(1e-3f, 0.0f, 0.0f);
        vecs[11] = QVector3D(1e-10f, 0.0f, 0.0f);
        const OFGlyphMesh g = ofVectorGlyphs(g4, vecs, 64, 1.0);
        QVector<int> cells;
        for (const OFGlyphArrow &a : g.arrows)
            cells.append(a.cell);
        const QVector<int> expected = { 5, 10, 37 };
        check(cells == expected, "threshold: cells with 1e-10*max are skipped; 1e-3, 0.5, 1.0 produce arrows");
        checkInt("threshold: 3 arrows, 72 triangles", g.triangles.size(), 72);
        if (g.arrows.size() == 3) {
            checkNear("threshold: cell 37 (|v|=max) |tip-center| == 0.2", magD(g.arrows[2].tip - g.arrows[2].center), 0.2, 1e-5);
            checkNear("threshold: cell 5 (|v|=0.5 max) |tip-center| == 0.1", magD(g.arrows[0].tip - g.arrows[0].center), 0.1, 1e-5);
            checkNear("threshold: cell 10 (|v|=1e-3 max) |tip-center| == 2e-4", magD(g.arrows[1].tip - g.arrows[1].center), 2e-4, 1e-7);
        }
        const GlyphStats st = analyzeGlyphs(vecs, 1.0, sp4, 1.0, g);
        check(st.nonFinite == 0 && st.degenerate == 0 && st.arrowsWithBadCount == 0,
              "threshold: skipped tiny arrows, remaining arrows have 24 valid triangles");
        // All-zero and all-NaN vector fields.
        check(ofVectorGlyphs(g4, QVector<QVector3D>(64, QVector3D(0, 0, 0)), 64, 1.0).arrows.isEmpty(),
              "zero vector field -> no arrows");
        QVector<QVector3D> nanVecs(64, QVector3D(std::numeric_limits<float>::quiet_NaN(), 0.0f, 0.0f));
        check(ofVectorGlyphs(g4, nanVecs, 64, 1.0).arrows.isEmpty(), "all-NaN vector field -> no arrows");
        check(ofVectorGlyphs(g4, {}, 64, 1.0).arrows.isEmpty(), "empty vector array -> no arrows");
        check(ofVectorGlyphs(g4, vecs, 64, 0.0).arrows.isEmpty(), "lengthScale 0 -> no arrows");
        check(ofVectorGlyphs(g4, vecs, 64, -1.0).arrows.isEmpty(), "lengthScale -1 -> no arrows");
        check(ofVectorGlyphs(g4, vecs, 64, std::numeric_limits<double>::quiet_NaN()).arrows.isEmpty(),
              "lengthScale NaN -> no arrows");
        OFMeshData empty;
        check(ofVectorGlyphs(empty, vecs, 64, 1.0).arrows.isEmpty(), "empty mesh -> no arrows");
    }

    // ── Explicit cellIndices ─────────────────────────────────────────────────
    {
        const QVector<QVector3D> vecs(1000, QVector3D(1.0f, 0.0f, 0.0f));
        const QVector<int> idx = { 0, 5, 500, 999 };
        const OFGlyphMesh g = ofVectorGlyphs(cube, vecs, 0, 1.0, idx);
        QVector<int> got;
        for (const OFGlyphArrow &a : g.arrows)
            got.append(a.cell);
        check(got == idx, "explicit cellIndices {0,5,500,999}: exactly those arrows, in order (targetCount 0 ignored)");
        checkInt("explicit cellIndices: 4 arrows -> 96 triangles", g.triangles.size(), 96);
        checkNear("explicit cellIndices: all arrows have half-length 0.08", g.arrows.size() == 4 ? magD(g.arrows[0].tip - g.arrows[0].center) : -1.0,
                  0.08, 1e-5);
        const OFGlyphMesh gd = ofVectorGlyphs(cube, vecs, 100, 1.0, { 3, 3, 7, 3 });
        check(gd.arrows.size() == 2 && gd.arrows[0].cell == 3 && gd.arrows[1].cell == 7,
              "explicit cellIndices: duplicates de-duplicated (first occurrence wins)");
        const OFGlyphMesh go = ofVectorGlyphs(cube, vecs, 100, 1.0, { -5, 1000, 42, 5000, 42 });
        check(go.arrows.size() == 1 && go.arrows[0].cell == 42, "explicit cellIndices: out-of-range indices ignored");
        const OFGlyphMesh gn = ofVectorGlyphs(cube, vecs, 100, 1.0, { -5, 1000 });
        check(gn.arrows.isEmpty() && gn.triangles.isEmpty(), "explicit cellIndices with only invalid indices -> empty");
    }

    // Explicit subset with non-uniform magnitudes: global maxMagnitude normalisation.
    {
        QVector<QVector3D> vecs(1000);
        for (int c = 0; c < 1000; ++c)
            vecs[c] = QVector3D(float(1.0 + 0.25 * (c % 7)), 0.0f, 0.0f);
        // mags: 0 -> 1.0 | 6 -> 2.5 | 12 -> 2.25 | 637 -> 1.0 ; global max 2.5
        const QVector<int> idx = { 0, 6, 12, 637 };
        const OFGlyphMesh g = ofVectorGlyphs(cube, vecs, 100, 1.0, idx);
        QVector<int> got;
        double err = 0.0;
        for (const OFGlyphArrow &a : g.arrows) {
            got.append(a.cell);
            const double mag = magD(vecAtTest(vecs, a.cell));
            const double expectedHalf = 0.5 * spacing * 1.6 * (mag / 2.5);
            err = std::max(err, std::fabs(magD(a.tip - a.center) - expectedHalf));
        }
        check(got == idx, "explicit subset: only the requested cells {0,6,12,637} are generated");
        checkNear("explicit subset: lengths normalised by the global maxMagnitude 2.5 (max error)", err, 0.0, 1e-5);
        checkInt("explicit subset: 4 arrows -> 96 triangles", g.triangles.size(), 96);
    }

    // Explicit subset containing zero vectors: zero-magnitude cells are skipped.
    {
        const OFMeshData g4 = makeGrid(GridSpec{ 4, 4, 4, 1.0, 1.0, 1.0, 0.0, 0.0, 0.0 });
        QVector<QVector3D> vecs(64, QVector3D(0.5f, 0.0f, 0.0f));
        vecs[3] = QVector3D(0, 0, 0);
        vecs[4] = QVector3D(1.0f, 0.0f, 0.0f);
        const OFGlyphMesh g = ofVectorGlyphs(g4, vecs, 64, 1.0, { 3, 4, 5 });
        QVector<int> got;
        for (const OFGlyphArrow &a : g.arrows)
            got.append(a.cell);
        const QVector<int> expected = { 4, 5 };
        check(got == expected, "explicit subset with a zero vector: zero cell skipped, cells 4 and 5 kept");
        check(g.arrows.size() == 2 && std::fabs(magD(g.arrows[0].tip - g.arrows[0].center) - 0.2) < 1e-5
                  && std::fabs(magD(g.arrows[1].tip - g.arrows[1].center) - 0.1) < 1e-5,
              "explicit subset: cell 4 (|v|=max) half-length 0.2, cell 5 (0.5 max) half-length 0.1");
    }

    // Determinism and uniform size-1 input.
    {
        QVector<QVector3D> vecs(1000);
        for (int c = 0; c < 1000; ++c)
            vecs[c] = QVector3D(float(1.0 + 0.25 * (c % 7)), float(0.3 * std::sin(c * 0.1)), 0.0f);
        const OFGlyphMesh a = ofVectorGlyphs(cube, vecs, 200);
        const OFGlyphMesh b = ofVectorGlyphs(cube, vecs, 200);
        bool same = a.arrows.size() == b.arrows.size() && a.triangles.size() == b.triangles.size();
        for (int i = 0; i < a.arrows.size() && same; ++i)
            same = a.arrows[i].cell == b.arrows[i].cell && a.arrows[i].tip == b.arrows[i].tip;
        for (int i = 0; i < a.triangles.size() && same; ++i)
            same = a.triangles[i].a == b.triangles[i].a && a.triangles[i].b == b.triangles[i].b
                   && a.triangles[i].c == b.triangles[i].c;
        check(same, "ofVectorGlyphs: deterministic (identical arrows and triangles on repeat)");
        const QVector<QVector3D> uni = { QVector3D(1.0f, 0.0f, 0.0f) };
        const OFGlyphMesh gu = ofVectorGlyphs(cube, uni, 100);
        checkInt("uniform size-1 cellVectors: 100 arrows", gu.arrows.size(), 100);
        checkInt("uniform size-1 cellVectors: 2400 triangles", gu.triangles.size(), 2400);
        const int cell = gu.arrows.isEmpty() ? -1 : gu.arrows[0].cell;
        check(gu.triangles.isEmpty() ? false : gu.triangles[0].arrow == 0 && cell >= 0,
              "glyph triangle.arrow indexes into OFGlyphMesh::arrows");
    }
}

// ─────────────────────────────────────────────────────────────────────────────
// Section 5c — 2D thin-layer glyphs
// ─────────────────────────────────────────────────────────────────────────────
void testGlyph2D()
{
    section("5c. Vector glyphs on a 2D thin layer (20x10x1, 1 x 0.5 x 0.01)");
    const OFMeshData thin = makeGrid(GridSpec{ 20, 10, 1, 1.0, 0.5, 0.01, 0.0, 0.0, 0.0 });
    const double spacing2D = 0.05; // sqrt(area / cells) = sqrt(0.5 / 200)
    checkNear("thin layer: ofTypicalSpacing uses 2D area/cellCount (0.05, not cbrt volume)", ofTypicalSpacing(thin),
              spacing2D, 1e-7);

    // ── In-plane rotational field (z = 0) ────────────────────────────────────
    {
        const QVector<QVector3D> centers = ofCellCenters(thin);
        QVector<QVector3D> vecs(200);
        for (int c = 0; c < 200; ++c) {
            const QVector3D p = centers.at(c);
            vecs[c] = QVector3D(0.5f - p.y(), p.x() - 0.5f, 0.0f);
        }
        const double maxMag = maxMagnitudeOf(vecs, 200);
        check(maxMag > 0.2, "rotational 2D field: non-zero max magnitude");
        const QVector<int> cells = ofGlyphCells(thin, vecs, centers, 100);
        checkInt("2D ofGlyphCells(target 100): 98 cells (14 x 7 bins, thin axis not binned)", cells.size(), 98);
        check(cells.size() >= 60 && cells.size() <= 140, "2D ofGlyphCells(100): within +-40% of target");
        const OFGlyphMesh g = ofVectorGlyphs(thin, vecs, 100, 1.0);
        checkInt("2D rotational: arrows == ofGlyphCells count", g.arrows.size(), cells.size());
        checkInt("2D rotational: triangles == 24 * arrows", g.triangles.size(), g.arrows.size() * 24);
        const GlyphStats st = analyzeGlyphs(vecs, maxMag, spacing2D, 1.0, g);
        checkInt("2D rotational: non-finite triangles", st.nonFinite, 0);
        checkInt("2D rotational: degenerate triangles", st.degenerate, 0);
        checkInt("2D rotational: all arrows have 24 triangles (min)", st.perArrowMin, 24);
        checkInt("2D rotational: all arrows have 24 triangles (max)", st.perArrowMax, 24);
        checkNear("2D rotational: max half-length error using 2D spacing (0.5*0.05*1.6*|v|/max)", st.maxHalfLengthErr, 0.0, 1e-5);
        checkRange("2D rotational: max |tip.z - center.z| (axis lies in the x-y plane)", st.maxTipZOffset, 0.0, 1e-7);
        checkRange("2D rotational: max vertex z offset <= head radius 0.26*0.05 = 0.013", st.maxZOffset, 0.0, 0.013 + 1e-5);
        checkRange("2D rotational: max vertex lateral <= 0.013", st.maxLateral, 0.0, 0.013 + 1e-5);
        checkNear("2D rotational: max half-length (z=0, in-plane) == 0.5*spacing2D*1.6 = 0.04", st.maxTipLength, 0.04, 1e-5);
        // 3D spacing would have been cbrt(0.005/200) = 0.02924 -> 0.0234 half-length; verify we are clearly 2D.
        check(st.maxTipLength > 0.5 * std::cbrt(1.0 * 0.5 * 0.01 / 200.0) * 1.6 + 0.01,
              "2D rotational: arrow length uses sqrt(area/cellCount), not cbrt(volume/cellCount)");
        bool allInDomainPlane = true;
        for (const OFGlyphTriangle &t : g.triangles) {
            const QVector3D *ps[3] = { &t.a, &t.b, &t.c };
            for (const QVector3D *p : ps) {
                if (double(p->z()) < -0.010 || double(p->z()) > 0.020)
                    allInDomainPlane = false;
            }
        }
        check(allInDomainPlane, "2D rotational: arrow cross-sections stay close to the thin layer (z in [-0.010, 0.020])");
    }

    // ── Uniform in-plane (1,0,0): exact 2D length, x-y direction ─────────────
    {
        const QVector<QVector3D> vecs(200, QVector3D(1.0f, 0.0f, 0.0f));
        const OFGlyphMesh g = ofVectorGlyphs(thin, vecs, 100, 1.0);
        checkInt("2D uniform (1,0,0): 98 arrows", g.arrows.size(), 98);
        bool dirOk = true;
        double maxErr = 0.0;
        for (const OFGlyphArrow &a : g.arrows) {
            if (!(a.tip.x() > a.center.x()) || std::fabs(double(a.tip.y()) - double(a.center.y())) > 1e-6
                || std::fabs(double(a.tip.z()) - double(a.center.z())) > 1e-7)
                dirOk = false;
            maxErr = std::max(maxErr, std::fabs(magD(a.tip - a.center) - 0.5 * spacing2D * 1.6));
        }
        check(dirOk, "2D uniform (1,0,0): every arrow points +x in the x-y plane (tip.z == center.z)");
        checkNear("2D uniform (1,0,0): max |half-length - 0.04| (2D spacing 0.05)", maxErr, 0.0, 1e-5);
        const GlyphStats st = analyzeGlyphs(vecs, 1.0, spacing2D, 1.0, g);
        check(st.nonFinite == 0 && st.degenerate == 0 && st.arrowsWithBadCount == 0 && st.maxHalfLengthErr < 1e-5,
              "2D uniform: valid triangles, 24 per arrow, 2D length formula");
    }

    // ── Explicit indices on the thin mesh ────────────────────────────────────
    {
        const QVector<QVector3D> vecs(200, QVector3D(0.0f, 1.0f, 0.0f));
        const OFGlyphMesh g = ofVectorGlyphs(thin, vecs, 0, 1.0, { 0, 99, 199 });
        checkInt("2D explicit cellIndices {0,99,199}: 3 arrows", g.arrows.size(), 3);
        checkInt("2D explicit: 72 triangles", g.triangles.size(), 72);
        bool ok = g.arrows.size() == 3;
        for (int i = 0; i < g.arrows.size() && ok; ++i) {
            ok = g.arrows[i].cell == QVector<int>({ 0, 99, 199 }).at(i) && g.arrows[i].tip.y() > g.arrows[i].center.y()
                 && std::fabs(double(g.arrows[i].tip.x()) - double(g.arrows[i].center.x())) < 1e-6
                 && std::fabs(magD(g.arrows[i].tip - g.arrows[i].center) - 0.04) < 1e-5;
        }
        check(ok, "2D explicit: arrows point +y, half-length 0.04, requested cells only");
    }
}

// ─────────────────────────────────────────────────────────────────────────────
// Section 6 — performance (synthetic 2,268-cell damBreak-like layer)
// ─────────────────────────────────────────────────────────────────────────────
struct PerfResult
{
    double isoMs = 0.0;
    double glyphMs = 0.0;
    double centersMs = 0.0;
    double selectMs = 0.0;
    int isoTriangles = 0;
    int arrows = 0;
    int glyphTriangles = 0;
};

PerfResult testSyntheticPerformance()
{
    section("6a. Performance — synthetic damBreak-like layer (63x36x1 = 2,268 cells, 6,903 faces)");
    const GridSpec gs{ 63, 36, 1, 0.584, 0.584, 0.0146, 0.0, 0.0, 0.0 };
    const OFMeshData mesh = makeGrid(gs);
    checkInt("perf mesh: 2,268 cells", mesh.cellCount, 2268);
    checkInt("perf mesh: 6,903 faces", mesh.faces.size(), gridFaceCount(gs));
    const double spacing = ofTypicalSpacing(mesh);
    const double expectedSpacing = std::sqrt(0.584 * 0.584 / 2268.0);
    checkNear("perf mesh: ofTypicalSpacing == sqrt(0.584^2 / 2268) (2D)", spacing, expectedSpacing, 1e-7);
    out() << "  info  spacing = " << fmt(spacing, 8) << " (2D), bounds diagonal = " << fmt(ofBoundsDiagonal(mesh), 8) << "\n";

    // Smooth dam-break-like volume fraction and an in-plane vortex.
    const FieldFn alphaFn = [](const QVector3D &p) {
        const double x = double(p.x());
        const double y = double(p.y());
        return 0.5 + 0.5 * std::tanh((0.28 - x + 0.06 * std::sin(2.0 * kPi * y / 0.584)) / 0.07);
    };
    const QVector<float> vertexValues = vertexValuesAt(mesh, alphaFn);
    const QVector<double> cellValues = cellValuesAtCenters(mesh, alphaFn);
    const QVector<double> isoValues = { 0.2, 0.4, 0.6, 0.8 };
    const QVector<QVector3D> centers = ofCellCenters(mesh);
    QVector<QVector3D> vectors(2268);
    for (int c = 0; c < 2268; ++c) {
        const QVector3D p = centers.at(c);
        vectors[c] = QVector3D(4.0f * (0.292f - p.y()), 4.0f * (p.x() - 0.292f), 0.0f);
    }
    const double maxMag = maxMagnitudeOf(vectors, 2268);
    const int targetArrows = 400;

    // Warm-up + 5 timed repetitions.
    QVector<OFIsoSurface> iso;
    OFGlyphMesh glyphs;
    QElapsedTimer timer;
    const int reps = 5;
    double isoBest = 1e9, glyphBest = 1e9, centersBest = 1e9, selectBest = 1e9;
    for (int r = 0; r < reps + 1; ++r) {
        timer.start();
        iso = ofIsoSurfaces(mesh, vertexValues, cellValues, isoValues);
        const double tIso = double(timer.nsecsElapsed()) / 1e6;
        timer.restart();
        glyphs = ofVectorGlyphs(mesh, vectors, targetArrows, 1.0);
        const double tGlyph = double(timer.nsecsElapsed()) / 1e6;
        timer.restart();
        const QVector<QVector3D> cs = ofCellCenters(mesh);
        const double tCenters = double(timer.nsecsElapsed()) / 1e6;
        timer.restart();
        const QVector<int> sel = ofGlyphCells(mesh, vectors, cs, targetArrows);
        const double tSelect = double(timer.nsecsElapsed()) / 1e6;
        if (r > 0) {
            isoBest = std::min(isoBest, tIso);
            glyphBest = std::min(glyphBest, tGlyph);
            centersBest = std::min(centersBest, tCenters);
            selectBest = std::min(selectBest, tSelect);
        }
    }
    PerfResult pr;
    pr.isoMs = isoBest;
    pr.glyphMs = glyphBest;
    pr.centersMs = centersBest;
    pr.selectMs = selectBest;
    out() << "  timing  " << reps << " reps, best of " << reps << " at -O2 (release):\n";
    out() << "          ofIsoSurfaces (4 iso levels)         : " << fmt(isoBest, 6) << " ms\n";
    out() << "          ofVectorGlyphs (400 arrows, 24 tris)  : " << fmt(glyphBest, 6) << " ms\n";
    out() << "          ofCellCenters                         : " << fmt(centersBest, 6) << " ms\n";
    out() << "          ofGlyphCells (400 target)             : " << fmt(selectBest, 6) << " ms\n";
    out() << "          combined iso + glyphs                 : " << fmt(isoBest + glyphBest, 6) << " ms\n";
    out().flush();

    // Validate the generated geometry.
    int totalIsoTris = 0, isoNonFinite = 0, isoDegenerate = 0;
    bool allNonEmpty = true;
    for (int i = 0; i < iso.size(); ++i) {
        const QVector<OFIsoTriangle> &tris = iso.at(i).triangles;
        if (tris.isEmpty())
            allNonEmpty = false;
        totalIsoTris += tris.size();
        TriAccum acc;
        accumulateTris(tris, acc);
        isoNonFinite += acc.nonFinite;
        isoDegenerate += acc.degenerate;
        check(tris.size() > 0, QString("perf iso[%1] = %2: non-empty (n=%3, area=%4)")
                                    .arg(i)
                                    .arg(iso.at(i).value, 0, 'f', 1)
                                    .arg(tris.size())
                                    .arg(fmt(acc.area, 6)));
        // All vertices lie on the analytic iso level (tanh field, interpolated linearly).
        double dev = 0.0;
        for (const OFIsoTriangle &t : tris) {
            const QVector3D *ps[3] = { &t.a, &t.b, &t.c };
            for (const QVector3D *p : ps)
                dev = std::max(dev, std::fabs(alphaFn(*p) - iso.at(i).value));
        }
        checkRange(QString("perf iso[%1]: max |alpha(x,y) - iso| over vertices").arg(i), dev, 0.0, 0.01);
    }
    check(allNonEmpty, "perf iso: all 4 levels produce surfaces");
    checkInt("perf iso: no non-finite triangles", isoNonFinite, 0);
    checkInt("perf iso: no degenerate triangles", isoDegenerate, 0);
    check(totalIsoTris > 1000, "perf iso: plausible triangle count (" + QString::number(totalIsoTris) + ")");

    pr.isoTriangles = totalIsoTris;
    pr.arrows = int(glyphs.arrows.size());
    pr.glyphTriangles = int(glyphs.triangles.size());
    checkInt("perf glyphs: arrows == ofGlyphCells count", glyphs.arrows.size(),
             ofGlyphCells(mesh, vectors, centers, targetArrows).size());
    check(glyphs.arrows.size() >= 240 && glyphs.arrows.size() <= 560,
          "perf glyphs: arrow count within +-40% of target 400 (got " + QString::number(glyphs.arrows.size()) + ")");
    checkInt("perf glyphs: triangles == 24 * arrows", glyphs.triangles.size(), glyphs.arrows.size() * 24);
    const GlyphStats st = analyzeGlyphs(vectors, maxMag, spacing, 1.0, glyphs);
    check(st.nonFinite == 0 && st.degenerate == 0 && st.arrowsWithBadCount == 0,
          "perf glyphs: finite, non-degenerate, 24 triangles per arrow");
    checkNear("perf glyphs: max half-length == 0.5*spacing*1.6", st.maxTipLength, 0.5 * spacing * 1.6, 1e-5);
    checkRange("perf glyphs: max |tip.z - center.z| (in-plane vectors)", st.maxTipZOffset, 0.0, 1e-7);
    check(isoBest < 1000.0 && glyphBest < 1000.0,
          "perf: iso build and glyph build each well under 1 s (loose sanity bound, actual ms printed above)");

    out() << "  info  iso triangles = " << totalIsoTris << ", arrows = " << glyphs.arrows.size()
          << ", glyph triangles = " << glyphs.triangles.size() << "\n";
    out() << "  info  arrow sizes (lengthScale 1.0): longest " << fmt(spacing * 1.6, 5) << " m ("
          << fmt(100.0 * spacing * 1.6 / 0.584, 4) << "% of domain, ~"
          << fmt(800.0 * spacing * 1.6 / 0.584, 3) << " px in an 800 px view), half-length "
          << fmt(spacing * 0.8, 5) << " m; head radius " << fmt(0.26 * spacing, 5) << " m, shaft radius "
          << fmt(0.085 * spacing, 5) << " m\n";
    out().flush();
    return pr;
}

// ─────────────────────────────────────────────────────────────────────────────
// Real damBreak case (optional; skipped gracefully if unavailable)
// ─────────────────────────────────────────────────────────────────────────────
struct RealCaseData
{
    bool meshOk = false;
    bool alphaOk = false;
    bool velocityOk = false;
    OFMeshData mesh;
    QVector<double> alphaCell;
    QVector<float> alphaPoint;
    QVector<QVector3D> velocity;
    double meshMs = 0.0;
    double isoMs = 0.0;
    double glyphMs = 0.0;
    double isoMsReal = 0.0;
    double glyphMsReal = 0.0;
    int isoTriangles = 0;
    int arrows = 0;
    int glyphTriangles = 0;
    int levels = 0;
};

RealCaseData testRealDamBreak(const QString &casePath)
{
    section("6b. Real examples/damBreak via OFMeshReader (2,268 cells, 9,176 faces)");
    RealCaseData rd;
    const QDir dir(casePath);
    if (!QFileInfo::exists(dir.filePath(QStringLiteral("constant/polyMesh/owner")))) {
        skipNote(QString("real case not found at %1 (pass --case DIR to enable)").arg(QDir::toNativeSeparators(casePath)));
        return rd;
    }
    OFMeshReader reader;
    QElapsedTimer timer;
    timer.start();
    const bool ok = reader.readMesh(casePath, rd.mesh);
    rd.meshMs = double(timer.nsecsElapsed()) / 1e6;
    if (!ok) {
        skipNote(QString("OFMeshReader::readMesh failed: %1").arg(reader.lastError()));
        return rd;
    }
    rd.meshOk = true;
    out() << "  info  readMesh: " << fmt(rd.meshMs, 6) << " ms, cells = " << rd.mesh.cellCount
          << ", faces = " << rd.mesh.faces.size() << ", vertices = " << rd.mesh.vertices.size() << "\n";
    checkInt("real damBreak: cellCount == 2,268", rd.mesh.cellCount, 2268);
    checkInt("real damBreak: faces == 9,176", rd.mesh.faces.size(), 9176);
    checkRange("real damBreak: vertices == 4,746", rd.mesh.vertices.size(), 4746, 4746);
    const double dx = rd.mesh.bounds[1] - rd.mesh.bounds[0];
    const double dy = rd.mesh.bounds[3] - rd.mesh.bounds[2];
    const double dz = rd.mesh.bounds[5] - rd.mesh.bounds[4];
    out() << "  info  bounds: x [" << fmt(rd.mesh.bounds[0], 6) << ", " << fmt(rd.mesh.bounds[1], 6) << "]  y ["
          << fmt(rd.mesh.bounds[2], 6) << ", " << fmt(rd.mesh.bounds[3], 6) << "]  z [" << fmt(rd.mesh.bounds[4], 6)
          << ", " << fmt(rd.mesh.bounds[5], 6) << "]\n";
    check(dx > 0.5 && dy > 0.5 && dz < 0.02, "real damBreak: thin 2D slab (z extent < 0.02, x/y ~ 0.584)");
    const double spacing = ofTypicalSpacing(rd.mesh);
    checkNear("real damBreak: ofTypicalSpacing == sqrt((x*y)/cells) (2D)", spacing,
              std::sqrt(dx * dy / double(rd.mesh.cellCount)), 1e-7);
    out() << "  info  spacing = " << fmt(spacing, 8) << " m (2D), bounds diagonal = "
          << fmt(ofBoundsDiagonal(rd.mesh), 8) << " m\n";

    // ── Scalar: alpha.water at t = 0.3 ───────────────────────────────────────
    const QString alphaPath = dir.filePath(QStringLiteral("0.3/alpha.water"));
    if (!QFileInfo::exists(alphaPath)) {
        skipNote("0.3/alpha.water not found — skipping real contour test");
        return rd;
    }
    rd.alphaCell = parseScalarField(alphaPath, rd.mesh.cellCount);
    if (rd.alphaCell.size() != rd.mesh.cellCount) {
        skipNote(QString("could not parse %1 cell scalars from 0.3/alpha.water (got %2)")
                     .arg(rd.mesh.cellCount)
                     .arg(rd.alphaCell.size()));
        return rd;
    }
    rd.alphaOk = true;
    rd.alphaPoint = pointValuesFromCells(rd.mesh, rd.alphaCell);
    double aMin = 1e300, aMax = -1e300;
    for (const double v : rd.alphaCell) {
        aMin = std::min(aMin, v);
        aMax = std::max(aMax, v);
    }
    out() << "  info  alpha.water t=0.3: cell range [" << fmt(aMin, 6) << ", " << fmt(aMax, 6) << "], point values "
          << rd.alphaPoint.size() << "\n";
    const QVector<double> isoValues = { 0.1, 0.3, 0.5, 0.7, 0.9 };
    rd.levels = isoValues.size();
    QVector<OFIsoSurface> surfaces;
    timer.start();
    for (int r = 0; r < 6; ++r) {
        timer.restart();
        surfaces = ofIsoSurfaces(rd.mesh, rd.alphaPoint, rd.alphaCell, isoValues);
        const double ms = double(timer.nsecsElapsed()) / 1e6;
        if (r == 0)
            rd.isoMs = ms;
        rd.isoMs = std::min(rd.isoMs, ms);
        rd.isoMsReal = ms;
    }
    out() << "  timing  ofIsoSurfaces (5 alpha levels, real mesh): best " << fmt(rd.isoMs, 6) << " ms\n";
    checkInt("real iso: one surface per level", surfaces.size(), isoValues.size());
    int totalTris = 0, nonFinite = 0, degenerate = 0;
    const double realBox[6] = { rd.mesh.bounds[0], rd.mesh.bounds[1], rd.mesh.bounds[2],
                                rd.mesh.bounds[3], rd.mesh.bounds[4], rd.mesh.bounds[5] };
    for (int i = 0; i < surfaces.size(); ++i) {
        const QVector<OFIsoTriangle> &tris = surfaces.at(i).triangles;
        totalTris += tris.size();
        TriAccum acc;
        accumulateTris(tris, acc);
        nonFinite += acc.nonFinite;
        degenerate += acc.degenerate;
        check(tris.size() > 0, QString("real iso[%1] = %2: non-empty (n=%3, area=%4 m^2)")
                                    .arg(i)
                                    .arg(surfaces.at(i).value, 0, 'f', 2)
                                    .arg(tris.size())
                                    .arg(fmt(acc.area, 6)));
        check(trisInBox(tris, realBox, 1e-4), QString("real iso[%1]: vertices inside the mesh bounds").arg(i));
    }
    rd.isoTriangles = totalTris;
    checkInt("real iso: no non-finite triangles", nonFinite, 0);
    checkInt("real iso: no degenerate triangles", degenerate, 0);
    out() << "  info  real iso triangles total = " << totalTris << "\n";

    // ── Vectors: U at t = 0.3 ────────────────────────────────────────────────
    const QString uPath = dir.filePath(QStringLiteral("0.3/U"));
    if (!QFileInfo::exists(uPath)) {
        skipNote("0.3/U not found — skipping real vector glyph test");
        return rd;
    }
    rd.velocity = parseVectorField(uPath, rd.mesh.cellCount);
    if (rd.velocity.size() != rd.mesh.cellCount) {
        skipNote(QString("could not parse 2,268 U vectors (got %1)").arg(rd.velocity.size()));
        return rd;
    }
    rd.velocityOk = true;
    const double maxMag = maxMagnitudeOf(rd.velocity, rd.mesh.cellCount);
    QVector<OFGlyphMesh> glyphStore;
    OFGlyphMesh glyphs;
    double bestGlyph = 1e9;
    for (int r = 0; r < 6; ++r) {
        timer.restart();
        glyphs = ofVectorGlyphs(rd.mesh, rd.velocity, 400, 1.0);
        const double ms = double(timer.nsecsElapsed()) / 1e6;
        bestGlyph = std::min(bestGlyph, ms);
        if (r == 0)
            rd.glyphMsReal = ms;
    }
    rd.glyphMs = bestGlyph;
    rd.arrows = int(glyphs.arrows.size());
    rd.glyphTriangles = int(glyphs.triangles.size());
    out() << "  timing  ofVectorGlyphs (target 400, real mesh): best " << fmt(rd.glyphMs, 6) << " ms\n";
    out() << "  info  U t=0.3: |U| max = " << fmt(maxMag, 6) << " m/s; arrows = " << rd.arrows
          << ", glyph triangles = " << rd.glyphTriangles << "\n";
    check(rd.arrows >= 240 && rd.arrows <= 560,
          "real glyphs: arrow count within +-40% of target 400 (got " + QString::number(rd.arrows) + ")");
    checkInt("real glyphs: triangles == 24 * arrows", glyphs.triangles.size(), glyphs.arrows.size() * 24);
    const GlyphStats st = analyzeGlyphs(rd.velocity, maxMag, spacing, 1.0, glyphs);
    check(st.nonFinite == 0 && st.degenerate == 0 && st.arrowsWithBadCount == 0 && st.badArrowIndex == 0,
          "real glyphs: finite, non-degenerate, 24 triangles per arrow, valid arrow indices");
    checkNear("real glyphs: max half-length == 0.5*spacing*1.6 (real 2D spacing)", st.maxTipLength,
              0.5 * spacing * 1.6, 1e-5);
    checkRange("real glyphs: max |tip.z - center.z| (U has z=0 -> axis in x-y plane)", st.maxTipZOffset, 0.0, 1e-7);
    checkRange("real glyphs: max vertex z offset <= 0.26*spacing", st.maxZOffset, 0.0, 0.26 * spacing + 1e-5);
    bool inBounds = true;
    for (const OFGlyphTriangle &t : glyphs.triangles) {
        const QVector3D *ps[3] = { &t.a, &t.b, &t.c };
        for (const QVector3D *p : ps) {
            if (double(p->x()) < realBox[0] - 0.02 || double(p->x()) > realBox[1] + 0.02
                || double(p->y()) < realBox[2] - 0.02 || double(p->y()) > realBox[3] + 0.02
                || double(p->z()) < realBox[4] - 0.02 || double(p->z()) > realBox[5] + 0.02)
                inBounds = false;
        }
    }
    check(inBounds, "real glyphs: all arrow vertices lie within the domain (+0.02 m margin)");
    out() << "  info  real arrow sizes (lengthScale 1.0): longest " << fmt(spacing * 1.6, 5) << " m, half-length "
          << fmt(spacing * 0.8, 5) << " m, head radius " << fmt(0.26 * spacing, 5) << " m, shaft radius "
          << fmt(0.085 * spacing, 5) << " m\n";
    out() << "  info  real combined iso + glyphs: best " << fmt(rd.isoMs + rd.glyphMs, 6) << " ms\n";
    out().flush();
    return rd;
}

// ─────────────────────────────────────────────────────────────────────────────
// Optional preview PNGs (software z-buffer + QPainter labels)
// ─────────────────────────────────────────────────────────────────────────────
namespace preview
{
struct Rgb
{
    int r = 0, g = 0, b = 0;
};

Rgb mixColor(const QVector<QPair<double, Rgb>> &stops, double t)
{
    t = std::max(0.0, std::min(1.0, t));
    if (stops.isEmpty())
        return Rgb{ 200, 200, 200 };
    if (t <= stops.first().first)
        return stops.first().second;
    for (int i = 1; i < stops.size(); ++i) {
        if (t <= stops.at(i).first) {
            const double u = (t - stops.at(i - 1).first) / std::max(1e-12, stops.at(i).first - stops.at(i - 1).first);
            const Rgb &a = stops.at(i - 1).second;
            const Rgb &b = stops.at(i).second;
            return Rgb{ int(std::lround(a.r + (b.r - a.r) * u)), int(std::lround(a.g + (b.g - a.g) * u)),
                        int(std::lround(a.b + (b.b - a.b) * u)) };
        }
    }
    return stops.last().second;
}

Rgb contourColor(double t)
{
    static const QVector<QPair<double, Rgb>> stops = {
        { 0.00, Rgb{ 58, 76, 192 } },  { 0.25, Rgb{ 32, 148, 214 } }, { 0.50, Rgb{ 36, 190, 148 } },
        { 0.75, Rgb{ 240, 196, 64 } }, { 1.00, Rgb{ 232, 86, 62 } }
    };
    return mixColor(stops, t);
}

Rgb arrowColor(double t)
{
    static const QVector<QPair<double, Rgb>> stops = {
        { 0.0, Rgb{ 232, 122, 62 } }, { 0.5, Rgb{ 255, 186, 84 } }, { 1.0, Rgb{ 255, 238, 176 } }
    };
    return mixColor(stops, t);
}

// The offscreen QPA plugin ships without a font directory, so QPainter text
// would render as tofu boxes.  Register a system TTF explicitly (best effort);
// when none is found the images are still written, just without readable text.
QString previewFontFamily()
{
    static bool resolved = false;
    static QString family;
    if (resolved)
        return family;
    resolved = true;
    const QStringList candidates = {
        QStringLiteral("C:/Windows/Fonts/segoeui.ttf"),
        QStringLiteral("C:/Windows/Fonts/arial.ttf"),
        QStringLiteral("C:/Windows/Fonts/DejaVuSans.ttf"),
        QStringLiteral("/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf"),
        QStringLiteral("/usr/share/fonts/truetype/liberation/LiberationSans-Regular.ttf"),
    };
    for (const QString &path : candidates) {
        if (!QFileInfo::exists(path))
            continue;
        const int id = QFontDatabase::addApplicationFont(path);
        if (id < 0)
            continue;
        const QStringList families = QFontDatabase::applicationFontFamilies(id);
        if (!families.isEmpty()) {
            family = families.first();
            break;
        }
    }
    return family;
}

QColor toQColor(const Rgb &c)
{
    return QColor(c.r, c.g, c.b);
}

struct RTri
{
    QVector3D a, b, c;
    Rgb base;
};

void appendIsoTris(QVector<RTri> &out, const QVector<OFIsoSurface> &surfs, double levelMin, double levelMax)
{
    for (const OFIsoSurface &s : surfs) {
        const double t = levelMax > levelMin ? (s.value - levelMin) / (levelMax - levelMin) : 0.5;
        const Rgb base = contourColor(t);
        for (const OFIsoTriangle &tr : s.triangles)
            out.append(RTri{ tr.a, tr.b, tr.c, base });
    }
}

void appendGlyphTris(QVector<RTri> &out, const OFGlyphMesh &glyphs, double maxMag)
{
    for (const OFGlyphTriangle &tr : glyphs.triangles) {
        if (tr.arrow < 0 || tr.arrow >= glyphs.arrows.size())
            continue;
        const double t = maxMag > 0.0 ? glyphs.arrows.at(tr.arrow).magnitude / maxMag : 0.0;
        out.append(RTri{ tr.a, tr.b, tr.c, arrowColor(t) });
    }
}

bool renderScene(const QString &path, const QVector<RTri> &tris, const QString &title, const QString &subtitle,
                 const QVector<QPair<QString, QColor>> &legend, double yawDeg, double pitchDeg, double zScale,
                 const QVector3D &pivot, int W = 960, int H = 660)
{
    if (tris.isEmpty()) {
        out() << "  preview skipped (no geometry): " << path << "\n";
        return false;
    }
    // Apply the (preview-only) z exaggeration.
    QVector<RTri> t3;
    t3.reserve(tris.size());
    QVector3D lo(1e30f, 1e30f, 1e30f), hi(-1e30f, -1e30f, -1e30f);
    auto tx = [zScale, pivot](const QVector3D &p) {
        return QVector3D(p.x(), p.y(), pivot.z() + (p.z() - pivot.z()) * float(zScale));
    };
    for (const RTri &t : tris) {
        RTri r{ tx(t.a), tx(t.b), tx(t.c), t.base };
        t3.append(r);
        const QVector3D *ps[3] = { &r.a, &r.b, &r.c };
        for (const QVector3D *p : ps) {
            lo.setX(std::min(lo.x(), p->x()));
            lo.setY(std::min(lo.y(), p->y()));
            lo.setZ(std::min(lo.z(), p->z()));
            hi.setX(std::max(hi.x(), p->x()));
            hi.setY(std::max(hi.y(), p->y()));
            hi.setZ(std::max(hi.z(), p->z()));
        }
    }
    const QVector3D target = (lo + hi) * 0.5f;
    const double diag = double((hi - lo).length());
    if (!(diag > 0.0))
        return false;

    // Camera: orbit around the domain centre.
    const double yaw = yawDeg * kPi / 180.0;
    const double pitch = pitchDeg * kPi / 180.0;
    const QVector3D fromTarget(std::cos(pitch) * std::cos(yaw), std::cos(pitch) * std::sin(yaw), std::sin(pitch));
    const QVector3D camPos = target + fromTarget * float(2.6 * diag);
    const QVector3D forward = (target - camPos).normalized();
    const QVector3D worldUp = std::fabs(forward.z()) > 0.97f ? QVector3D(0, 1, 0) : QVector3D(0, 0, 1);
    const QVector3D right = QVector3D::crossProduct(forward, worldUp).normalized();
    const QVector3D up = QVector3D::crossProduct(right, forward).normalized();
    const double fov = 30.0 * kPi / 180.0;
    const double focal0 = (0.5 * H) / std::tan(0.5 * fov);
    struct Proj
    {
        double rx, ry, z;
    };
    auto project = [&](const QVector3D &p) -> Proj {
        const QVector3D v = p - camPos;
        const double zc = double(QVector3D::dotProduct(v, forward));
        const double xc = double(QVector3D::dotProduct(v, right));
        const double yc = double(QVector3D::dotProduct(v, up));
        return Proj{ focal0 * xc / std::max(1e-9, zc), -focal0 * yc / std::max(1e-9, zc), zc };
    };
    double minx = 1e300, maxx = -1e300, miny = 1e300, maxy = -1e300;
    for (const RTri &t : t3) {
        const QVector3D *ps[3] = { &t.a, &t.b, &t.c };
        for (const QVector3D *p : ps) {
            const Proj pr = project(*p);
            minx = std::min(minx, pr.rx);
            maxx = std::max(maxx, pr.rx);
            miny = std::min(miny, pr.ry);
            maxy = std::max(maxy, pr.ry);
        }
    }
    const double bw = std::max(1e-9, maxx - minx);
    const double bh = std::max(1e-9, maxy - miny);
    const double fit = std::min(0.92 * W / bw, 0.80 * H / bh);
    const double rawCx = 0.5 * (minx + maxx);
    const double rawCy = 0.5 * (miny + maxy);

    const int SS = 2;
    const int SW = W * SS, SH = H * SS;
    QImage img(SW, SH, QImage::Format_RGB32);
    QVector<float> zbuf(size_t(SW) * size_t(SH), std::numeric_limits<float>::infinity());
    // Background gradient.
    for (int y = 0; y < SH; ++y) {
        const double t = double(y) / double(SH - 1);
        const int r = int(std::lround(19.0 + (7.0 - 19.0) * t));
        const int g = int(std::lround(25.0 + (10.0 - 25.0) * t));
        const int b = int(std::lround(38.0 + (17.0 - 38.0) * t));
        QRgb *line = reinterpret_cast<QRgb *>(img.scanLine(y));
        for (int x = 0; x < SW; ++x)
            line[x] = qRgb(r, g, b);
    }
    const QVector3D light = QVector3D(-0.35f, -0.55f, 0.76f).normalized();

    for (const RTri &t : t3) {
        const Proj pa = project(t.a), pb = project(t.b), pc = project(t.c);
        if (!(pa.z > 1e-6) || !(pb.z > 1e-6) || !(pc.z > 1e-6))
            continue;
        const double X0 = (0.5 * W + fit * (pa.rx - rawCx)) * SS;
        const double Y0 = (0.53 * H + fit * (pa.ry - rawCy)) * SS;
        const double X1 = (0.5 * W + fit * (pb.rx - rawCx)) * SS;
        const double Y1 = (0.53 * H + fit * (pb.ry - rawCy)) * SS;
        const double X2 = (0.5 * W + fit * (pc.rx - rawCx)) * SS;
        const double Y2 = (0.53 * H + fit * (pc.ry - rawCy)) * SS;
        const double area = (X1 - X0) * (Y2 - Y0) - (X2 - X0) * (Y1 - Y0);
        if (std::fabs(area) < 1e-9)
            continue;
        // Flat shading (two-sided).
        QVector3D n = QVector3D::crossProduct(t.b - t.a, t.c - t.a);
        if (n.lengthSquared() <= 0.0f)
            continue;
        n.normalize();
        const double lambert = std::fabs(double(QVector3D::dotProduct(n, light)));
        const double shade = std::max(0.30, std::min(1.12, 0.36 + 0.74 * lambert));
        const int cr = std::max(0, std::min(255, int(std::lround(t.base.r * shade))));
        const int cg = std::max(0, std::min(255, int(std::lround(t.base.g * shade))));
        const int cb = std::max(0, std::min(255, int(std::lround(t.base.b * shade))));
        const QRgb col = qRgb(cr, cg, cb);
        const double invArea = 1.0 / area;
        const double iz0 = 1.0 / pa.z, iz1 = 1.0 / pb.z, iz2 = 1.0 / pc.z;
        int xmin = std::max(0, int(std::floor(std::min({ X0, X1, X2 }))));
        int xmax = std::min(SW - 1, int(std::ceil(std::max({ X0, X1, X2 }))));
        int ymin = std::max(0, int(std::floor(std::min({ Y0, Y1, Y2 }))));
        int ymax = std::min(SH - 1, int(std::ceil(std::max({ Y0, Y1, Y2 }))));
        for (int y = ymin; y <= ymax; ++y) {
            QRgb *line = reinterpret_cast<QRgb *>(img.scanLine(y));
            float *zline = zbuf.data() + size_t(y) * size_t(SW);
            const double fy = double(y) + 0.5;
            for (int x = xmin; x <= xmax; ++x) {
                const double fx = double(x) + 0.5;
                const double w0 = ((X1 - fx) * (Y2 - fy) - (X2 - fx) * (Y1 - fy)) * invArea;
                const double w1 = ((X2 - fx) * (Y0 - fy) - (X0 - fx) * (Y2 - fy)) * invArea;
                const double w2 = 1.0 - w0 - w1;
                if (w0 < -1e-6 || w1 < -1e-6 || w2 < -1e-6)
                    continue;
                const double invz = w0 * iz0 + w1 * iz1 + w2 * iz2;
                if (!(invz > 0.0))
                    continue;
                const double depth = 1.0 / invz;
                if (depth < double(zline[x])) {
                    zline[x] = float(depth);
                    line[x] = col;
                }
            }
        }
    }

    QImage finalImg = img.scaled(W, H, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    QPainter p(&finalImg);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::TextAntialiasing, true);
    // Soft vignette bar at the top for the title.
    QLinearGradient topGrad(0, 0, 0, 92);
    topGrad.setColorAt(0.0, QColor(6, 9, 15, 205));
    topGrad.setColorAt(1.0, QColor(6, 9, 15, 0));
    p.fillRect(QRect(0, 0, W, 92), topGrad);
    QFont f = p.font();
    if (!previewFontFamily().isEmpty())
        f.setFamily(previewFontFamily());
    f.setPixelSize(20);
    f.setBold(true);
    p.setFont(f);
    p.setPen(QColor(242, 246, 252));
    p.drawText(QRect(28, 18, W - 56, 28), Qt::AlignLeft | Qt::AlignVCenter, title);
    f.setPixelSize(11);
    f.setBold(false);
    p.setFont(f);
    p.setPen(QColor(172, 186, 206));
    p.drawText(QRect(28, 50, W - 56, 20), Qt::AlignLeft | Qt::AlignVCenter, subtitle);
    // Legend chips along the bottom.
    int lx = 28;
    const int ly = H - 36;
    for (const auto &entry : legend) {
        p.setPen(Qt::NoPen);
        p.setBrush(entry.second);
        p.drawRoundedRect(QRectF(lx, ly + 2, 14, 10), 2.5, 2.5);
        p.setPen(QColor(206, 216, 230));
        f.setPixelSize(11);
        p.setFont(f);
        const int tw = p.fontMetrics().horizontalAdvance(entry.first);
        p.drawText(QRect(lx + 20, ly - 2, tw + 4, 18), Qt::AlignLeft | Qt::AlignVCenter, entry.first);
        lx += 20 + tw + 22;
    }
    f.setPixelSize(10);
    p.setFont(f);
    p.setPen(QColor(120, 135, 155));
    p.drawText(QRect(0, H - 28, W - 24, 18), Qt::AlignRight | Qt::AlignVCenter,
               QStringLiteral("OpenFOAM Workbench · field_display_check · software z-buffer (2x SSAA)"));
    p.end();
    const bool saved = finalImg.save(path, "PNG");
    out() << (saved ? "  preview " : "  preview FAILED ") << path << "  (" << tris.size() << " triangles)\n";
    out().flush();
    return saved;
}

QString imageDirPath(const QString &dir)
{
    QDir().mkpath(dir);
    return dir;
}

// Preview 1: five wavy iso-surfaces on a 30x26x22 grid.
bool makeIsoPreview(const QString &dir)
{
    const GridSpec gs{ 30, 26, 22, 1.0, 1.0, 1.0, 0.0, 0.0, 0.0 };
    const OFMeshData mesh = makeGrid(gs);
    const FieldFn f = [](const QVector3D &p) {
        return double(p.z())
               + 0.16 * std::sin(2.4 * kPi * double(p.x())) * std::cos(2.4 * kPi * double(p.y()));
    };
    const QVector<float> vv = vertexValuesAt(mesh, f);
    const QVector<double> cv = cellValuesAtCenters(mesh, f);
    const QVector<double> levels = { 0.10, 0.30, 0.50, 0.70, 0.90 };
    const QVector<OFIsoSurface> surfs = ofIsoSurfaces(mesh, vv, cv, levels);
    QVector<RTri> tris;
    appendIsoTris(tris, surfs, levels.first(), levels.last());
    QVector<QPair<QString, QColor>> legend;
    for (int i = 0; i < levels.size(); ++i) {
        const double t = double(i) / double(levels.size() - 1);
        legend.append(qMakePair(QString("iso %1").arg(levels.at(i), 0, 'f', 2), toQColor(contourColor(t))));
    }
    int triCount = 0;
    for (const OFIsoSurface &s : surfs)
        triCount += s.triangles.size();
    out() << "  preview data: 30x26x22 synthetic grid, 5 iso levels, " << triCount << " iso triangles\n";
    return renderScene(imageDirPath(dir) + "/iso_surface_preview.png", tris,
                       "Contour · iso-surfaces by marching tetrahedra",
                       "30×26×22 hex grid · f = z + 0.16 sin(2.4πx) cos(2.4πy) · 5 iso levels · flat shaded",
                       legend, -58.0, 27.0, 1.0, QVector3D(0.5f, 0.5f, 0.5f));
}

// Preview 2: damBreak contours + vectors (real mesh when available, otherwise
// the synthetic 2,268-cell layer).
bool makeDamBreakPreview(const QString &dir, const RealCaseData &real)
{
    OFMeshData mesh;
    QVector<double> alphaCell;
    QVector<float> alphaPoint;
    QVector<QVector3D> vectors;
    QVector<double> levels = { 0.1, 0.3, 0.5, 0.7, 0.9 };
    double zScale = 5.0;
    double lengthScale = 1.5;
    QString title;
    QString subtitle;
    if (real.meshOk && real.alphaOk && real.velocityOk) {
        mesh = real.mesh;
        alphaCell = real.alphaCell;
        alphaPoint = real.alphaPoint;
        vectors = real.velocity;
        title = QStringLiteral("Contour + Vectors · real examples/damBreak at t = 0.3 (2,268 cells)");
        subtitle = QStringLiteral("alpha.water iso 0.10 … 0.90 · U glyphs: target 400, lengthScale 1.5, 24 tris/arrow · z ×5 for visibility");
    } else {
        const GridSpec gs{ 63, 36, 1, 0.584, 0.584, 0.0146, 0.0, 0.0, 0.0 };
        mesh = makeGrid(gs);
        const FieldFn alphaFn = [](const QVector3D &p) {
            return 0.5 + 0.5 * std::tanh((0.28 - double(p.x()) + 0.06 * std::sin(2.0 * kPi * double(p.y()) / 0.584)) / 0.07);
        };
        alphaPoint = vertexValuesAt(mesh, alphaFn);
        alphaCell = cellValuesAtCenters(mesh, alphaFn);
        const QVector<QVector3D> centers = ofCellCenters(mesh);
        vectors.resize(centers.size());
        for (int c = 0; c < centers.size(); ++c)
            vectors[c] = QVector3D(4.0f * (0.292f - centers[c].y()), 4.0f * (centers[c].x() - 0.292f), 0.0f);
        title = QStringLiteral("Contour + Vectors · synthetic damBreak-like layer (63×36×1 = 2,268 cells)");
        subtitle = QStringLiteral("smooth alpha iso 0.10 … 0.90 · in-plane vortex glyphs: target 400, lengthScale 1.5 · z ×5 for visibility");
        zScale = 5.0;
        lengthScale = 1.5;
    }
    QVector<OFIsoSurface> surfs = ofIsoSurfaces(mesh, alphaPoint, alphaCell, levels);
    const double maxMag = maxMagnitudeOf(vectors, mesh.cellCount);
    const OFGlyphMesh glyphs = ofVectorGlyphs(mesh, vectors, 400, lengthScale);
    QVector<RTri> tris;
    appendIsoTris(tris, surfs, levels.first(), levels.last());
    appendGlyphTris(tris, glyphs, maxMag);
    QVector<QPair<QString, QColor>> legend;
    for (int i = 0; i < levels.size(); ++i) {
        const double t = double(i) / double(levels.size() - 1);
        legend.append(qMakePair(QString("alpha %1").arg(levels.at(i), 0, 'f', 1), toQColor(contourColor(t))));
    }
    legend.append(qMakePair(QStringLiteral("|U| low"), toQColor(arrowColor(0.0))));
    legend.append(qMakePair(QStringLiteral("|U| high"), toQColor(arrowColor(1.0))));
    const QVector3D pivot((mesh.bounds[0] + mesh.bounds[1]) * 0.5f, (mesh.bounds[2] + mesh.bounds[3]) * 0.5f,
                          (mesh.bounds[4] + mesh.bounds[5]) * 0.5f);
    out() << "  preview data: " << (real.meshOk && real.alphaOk && real.velocityOk ? "REAL damBreak" : "synthetic layer")
          << ", alpha levels " << levels.size() << ", arrows " << glyphs.arrows.size() << ", glyph triangles "
          << glyphs.triangles.size() << "\n";
    return renderScene(imageDirPath(dir) + "/contour_glyphs_preview.png", tris, title, subtitle, legend, -64.0, 40.0,
                       zScale, pivot);
}

// Preview 3: 3D arrow field on a 10x10x10 grid.
bool makeGlyph3dPreview(const QString &dir)
{
    const OFMeshData mesh = makeGrid(GridSpec{ 10, 10, 10, 1.0, 1.0, 1.0, 0.0, 0.0, 0.0 });
    const QVector<QVector3D> centers = ofCellCenters(mesh);
    QVector<QVector3D> vectors(centers.size());
    for (int c = 0; c < centers.size(); ++c) {
        const float x = centers.at(c).x(), y = centers.at(c).y(), z = centers.at(c).z();
        vectors[c] = QVector3D(-(y - 0.5f) + 0.12f * std::sin(2.0f * float(kPi) * z),
                               (x - 0.5f),
                               0.28f * std::sin(2.0f * float(kPi) * x) * std::cos(2.0f * float(kPi) * y));
    }
    const double maxMag = maxMagnitudeOf(vectors, 1000);
    const OFGlyphMesh glyphs = ofVectorGlyphs(mesh, vectors, 180, 1.15);
    QVector<RTri> tris;
    appendGlyphTris(tris, glyphs, maxMag);
    QVector<QPair<QString, QColor>> legend;
    legend.append(qMakePair(QStringLiteral("|v| low"), toQColor(arrowColor(0.0))));
    legend.append(qMakePair(QStringLiteral("|v| high"), toQColor(arrowColor(1.0))));
    out() << "  preview data: 10x10x10 grid, target 180 arrows -> " << glyphs.arrows.size() << " arrows, "
          << glyphs.triangles.size() << " glyph triangles\n";
    return renderScene(imageDirPath(dir) + "/glyphs_3d_preview.png", tris,
                       "Vectors · glyph arrows (3-sided prism shaft + 8-segment cone)",
                       "10×10×10 grid · 180 arrows selected by spatial binning · 24 triangles per arrow · lengthScale 1.15 · flat shaded",
                       legend, -56.0, 26.0, 1.0, QVector3D(0.5f, 0.5f, 0.5f));
}

} // namespace preview

} // namespace

// ─────────────────────────────────────────────────────────────────────────────
// main
// ─────────────────────────────────────────────────────────────────────────────
int main(int argc, char *argv[])
{
    // Offscreen only: no window is ever created.  The default platform for this
    // console self-test is "offscreen"; an explicit QT_QPA_PLATFORM wins.
    if (qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM"))
        qputenv("QT_QPA_PLATFORM", QByteArrayLiteral("offscreen"));
    // Point Qt's basic (offscreen) font database at the system fonts so the
    // preview labels render without the "Cannot find font directory" warning.
    if (qEnvironmentVariableIsEmpty("QT_QPA_FONTDIR") && QFileInfo::exists(QStringLiteral("C:/Windows/Fonts")))
        qputenv("QT_QPA_FONTDIR", QByteArrayLiteral("C:/Windows/Fonts"));
    g_previousHandler = qInstallMessageHandler(quietFontNoise);
    QGuiApplication app(argc, argv);

    out().setRealNumberPrecision(10);
    out() << "OpenFOAM Workbench — field_display_check (Contour + Vectors geometry self-test)\n";
    out() << "Built " << __DATE__ << " " << __TIME__ << " · run " << QDateTime::currentDateTime().toString(Qt::ISODate)
          << " · Qt " << qVersion() << "\n";
#ifdef QT_NO_DEBUG
    out() << "Configuration: release (-O2, QT_NO_DEBUG)\n";
#else
    out() << "Configuration: DEBUG build (use `make -f Makefile.Release` for the measured -O2 run)\n";
#endif

    QString casePath = QStringLiteral(OFWB_GEOM_SOURCE_DIR) + QStringLiteral("/examples/damBreak");
    QString imageDir = QStringLiteral(OFWB_GEOM_IMAGE_DIR);
    bool runReal = true;
    bool runPreview = true;
    for (int i = 1; i < argc; ++i) {
        const QString a = QString::fromLocal8Bit(argv[i]);
        if (a == QLatin1String("--selftest")) {
            // default behaviour
        } else if (a == QLatin1String("--no-real")) {
            runReal = false;
        } else if (a == QLatin1String("--no-preview")) {
            runPreview = false;
        } else if (a == QLatin1String("--case") && i + 1 < argc) {
            casePath = QString::fromLocal8Bit(argv[++i]);
        } else if (a == QLatin1String("--out") && i + 1 < argc) {
            imageDir = QString::fromLocal8Bit(argv[++i]);
        } else {
            out() << "Unknown argument: " << a
                  << "\nUsage: field_display_check [--selftest] [--case DIR] [--out DIR] [--no-real] [--no-preview]\n";
            return 2;
        }
    }
    out() << "Case for optional real-mesh check: " << QDir::toNativeSeparators(casePath) << "\n";
    out() << "Preview output directory: " << QDir::toNativeSeparators(imageDir) << "\n";

    testCellCentersAndScaling();
    testIsoLinear();
    testIsoRobustness();
    testIsoThinLayer();
    testGlyphSelection();
    testGlyphGeometry();
    testGlyph2D();
    const PerfResult perf = testSyntheticPerformance();

    RealCaseData real;
    if (runReal)
        real = testRealDamBreak(casePath);
    else
        skipNote("real damBreak benchmark disabled with --no-real");
    Q_UNUSED(perf);

    if (runPreview) {
        section("7. Preview images (QImage + software z-buffer, saved to disk)");
        const bool p1 = preview::makeIsoPreview(imageDir);
        const bool p2 = preview::makeDamBreakPreview(imageDir, real);
        const bool p3 = preview::makeGlyph3dPreview(imageDir);
        check(p1, "preview PNG written: iso_surface_preview.png");
        check(p2, "preview PNG written: contour_glyphs_preview.png");
        check(p3, "preview PNG written: glyphs_3d_preview.png");
    } else {
        skipNote("preview images disabled with --no-preview");
    }

    // ── Summary ─────────────────────────────────────────────────────────────
    out() << "\n================ SUMMARY ================\n";
    out() << "Checks: " << g_total << " total, " << (g_total - g_failed) << " passed, " << g_failed << " failed";
    if (g_skipped > 0)
        out() << ", " << g_skipped << " skipped";
    out() << "\n";
    out() << "Synthetic benchmark (2,268 cells, 4 iso + 400 arrows): iso " << fmt(perf.isoMs, 6) << " ms + glyphs "
          << fmt(perf.glyphMs, 6) << " ms = " << fmt(perf.isoMs + perf.glyphMs, 6) << " ms\n";
    if (real.meshOk) {
        out() << "Real damBreak benchmark (2,268 cells): readMesh " << fmt(real.meshMs, 6) << " ms";
        if (real.alphaOk)
            out() << ", 5 iso levels " << fmt(real.isoMs, 6) << " ms (" << real.isoTriangles << " tris)";
        if (real.velocityOk)
            out() << ", glyphs " << fmt(real.glyphMs, 6) << " ms (" << real.arrows << " arrows, "
                  << real.glyphTriangles << " tris)";
        out() << "\n";
    } else {
        out() << "Real damBreak benchmark: skipped\n";
    }
    if (g_failed > 0) {
        out() << "\nFailed checks:\n";
        for (const QString &f : g_failures)
            out() << "  - " << f << "\n";
        out() << "\nRESULT: FAIL\n";
    } else {
        out() << "\nRESULT: PASS\n";
    }
    out().flush();
    return g_failed == 0 ? 0 : 1;
}
