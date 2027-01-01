// surface_raster_check - self-test + visual evidence for OFSurfaceRaster.
//
// Build: qmake surface_raster_check.pro CONFIG+=release && mingw32-make -f Makefile.Release
// Run:   surface_raster_check.exe [--out DIR] [--quick]
//
// The console program needs QtGui only (QGuiApplication under the offscreen
// platform plugin); it never shows a window.  Exit code 0 = every check
// passed.  PNGs are written to the images/ directory next to this file (or
// to --out DIR); --quick skips the optional "large triangles" timing run.

#include "ofsurfaceraster.h"

#include <QDir>
#include <QElapsedTimer>
#include <QGuiApplication>
#include <QImage>
#include <QString>
#include <QStringList>
#include <QVector>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>
#include <vector>

#ifndef OFSR_TEST_IMAGE_DIR
#define OFSR_TEST_IMAGE_DIR ""
#endif

// ---------------------------------------------------------------------------
// Tiny check framework
// ---------------------------------------------------------------------------

static int g_checks = 0;
static int g_fails = 0;
static QString g_imgDir;
static bool g_quick = false;

static void checkImpl(bool ok, const QString &what, int line)
{
    ++g_checks;
    if (!ok) {
        ++g_fails;
        std::printf("  [FAIL] line %d: %s\n", line, qPrintable(what));
        std::fflush(stdout);
    }
}

#define CHECK(cond, what) checkImpl((cond), (what), __LINE__)

static void section(const char *name)
{
    std::printf("\n== %s ==\n", name);
    std::fflush(stdout);
}

// ---------------------------------------------------------------------------
// Pixel / image helpers (raw access to premultiplied ARGB32 scanlines)
// ---------------------------------------------------------------------------

struct Px
{
    int a = 0;
    int r = 0;
    int g = 0;
    int b = 0;
};

static Px rawPx(const QImage &img, int x, int y)
{
    const QRgb p = reinterpret_cast<const QRgb *>(img.constScanLine(y))[x];
    return Px{ int(p >> 24), int((p >> 16) & 0xFFu), int((p >> 8) & 0xFFu), int(p & 0xFFu) };
}

static QString pxText(const Px &p)
{
    return QString("a=%1 r=%2 g=%3 b=%4").arg(p.a).arg(p.r).arg(p.g).arg(p.b);
}

static bool pxIs(const Px &p, int a, int r, int g, int b, int tol)
{
    return std::abs(p.a - a) <= tol && std::abs(p.r - r) <= tol
        && std::abs(p.g - g) <= tol && std::abs(p.b - b) <= tol;
}

static bool expectPxImpl(const QImage &img, int x, int y, int a, int r, int g, int b,
                         const QString &what, int tol, int line)
{
    const Px p = rawPx(img, x, y);
    const bool ok = pxIs(p, a, r, g, b, tol);
    if (!ok) {
        std::printf("  [FAIL] line %d: %s @(%d,%d): got %s, expected a=%d r=%d g=%d b=%d (+-%d)\n",
                    line, qPrintable(what), x, y, qPrintable(pxText(p)), a, r, g, b, tol);
        std::fflush(stdout);
    }
    checkImpl(ok, what, line);
    return ok;
}

#define EXPECT_PX(img, x, y, a, r, g, b, what) expectPxImpl((img), (x), (y), (a), (r), (g), (b), (what), 1, __LINE__)
#define EXPECT_PXT(img, x, y, a, r, g, b, tol, what) expectPxImpl((img), (x), (y), (a), (r), (g), (b), (what), (tol), __LINE__)

static OFRasterVertex V(float x, float y, float z, float r, float g, float b)
{
    OFRasterVertex v;
    v.x = x;
    v.y = y;
    v.z = z;
    v.r = r;
    v.g = g;
    v.b = b;
    return v;
}

// Independent barycentric evaluation used to predict colours in the tests.
struct Rgbd
{
    double r = 0, g = 0, b = 0;
};

static Rgbd baryColor(double px, double py, const OFRasterVertex &a,
                      const OFRasterVertex &b, const OFRasterVertex &c)
{
    const double ax = a.x, ay = a.y, bx = b.x, by = b.y, cx = c.x, cy = c.y;
    const double den = (bx - ax) * (cy - ay) - (cx - ax) * (by - ay);
    const double w1 = ((px - ax) * (cy - ay) - (cx - ax) * (py - ay)) / den;
    const double w2 = ((bx - ax) * (py - ay) - (px - ax) * (by - ay)) / den;
    const double w0 = 1.0 - w1 - w2;
    Rgbd o;
    o.r = w0 * a.r + w1 * b.r + w2 * c.r;
    o.g = w0 * a.g + w1 * b.g + w2 * c.g;
    o.b = w0 * a.b + w1 * b.b + w2 * c.b;
    return o;
}

static bool nearRgb(const Rgbd &e, const Px &p, double tol)
{
    return std::fabs(e.r - p.r) <= tol && std::fabs(e.g - p.g) <= tol && std::fabs(e.b - p.b) <= tol;
}

// ---------------------------------------------------------------------------
// Preview composition (test-only; the rasterizer itself only writes QImage)
// ---------------------------------------------------------------------------

static QImage toPremul(const QImage &img)
{
    if (img.format() == QImage::Format_ARGB32_Premultiplied)
        return img;
    return img.convertToFormat(QImage::Format_ARGB32_Premultiplied);
}

// Composite a premultiplied ARGB image over a light transparency checkerboard.
static QImage onChecker(const QImage &srcIn, int cell = 14)
{
    const QImage src = toPremul(srcIn);
    QImage out(src.width(), src.height(), QImage::Format_RGB32);
    for (int y = 0; y < src.height(); ++y) {
        QRgb *d = reinterpret_cast<QRgb *>(out.scanLine(y));
        for (int x = 0; x < src.width(); ++x) {
            const Px s = rawPx(src, x, y);
            const bool dark = (((x / cell) + (y / cell)) & 1) != 0;
            const int br = dark ? 204 : 236;
            const int bg = dark ? 209 : 239;
            const int bb = dark ? 217 : 242;
            int r = s.r + (br * (255 - s.a) + 127) / 255;
            int g = s.g + (bg * (255 - s.a) + 127) / 255;
            int b = s.b + (bb * (255 - s.a) + 127) / 255;
            r = std::min(255, r);
            g = std::min(255, g);
            b = std::min(255, b);
            d[x] = qRgb(r, g, b);
        }
    }
    return out;
}

// Place opaque panels side by side on a neutral sheet.
static QImage makeSheet(const QVector<QImage> &panels, int gap = 12, int margin = 12)
{
    int totalW = 0;
    int maxH = 0;
    QVector<QImage> conv;
    conv.reserve(panels.size());
    for (const QImage &p : panels) {
        QImage q = (p.format() == QImage::Format_RGB32) ? p : p.convertToFormat(QImage::Format_RGB32);
        conv.append(q);
        totalW += q.width();
        maxH = std::max(maxH, q.height());
    }
    QImage out(totalW + gap * (conv.size() - 1) + 2 * margin, maxH + 2 * margin, QImage::Format_RGB32);
    out.fill(qRgb(248, 248, 250));
    int offX = margin;
    for (const QImage &p : conv) {
        for (int y = 0; y < p.height(); ++y) {
            std::memcpy(out.scanLine(margin + y) + offX * 4, p.constScanLine(y), size_t(p.width()) * 4);
        }
        offX += p.width() + gap;
    }
    return out;
}

static void savePng(const QImage &img, const QString &name)
{
    const QString path = QDir(g_imgDir).filePath(name);
    const bool ok = img.save(path, "PNG");
    if (ok) {
        std::printf("  saved %-28s %4dx%-4d\n", qPrintable(name), img.width(), img.height());
        std::fflush(stdout);
    }
    checkImpl(ok, QString("save %1").arg(name), __LINE__);
}

// ---------------------------------------------------------------------------
// Statistics helpers
// ---------------------------------------------------------------------------

struct AlphaStats
{
    int transparent = 0;
    int opaque = 0;
    int partial = 0;
    double coverage = 0.0; // sum of alpha/255 over all output pixels
    int hist[256] = { 0 };
};

static AlphaStats alphaStats(const QImage &img)
{
    AlphaStats s;
    for (int y = 0; y < img.height(); ++y) {
        const QRgb *p = reinterpret_cast<const QRgb *>(img.constScanLine(y));
        for (int x = 0; x < img.width(); ++x) {
            const int a = int(p[x] >> 24);
            s.hist[a] += 1;
            s.coverage += a / 255.0;
            if (a == 0)
                s.transparent += 1;
            else if (a == 255)
                s.opaque += 1;
            else
                s.partial += 1;
        }
    }
    return s;
}

static int distinctPartialAlphas(const AlphaStats &s)
{
    int n = 0;
    for (int a = 1; a < 255; ++a)
        if (s.hist[a] > 0)
            ++n;
    return n;
}

// Largest per-channel difference between horizontally adjacent opaque pixels.
static int maxHorizontalDiff(const QImage &img)
{
    int worst = 0;
    for (int y = 0; y < img.height(); ++y) {
        const QRgb *p = reinterpret_cast<const QRgb *>(img.constScanLine(y));
        for (int x = 0; x + 1 < img.width(); ++x) {
            if ((p[x] >> 24) != 255 || (p[x + 1] >> 24) != 255)
                continue;
            for (int sh = 0; sh <= 16; sh += 8) {
                const int c0 = int((p[x] >> sh) & 0xFFu);
                const int c1 = int((p[x + 1] >> sh) & 0xFFu);
                worst = std::max(worst, std::abs(c0 - c1));
            }
        }
    }
    return worst;
}

static bool allTransparent(const QImage &img)
{
    for (int y = 0; y < img.height(); ++y) {
        const QRgb *p = reinterpret_cast<const QRgb *>(img.constScanLine(y));
        for (int x = 0; x < img.width(); ++x)
            if ((p[x] >> 24) != 0)
                return false;
    }
    return true;
}

// Draw an axis-aligned opaque quad as two triangles sharing the diagonal.
static void addQuad(OFSurfaceRaster &r, float x0, float y0, float x1, float y1,
                    float z, float cr, float cg, float cb, float alpha = 1.0f)
{
    const OFRasterVertex a = V(x0, y0, z, cr, cg, cb);
    const OFRasterVertex b = V(x1, y0, z, cr, cg, cb);
    const OFRasterVertex c = V(x1, y1, z, cr, cg, cb);
    const OFRasterVertex d = V(x0, y1, z, cr, cg, cb);
    r.addTriangle(a, b, c, alpha);
    r.addTriangle(a, c, d, alpha);
}

// ---------------------------------------------------------------------------
// A. Gouraud gradient
// ---------------------------------------------------------------------------

static void testGradient()
{
    section("A1. Gouraud gradient - big RGB triangle, 1x");
    const int W = 600, H = 450;
    OFSurfaceRaster r(W, H, 1);
    CHECK(r.outputWidth() == W && r.outputHeight() == H, "raster reports 600x450");
    CHECK(r.isEmpty(), "isEmpty() true after construction");
    CHECK(r.triangleCount() == 0, "triangleCount() 0 after construction");
    {
        const QImage img = r.image();
        CHECK(img.size() == QSize(W, H), "image() size 600x450");
        CHECK(img.format() == QImage::Format_ARGB32_Premultiplied, "image() format ARGB32_Premultiplied");
        CHECK(allTransparent(img), "fresh image is fully transparent");
    }

    const OFRasterVertex a = V(40, 40, 0, 255, 0, 0);    // red, top-left
    const OFRasterVertex b = V(560, 40, 0, 0, 255, 0);   // green, top-right
    const OFRasterVertex c = V(300, 400, 0, 0, 0, 255);  // blue, bottom
    r.addTriangle(a, b, c);
    CHECK(r.triangleCount() == 1, "triangleCount() 1 after one triangle");
    CHECK(!r.isEmpty(), "isEmpty() false after drawing");

    const QImage img = r.image();
    EXPECT_PX(img, 0, 0, 0, 0, 0, 0, "top-left corner transparent");
    EXPECT_PX(img, W - 1, 0, 0, 0, 0, 0, "top-right corner transparent");
    EXPECT_PX(img, 0, H - 1, 0, 0, 0, 0, "bottom-left corner transparent");
    EXPECT_PX(img, W - 1, H - 1, 0, 0, 0, 0, "bottom-right corner transparent");
    EXPECT_PX(img, 100, 430, 0, 0, 0, 0, "inside bbox but outside triangle -> transparent");
    EXPECT_PX(img, 10, 220, 0, 0, 0, 0, "left of edge -> transparent");

    // Sample points inside: expected colour from an independent barycentric
    // evaluation at the pixel centre.
    struct Sample { int x, y; };
    const Sample samples[] = { { 300, 160 }, { 300, 100 }, { 120, 70 }, { 480, 70 },
                               { 300, 360 }, { 200, 250 }, { 400, 250 }, { 60, 52 } };
    for (const Sample &s : samples) {
        const Rgbd e = baryColor(s.x + 0.5, s.y + 0.5, a, b, c);
        const Px p = rawPx(img, s.x, s.y);
        const bool ok = p.a == 255 && nearRgb(e, p, 2.0);
        if (!ok) {
            std::printf("  [FAIL] gradient sample (%d,%d): got %s, expected r=%.1f g=%.1f b=%.1f\n",
                        s.x, s.y, qPrintable(pxText(p)), e.r, e.g, e.b);
        }
        checkImpl(ok, QString("gradient pixel (%1,%2) matches barycentric colour").arg(s.x).arg(s.y), __LINE__);
    }
    {
        const Px p = rawPx(img, 300, 160);
        const Rgbd e = baryColor(300.5, 160.5, a, b, c);
        std::printf("  centroid (300,160): raw %s, barycentric r=%.1f g=%.1f b=%.1f\n",
                    qPrintable(pxText(p)), e.r, e.g, e.b);
    }

    // At 1x an opaque triangle must produce only alpha 0 or 255.
    const AlphaStats st = alphaStats(img);
    CHECK(st.partial == 0, "1x opaque triangle has no partial-alpha pixels");
    CHECK(st.opaque > 90000, "triangle covers a large area (93,600 px expected)");

    // Smoothness along a horizontal scanline: consecutive covered pixels may
    // differ by at most a couple of LSBs and must span a wide gradient.
    {
        const int y = 100;
        int first = -1, last = -1;
        int maxDiff = 0;
        int minR = 255, maxR = -1;
        for (int x = 0; x < W; ++x) {
            const Px p = rawPx(img, x, y);
            if (p.a != 255)
                continue;
            if (first < 0)
                first = x;
            last = x;
            minR = std::min(minR, p.r);
            maxR = std::max(maxR, p.r);
            if (x > first) {
                const Px q = rawPx(img, x - 1, y);
                if (q.a == 255) {
                    maxDiff = std::max(maxDiff, std::abs(p.r - q.r));
                    maxDiff = std::max(maxDiff, std::abs(p.g - q.g));
                    maxDiff = std::max(maxDiff, std::abs(p.b - q.b));
                }
            }
        }
        std::printf("  row y=100: covered x=%d..%d, max neighbour diff=%d, red range=%d..%d\n",
                    first, last, maxDiff, minR, maxR);
        CHECK(first >= 0 && last > first, "row y=100 covered");
        CHECK(maxDiff <= 4, "row y=100 smooth: neighbour channel diff <= 4");
        CHECK(maxR - minR > 80, "row y=100 spans a wide red gradient");
    }

    savePng(img, "gradient.png");
    savePng(onChecker(img, 16), "gradient_preview.png");
}

static void testGradientQuad()
{
    section("A2. Two triangles sharing a diagonal, 2x supersampling, horizontal red->blue gradient");
    const int W = 480, H = 240;
    const float X0 = 30, Y0 = 30, X1 = 450, Y1 = 210; // 420x180 quad
    OFSurfaceRaster r(W, H, 2);
    const OFRasterVertex tl = V(X0, Y0, 0.5f, 255, 0, 0);
    const OFRasterVertex tr = V(X1, Y0, 0.5f, 0, 0, 255);
    const OFRasterVertex bl = V(X0, Y1, 0.5f, 255, 0, 0);
    const OFRasterVertex br = V(X1, Y1, 0.5f, 0, 0, 255);
    // T1: TL, TR, BR (upper-right half); T2: TL, BR, BL (lower-left half).
    r.addTriangle(tl, tr, br);
    r.addTriangle(tl, br, bl);
    CHECK(r.triangleCount() == 2, "two triangles accepted");
    const QImage img = r.image();
    CHECK(img.size() == QSize(W, H), "2x output size equals requested 480x240");

    // Every pixel whose centre is inside the quad must be fully opaque: a
    // crack along the shared diagonal would show up as alpha < 255.
    int cracks = 0;
    int colorBad = 0;
    double worst = 0.0;
    for (int y = 30; y < 210; ++y) {
        for (int x = 30; x < 450; ++x) {
            const Px p = rawPx(img, x, y);
            if (p.a != 255) {
                ++cracks;
                continue;
            }
            const double t = ((x + 0.5) - X0) / (X1 - X0);
            const double er = 255.0 * (1.0 - t);
            const double eb = 255.0 * t;
            const double d = std::max(std::fabs(p.r - er), std::fabs(p.b - eb));
            worst = std::max(worst, d);
            if (d > 2.0 || p.g != 0)
                ++colorBad;
        }
    }
    std::printf("  quad interior 420x180=75600 px: non-opaque=%d, colour outliers=%d, worst |err|=%.2f\n",
                cracks, colorBad, worst);
    CHECK(cracks == 0, "no cracks: every interior pixel is opaque (2x, shared diagonal)");
    CHECK(colorBad == 0, "interior colour follows the analytic horizontal gradient (<=2)");
    EXPECT_PX(img, 10, 10, 0, 0, 0, 0, "outside quad transparent (top-left)");
    EXPECT_PX(img, 470, 230, 0, 0, 0, 0, "outside quad transparent (bottom-right)");
    EXPECT_PX(img, 20, 100, 0, 0, 0, 0, "left of quad transparent");
    EXPECT_PX(img, 460, 100, 0, 0, 0, 0, "right of quad transparent");
    EXPECT_PX(img, 240, 20, 0, 0, 0, 0, "above quad transparent");
    EXPECT_PX(img, 240, 220, 0, 0, 0, 0, "below quad transparent");

    savePng(img, "gradient_quad_2x.png");
    savePng(onChecker(img, 16), "gradient_quad_preview.png");
}

// ---------------------------------------------------------------------------
// B/C. Depth buffer: occlusion, submission order, equal-depth rule
// ---------------------------------------------------------------------------

static void testOcclusion()
{
    section("B/C. Z-buffer: occlusion, reverse submission order, equal-depth rule");
    const int W = 320, H = 240;
    const OFRasterVertex farA = V(20, 20, 0.2f, 0, 0, 255);
    const OFRasterVertex farB = V(300, 20, 0.2f, 0, 0, 255);
    const OFRasterVertex farC = V(20, 220, 0.2f, 0, 0, 255);
    const OFRasterVertex nearA = V(100, 60, 0.8f, 255, 0, 0);
    const OFRasterVertex nearB = V(300, 60, 0.8f, 255, 0, 0);
    const OFRasterVertex nearC = V(300, 220, 0.8f, 255, 0, 0);
    // Overlap (150,80) lies in both; (60,40) only in far; (280,200) only in near.

    // --- far submitted first, near second
    OFSurfaceRaster r(W, H, 1);
    r.addTriangle(farA, farB, farC);   // blue, z=0.2
    r.addTriangle(nearA, nearB, nearC); // red, z=0.8
    CHECK(r.triangleCount() == 2, "forward: 2 triangles accepted");
    QImage forward = r.image();
    EXPECT_PX(forward, 150, 80, 255, 255, 0, 0, "forward: overlap shows near red");
    EXPECT_PX(forward, 60, 40, 255, 0, 0, 255, "forward: far-only region blue");
    EXPECT_PX(forward, 280, 200, 255, 255, 0, 0, "forward: near-only region red");
    EXPECT_PX(forward, 5, 5, 0, 0, 0, 0, "forward: background transparent");
    // Far's depth must survive in the far-only region.
    r.addTriangle(nearA, nearB, nearC); // resubmit near: overlap unchanged
    EXPECT_PX(r.image(), 150, 80, 255, 255, 0, 0, "forward: resubmitted near keeps red");
    savePng(forward, "occlusion_forward.png");

    // --- near submitted first, far second: the far triangle must lose where
    //     the near triangle is already in the z-buffer, but still fill the
    //     area where no depth was written yet.
    OFSurfaceRaster rr(W, H, 1);
    rr.addTriangle(nearA, nearB, nearC); // red, z=0.8 first
    rr.addTriangle(farA, farB, farC);    // blue, z=0.2 second
    CHECK(rr.triangleCount() == 2, "reverse: 2 triangles accepted");
    QImage reverse = rr.image();
    EXPECT_PX(reverse, 150, 80, 255, 255, 0, 0, "reverse: overlap still shows near red");
    EXPECT_PX(reverse, 60, 40, 255, 0, 0, 255, "reverse: far-only region blue (depth -inf)");
    EXPECT_PX(reverse, 280, 200, 255, 255, 0, 0, "reverse: near-only region red");
    EXPECT_PX(reverse, 5, 5, 0, 0, 0, 0, "reverse: background transparent");
    savePng(reverse, "occlusion_reverse.png");
    {
        int diff = 0;
        for (int y = 0; y < H; ++y) {
            for (int x = 0; x < W; ++x) {
                const Px p = rawPx(forward, x, y);
                const Px q = rawPx(reverse, x, y);
                if (!pxIs(p, q.a, q.r, q.g, q.b, 0))
                    ++diff;
            }
        }
        CHECK(diff == 0, "forward and reverse submission give identical pixels");
    }

    // --- equal depth: strict '>' keeps the colour that was drawn first
    OFSurfaceRaster rt(W, H, 1);
    const OFRasterVertex gA = V(20, 20, 0.5f, 0, 255, 0), gB = V(300, 20, 0.5f, 0, 255, 0), gC = V(20, 220, 0.5f, 0, 255, 0);
    const OFRasterVertex yA = V(100, 60, 0.5f, 255, 255, 0), yB = V(300, 60, 0.5f, 255, 255, 0), yC = V(300, 220, 0.5f, 255, 255, 0);
    rt.addTriangle(gA, gB, gC); // green, z=0.5
    rt.addTriangle(yA, yB, yC); // yellow, z=0.5
    QImage tie = rt.image();
    EXPECT_PX(tie, 150, 80, 255, 0, 255, 0, "equal z: overlap keeps the first (green) colour");
    EXPECT_PX(tie, 280, 200, 255, 255, 255, 0, "equal z: second triangle still fills fresh area");
    EXPECT_PX(tie, 60, 40, 255, 0, 255, 0, "equal z: far-only green");
    EXPECT_PX(tie, 5, 5, 0, 0, 0, 0, "equal z: background transparent");
    savePng(tie, "occlusion_tie.png");

    // --- same geometry, same z, different colour: first wins everywhere.
    OFSurfaceRaster rs(64, 64, 1);
    rs.addTriangle(V(4, 4, 0.5f, 10, 20, 30), V(60, 4, 0.5f, 10, 20, 30), V(4, 60, 0.5f, 10, 20, 30));
    rs.addTriangle(V(4, 4, 0.5f, 200, 100, 50), V(60, 4, 0.5f, 200, 100, 50), V(4, 60, 0.5f, 200, 100, 50));
    EXPECT_PX(rs.image(), 20, 20, 255, 10, 20, 30, "identical geometry + equal z: first colour kept");

    // --- contact sheet for visual review: forward | reverse | tie
    const QImage sheet = makeSheet(QVector<QImage>{
        onChecker(forward, 12), onChecker(reverse, 12), onChecker(tie, 12) });
    savePng(sheet, "occlusion_cases.png");
}

// ---------------------------------------------------------------------------
// D. Alpha blending
// ---------------------------------------------------------------------------

static void testAlpha()
{
    section("D. Alpha blending (0.5), depth claims, stacking, watertight alpha");
    const int W = 240, H = 180;

    // --- Panel A: red alpha=0.5 over opaque blue (half of it) and over
    //     transparent background.  Premultiplied expectations:
    //       red 0.5 over blue  -> a=255 r=128 g=0 b=128
    //       red 0.5 over empty -> a=128 r=128 g=0 b=0
    OFSurfaceRaster ra(W, H, 1);
    addQuad(ra, 20, 20, 160, 120, 0.2f, 0, 0, 255);
    ra.addTriangle(V(100, 40, 0.6f, 255, 0, 0), V(220, 40, 0.6f, 255, 0, 0), V(220, 160, 0.6f, 255, 0, 0), 0.5f);
    CHECK(ra.triangleCount() == 3, "alpha panel A: 3 triangles accepted");
    const QImage ia = ra.image();
    EXPECT_PXT(ia, 130, 60, 255, 128, 0, 128, 1, "alpha 0.5 red over opaque blue -> premul (255,128,0,128)");
    EXPECT_PXT(ia, 200, 100, 128, 128, 0, 0, 1, "alpha 0.5 red over transparent -> premul (128,128,0,0)");
    EXPECT_PX(ia, 40, 30, 255, 0, 0, 255, "opaque blue untouched where red does not reach");
    EXPECT_PX(ia, 130, 100, 255, 0, 0, 255, "blue outside red triangle unchanged");
    EXPECT_PX(ia, 5, 5, 0, 0, 0, 0, "alpha panel A: background transparent");
    savePng(ia, "alpha_over_opaque.png");

    // --- Panel B: blended triangle claims depth.  Green 0.5 at z=0.8 is
    //     drawn over blue, then opaque red at z=0.3 is submitted: red must be
    //     rejected where green claimed depth, and still draw where it did not.
    OFSurfaceRaster rb(W, H, 1);
    addQuad(rb, 20, 20, 160, 120, 0.2f, 0, 0, 255);
    rb.addTriangle(V(100, 40, 0.8f, 0, 255, 0), V(220, 40, 0.8f, 0, 255, 0), V(220, 160, 0.8f, 0, 255, 0), 0.5f);
    rb.addTriangle(V(160, 20, 0.3f, 255, 0, 0), V(240, 20, 0.3f, 255, 0, 0), V(240, 100, 0.3f, 255, 0, 0));
    CHECK(rb.triangleCount() == 4, "alpha panel B: 4 triangles accepted");
    const QImage ib = rb.image();
    EXPECT_PXT(ib, 130, 60, 255, 0, 128, 128, 1, "green 0.5 over blue -> premul (255,0,128,128)");
    EXPECT_PXT(ib, 190, 45, 128, 0, 128, 0, 1, "far opaque red rejected where alpha triangle claimed depth");
    EXPECT_PXT(ib, 200, 100, 128, 0, 128, 0, 1, "green 0.5 over transparent -> premul (128,0,128,0)");
    EXPECT_PX(ib, 200, 30, 255, 255, 0, 0, "far opaque red still fills area with no nearer depth");
    EXPECT_PX(ib, 40, 30, 255, 0, 0, 255, "blue unchanged outside green");
    EXPECT_PXT(ib, 230, 110, 0, 0, 0, 0, 0, "alpha panel B: background transparent");

    // --- Panel C: stacking.  Blue opaque, then red 0.5, then green 0.5.
    OFSurfaceRaster rc(W, H, 1);
    addQuad(rc, 20, 20, 160, 120, 0.2f, 0, 0, 255);
    addQuad(rc, 60, 60, 200, 160, 0.4f, 255, 0, 0, 0.5f);
    addQuad(rc, 100, 100, 220, 140, 0.6f, 0, 255, 0, 0.5f);
    const QImage ic = rc.image();
    EXPECT_PX(ic, 40, 40, 255, 0, 0, 255, "stacking: blue only");
    EXPECT_PXT(ic, 80, 80, 255, 128, 0, 128, 1, "stacking: red 0.5 over blue -> (255,128,0,128)");
    EXPECT_PXT(ic, 130, 130, 192, 64, 128, 0, 1, "stacking: green 0.5 over (red 0.5 over transparent)");
    EXPECT_PXT(ic, 180, 145, 128, 128, 0, 0, 1, "stacking: red 0.5 over transparent");
    EXPECT_PXT(ic, 210, 120, 128, 0, 128, 0, 1, "stacking: green 0.5 over transparent");
    EXPECT_PX(ic, 10, 170, 0, 0, 0, 0, "stacking: background transparent");

    // --- alpha = 0.5 drawn twice over transparent: premultiplied result
    //     128 -> 192 in both alpha and red (straight red stays ~255).
    OFSurfaceRaster rd(64, 64, 1);
    const OFRasterVertex d0 = V(4, 4, 0.5f, 255, 0, 0), d1 = V(60, 4, 0.5f, 255, 0, 0), d2 = V(4, 60, 0.5f, 255, 0, 0);
    rd.addTriangle(d0, d1, d2, 0.5f);
    EXPECT_PXT(rd.image(), 20, 20, 128, 128, 0, 0, 1, "single 0.5 red over transparent");
    // The second submission needs a larger z to pass the strict depth test.
    rd.addTriangle(V(4, 4, 0.6f, 255, 0, 0), V(60, 4, 0.6f, 255, 0, 0), V(4, 60, 0.6f, 255, 0, 0), 0.5f);
    EXPECT_PXT(rd.image(), 20, 20, 192, 192, 0, 0, 1, "second 0.5 red over first -> premul 192 (alpha ~0.75)");

    // --- alpha blend that fails the depth test must not change colour or depth.
    OFSurfaceRaster re(80, 80, 1);
    addQuad(re, 10, 10, 70, 70, 0.9f, 0, 0, 255);                    // opaque blue near
    addQuad(re, 10, 10, 70, 70, 0.5f, 255, 0, 0, 0.5f);              // red 0.5 far -> rejected
    addQuad(re, 10, 10, 70, 70, 0.6f, 0, 255, 0);                    // green opaque far -> rejected
    EXPECT_PX(re.image(), 40, 40, 255, 0, 0, 255, "rejected alpha blend and later far triangle leave blue intact");
    addQuad(re, 10, 10, 70, 70, 0.95f, 255, 255, 0);                 // yellow nearest -> accepted
    EXPECT_PX(re.image(), 40, 40, 255, 255, 255, 0, "depth kept at 0.9: z=0.95 triangle passes");

    // --- alpha = 1 fast path equals opaque; alpha > 1 clamps to opaque.
    OFSurfaceRaster rf(64, 64, 1);
    rf.addTriangle(d0, d1, d2, 1.0f);
    EXPECT_PX(rf.image(), 20, 20, 255, 255, 0, 0, "alpha=1.0 writes straight opaque red");
    OFSurfaceRaster rg(64, 64, 1);
    rg.addTriangle(d0, d1, d2, 2.5f);
    EXPECT_PX(rg.image(), 20, 20, 255, 255, 0, 0, "alpha=2.5 clamps to opaque");
    OFSurfaceRaster rh(64, 64, 1);
    rh.addTriangle(d0, d1, d2, -3.0f);
    CHECK(allTransparent(rh.image()), "alpha=-3 clamps to 0: no colour written");
    CHECK(rh.isEmpty(), "alpha=0 triangle does not mark the raster non-empty");

    // --- alpha=0 still claims depth when it passes the depth test.
    OFSurfaceRaster rz(80, 80, 1);
    addQuad(rz, 10, 10, 70, 70, 0.2f, 0, 0, 255);
    rz.addTriangle(V(5, 5, 0.9f, 0, 255, 0), V(75, 5, 0.9f, 0, 255, 0), V(5, 75, 0.9f, 0, 255, 0), 0.0f);
    rz.addTriangle(V(5, 5, 0.5f, 255, 0, 0), V(75, 5, 0.5f, 255, 0, 0), V(5, 75, 0.5f, 255, 0, 0));
    EXPECT_PX(rz.image(), 40, 40, 255, 0, 0, 255, "alpha=0 leaves blue colour untouched and blue depth stays nearest");
    EXPECT_PX(rz.image(), 70, 6, 0, 0, 0, 0, "alpha=0 claimed depth: later z=0.5 red rejected over a transparent area");
    std::printf("  note: alpha=0 blends no colour but claims depth when it passes the depth test (per spec)\n");

    // --- watertight alpha: 200x200 square split along the y=x diagonal,
    //     both triangles alpha 0.5 white.  Pixel centres (and at 2x, all four
    //     sub-samples on the diagonal output pixels) lie exactly on the shared
    //     edge.  A crack would give alpha 64, a double blend alpha 192.
    for (int ss = 1; ss <= 2; ++ss) {
        OFSurfaceRaster rw(240, 240, ss);
        const OFRasterVertex tl = V(20, 20, 0.5f, 255, 255, 255);
        const OFRasterVertex tr = V(220, 20, 0.5f, 255, 255, 255);
        const OFRasterVertex br = V(220, 220, 0.5f, 255, 255, 255);
        const OFRasterVertex bl = V(20, 220, 0.5f, 255, 255, 255);
        rw.addTriangle(tl, tr, br, 0.5f);
        rw.addTriangle(tl, br, bl, 0.5f);
        const QImage iw = rw.image();
        int crack = 0, dbl = 0, other = 0, outBad = 0;
        for (int y = 0; y < 240; ++y) {
            for (int x = 0; x < 240; ++x) {
                const Px p = rawPx(iw, x, y);
                const bool inside = (x >= 20 && x < 220 && y >= 20 && y < 220);
                if (inside) {
                    if (p.a < 128)
                        ++crack;
                    else if (p.a > 128)
                        ++dbl;
                    else if (p.r != 128 || p.g != 128 || p.b != 128)
                        ++other;
                } else if (p.a != 0) {
                    ++outBad;
                }
            }
        }
        std::printf("  watertight alpha ss=%d: inside 200x200 -> cracks(a<128)=%d double(a>128)=%d other=%d outside=%d\n",
                    ss, crack, dbl, other, outBad);
        CHECK(crack == 0 && dbl == 0 && other == 0, QString("watertight alpha ss=%1: every inside pixel blended exactly once (a=128)").arg(ss));
        CHECK(outBad == 0, QString("watertight alpha ss=%1: outside pixels transparent").arg(ss));
        if (ss == 2) {
            // White at alpha 0.5 is invisible on a white page: save the raw
            // image (for pixel-exact evidence) and a checkerboard preview.
            savePng(iw, "quad_alpha_2x_raw.png");
            savePng(onChecker(iw, 12), "quad_alpha_2x.png");
        }

        // Same square, opaque: every inside pixel alpha 255, outside 0.
        OFSurfaceRaster ro(240, 240, ss);
        ro.addTriangle(tl, tr, br);
        ro.addTriangle(tl, br, bl);
        const QImage io = ro.image();
        int bad = 0;
        for (int y = 0; y < 240; ++y) {
            for (int x = 0; x < 240; ++x) {
                const bool inside = (x >= 20 && x < 220 && y >= 20 && y < 220);
                const int a = rawPx(io, x, y).a;
                if (inside ? (a != 255) : (a != 0))
                    ++bad;
            }
        }
        CHECK(bad == 0, QString("watertight opaque ss=%1: inside alpha 255, outside alpha 0 (shared diagonal y=x)").arg(ss));
    }

    const QImage sheet = makeSheet(QVector<QImage>{ onChecker(ia, 12), onChecker(ib, 12), onChecker(ic, 12) });
    savePng(sheet, "alpha_cases.png");
}

// ---------------------------------------------------------------------------
// F. Supersampling
// ---------------------------------------------------------------------------

static void testSupersampling()
{
    section("F. 2x supersampling: edge quality, coverage accuracy, cache");
    const int W = 200, H = 200;
    // Slightly non-integer vertices and a hypotenuse from (160.2,40.6) to
    // (40.3,150.2): the edge cuts 2x2 sample blocks at 1/4, 2/4 and 3/4, so the
    // 2x image contains alpha 64, 128 and 191.  1x coverage misses the exact
    // area by 15.5 px^2, 2x by 9.5 px^2.
    const OFRasterVertex a = V(40.3f, 40.6f, 0, 255, 255, 255);
    const OFRasterVertex b = V(160.2f, 40.6f, 0, 255, 255, 255);
    const OFRasterVertex c = V(40.3f, 150.2f, 0, 255, 255, 255);

    OFSurfaceRaster r1(W, H, 1), r2(W, H, 2);
    r1.addTriangle(a, b, c);
    r2.addTriangle(a, b, c);
    const QImage i1 = r1.image();
    const QImage i2 = r2.image();
    CHECK(i1.size() == QSize(W, H) && i2.size() == QSize(W, H), "1x and 2x images are 200x200 output pixels");
    CHECK(r2.triangleCount() == 1, "2x raster counts triangle once");

    const AlphaStats s1 = alphaStats(i1);
    const AlphaStats s2 = alphaStats(i2);
    const double exactArea = 0.5 * (160.2 - 40.3) * (150.2 - 40.6); // 6570.52 px^2
    std::printf("  1x: opaque=%d partial=%d coverage=%.1f (exact %.1f, err %+.1f)\n",
                s1.opaque, s1.partial, s1.coverage, exactArea, s1.coverage - exactArea);
    std::printf("  2x: opaque=%d partial=%d distinct partial alphas=%d coverage=%.1f (err %+.1f)\n",
                s2.opaque, s2.partial, distinctPartialAlphas(s2), s2.coverage, s2.coverage - exactArea);
    CHECK(s1.partial == 0, "1x opaque triangle: binary coverage only (no partial alpha)");
    CHECK(s2.partial > 50, "2x: boundary pixels receive partial coverage");
    CHECK(distinctPartialAlphas(s2) >= 3, "2x: alpha 64 / 128 / 191 (quarter, half and three-quarter coverage) all present");
    CHECK(s2.hist[128] > 0, "2x: some edge pixels are exactly half covered (alpha 128)");
    CHECK(std::fabs(s2.coverage - exactArea) < std::fabs(s1.coverage - exactArea),
          "2x coverage is closer to the exact triangle area than 1x coverage");
    CHECK(std::fabs(s2.coverage - exactArea) <= exactArea * 0.01, "2x coverage within 1% of exact area");
    CHECK(s2.opaque + s2.partial > 0, "2x triangle visible");
    EXPECT_PX(i1, 0, 0, 0, 0, 0, 0, "1x corner transparent");
    EXPECT_PX(i2, 0, 0, 0, 0, 0, 0, "2x corner transparent");
    EXPECT_PX(i2, 50, 50, 255, 255, 255, 255, "2x interior pixel opaque white");
    EXPECT_PX(i2, 190, 190, 0, 0, 0, 0, "2x bottom-right transparent");

    // cache: repeated image() returns the same buffer; adding geometry
    // invalidates it, and the previously returned image stays valid.
    {
        const QImage c1 = r2.image();
        const QImage c2 = r2.image();
        CHECK(c1.constBits() == c2.constBits(), "2x image() is cached (same buffer on repeated calls)");
        const QImage before = c1;
        r2.addTriangle(V(170, 20, 0, 255, 0, 0), V(195, 20, 0, 255, 0, 0), V(170, 45, 0, 255, 0, 0));
        const QImage after = r2.image();
        CHECK(after.constBits() != before.constBits(), "2x image() recomputed after new geometry");
        EXPECT_PX(before, 180, 30, 0, 0, 0, 0, "previously returned 2x image stays unchanged after more drawing");
        EXPECT_PX(after, 180, 30, 255, 255, 0, 0, "new 2x image contains the added triangle");
    }
    // 1x cache behaviour as well.
    {
        const QImage c1 = r1.image();
        const QImage c2 = r1.image();
        CHECK(c1.constBits() == c2.constBits(), "1x image() is cached (same buffer on repeated calls)");
        QImage before = c1;
        r1.addTriangle(V(170, 20, 0, 0, 255, 0), V(195, 20, 0, 0, 255, 0), V(170, 45, 0, 0, 255, 0));
        const QImage after = r1.image();
        EXPECT_PX(before, 180, 30, 0, 0, 0, 0, "previously returned 1x image stays unchanged after more drawing");
        EXPECT_PX(after, 180, 30, 255, 0, 255, 0, "new 1x image contains the added triangle");
    }

    // zoomed comparison around the hypotenuse: 1x staircase vs 2x
    // alpha-graded edge.  Crop 48x48 around the middle of the edge
    // (about (120,77)) and scale 6x nearest.
    {
        const int rx = 96, ry = 52, rw = 48, rh = 48, zoom = 6;
        const QImage z1 = onChecker(i1, 8).copy(rx, ry, rw, rh).scaled(rw * zoom, rh * zoom, Qt::IgnoreAspectRatio, Qt::FastTransformation);
        const QImage z2 = onChecker(i2, 8).copy(rx, ry, rw, rh).scaled(rw * zoom, rh * zoom, Qt::IgnoreAspectRatio, Qt::FastTransformation);
        savePng(i1, "edge_1x.png");
        savePng(i2, "edge_2x.png");
        savePng(makeSheet(QVector<QImage>{ z1, z2 }), "edge_zoom_1x_vs_2x.png");
    }
}

// ---------------------------------------------------------------------------
// E. Robustness: NaN/Inf, degenerate, off-screen, huge coordinates, limits
// ---------------------------------------------------------------------------

static void testRobustness()
{
    section("E. Robustness: NaN/Inf, degenerate, off-screen, huge coordinates, reuse");
    const int W = 200, H = 150;
    OFSurfaceRaster r(W, H, 1);
    // --- malformed triangles are ignored, not counted, and change nothing
    int rejected = 0;
    auto expectIgnored = [&](const OFRasterVertex &a, const OFRasterVertex &b, const OFRasterVertex &c, const char *why) {
        const int before = r.triangleCount();
        r.addTriangle(a, b, c);
        ++rejected;
        CHECK(r.triangleCount() == before, QString("ignored (%1): triangleCount unchanged").arg(why));
        CHECK(r.isEmpty(), QString("ignored (%1): raster stays empty").arg(why));
    };
    const float nan = std::numeric_limits<float>::quiet_NaN();
    const float pinf = std::numeric_limits<float>::infinity();
    expectIgnored(V(nan, 20, 0, 255, 0, 0), V(100, 20, 0, 255, 0, 0), V(50, 100, 0, 255, 0, 0), "x = NaN");
    expectIgnored(V(20, nan, 0, 255, 0, 0), V(100, 20, 0, 255, 0, 0), V(50, 100, 0, 255, 0, 0), "y = NaN");
    expectIgnored(V(20, 20, nan, 255, 0, 0), V(100, 20, 0, 255, 0, 0), V(50, 100, 0, 255, 0, 0), "z = NaN");
    expectIgnored(V(20, 20, 0, nan, 0, 0), V(100, 20, 0, 255, 0, 0), V(50, 100, 0, 255, 0, 0), "r = NaN");
    expectIgnored(V(20, 20, 0, 255, pinf, 0), V(100, 20, 0, 255, 0, 0), V(50, 100, 0, 255, 0, 0), "g = +Inf");
    expectIgnored(V(20, 20, 0, 255, 0, 0), V(100, 20, 0, 255, 0, 0), V(50, 100, 0, 255, 0, -pinf), "b = -Inf");
    expectIgnored(V(20, 20, 0, 0, 0, 0), V(100, 20, pinf, 0, 0, 0), V(50, 100, 0, 0, 0, 0), "vertex z = +Inf");
    // degenerate: collinear, duplicate vertices, sub-threshold area
    expectIgnored(V(20, 20, 0, 255, 0, 0), V(60, 40, 0, 255, 0, 0), V(100, 60, 0, 255, 0, 0), "collinear");
    expectIgnored(V(20, 20, 0, 255, 0, 0), V(20, 20, 0, 255, 0, 0), V(100, 100, 0, 255, 0, 0), "duplicate vertices");
    expectIgnored(V(20, 20, 0, 255, 0, 0), V(100, 20, 0, 255, 0, 0), V(100, 20, 0, 255, 0, 0), "two identical vertices");
    expectIgnored(V(20, 20, 0, 255, 0, 0), V(20, 20.00001f, 0, 255, 0, 0), V(20.00001f, 20, 0, 255, 0, 0), "near-zero area");
    // completely off-screen
    expectIgnored(V(-100, -100, 0, 255, 0, 0), V(-50, -100, 0, 255, 0, 0), V(-100, -50, 0, 255, 0, 0), "off-screen top-left");
    expectIgnored(V(300, 10, 0, 255, 0, 0), V(350, 10, 0, 255, 0, 0), V(300, 60, 0, 255, 0, 0), "off-screen right");
    expectIgnored(V(10, 300, 0, 255, 0, 0), V(60, 300, 0, 255, 0, 0), V(10, 350, 0, 255, 0, 0), "off-screen below");
    expectIgnored(V(1e20f, 1e20f, 0, 255, 0, 0), V(2e20f, 1e20f, 0, 255, 0, 0), V(1e20f, 2e20f, 0, 255, 0, 0), "huge triangle far off-screen");
    // Near the float range limit (area2 ~ 4e74, still finite in double): the
    // off-screen test must reject it by its clamped bounding box, not overflow.
    expectIgnored(V(-8e37f, -8e37f, 0, 255, 0, 0), V(-6e37f, -8e37f, 0, 255, 0, 0), V(-8e37f, -6e37f, 0, 255, 0, 0), "huge triangle near FLT range, off-screen");
    {
        r.addTriangle(V(10.2f, 10.2f, 0, 255, 0, 0), V(10.4f, 10.2f, 0, 255, 0, 0), V(10.2f, 10.4f, 0, 255, 0, 0));
        // The bounding box holds no pixel centre, so it must be ignored.
        CHECK(r.triangleCount() == 0, "sub-pixel triangle between pixel centres is ignored");
    }
    CHECK(allTransparent(r.image()), "image still fully transparent after malformed input");
    std::printf("  rejected %d malformed/off-screen triangles without crash\n", rejected);
    // reset after the optional sub-pixel triangle
    r.clear();
    CHECK(r.isEmpty() && r.triangleCount() == 0 && allTransparent(r.image()), "clear() after rejected input");

    // --- huge triangle covering the whole raster (vertices at +-1e30)
    r.addTriangle(V(-1e30f, -1e30f, 0.5f, 255, 0, 0), V(1e30f, -1e30f, 0.5f, 0, 255, 0), V(0, 1e30f, 0.5f, 0, 0, 255));
    CHECK(r.triangleCount() == 1, "huge covering triangle accepted");
    {
        const QImage img = r.image();
        const AlphaStats st = alphaStats(img);
        CHECK(st.opaque == W * H, "huge covering triangle: every pixel opaque");
        Rgbd e = baryColor(100.5, 75.5, V(-1e30f, -1e30f, 0.5f, 255, 0, 0), V(1e30f, -1e30f, 0.5f, 0, 255, 0), V(0, 1e30f, 0.5f, 0, 0, 255));
        const Px p = rawPx(img, 100, 75);
        std::printf("  +-1e30 covering triangle: centre (%d,%d) raw %s, expected r=%.1f g=%.1f b=%.1f\n",
                    100, 75, qPrintable(pxText(p)), e.r, e.g, e.b);
        CHECK(nearRgb(e, p, 3.0), "huge covering triangle: barycentric colour at centre");
        savePng(onChecker(img, 16), "huge_coords_preview.png");
        savePng(img, "huge_coords.png");
    }

    // --- huge thin triangle spanning the screen at +-1e9: covers exactly one
    //     pixel row (y=50, centres 50.5; apex at (0,51)); tests clamp + span
    //     logic with large values.
    r.clear();
    const OFRasterVertex ta = V(-1e9f, 50.0f, 0.3f, 255, 0, 0);
    const OFRasterVertex tb = V(1e9f, 50.0f, 0.3f, 0, 255, 0);
    const OFRasterVertex tc = V(0.0f, 51.0f, 0.3f, 0, 0, 255);
    r.addTriangle(ta, tb, tc);
    CHECK(r.triangleCount() == 1, "huge thin triangle accepted");
    {
        const QImage img = r.image();
        int row50 = 0, otherRows = 0, partial = 0;
        for (int y = 0; y < H; ++y) {
            for (int x = 0; x < W; ++x) {
                const int a = rawPx(img, x, y).a;
                if (y == 50) {
                    if (a == 255)
                        ++row50;
                    else
                        ++partial;
                } else if (a != 0) {
                    ++otherRows;
                }
            }
        }
        std::printf("  +-1e9 thin triangle: row 50 opaque=%d/200 partial=%d, other rows covered=%d\n", row50, partial, otherRows);
        CHECK(row50 == W && partial == 0, "huge thin triangle fills exactly row 50 with opaque pixels");
        CHECK(otherRows == 0, "huge thin triangle covers no other row");
        // Vertex C carries weight 0.5 along the whole row -> (64,64,128).
        bool colorOk = true;
        for (int x : { 0, 100, 199 }) {
            const Rgbd e = baryColor(x + 0.5, 50.5, ta, tb, tc);
            const Px p = rawPx(img, x, 50);
            if (p.a != 255 || !nearRgb(e, p, 3.0))
                colorOk = false;
        }
        const Rgbd e0b = baryColor(0.5, 50.5, ta, tb, tc);
        const Px p0 = rawPx(img, 0, 50);
        std::printf("  +-1e9 thin triangle: pixel (0,50) raw %s, barycentric r=%.1f g=%.1f b=%.1f\n",
                    qPrintable(pxText(p0)), e0b.r, e0b.g, e0b.b);
        CHECK(colorOk, "huge thin triangle: colours match barycentric interpolation (~64,64,128)");
    }

    // --- sliver with extreme coordinates must not crash even if it covers nothing
    r.clear();
    r.addTriangle(V(-1e30f, 10.5f, 0, 255, 255, 255), V(1e30f, 10.5f, 0, 255, 255, 255), V(0, 10.500001f, 0, 255, 255, 255));
    r.addTriangle(V(-1e9f, 20.5f, 0, 255, 255, 255), V(1e9f, 20.5f, 0, 255, 255, 255), V(0, 20.50001f, 0, 255, 255, 255));
    {
        const QImage img = r.image();
        CHECK(img.size() == QSize(W, H) && img.format() == QImage::Format_ARGB32_Premultiplied, "extreme slivers: image intact");
        std::printf("  extreme slivers: accepted=%d, image valid (no crash)\n", r.triangleCount());
    }

    // --- alpha NaN: sanitised to 0 -> no colour, depth claimed; no crash
    r.clear();
    {
        const float anan = std::numeric_limits<float>::quiet_NaN();
        r.addTriangle(V(20, 20, 0.9f, 255, 0, 0), V(180, 20, 0.9f, 255, 0, 0), V(20, 130, 0.9f, 255, 0, 0), anan);
        CHECK(r.triangleCount() == 1, "alpha=NaN triangle accepted");
        CHECK(allTransparent(r.image()), "alpha=NaN sanitised to 0: no colour");
        CHECK(r.isEmpty(), "alpha=NaN does not mark raster non-empty");
        r.addTriangle(V(20, 20, 0.1f, 0, 255, 0), V(180, 20, 0.1f, 0, 255, 0), V(20, 130, 0.1f, 0, 255, 0));
        EXPECT_PX(r.image(), 40, 40, 0, 0, 0, 0, "alpha=NaN claimed depth 0.9: later z=0.1 triangle rejected");
    }

    // --- after all of the above a normal triangle still renders correctly
    r.clear();
    addQuad(r, 20, 20, 120, 100, 0.5f, 10, 200, 30);
    EXPECT_PX(r.image(), 70, 60, 255, 10, 200, 30, "normal triangle renders after malformed input and clears");
    CHECK(r.triangleCount() == 2 && !r.isEmpty(), "state consistent after robustness section");

    // --- constructor limits: non-positive dimensions, supersample clamp
    {
        OFSurfaceRaster z0(-5, 0, 1);
        CHECK(z0.outputWidth() == 1 && z0.outputHeight() == 1, "negative/zero size clamps to 1x1");
        CHECK(z0.image().size() == QSize(1, 1) && allTransparent(z0.image()), "1x1 image transparent");
        z0.addTriangle(V(-1, -1, 0, 255, 0, 0), V(3, -1, 0, 255, 0, 0), V(-1, 3, 0, 255, 0, 0));
        EXPECT_PX(z0.image(), 0, 0, 255, 255, 0, 0, "1x1 raster receives a covering triangle");

        // supersample <= 1 behaves as 1x; huge supersample clamps to 2x.
        const OFRasterVertex ea = V(0, 0, 0, 255, 255, 255), eb = V(9.5f, 0, 0, 255, 255, 255), ec = V(0, 9.5f, 0, 255, 255, 255);
        OFSurfaceRaster s0(10, 10, 0), s1(10, 10, 1), s99(10, 10, 99), s2(10, 10, 2);
        s0.addTriangle(ea, eb, ec);
        s1.addTriangle(ea, eb, ec);
        s99.addTriangle(ea, eb, ec);
        s2.addTriangle(ea, eb, ec);
        CHECK(s0.outputWidth() == 10 && s0.outputHeight() == 10, "supersample=0: output stays 10x10");
        CHECK(s99.outputWidth() == 10 && s99.outputHeight() == 10, "supersample=99: output stays 10x10");
        CHECK(s0.image() == s1.image(), "supersample=0 identical to supersample=1");
        CHECK(s99.image() == s2.image(), "supersample=99 clamped to 2 (identical to supersample=2)");
        const AlphaStats a0 = alphaStats(s0.image());
        const AlphaStats a99 = alphaStats(s99.image());
        CHECK(a0.partial == 0, "supersample=0 -> 1x: no partial alpha");
        CHECK(a99.partial > 0, "supersample=99 -> 2x: partial alpha present");
    }
}

// ---------------------------------------------------------------------------
// H. Reuse: clear() cycles, cache invalidation, depth reset
// ---------------------------------------------------------------------------

static void testReuse()
{
    section("H. Repeated clear()/reuse, cache invalidation, depth reset");
    for (int ss = 1; ss <= 2; ++ss) {
        const int W = 120, H = 100;
        OFSurfaceRaster r(W, H, ss);
        bool allOk = true;
        for (int i = 0; i < 24; ++i) {
            r.clear();
            if (!r.isEmpty() || r.triangleCount() != 0)
                allOk = false;
            const int cr = (i * 37) % 256;
            const int cg = (i * 91 + 40) % 256;
            const int cb = (i * 53 + 90) % 256;
            if ((i & 1) == 0) {
                // lower-left half: (0,0),(119,0),(0,99)
                r.addTriangle(V(0, 0, 0.5f, cr, cg, cb), V(119, 0, 0.5f, cr, cg, cb), V(0, 99, 0.5f, cr, cg, cb));
            } else {
                // upper-right half: (119,99),(119,0),(0,99)
                r.addTriangle(V(119, 99, 0.5f, cr, cg, cb), V(119, 0, 0.5f, cr, cg, cb), V(0, 99, 0.5f, cr, cg, cb));
            }
            if (r.triangleCount() != 1)
                allOk = false;
            const QImage img = r.image();
            const QImage img2 = r.image();
            if (img.constBits() != img2.constBits())
                allOk = false;
            const Px low = rawPx(img, 20, 20);
            const Px high = rawPx(img, 110, 90);
            const bool lowInside = (i & 1) == 0;
            const Px &insidePx = lowInside ? low : high;
            const Px &outsidePx = lowInside ? high : low;
            if (insidePx.a != 255 || insidePx.r != cr || insidePx.g != cg || insidePx.b != cb)
                allOk = false;
            if (outsidePx.a != 0 || outsidePx.r != 0 || outsidePx.g != 0 || outsidePx.b != 0)
                allOk = false;
        }
        CHECK(allOk, QString("24 clear/draw cycles ss=%1: counts, colours, transparent complement, cached image all consistent").arg(ss));
        // depth buffer must be reset by clear(): draw near, clear, draw far.
        r.clear();
        r.addTriangle(V(0, 0, 100.0f, 255, 0, 0), V(119, 0, 100.0f, 255, 0, 0), V(0, 99, 100.0f, 255, 0, 0));
        EXPECT_PX(r.image(), 20, 20, 255, 255, 0, 0, QString("ss=%1: near red drawn").arg(ss));
        r.clear();
        r.addTriangle(V(0, 0, -100.0f, 0, 0, 255), V(119, 0, -100.0f, 0, 0, 255), V(0, 99, -100.0f, 0, 0, 255));
        EXPECT_PX(r.image(), 20, 20, 255, 0, 0, 255, QString("ss=%1: clear() reset depth, far blue visible").arg(ss));
    }

    // image() then addTriangle() with 1x: the earlier returned image stays
    // valid because QImage detaches on write.
    {
        OFSurfaceRaster r(100, 80, 1);
        r.addTriangle(V(10, 10, 0.2f, 255, 0, 0), V(90, 10, 0.2f, 255, 0, 0), V(10, 70, 0.2f, 255, 0, 0));
        const QImage before = r.image();
        EXPECT_PX(before, 30, 30, 255, 255, 0, 0, "snapshot before more drawing: red");
        r.addTriangle(V(10, 10, 0.8f, 0, 255, 0), V(90, 10, 0.8f, 0, 255, 0), V(10, 70, 0.8f, 0, 255, 0));
        EXPECT_PX(before, 30, 30, 255, 255, 0, 0, "snapshot stays red after rasterizer is modified");
        EXPECT_PX(r.image(), 30, 30, 255, 0, 255, 0, "new image shows the nearer green triangle");
        // drawing something that fails the depth test must leave image() content unchanged
        r.addTriangle(V(10, 10, 0.1f, 0, 0, 255), V(90, 10, 0.1f, 0, 0, 255), V(10, 70, 0.1f, 0, 0, 255));
        EXPECT_PX(r.image(), 30, 30, 255, 0, 255, 0, "rejected far triangle leaves cached content unchanged");
    }
}

// Small deterministic xorshift PRNG shared by the differential test and the
// benchmark generators.
struct Rng
{
    quint64 s;
    explicit Rng(quint64 seed) : s(seed ? seed : 0x9E3779B97F4A7C15ull) {}
    quint32 next()
    {
        s ^= s << 13;
        s ^= s >> 7;
        s ^= s << 17;
        return quint32(s >> 32);
    }
    float unit() { return float(next() >> 8) / float(1u << 24); }
};

// ---------------------------------------------------------------------------
// I. Differential test: the optimized rasterizer (scanline spans + top-left
// trimming + SSE2 opaque blocks) against a deliberately naive per-pixel
// reference that scans the whole bounding box for every triangle.
// ---------------------------------------------------------------------------

class RefRaster
{
public:
    RefRaster(int w, int h, int ss)
        : m_w(w), m_h(h), m_ss(ss), m_sw(w * ss), m_sh(h * ss),
          m_z(size_t(w) * ss * h * ss, -std::numeric_limits<float>::infinity()),
          m_c(size_t(w) * ss * h * ss, 0u)
    {
    }

    int triangleCount() const { return m_count; }

    static int byte(double v)
    {
        if (!(v > 0.0))
            return 0;
        if (v >= 255.0)
            return 255;
        return int(v + 0.5);
    }

    void addTriangle(const OFRasterVertex &A, const OFRasterVertex &B, const OFRasterVertex &C, float alpha)
    {
        auto finite = [](const OFRasterVertex &v) {
            return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z)
                && std::isfinite(v.r) && std::isfinite(v.g) && std::isfinite(v.b);
        };
        if (!finite(A) || !finite(B) || !finite(C))
            return;
        float af = alpha;
        if (std::isnan(af) || af <= 0.0f)
            af = 0.0f;
        else if (af >= 1.0f)
            af = 1.0f;
        struct V { double x, y, z, r, g, b; };
        auto load = [this](const OFRasterVertex &v) {
            V o;
            o.x = double(v.x) * m_ss;
            o.y = double(v.y) * m_ss;
            o.z = v.z;
            o.r = std::min(255.0, std::max(0.0, double(v.r)));
            o.g = std::min(255.0, std::max(0.0, double(v.g)));
            o.b = std::min(255.0, std::max(0.0, double(v.b)));
            return o;
        };
        V v[3] = { load(A), load(B), load(C) };
        double area2 = (v[1].x - v[0].x) * (v[2].y - v[0].y) - (v[1].y - v[0].y) * (v[2].x - v[0].x);
        if (!(std::fabs(area2) > 1e-12))
            return;
        if (area2 < 0.0) {
            std::swap(v[1], v[2]);
            area2 = -area2;
        }
        const double invArea = 1.0 / area2;
        // Direct (non-incremental) edge functions for the three edges
        // v1->v2, v2->v0, v0->v1.
        const double ux[3] = { v[1].x, v[2].x, v[0].x };
        const double uy[3] = { v[1].y, v[2].y, v[0].y };
        const double dx[3] = { v[2].x - v[1].x, v[0].x - v[2].x, v[1].x - v[0].x };
        const double dy[3] = { v[2].y - v[1].y, v[0].y - v[2].y, v[1].y - v[0].y };
        const bool tl[3] = {
            (dy[0] < 0.0) || (dy[0] == 0.0 && dx[0] < 0.0),
            (dy[1] < 0.0) || (dy[1] == 0.0 && dx[1] < 0.0),
            (dy[2] < 0.0) || (dy[2] == 0.0 && dx[2] < 0.0)
        };

        // Generous clamped bounding box; every pixel centre is evaluated
        // from scratch below.
        double mnx = std::min(v[0].x, std::min(v[1].x, v[2].x));
        double mxx = std::max(v[0].x, std::max(v[1].x, v[2].x));
        double mny = std::min(v[0].y, std::min(v[1].y, v[2].y));
        double mxy = std::max(v[0].y, std::max(v[1].y, v[2].y));
        // Same acceptance rule as OFSurfaceRaster: the bounding box must
        // contain at least one pixel centre inside the image.
        {
            const double bx0 = std::ceil(mnx - 0.5), bx1 = std::floor(mxx - 0.5);
            const double by0 = std::ceil(mny - 0.5), by1 = std::floor(mxy - 0.5);
            if (!(bx1 >= 0.0) || !(bx0 <= double(m_sw - 1)) || !(by1 >= 0.0) || !(by0 <= double(m_sh - 1)))
                return;
        }
        ++m_count;
        const int xa = std::max(0, int(std::floor(mnx - 1.0)));
        const int xb = std::min(m_sw - 1, int(std::ceil(mxx + 1.0)));
        const int ya = std::max(0, int(std::floor(mny - 1.0)));
        const int yb = std::min(m_sh - 1, int(std::ceil(mxy + 1.0)));

        const double invA = 1.0 - double(af);
        for (int y = ya; y <= yb; ++y) {
            const double py = y + 0.5;
            for (int x = xa; x <= xb; ++x) {
                const double px = x + 0.5;
                const double e0 = dx[0] * (py - uy[0]) - dy[0] * (px - ux[0]);
                const double e1 = dx[1] * (py - uy[1]) - dy[1] * (px - ux[1]);
                const double e2 = dx[2] * (py - uy[2]) - dy[2] * (px - ux[2]);
                if (!((e0 > 0.0 || (e0 == 0.0 && tl[0]))
                      && (e1 > 0.0 || (e1 == 0.0 && tl[1]))
                      && (e2 > 0.0 || (e2 == 0.0 && tl[2]))))
                    continue;
                const double w1 = e1 * invArea;
                const double w2 = e2 * invArea;
                const double z = v[0].z + (v[1].z - v[0].z) * w1 + (v[2].z - v[0].z) * w2;
                const float zf = float(z);
                const size_t idx = size_t(y) * m_sw + x;
                if (!(zf > m_z[idx]))
                    continue;
                m_z[idx] = zf;
                const double r = v[0].r + (v[1].r - v[0].r) * w1 + (v[2].r - v[0].r) * w2;
                const double g = v[0].g + (v[1].g - v[0].g) * w1 + (v[2].g - v[0].g) * w2;
                const double b = v[0].b + (v[1].b - v[0].b) * w1 + (v[2].b - v[0].b) * w2;
                if (af >= 1.0f) {
                    m_c[idx] = 0xFF000000u | (QRgb(byte(r)) << 16) | (QRgb(byte(g)) << 8) | QRgb(byte(b));
                } else if (af > 0.0f) {
                    const QRgb dst = m_c[idx];
                    const double da = double((dst >> 24) & 0xFFu);
                    const double dr = double((dst >> 16) & 0xFFu);
                    const double dg = double((dst >> 8) & 0xFFu);
                    const double db = double(dst & 0xFFu);
                    const unsigned oa = unsigned(byte(255.0 * af + da * invA));
                    const unsigned orr = unsigned(byte(r * af + dr * invA));
                    const unsigned og = unsigned(byte(g * af + dg * invA));
                    const unsigned ob = unsigned(byte(b * af + db * invA));
                    m_c[idx] = QRgb((oa << 24) | (orr << 16) | (og << 8) | ob);
                }
            }
        }
    }

    QImage image() const
    {
        QImage out(m_w, m_h, QImage::Format_ARGB32_Premultiplied);
        if (m_ss == 1) {
            for (int y = 0; y < m_h; ++y) {
                QRgb *d = reinterpret_cast<QRgb *>(out.scanLine(y));
                for (int x = 0; x < m_w; ++x)
                    d[x] = m_c[size_t(y) * m_sw + x];
            }
            return out;
        }
        for (int y = 0; y < m_h; ++y) {
            QRgb *d = reinterpret_cast<QRgb *>(out.scanLine(y));
            for (int x = 0; x < m_w; ++x) {
                const QRgb p00 = m_c[size_t(2 * y) * m_sw + 2 * x];
                const QRgb p01 = m_c[size_t(2 * y) * m_sw + 2 * x + 1];
                const QRgb p10 = m_c[size_t(2 * y + 1) * m_sw + 2 * x];
                const QRgb p11 = m_c[size_t(2 * y + 1) * m_sw + 2 * x + 1];
                const unsigned a = ((p00 >> 24) + (p01 >> 24) + (p10 >> 24) + (p11 >> 24) + 2u) >> 2;
                const unsigned r = (((p00 >> 16) & 0xFFu) + ((p01 >> 16) & 0xFFu) + ((p10 >> 16) & 0xFFu) + ((p11 >> 16) & 0xFFu) + 2u) >> 2;
                const unsigned g = (((p00 >> 8) & 0xFFu) + ((p01 >> 8) & 0xFFu) + ((p10 >> 8) & 0xFFu) + ((p11 >> 8) & 0xFFu) + 2u) >> 2;
                const unsigned b = ((p00 & 0xFFu) + (p01 & 0xFFu) + (p10 & 0xFFu) + (p11 & 0xFFu) + 2u) >> 2;
                d[x] = QRgb((a << 24) | (r << 16) | (g << 8) | b);
            }
        }
        return out;
    }

private:
    int m_w, m_h, m_ss, m_sw, m_sh;
    std::vector<float> m_z;
    std::vector<QRgb> m_c;
    int m_count = 0;
};

static void testDifferential()
{
    section("I. Differential test: optimized rasterizer vs naive per-pixel reference");
    for (int ss = 1; ss <= 2; ++ss) {
        for (int mode = 0; mode < 2; ++mode) { // 0 = opaque only, 1 = mixed alpha / clamping
            const int W = 96, H = 72;
            OFSurfaceRaster fast(W, H, ss);
            RefRaster ref(W, H, ss);
            Rng rng(0xD1FF0000ull + quint64(ss) * 100 + quint64(mode));
            const float zs[] = { 0.0f, 0.25f, 0.5f, 0.75f, 1.0f, -0.5f };
            const float alphas[] = { 1.0f, 1.0f, 0.5f, 0.25f, 0.75f, 0.0f, 1.5f, -0.5f };
            int accepted = 0;
            for (int i = 0; i < 80; ++i) {
                OFRasterVertex a, b, c;
                auto coord = [&](float span) { return -12.0f + rng.unit() * (span + 24.0f); };
                a.x = coord(float(W)); a.y = coord(float(H));
                b.x = coord(float(W)); b.y = coord(float(H));
                c.x = coord(float(W)); c.y = coord(float(H));
                // Constant z per triangle => exact equal-depth ties between
                // triangles and no float/double interpolation ambiguity.
                a.z = b.z = c.z = zs[rng.next() % 6u];
                auto color = [&]() { return rng.unit() * 300.0f - 20.0f; }; // includes out-of-range values
                a.r = color(); a.g = color(); a.b = color();
                b.r = color(); b.g = color(); b.b = color();
                c.r = color(); c.g = color(); c.b = color();
                if (i % 19 == 18) { // degenerate: collapse two vertices
                    b.x = a.x;
                    b.y = a.y;
                }
                const float alpha = (mode == 0) ? 1.0f : alphas[rng.next() % 8u];
                fast.addTriangle(a, b, c, alpha);
                ref.addTriangle(a, b, c, alpha);
                if (i % 19 != 18)
                    ++accepted;
            }
            const QImage fi = fast.image();
            const QImage ri = ref.image();
            int alphaBad = 0;
            int colorBad = 0;
            int worst = 0;
            int opaque = 0, partial = 0;
            for (int y = 0; y < H; ++y) {
                for (int x = 0; x < W; ++x) {
                    const Px p = rawPx(fi, x, y);
                    const Px q = rawPx(ri, x, y);
                    if (p.a != q.a)
                        ++alphaBad;
                    const int d = std::max(std::abs(p.r - q.r), std::max(std::abs(p.g - q.g), std::abs(p.b - q.b)));
                    worst = std::max(worst, d);
                    if (d > 2)
                        ++colorBad;
                    if (p.a == 255)
                        ++opaque;
                    else if (p.a > 0)
                        ++partial;
                }
            }
            std::printf("  ss=%d %-13s: %d tris -> alpha mismatches=%d, colour mismatches(>2)=%d, worst channel diff=%d, opaque=%d partial=%d\n",
                        ss, mode == 0 ? "opaque" : "mixed-alpha", fast.triangleCount(), alphaBad, colorBad, worst, opaque, partial);
            CHECK(fast.triangleCount() == ref.triangleCount(), QString("diff ss=%1 mode=%2: accepted triangle count matches reference").arg(ss).arg(mode));
            CHECK(alphaBad == 0, QString("diff ss=%1 mode=%2: alpha identical to reference at every pixel").arg(ss).arg(mode));
            CHECK(colorBad == 0, QString("diff ss=%1 mode=%2: premultiplied RGB within +-2 of reference everywhere").arg(ss).arg(mode));
            CHECK(opaque > 1000, QString("diff ss=%1 mode=%2: scene is non-trivial").arg(ss).arg(mode));
            if (mode == 1)
                CHECK(partial > 100, QString("diff ss=%1: blended pixels present").arg(ss));
            (void)accepted;
        }
    }
}

// ---------------------------------------------------------------------------
// Field demo: 80x45 smooth-shaded grid (7,200 triangles), the Point Data use
// case: continuous values interpolated between mesh vertices.
// ---------------------------------------------------------------------------

static OFRasterVertex fieldVertex(int i, int j, int cols, int rows, float W, float H)
{
    const float x = W * float(i) / float(cols);
    const float y = H * float(j) / float(rows);
    const float u = x / W;
    const float v = y / H;
    const float t = 0.5f + 0.5f * std::sin(6.2831853f * (1.55f * u + 0.18f * v) + 0.6f * std::sin(6.2831853f * 0.9f * v));
    OFRasterVertex o;
    o.x = x;
    o.y = y;
    o.z = 0.5f + 0.30f * std::sin(6.2831853f * 1.3f * u) * std::cos(6.2831853f * 0.9f * v);
    // 3-stop ramp: deep blue -> teal -> warm yellow
    if (t < 0.5f) {
        const float k = t * 2.0f;
        o.r = 24.0f + k * (70.0f - 24.0f);
        o.g = 76.0f + k * (205.0f - 76.0f);
        o.b = 200.0f + k * (205.0f - 200.0f);
    } else {
        const float k = (t - 0.5f) * 2.0f;
        o.r = 70.0f + k * (252.0f - 70.0f);
        o.g = 205.0f + k * (178.0f - 205.0f);
        o.b = 205.0f + k * (46.0f - 205.0f);
    }
    return o;
}

static std::vector<OFRasterVertex> makeFieldTriangles(int cols, int rows, float W, float H)
{
    std::vector<OFRasterVertex> tris;
    tris.reserve(size_t(cols) * rows * 6);
    for (int j = 0; j < rows; ++j) {
        for (int i = 0; i < cols; ++i) {
            const OFRasterVertex v00 = fieldVertex(i, j, cols, rows, W, H);
            const OFRasterVertex v10 = fieldVertex(i + 1, j, cols, rows, W, H);
            const OFRasterVertex v11 = fieldVertex(i + 1, j + 1, cols, rows, W, H);
            const OFRasterVertex v01 = fieldVertex(i, j + 1, cols, rows, W, H);
            tris.push_back(v00); tris.push_back(v10); tris.push_back(v11);
            tris.push_back(v00); tris.push_back(v11); tris.push_back(v01);
        }
    }
    return tris;
}

// Expected colour of the piecewise-linear mesh field at a point (no sampling).
static Rgbd fieldExpected(double px, double py, int cols, int rows, float W, float H)
{
    const double cw = double(W) / cols;
    const double ch = double(H) / rows;
    const int ci = std::min(cols - 1, std::max(0, int(px / cw)));
    const int cj = std::min(rows - 1, std::max(0, int(py / ch)));
    const double u = (px - ci * cw) / cw;
    const double v = (py - cj * ch) / ch;
    const OFRasterVertex v00 = fieldVertex(ci, cj, cols, rows, W, H);
    const OFRasterVertex v10 = fieldVertex(ci + 1, cj, cols, rows, W, H);
    const OFRasterVertex v11 = fieldVertex(ci + 1, cj + 1, cols, rows, W, H);
    const OFRasterVertex v01 = fieldVertex(ci, cj + 1, cols, rows, W, H);
    double w00, w10, w11, w01;
    if (u >= v) { // triangle v00, v10, v11
        w10 = u - v;
        w11 = v;
        w00 = 1.0 - u;
        w01 = 0.0;
    } else { // triangle v00, v11, v01
        w01 = v - u;
        w11 = u;
        w00 = 1.0 - v;
        w10 = 0.0;
    }
    Rgbd o;
    o.r = w00 * v00.r + w10 * v10.r + w11 * v11.r + w01 * v01.r;
    o.g = w00 * v00.g + w10 * v10.g + w11 * v11.g + w01 * v01.g;
    o.b = w00 * v00.b + w10 * v10.b + w11 * v11.b + w01 * v01.b;
    return o;
}

static void testField()
{
    section("G. Smooth field demo: 80x45 grid (7,200 triangles), 640x360, 1x vs 2x");
    const int W = 640, H = 360, cols = 80, rows = 45;
    const std::vector<OFRasterVertex> tris = makeFieldTriangles(cols, rows, float(W), float(H));
    CHECK(tris.size() == size_t(cols) * rows * 6, "field: 7,200 triangles generated");

    QImage img1, img2;
    for (int ss = 1; ss <= 2; ++ss) {
        OFSurfaceRaster r(W, H, ss);
        for (size_t i = 0; i + 2 < tris.size(); i += 3)
            r.addTriangle(tris[i], tris[i + 1], tris[i + 2]);
        CHECK(r.triangleCount() == cols * rows * 2, QString("field ss=%1: all 7,200 triangles accepted").arg(ss));
        const QImage img = r.image();
        // every output pixel must be opaque: no cracks across cells or diagonals
        const AlphaStats st = alphaStats(img);
        CHECK(st.opaque == W * H && st.transparent == 0 && st.partial == 0,
              QString("field ss=%1: every pixel opaque (no cracks at shared edges)").arg(ss));
        // colour accuracy against the piecewise-linear field at 400 sample centres
        quint64 seed = 0x9E3779B97F4A7C15ull;
        double worst = 0.0;
        int outliers = 0;
        const double tol = (ss == 2) ? 4.0 : 2.0;
        for (int k = 0; k < 400; ++k) {
            seed ^= seed << 13; seed ^= seed >> 7; seed ^= seed << 17;
            const double px = 1.0 + double((seed >> 11) % (W - 2)) + 0.5;
            seed ^= seed << 13; seed ^= seed >> 7; seed ^= seed << 17;
            const double py = 1.0 + double((seed >> 11) % (H - 2)) + 0.5;
            const int xi = int(px);
            const int yi = int(py);
            const Rgbd e = fieldExpected(px, py, cols, rows, float(W), float(H));
            const Px p = rawPx(img, xi, yi);
            const double d = std::max(std::fabs(e.r - p.r), std::max(std::fabs(e.g - p.g), std::fabs(e.b - p.b)));
            worst = std::max(worst, d);
            if (d > tol)
                ++outliers;
        }
        const int maxDiff = maxHorizontalDiff(img);
        std::printf("  field ss=%d: max |colour error| vs piecewise-linear field = %.2f (tol %.0f, outliers=%d), max horizontal neighbour diff = %d\n",
                    ss, worst, tol, outliers, maxDiff);
        CHECK(outliers == 0, QString("field ss=%1: 400 sampled pixels match the analytic piecewise-linear field").arg(ss));
        CHECK(maxDiff <= 16, QString("field ss=%1: smooth horizontal gradient (max neighbour channel diff <= 16)").arg(ss));
        if (ss == 1)
            img1 = img;
        else
            img2 = img;
    }
    savePng(img1, "field_1x.png");
    savePng(img2, "field_2x.png");
    savePng(makeSheet(QVector<QImage>{ img1, img2 }), "field_1x_vs_2x.png");
}

// ---------------------------------------------------------------------------
// Performance
// ---------------------------------------------------------------------------

// Regular 200x100 grid => 40,000 triangles tiling 1920x1080.
static std::vector<OFRasterVertex> makeMeshBench(int cols, int rows, float W, float H)
{
    std::vector<OFRasterVertex> grid(size_t(cols + 1) * (rows + 1));
    for (int j = 0; j <= rows; ++j) {
        for (int i = 0; i <= cols; ++i) {
            const float x = W * float(i) / float(cols);
            const float y = H * float(j) / float(rows);
            const float u = x / W;
            const float v = y / H;
            OFRasterVertex o;
            o.x = x;
            o.y = y;
            o.z = 0.5f + 0.25f * std::sin(6.2831853f * 1.3f * u) * std::cos(6.2831853f * 0.8f * v);
            o.r = 30.0f + 210.0f * u;
            o.g = 60.0f + 160.0f * v;
            o.b = 230.0f - 150.0f * u * v;
            grid[size_t(j) * (cols + 1) + i] = o;
        }
    }
    std::vector<OFRasterVertex> tris;
    tris.reserve(size_t(cols) * rows * 6);
    for (int j = 0; j < rows; ++j) {
        for (int i = 0; i < cols; ++i) {
            const OFRasterVertex &v00 = grid[size_t(j) * (cols + 1) + i];
            const OFRasterVertex &v10 = grid[size_t(j) * (cols + 1) + i + 1];
            const OFRasterVertex &v01 = grid[size_t(j + 1) * (cols + 1) + i];
            const OFRasterVertex &v11 = grid[size_t(j + 1) * (cols + 1) + i + 1];
            tris.push_back(v00); tris.push_back(v10); tris.push_back(v11);
            tris.push_back(v00); tris.push_back(v11); tris.push_back(v01);
        }
    }
    return tris;
}

// Random right triangles with legs in [minLeg, maxLeg] pixels, placed fully
// inside the screen at a random position, with random per-vertex depth and
// per-vertex colours.  Every triangle is accepted and the overdraw grows with
// the square of the leg size.
static std::vector<OFRasterVertex> makeRandomBench(int count, quint64 seed, float minLeg, float maxLeg, float W, float H)
{
    Rng rng(seed);
    std::vector<OFRasterVertex> v;
    v.reserve(size_t(count) * 3);
    for (int i = 0; i < count; ++i) {
        const float w = minLeg + rng.unit() * (maxLeg - minLeg);
        const float h = minLeg + rng.unit() * (maxLeg - minLeg);
        const float x0 = rng.unit() * (W - w);
        const float y0 = rng.unit() * (H - h);
        const float zb = rng.unit() * 2.0f - 1.0f;
        OFRasterVertex a, b, c;
        a.x = x0; a.y = y0;
        b.x = x0 + w; b.y = y0;
        c.x = x0; c.y = y0 + h;
        a.z = zb + (rng.unit() - 0.5f) * 0.3f;
        b.z = zb + (rng.unit() - 0.5f) * 0.3f;
        c.z = zb + (rng.unit() - 0.5f) * 0.3f;
        a.r = rng.unit() * 255.0f; a.g = rng.unit() * 255.0f; a.b = rng.unit() * 255.0f;
        b.r = rng.unit() * 255.0f; b.g = rng.unit() * 255.0f; b.b = rng.unit() * 255.0f;
        c.r = rng.unit() * 255.0f; c.g = rng.unit() * 255.0f; c.b = rng.unit() * 255.0f;
        v.push_back(a);
        v.push_back(b);
        v.push_back(c);
    }
    return v;
}

struct BenchResult
{
    double addMs = 0.0;
    double imageMs = 0.0;
    double clearMs = 0.0;
    int requested = 0;
    int accepted = 0;
    double opaqueFraction = 0.0;
};

static BenchResult runBench(int W, int H, int ss, const std::vector<OFRasterVertex> &verts, int reps)
{
    BenchResult b;
    b.requested = int(verts.size() / 3);
    const OFRasterVertex *vp = verts.data();
    const int n = b.requested;
    OFSurfaceRaster r(W, H, ss);

    // warm-up (also lets the CPU clock ramp up)
    for (int i = 0; i < n; ++i)
        r.addTriangle(vp[3 * i], vp[3 * i + 1], vp[3 * i + 2]);
    (void)r.image();

    {
        QElapsedTimer tc;
        tc.start();
        for (int k = 0; k < 5; ++k)
            r.clear();
        b.clearMs = tc.nsecsElapsed() / 1e6 / 5.0;
    }

    double best = 1e30;
    for (int rep = 0; rep < reps; ++rep) {
        r.clear();
        QElapsedTimer t;
        t.start();
        for (int i = 0; i < n; ++i)
            r.addTriangle(vp[3 * i], vp[3 * i + 1], vp[3 * i + 2]);
        const double ms = t.nsecsElapsed() / 1e6;
        if (ms < best)
            best = ms;
    }
    b.addMs = best;
    b.accepted = r.triangleCount();

    QElapsedTimer ti;
    ti.start();
    const QImage img = r.image();
    b.imageMs = ti.nsecsElapsed() / 1e6;

    qint64 opaque = 0;
    const qint64 total = qint64(img.width()) * img.height();
    for (int y = 0; y < img.height(); ++y) {
        const QRgb *p = reinterpret_cast<const QRgb *>(img.constScanLine(y));
        for (int x = 0; x < img.width(); ++x)
            if ((p[x] >> 24) == 255)
                ++opaque;
    }
    b.opaqueFraction = total > 0 ? double(opaque) / double(total) : 0.0;
    return b;
}

static void printBench(const char *name, int W, int H, int ss, const BenchResult &b, const char *note)
{
    std::printf("[perf] %-18s %dx%d ss=%d  %5d tris (accepted %5d)  addTriangle %7.2f ms  image() %6.2f ms  clear() %5.2f ms  opaque %5.1f%%  %s\n",
                name, W, H, ss, b.requested, b.accepted, b.addMs, b.imageMs, b.clearMs,
                100.0 * b.opaqueFraction, note ? note : "");
    std::fflush(stdout);
}

static void testPerformance()
{
    section("PERF. 1920x1080, 40,000 triangles, release build, best of runs");
    const int W = 1920, H = 1080;
    bool ok = true;

    // --- A. Realistic 40k-triangle field mesh: 200x100 cells tiling the
    //        screen, ~52 px^2 per triangle, every pixel covered once.
    const std::vector<OFRasterVertex> mesh = makeMeshBench(200, 100, float(W), float(H));
    CHECK(mesh.size() == 40000 * 3, "mesh bench: 40,000 triangles generated");
    const BenchResult mesh1 = runBench(W, H, 1, mesh, 8);
    printBench("mesh-40k", W, H, 1, mesh1, "regular grid, tiling the screen");
    const BenchResult mesh2 = runBench(W, H, 2, mesh, 2);
    printBench("mesh-40k", W, H, 2, mesh2, "same, supersampled");
    CHECK(mesh1.accepted == 40000, "mesh bench: all 40,000 triangles accepted");
    CHECK(mesh1.opaqueFraction > 0.9999, "mesh bench: screen fully covered");
    CHECK(mesh1.addMs < 150.0, QString("mesh-40k ss=1: addTriangle %1 ms < 150 ms").arg(mesh1.addMs, 0, 'f', 2));

    // --- B. 40,000 random small triangles: legs 8..18 px (mean 13 px,
    //        ~85 px^2 each => about 1.6x screen overdraw), random position,
    //        per-vertex depth and colours.  This is the random counterpart of
    //        the target workload ("40,000 small triangles").
    const std::vector<OFRasterVertex> small = makeRandomBench(40000, 0xC0FFEE123456789ull, 8.0f, 18.0f, float(W), float(H));
    CHECK(small.size() == 40000 * 3, "random bench: 40,000 triangles generated");
    const BenchResult sm1 = runBench(W, H, 1, small, 10);
    printBench("random-40k", W, H, 1, sm1, "random legs 8..18 px, ~1.6x overdraw");
    const BenchResult sm2 = runBench(W, H, 2, small, 2);
    printBench("random-40k", W, H, 2, sm2, "same, supersampled");
    CHECK(sm1.accepted == 40000, "random bench: all 40,000 triangles accepted");
    CHECK(sm1.opaqueFraction > 0.70, "random bench: screen > 70% covered");
    CHECK(sm1.addMs < 150.0, QString("random-40k ss=1: addTriangle %1 ms < 150 ms").arg(sm1.addMs, 0, 'f', 2));
    ok = ok && (sm1.addMs < 150.0);

    // --- C. Heavy-overdraw stress: 40,000 random triangles with legs 32..64 px
    //        (mean 48 px, ~1,150 px^2 each => about 22x screen overdraw, random
    //        z so the depth test is maximally unpredictable).  This is much
    //        heavier than the target workload; timings are reported for
    //        scaling and only given a generous sanity bound.
    const std::vector<OFRasterVertex> stress = makeRandomBench(40000, 0x5EEDBEEF987654ull, 32.0f, 64.0f, float(W), float(H));
    const BenchResult st1 = runBench(W, H, 1, stress, 8);
    printBench("stress-40k", W, H, 1, st1, "random legs 32..64 px, ~22x overdraw (heavy)");
    const BenchResult st2 = runBench(W, H, 2, stress, 2);
    printBench("stress-40k", W, H, 2, st2, "same, supersampled");
    CHECK(st1.accepted == 40000, "stress bench: all 40,000 triangles accepted");
    CHECK(st1.opaqueFraction > 0.95, "stress bench: screen > 95% covered");
    CHECK(st1.addMs < 2000.0, QString("stress-40k ss=1: sanity bound %1 ms < 2000 ms").arg(st1.addMs, 0, 'f', 2));

    // --- D. large overlapping triangles (scaling reference, not part of the target)
    if (!g_quick) {
        const std::vector<OFRasterVertex> large = makeRandomBench(40000, 0x5EEDBEEF987654ull, 80.0f, 128.0f, float(W), float(H));
        const BenchResult lg1 = runBench(W, H, 1, large, 1);
        printBench("large-40k", W, H, 1, lg1, "random legs 80..128 px, ~105x overdraw (reference)");
        const BenchResult lg2 = runBench(W, H, 2, large, 1);
        printBench("large-40k", W, H, 2, lg2, "same, supersampled");
    }

    std::printf("  summary: mesh-40k %.1f ms (1x) / %.1f ms (2x); random-40k %.1f ms (1x) / %.1f ms (2x); "
                "stress-40k %.1f ms (1x) / %.1f ms (2x)\n",
                mesh1.addMs, mesh2.addMs, sm1.addMs, sm2.addMs, st1.addMs, st2.addMs);
    std::printf("  2x vs 1x: mesh %.2fx, random %.2fx, stress %.2fx; image() 2x downsample: %.2f / %.2f / %.2f ms\n",
                mesh1.addMs > 0 ? mesh2.addMs / mesh1.addMs : 0.0,
                sm1.addMs > 0 ? sm2.addMs / sm1.addMs : 0.0,
                st1.addMs > 0 ? st2.addMs / st1.addMs : 0.0,
                mesh2.imageMs, sm2.imageMs, st2.imageMs);
    std::printf("  target: 40,000 triangles, 1920x1080, ss=1, addTriangle total < 150 ms -> checked on mesh-40k and random-40k\n");
    CHECK(ok, "performance target: 40,000-triangle target workloads, ss=1, < 150 ms");
}

// ---------------------------------------------------------------------------
// main
// ---------------------------------------------------------------------------

int main(int argc, char **argv)
{
    if (qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM"))
        qputenv("QT_QPA_PLATFORM", "offscreen");
    QGuiApplication app(argc, argv);

    g_imgDir = QString::fromUtf8(OFSR_TEST_IMAGE_DIR);
    const QStringList args = QCoreApplication::arguments();
    for (int i = 1; i < args.size(); ++i) {
        if (args[i] == QLatin1String("--out") && i + 1 < args.size())
            g_imgDir = args[++i];
        else if (args[i] == QLatin1String("--quick"))
            g_quick = true;
    }
    if (g_imgDir.isEmpty())
        g_imgDir = QDir::current().filePath("images");
    QDir().mkpath(g_imgDir);
    g_imgDir = QDir(g_imgDir).absolutePath();

    std::printf("OFSurfaceRaster self-test\n");
    std::printf("  Qt %s, %s build, images -> %s\n", qVersion(),
#ifdef QT_NO_DEBUG
                "release",
#else
                "debug",
#endif
                qPrintable(g_imgDir));
    if (g_quick)
        std::printf("  --quick: skipping the optional large-triangle timing run\n");

    testGradient();
    testGradientQuad();
    testOcclusion();
    testAlpha();
    testSupersampling();
    testDifferential();
    testField();
    testRobustness();
    testReuse();
    testPerformance();

    std::printf("\n=== SUMMARY: %d checks, %d failure(s) ===\n", g_checks, g_fails);
    std::fflush(stdout);
    return g_fails == 0 ? 0 : 1;
}
