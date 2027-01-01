#ifndef OFCOLORMAP_H
#define OFCOLORMAP_H

#include <QColor>
#include <QList>
#include <QString>
#include <QStringList>
#include <QVector>

// ParaView-style colour presets for the Mesh Scene scalar colouring.
//
// This module deliberately depends on QtGui/QtCore only (no QtWidgets), so it
// can be reused by the mesh scene, the "Choose Preset" dialog and any exporter.
// The colour tables are fixed, curated approximations of ParaView's own LUTs
// (ColorMaps.json); "Cool to Warm" is the same ramp the mesh scene has always
// used (see wbmeshscene.cpp, fieldColorAt()).
//
// A map is a list of stops with positions in [0, 1] and 8-bit sRGB colours.
// OFColorMap::colorAt() clamps t, optionally mirrors it (1 - t) and linearly
// interpolates between the two surrounding stops in RGB.

struct OFColorMapStop
{
    double pos;   // Position in [0, 1], ascending.
    QColor color; // Stop colour (opaque).
};

struct OFColorMap
{
    QString name;                    // Display name / lookup key, e.g. "Cool to Warm".
    QVector<OFColorMapStop> stops;   // 7..17 stops covering 0..1.

    // Colour at t.  t is clamped to [0, 1]; NaN counts as 0.  With inverted
    // set, the ramp is mirrored (t is replaced by 1 - t) before interpolation,
    // so colorAt(0, true) == colorAt(1, false).  Returns an invalid QColor
    // only if the map has no stops at all.
    QColor colorAt(double t, bool inverted = false) const;
};

// Static registry of the built-in presets.  All accessors are thread-safe
// after the first call (the table is constructed once, as a function-local
// static, and never mutated).
class OFColorMaps
{
public:
    // Presets in ParaView "Choose Preset" order:
    //   Fast, Turbo, Cool to Warm, Cool to Warm (Extended), Black-Body Radiation,
    //   X Ray, Inferno (matplotlib), Black, Blue and White, Blue Orange
    //   (divergent), Viridis (matplotlib), Cold and Hot, Linear Green (Gr4L),
    //   Rainbow Desaturated, Blue - Green - Orange, Rainbow Uniform,
    //   Yellow - Gray - Blue.
    static const QList<OFColorMap> &presets();

    // Exact, case-sensitive lookup by name.  Returns nullptr when not found;
    // otherwise a pointer into the static presets() list (valid for the
    // lifetime of the process).
    static const OFColorMap *find(const QString &name);

    // All preset names, in presets() order.
    static QStringList names();

    // Colour for a preset name.  Unknown names fall back to Cool to Warm, so
    // a persisted/unknown setting never leaves the mesh uncoloured.  Calls
    // colorAt(t, inverted) on the resolved map.
    static QColor colorAt(const QString &name, double t, bool inverted = false);

    // "Cool to Warm" — the mesh scene's historical default.
    static QString defaultPresetName();

    // True when name exactly matches a preset (ASCII case matters).
    static bool isKnown(const QString &name);
};

#endif // OFCOLORMAP_H
