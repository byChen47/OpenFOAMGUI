#include "ofsurfaceraster.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

// The opaque inner loop has an SSE2 fast path (4 pixels at a time) on x86.
// Every other path - and the 0..3 pixel tail of each span - is scalar, so the
// code stays portable and alpha blending/alpha=0 keep the exact scalar rules.
#if defined(__SSE2__) || defined(_M_X64) || (defined(_M_IX86_FP) && _M_IX86_FP >= 2)
#  define OFSR_HAVE_SSE2 1
#  include <emmintrin.h>
#else
#  define OFSR_HAVE_SSE2 0
#endif

// Notes on the rasterization core
// -------------------------------
// After validation the vertices v0, v1, v2 are ordered so that
//
//     area2 = (v1 - v0) x (v2 - v0) > 0
//
// using the plain 2D cross product on raw (y-down) pixel coordinates.  Three
// edge functions are defined, each opposite one vertex:
//
//     e0: v1 -> v2   (weight of v0)
//     e1: v2 -> v0   (weight of v1)
//     e2: v0 -> v1   (weight of v2)
//     e_i(p) = (edge.x) * (p.y - origin.y) - (edge.y) * (p.x - origin.x)
//
// For this ordering e_i(p) >= 0 at every point of the triangle and barycentric
// weights are w_i = e_i / area2.  A pixel centre is covered when all e_i > 0,
// or e_i == 0 on an edge that is a "top" or "left" edge: dy < 0, or
// dy == 0 && dx < 0 (direction of the directed edge).  Opposite traversals of
// a shared edge cannot both satisfy that test, so a boundary pixel centre
// belongs to exactly one triangle.
//
// Each scanline:
//   1. The bounding-box x-range is narrowed to a conservative span using the
//      roots of the edge functions.  floor(t) for a lower bound and ceil(t)
//      for an upper bound can only be one pixel too generous, never too
//      tight (root rounding is absorbed by the exact trim in step 2).
//   2. The span is trimmed at both ends with the exact top-left rule above.
//      Since every edge function is linear in x, each edge admits a half-line
//      of x values and their intersection - the covered pixel centres - is a
//      contiguous run.  Once both ends are verified, every pixel in between
//      is covered, so the inner loop needs no edge tests at all.
//   3. Attributes are interpolated relative to v0:
//          attr(p) = attr0 + (attr1 - attr0) * w1 + (attr2 - attr0) * w2
//      which is affine in x.  They are evaluated at the first covered pixel
//      and advanced by a constant per pixel (4 adds per pixel, 1 for alpha=0).
//   4. Depth is compared as float against the float z-buffer with a strict
//      '>' so equal depths keep the first colour.
//
// The layout of the code deliberately favours the opaque path: the four
// per-pixel attribute increments are independent of the depth test and the
// colour conversion only runs for pixels that actually pass it.

namespace {

constexpr int kMaxDimension = 16384;
constexpr qint64 kMaxOutputPixels = 32LL * 1024 * 1024;    // 32 Mi pixels output
constexpr qint64 kMaxInternalSamples = 64LL * 1024 * 1024; // 64 Mi samples internal
// Twice the triangle area, in internal pixels^2, at or below which a triangle
// is treated as degenerate.  Far below one sample's footprint.
constexpr double kMinArea2 = 1e-12;

inline bool finiteVertex(const OFRasterVertex &v)
{
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z)
        && std::isfinite(v.r) && std::isfinite(v.g) && std::isfinite(v.b);
}

inline float sanitizeAlpha(float alpha)
{
    if (std::isnan(alpha) || alpha <= 0.0f)
        return 0.0f;
    if (alpha >= 1.0f)
        return 1.0f;
    return alpha;
}

// Clamp to 0..255 and round to nearest.
inline int toByte(double v)
{
    if (!(v > 0.0))
        return 0;
    if (v >= 255.0)
        return 255;
    return static_cast<int>(v + 0.5);
}

// Top-left rule for one pixel centre: inside, or exactly on a top/left edge.
inline bool covered(double e0, double e1, double e2, bool tl0, bool tl1, bool tl2)
{
    return (e0 > 0.0 || (e0 == 0.0 && tl0))
        && (e1 > 0.0 || (e1 == 0.0 && tl1))
        && (e2 > 0.0 || (e2 == 0.0 && tl2));
}

struct RVtx
{
    double x, y, z, r, g, b;
};

inline RVtx loadVertex(const OFRasterVertex &v, int ss)
{
    RVtx o;
    o.x = static_cast<double>(v.x) * ss;
    o.y = static_cast<double>(v.y) * ss;
    o.z = static_cast<double>(v.z);
    // Colours are clamped once on input; interpolation of convex weights then
    // keeps them inside 0..255.
    o.r = std::min(255.0, std::max(0.0, static_cast<double>(v.r)));
    o.g = std::min(255.0, std::max(0.0, static_cast<double>(v.g)));
    o.b = std::min(255.0, std::max(0.0, static_cast<double>(v.b)));
    return o;
}

// Exact 2x2 box filter on premultiplied ARGB32 samples.  Averaging the
// premultiplied channels is the correct linear filter for coverage/alpha;
// the result is rounded to nearest.
QImage downscale2x(const QImage &src, int outW, int outH)
{
    QImage out(outW, outH, QImage::Format_ARGB32_Premultiplied);
    if (out.isNull())
        return out;
    for (int y = 0; y < outH; ++y) {
        const QRgb *s0 = reinterpret_cast<const QRgb *>(src.constScanLine(2 * y));
        const QRgb *s1 = reinterpret_cast<const QRgb *>(src.constScanLine(2 * y + 1));
        QRgb *d = reinterpret_cast<QRgb *>(out.scanLine(y));
        for (int x = 0; x < outW; ++x) {
            const QRgb p00 = s0[2 * x];
            const QRgb p01 = s0[2 * x + 1];
            const QRgb p10 = s1[2 * x];
            const QRgb p11 = s1[2 * x + 1];
            const unsigned a = ((p00 >> 24) + (p01 >> 24) + (p10 >> 24) + (p11 >> 24) + 2u) >> 2;
            const unsigned r = (((p00 >> 16) & 0xFFu) + ((p01 >> 16) & 0xFFu)
                                + ((p10 >> 16) & 0xFFu) + ((p11 >> 16) & 0xFFu) + 2u) >> 2;
            const unsigned g = (((p00 >> 8) & 0xFFu) + ((p01 >> 8) & 0xFFu)
                                + ((p10 >> 8) & 0xFFu) + ((p11 >> 8) & 0xFFu) + 2u) >> 2;
            const unsigned b = ((p00 & 0xFFu) + (p01 & 0xFFu) + (p10 & 0xFFu) + (p11 & 0xFFu) + 2u) >> 2;
            d[x] = static_cast<QRgb>((a << 24) | (r << 16) | (g << 8) | b);
        }
    }
    return out;
}

} // namespace

OFSurfaceRaster::OFSurfaceRaster(int width, int height, int supersample)
{
    int w = std::min(kMaxDimension, std::max(1, width));
    int h = std::min(kMaxDimension, std::max(1, height));
    const qint64 requested = static_cast<qint64>(w) * h;
    if (requested > kMaxOutputPixels) {
        // Keep the aspect ratio and stay inside the memory budget.
        const double s = std::sqrt(static_cast<double>(kMaxOutputPixels) / static_cast<double>(requested));
        w = std::max(1, static_cast<int>(std::floor(w * s)));
        h = std::max(1, static_cast<int>(std::floor(h * s)));
    }
    m_width = w;
    m_height = h;
    m_ss = supersample >= 2 ? 2 : 1;
    if (static_cast<qint64>(w) * h * m_ss * m_ss > kMaxInternalSamples)
        m_ss = 1;
    m_sw = w * m_ss;
    m_sh = h * m_ss;

    m_color = QImage(m_sw, m_sh, QImage::Format_ARGB32_Premultiplied);
    if (m_color.isNull()) {
        // Allocation failure: fall back to a 1x1 transparent image so that all
        // calls stay safe and consistent.
        m_width = m_height = m_sw = m_sh = 1;
        m_ss = 1;
        m_color = QImage(1, 1, QImage::Format_ARGB32_Premultiplied);
    }
    m_color.fill(0);
    m_depth.resize(static_cast<qsizetype>(m_sw) * m_sh);
    std::fill(m_depth.begin(), m_depth.end(), -std::numeric_limits<float>::infinity());
    m_cache = QImage();
    m_cacheValid = false;
    m_triangleCount = 0;
    m_hasContent = false;
}

void OFSurfaceRaster::clear()
{
    m_color.fill(0);
    std::fill(m_depth.begin(), m_depth.end(), -std::numeric_limits<float>::infinity());
    m_triangleCount = 0;
    m_hasContent = false;
    m_cache = QImage();
    m_cacheValid = false;
}

bool OFSurfaceRaster::isEmpty() const
{
    return !m_hasContent;
}

int OFSurfaceRaster::triangleCount() const
{
    return m_triangleCount;
}

int OFSurfaceRaster::outputWidth() const
{
    return m_width;
}

int OFSurfaceRaster::outputHeight() const
{
    return m_height;
}

QImage OFSurfaceRaster::image() const
{
    if (!m_cacheValid) {
        if (m_ss == 1)
            m_cache = m_color;
        else
            m_cache = downscale2x(m_color, m_width, m_height);
        m_cacheValid = true;
    }
    return m_cache;
}

void OFSurfaceRaster::addTriangle(const OFRasterVertex &a, const OFRasterVertex &b,
                                  const OFRasterVertex &c, float alpha)
{
    if (!finiteVertex(a) || !finiteVertex(b) || !finiteVertex(c))
        return;
    if (m_color.isNull() || m_depth.size() != static_cast<qsizetype>(m_sw) * m_sh)
        return;
    const float alphaF = sanitizeAlpha(alpha);

    RVtx v[3] = { loadVertex(a, m_ss), loadVertex(b, m_ss), loadVertex(c, m_ss) };

    double area2 = (v[1].x - v[0].x) * (v[2].y - v[0].y)
                 - (v[1].y - v[0].y) * (v[2].x - v[0].x);
    if (!(std::fabs(area2) > kMinArea2))
        return;
    if (area2 < 0.0) {
        std::swap(v[1], v[2]);
        area2 = -area2;
    }
    const double invArea = 1.0 / area2;
    if (!std::isfinite(invArea))
        return;

    // --- Bounding box in pixel-index space; visible centres are index + 0.5.
    const double minX = std::min(v[0].x, std::min(v[1].x, v[2].x));
    const double maxX = std::max(v[0].x, std::max(v[1].x, v[2].x));
    const double minY = std::min(v[0].y, std::min(v[1].y, v[2].y));
    const double maxY = std::max(v[0].y, std::max(v[1].y, v[2].y));
    const double swd = static_cast<double>(m_sw - 1);
    const double shd = static_cast<double>(m_sh - 1);
    const double bx0 = std::ceil(minX - 0.5);
    const double bx1 = std::floor(maxX - 0.5);
    const double by0 = std::ceil(minY - 0.5);
    const double by1 = std::floor(maxY - 0.5);
    // Fully outside (or no pixel centre inside the bounding box): ignore.
    if (!(bx1 >= 0.0) || !(bx0 <= swd) || !(by1 >= 0.0) || !(by0 <= shd))
        return;
    const int xmin = static_cast<int>(bx0 < 0.0 ? 0.0 : bx0);
    const int xmax = static_cast<int>(bx1 > swd ? swd : bx1);
    const int ymin = static_cast<int>(by0 < 0.0 ? 0.0 : by0);
    const int ymax = static_cast<int>(by1 > shd ? shd : by1);
    if (xmin > xmax || ymin > ymax)
        return;

    m_triangleCount += 1;
    // Drop the cached final image before touching m_color; this also releases
    // our reference so the colour buffer is not detached for its own cache.
    if (m_cacheValid) {
        m_cacheValid = false;
        m_cache = QImage();
    }

    // --- Edge functions (see the comment at the top of the file).
    //     e_i(p) = edx_i * (p.y - uy_i) - edy_i * (p.x - ux_i)
    const double ux[3] = { v[1].x, v[2].x, v[0].x };
    const double uy[3] = { v[1].y, v[2].y, v[0].y };
    const double edx[3] = { v[2].x - v[1].x, v[0].x - v[2].x, v[1].x - v[0].x };
    const double edy[3] = { v[2].y - v[1].y, v[0].y - v[2].y, v[1].y - v[0].y };
    const double edx0 = edx[0], edy0 = edy[0];
    const double edx1 = edx[1], edy1 = edy[1];
    const double edx2 = edx[2], edy2 = edy[2];
    const double de0x = -edy0; // d e_i / d x
    const double de1x = -edy1;
    const double de2x = -edy2;
    // Reciprocals for the scanline root computation (0 marks a constant edge).
    const double invDe0 = (de0x != 0.0) ? 1.0 / de0x : 0.0;
    const double invDe1 = (de1x != 0.0) ? 1.0 / de1x : 0.0;
    const double invDe2 = (de2x != 0.0) ? 1.0 / de2x : 0.0;
    const bool tl[3] = {
        (edy0 < 0.0) || (edy0 == 0.0 && edx0 < 0.0),
        (edy1 < 0.0) || (edy1 == 0.0 && edx1 < 0.0),
        (edy2 < 0.0) || (edy2 == 0.0 && edx2 < 0.0)
    };
    const bool tl0 = tl[0], tl1 = tl[1], tl2 = tl[2];

    // --- Affine attribute steps along a scanline.
    const double dz1 = v[1].z - v[0].z, dz2 = v[2].z - v[0].z;
    const double dr1 = v[1].r - v[0].r, dr2 = v[2].r - v[0].r;
    const double dg1 = v[1].g - v[0].g, dg2 = v[2].g - v[0].g;
    const double db1 = v[1].b - v[0].b, db2 = v[2].b - v[0].b;
    const double dzdx = (dz1 * de1x + dz2 * de2x) * invArea;
    const double drdx = (dr1 * de1x + dr2 * de2x) * invArea;
    const double dgdx = (dg1 * de1x + dg2 * de2x) * invArea;
    const double dbdx = (db1 * de1x + db2 * de2x) * invArea;

    const bool opaque = (alphaF >= 1.0f);
    const bool blend = !opaque && (alphaF > 0.0f);
    const double af = static_cast<double>(alphaF);
    const double iaf = 1.0 - af;
    const double srcAlphaByte = 255.0 * af;

    bool wrote = false;

    for (int y = ymin; y <= ymax; ++y) {
        const double cyp = static_cast<double>(y) + 0.5;
        const double cxp0 = static_cast<double>(xmin) + 0.5;

        // Edge values at the first bounding-box pixel centre.
        double e0 = edx0 * (cyp - uy[0]) - edy0 * (cxp0 - ux[0]);
        double e1 = edx1 * (cyp - uy[1]) - edy1 * (cxp0 - ux[1]);
        double e2 = edx2 * (cyp - uy[2]) - edy2 * (cxp0 - ux[2]);

        // --- 1. Conservative scanline span from the roots of the edge
        //        functions.  floor(t) / ceil(t) are already conservative
        //        bounds (the true first/last covered pixel can only be one
        //        pixel further in), and the exact trim below removes any
        //        spare pixel, so root rounding can never drop coverage.
        const double ev[3] = { e0, e1, e2 };
        const double dev[3] = { de0x, de1x, de2x };
        const double invDev[3] = { invDe0, invDe1, invDe2 };
        int lo = xmin;
        int hi = xmax;
        bool rowEmpty = false;
        for (int i = 0; i < 3; ++i) {
            const double de = dev[i];
            if (de == 0.0) {
                // Constant along the row.
                if (ev[i] < 0.0 || (ev[i] == 0.0 && !tl[i])) {
                    rowEmpty = true;
                    break;
                }
                continue;
            }
            const double root = cxp0 - ev[i] * invDev[i]; // pixel-centre x where e == 0
            if (!std::isfinite(root))
                continue; // extremely long edge: leave the range untouched
            const double t = root - 0.5; // boundary in pixel-index units
            if (de > 0.0) {
                // Covered pixels start at/after t.
                const double lower = std::floor(t);
                if (lower > static_cast<double>(hi)) {
                    rowEmpty = true;
                    break;
                }
                if (lower > static_cast<double>(lo))
                    lo = static_cast<int>(lower);
            } else {
                // Covered pixels end at/before t.
                const double upper = std::ceil(t);
                if (upper < static_cast<double>(lo)) {
                    rowEmpty = true;
                    break;
                }
                if (upper < static_cast<double>(hi))
                    hi = static_cast<int>(upper);
            }
        }
        if (rowEmpty || lo > hi)
            continue;

        // --- 2. Trim to the exact covered interval with the top-left rule.
        {
            if (lo != xmin) {
                // Re-evaluate at the first candidate (no span drift).
                const double cxl = static_cast<double>(lo) + 0.5;
                e0 = edx0 * (cyp - uy[0]) - edy0 * (cxl - ux[0]);
                e1 = edx1 * (cyp - uy[1]) - edy1 * (cxl - ux[1]);
                e2 = edx2 * (cyp - uy[2]) - edy2 * (cxl - ux[2]);
            }
            while (lo <= hi && !covered(e0, e1, e2, tl0, tl1, tl2)) {
                ++lo;
                e0 += de0x;
                e1 += de1x;
                e2 += de2x;
            }
            if (lo > hi)
                continue;
            const double cxh = static_cast<double>(hi) + 0.5;
            double be0 = edx0 * (cyp - uy[0]) - edy0 * (cxh - ux[0]);
            double be1 = edx1 * (cyp - uy[1]) - edy1 * (cxh - ux[1]);
            double be2 = edx2 * (cyp - uy[2]) - edy2 * (cxh - ux[2]);
            while (hi > lo && !covered(be0, be1, be2, tl0, tl1, tl2)) {
                --hi;
                be0 -= de0x;
                be1 -= de1x;
                be2 -= de2x;
            }
            // Now every pixel centre in [lo, hi] is covered: each edge admits
            // a half-line of x values, so their intersection is contiguous.
        }

        // --- 3. Attributes at the first covered pixel; constant step in x.
        const double w1 = e1 * invArea;
        const double w2 = e2 * invArea;
        double z = v[0].z + dz1 * w1 + dz2 * w2;
        double r = v[0].r + dr1 * w1 + dr2 * w2;
        double g = v[0].g + dg1 * w1 + dg2 * w2;
        double b = v[0].b + db1 * w1 + db2 * w2;

        QRgb *line = reinterpret_cast<QRgb *>(m_color.scanLine(y));
        float *dline = m_depth.data() + static_cast<qsizetype>(y) * m_sw;

        if (opaque) {
            int x = lo;
#if OFSR_HAVE_SSE2
            // Four pixels at a time.  The depth test is a per-lane compare
            // mask; when no lane passes, the whole block is skipped with one
            // well-predicted branch.  Depth is compared/interpolated as float
            // here (z-buffer precision); colours are clamped, rounded half-up
            // and packed exactly like toByte() does in the scalar tail.
            const int blocks = (hi - lo + 1) >> 2;
            if (blocks > 0) {
                const __m128 zero = _mm_setzero_ps();
                const __m128 half = _mm_set1_ps(0.5f);
                const __m128 maxv = _mm_set1_ps(255.5f);
                __m128 vz = _mm_set_ps(static_cast<float>(z + 3.0 * dzdx), static_cast<float>(z + 2.0 * dzdx),
                                       static_cast<float>(z + dzdx), static_cast<float>(z));
                __m128 vr = _mm_set_ps(static_cast<float>(r + 3.0 * drdx), static_cast<float>(r + 2.0 * drdx),
                                       static_cast<float>(r + drdx), static_cast<float>(r));
                __m128 vg = _mm_set_ps(static_cast<float>(g + 3.0 * dgdx), static_cast<float>(g + 2.0 * dgdx),
                                       static_cast<float>(g + dgdx), static_cast<float>(g));
                __m128 vb = _mm_set_ps(static_cast<float>(b + 3.0 * dbdx), static_cast<float>(b + 2.0 * dbdx),
                                       static_cast<float>(b + dbdx), static_cast<float>(b));
                const __m128 stz = _mm_set1_ps(static_cast<float>(4.0 * dzdx));
                const __m128 str = _mm_set1_ps(static_cast<float>(4.0 * drdx));
                const __m128 stg = _mm_set1_ps(static_cast<float>(4.0 * dgdx));
                const __m128 stb = _mm_set1_ps(static_cast<float>(4.0 * dbdx));
                const __m128i opaqueBits = _mm_set1_epi32(static_cast<int>(0xFF000000u));
                for (int blk = 0; blk < blocks; ++blk, x += 4) {
                    const __m128 zold = _mm_loadu_ps(dline + x);
                    const __m128 mask = _mm_cmpgt_ps(vz, zold);
                    if (_mm_movemask_ps(mask) != 0) {
                        const __m128i maski = _mm_castps_si128(mask);
                        // New depth for passing lanes, old depth otherwise.
                        _mm_storeu_ps(dline + x, _mm_or_ps(_mm_and_ps(mask, vz), _mm_andnot_ps(mask, zold)));
                        // Rounded and clamped bytes: trunc(clamp(c + 0.5, 0, 255.5)).
                        const __m128i ri = _mm_cvttps_epi32(_mm_min_ps(_mm_max_ps(_mm_add_ps(vr, half), zero), maxv));
                        const __m128i gi = _mm_cvttps_epi32(_mm_min_ps(_mm_max_ps(_mm_add_ps(vg, half), zero), maxv));
                        const __m128i bi = _mm_cvttps_epi32(_mm_min_ps(_mm_max_ps(_mm_add_ps(vb, half), zero), maxv));
                        const __m128i col = _mm_or_si128(opaqueBits,
                                              _mm_or_si128(_mm_slli_epi32(ri, 16),
                                              _mm_or_si128(_mm_slli_epi32(gi, 8), bi)));
                        const __m128i oldc = _mm_loadu_si128(reinterpret_cast<const __m128i *>(line + x));
                        _mm_storeu_si128(reinterpret_cast<__m128i *>(line + x),
                                         _mm_or_si128(_mm_and_si128(maski, col), _mm_andnot_si128(maski, oldc)));
                        wrote = true;
                    }
                    vz = _mm_add_ps(vz, stz);
                    vr = _mm_add_ps(vr, str);
                    vg = _mm_add_ps(vg, stg);
                    vb = _mm_add_ps(vb, stb);
                }
                const double adv = 4.0 * blocks;
                z += adv * dzdx;
                r += adv * drdx;
                g += adv * dgdx;
                b += adv * dbdx;
            }
#endif // OFSR_HAVE_SSE2
            // Scalar tail (also the only path on non-x86 targets).
            for (; x <= hi; ++x) {
                const float zf = static_cast<float>(z);
                if (zf > dline[x]) {
                    dline[x] = zf;
                    line[x] = 0xFF000000u
                            | (static_cast<QRgb>(toByte(r)) << 16)
                            | (static_cast<QRgb>(toByte(g)) << 8)
                            | static_cast<QRgb>(toByte(b));
                    wrote = true;
                }
                z += dzdx;
                r += drdx;
                g += dgdx;
                b += dbdx;
            }
        } else if (blend) {
            for (int x = lo; x <= hi; ++x) {
                const float zf = static_cast<float>(z);
                if (zf > dline[x]) {
                    dline[x] = zf;
                    // Source-over on premultiplied ARGB32:
                    //   out = src * alpha + dst * (1 - alpha)
                    // where the stored destination channels are already
                    // premultiplied.  r/g/b are straight 0..255.
                    const QRgb dst = line[x];
                    const double da = static_cast<double>((dst >> 24) & 0xFFu);
                    const double dr = static_cast<double>((dst >> 16) & 0xFFu);
                    const double dg = static_cast<double>((dst >> 8) & 0xFFu);
                    const double db = static_cast<double>(dst & 0xFFu);
                    const unsigned oa = static_cast<unsigned>(toByte(srcAlphaByte + da * iaf));
                    const unsigned orr = static_cast<unsigned>(toByte(r * af + dr * iaf));
                    const unsigned og = static_cast<unsigned>(toByte(g * af + dg * iaf));
                    const unsigned ob = static_cast<unsigned>(toByte(b * af + db * iaf));
                    line[x] = static_cast<QRgb>((oa << 24) | (orr << 16) | (og << 8) | ob);
                    wrote = true;
                }
                z += dzdx;
                r += drdx;
                g += dgdx;
                b += dbdx;
            }
        } else {
            // alpha == 0: no colour contribution, but depth is still claimed
            // when the depth test passes (specified behaviour for alpha < 1).
            for (int x = lo; x <= hi; ++x) {
                const float zf = static_cast<float>(z);
                if (zf > dline[x])
                    dline[x] = zf;
                z += dzdx;
            }
        }
    }

    if (wrote)
        m_hasContent = true;
}
