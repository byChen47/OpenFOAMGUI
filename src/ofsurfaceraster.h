#ifndef OFSURFACERASTER_H
#define OFSURFACERASTER_H

// OFSurfaceRaster - small self-contained software triangle rasterizer used by
// the Mesh Scene (Point Data smooth shading, Slice/Clip polygons).
//
// Dependencies: QtGui (QImage) + QtCore only, C++17.  No Widgets, no OpenGL,
// no other project files.  Single threaded; not re-entrant on one instance.
//
// Conventions
// -----------
// * Vertices are given in OUTPUT pixel coordinates: x grows to the right,
//   y grows downwards, both in [0, width] x [0, height] for the visible area.
//   Pixel (i, j) is sampled at its centre (i + 0.5, j + 0.5).
// * z is a depth value where LARGER means CLOSER to the camera (the same
//   convention as WbMeshScene's camera-space depth).  The depth buffer is
//   cleared to -infinity and a pixel is written only when the interpolated z
//   is STRICTLY greater than the stored depth; equal depths keep the colour
//   that was drawn first.
// * r/g/b are sRGB byte values in 0..255 (clamped on input) and are
//   interpolated linearly in screen space (Gouraud shading): no gamma
//   correction and no perspective-correct interpolation are applied.
// * Coverage uses the top-left fill rule on pixel centres.  Adjacent
//   triangles that share an edge therefore cover a boundary pixel exactly
//   once (no cracks, no double blending), provided the shared vertices are
//   bit-identical.
// * alpha is a per-triangle coverage in 0..1 (clamped; NaN -> 0).  alpha == 1
//   uses the opaque fast path; alpha < 1 blends the triangle over the
//   existing pixel (source-over, premultiplied) and, when it passes the depth
//   test, still writes its depth - including alpha == 0, which leaves the
//   colour untouched but claims depth (as specified for alpha < 1).
// * Triangles with non-finite vertex fields (x, y, z, r, g, b), zero /
//   negligible area, or that cannot touch any pixel centre are ignored and
//   not counted by triangleCount().  Huge out-of-range coordinates are
//   clamped safely by the bounding-box test.
//
// Supersampling
// -------------
// supersample == 2 rasterizes into a 2x larger internal buffer (4 samples per
// output pixel) and image() box-filters 2x2 premultiplied samples down to the
// output size.  Output coordinates stay in output pixels; only sample
// density changes.  image() caches the result until the next clear() or
// addTriangle(); repeated image() calls do not downsample again.  Returned
// QImages are implicitly shared copies and stay valid (unchanged) after the
// rasterizer is drawn into again.
//
// Limits: output dimensions are clamped to [1, 16384]; if width*height
// exceeds 32 Mi pixels both sides are scaled down proportionally, and the
// 2x supersampling is dropped when the internal sample count would exceed
// 64 Mi samples (e.g. 8K output at 2x).  Normal desktop sizes are unaffected.

#include <QImage>
#include <QVector>

struct OFRasterVertex
{
    float x = 0.0f;   // output-pixel coordinates
    float y = 0.0f;
    float z = 0.0f;   // depth: larger = closer to the camera
    float r = 0.0f;   // 0..255 (sRGB values, interpolated linearly in screen space)
    float g = 0.0f;
    float b = 0.0f;
};

class OFSurfaceRaster
{
public:
    // width/height are the OUTPUT dimensions in pixels.  supersample is
    // clamped to 1 or 2 (values <= 1 mean no supersampling).
    explicit OFSurfaceRaster(int width, int height, int supersample = 1);

    // Reset to a fully transparent image: colour = 0, depth = -infinity,
    // triangle counter / isEmpty() reset, cached image dropped.  Buffers are
    // reused; nothing is reallocated.
    void clear();

    // True when no pixel has been drawn (depth test passed with alpha > 0)
    // since construction or the last clear().
    bool isEmpty() const;

    // Rasterize one triangle (see conventions above).  Does not allocate;
    // all buffers are owned by the rasterizer.  alpha is clamped to 0..1.
    void addTriangle(const OFRasterVertex &a, const OFRasterVertex &b,
                     const OFRasterVertex &c, float alpha = 1.0f);

    // Number of triangles accepted for rasterization since construction or
    // the last clear(): non-finite / degenerate / fully off-screen triangles
    // are not counted (a triangle whose bounding box overlaps the image is
    // counted even if it happens to cover no pixel centre).
    int triangleCount() const;

    // Final outputWidth() x outputHeight() image, QImage::Format_ARGB32_Premultiplied,
    // transparent background.  With supersampling this downscales once and
    // caches the result.
    QImage image() const;

    int outputWidth() const;
    int outputHeight() const;

private:
    int m_width = 1;        // output size
    int m_height = 1;
    int m_ss = 1;           // 1 or 2
    int m_sw = 1;           // internal (supersampled) size
    int m_sh = 1;
    QImage m_color;         // m_sw x m_sh, Format_ARGB32_Premultiplied, premultiplied
    QVector<float> m_depth; // m_sw * m_sh, cleared to -infinity
    mutable QImage m_cache; // final image, valid while m_cacheValid
    mutable bool m_cacheValid = false;
    int m_triangleCount = 0;
    bool m_hasContent = false;
};

#endif // OFSURFACERASTER_H
