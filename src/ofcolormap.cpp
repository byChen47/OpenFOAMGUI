#include "ofcolormap.h"

#include <QtGlobal>

#include <cmath>
#include <initializer_list>

// Colour tables for the Mesh Scene.
//
// Source data: ParaView's preset definitions (Remoting/Views/ColorMaps.json,
// the ColorMaps.json distributed with ParaView/VTK under their BSD-3-Clause
// licence).  Each preset was evaluated with the same interpolation space
// ParaView uses for it (RGB or CIELAB - see vtkColorTransferFunction), then
// reduced to 7..17 opaque 8-bit sRGB stops:
//
//   * Cool to Warm keeps the five control colours of fieldColorAt() in
//     wbmeshscene.cpp sampled at 17 uniform positions, so the ramp is the same
//     as the mesh scene's historical one (exact at 0, 0.25, 0.5, 0.75, 1 and
//     within one 8-bit step everywhere else).
//   * Turbo is sampled uniformly at 17 positions of the 256-point table.
//   * Maps with a few piecewise-linear RGB control points (Black-Body
//     Radiation, X Ray, Black, Blue and White, Cold and Hot, Rainbow
//     Desaturated) keep those control points, plus regular fillers, so they
//     match ParaView's LUT to 8-bit rounding (max 1/255).
//   * The remaining presets use 17 stops chosen adaptively (greedy placement
//     at the largest deviation from the full official curve).  Measured
//     against ParaView's LUT at 1001 samples, the maximum channel error stays
//     below 12/255 (mean below 4/255) even for the Lab-interpolated maps with
//     sharp features.  Two of them have a duplicate control point in
//     ParaView's data (a step at t = 0.5 for Cool to Warm (Extended), at
//     t ~ 0.328 for Yellow - Gray - Blue); the pair of closely spaced stops
//     preserves that step.
//
// OFColorMap::colorAt() is a plain piecewise-linear RGB interpolation, so a
// denser stop list simply gives a smoother ramp.  When editing a preset keep
// the positions ascending in [0, 1] with the first stop at 0 and the last at 1.
namespace
{

OFColorMap makeMap(const QString &name, std::initializer_list<OFColorMapStop> stops)
{
    OFColorMap map;
    map.name = name;
    map.stops = QVector<OFColorMapStop>(stops);
    return map;
}

QList<OFColorMap> buildPresets()
{
    QList<OFColorMap> presets;
    presets.reserve(16);
    // ParaView "Fast" (Lab-interpolated, 9 control points; 17 stops placed adaptively)
    presets.append(makeMap(QStringLiteral("Fast"), {
        { 0.00000, QColor( 14,  14, 120) },
        { 0.02734, QColor( 26,  32, 133) },
        { 0.06738, QColor( 39,  56, 153) },
        { 0.17139, QColor( 62, 117, 206) },
        { 0.23145, QColor( 78, 151, 224) },
        { 0.29834, QColor( 91, 190, 243) },
        { 0.32520, QColor(112, 199, 242) },
        { 0.35498, QColor(132, 210, 240) },
        { 0.43213, QColor(175, 237, 234) },
        { 0.46289, QColor(202, 239, 217) },
        { 0.50000, QColor(229, 241, 196) },
        { 0.54053, QColor(238, 228, 166) },
        { 0.58838, QColor(244, 213, 130) },
        { 0.70605, QColor(237, 159,  80) },
        { 0.84766, QColor(204,  90,  41) },
        { 0.94824, QColor(169,  48,  34) },
        { 1.00000, QColor(150,  20,  30) }
    }));

    // Google Turbo (Mikhailov), 256-point table sampled uniformly at 17 stops
    presets.append(makeMap(QStringLiteral("Turbo"), {
        { 0.00000, QColor( 48,  18,  59) },
        { 0.06250, QColor( 64,  64, 161) },
        { 0.12500, QColor( 70, 107, 227) },
        { 0.18750, QColor( 66, 147, 255) },
        { 0.25000, QColor( 41, 187, 236) },
        { 0.31250, QColor( 24, 220, 195) },
        { 0.37500, QColor( 49, 242, 153) },
        { 0.43750, QColor(107, 253, 100) },
        { 0.50000, QColor(163, 253,  60) },
        { 0.56250, QColor(204, 237,  52) },
        { 0.62500, QColor(237, 208,  58) },
        { 0.68750, QColor(253, 174,  53) },
        { 0.75000, QColor(251, 128,  34) },
        { 0.81250, QColor(236,  82,  15) },
        { 0.87500, QColor(210,  49,   5) },
        { 0.93750, QColor(172,  23,   1) },
        { 1.00000, QColor(122,   4,   3) }
    }));

    // Moreland diverging ramp - same ramp as fieldColorAt() in wbmeshscene.cpp (17 uniform stops)
    presets.append(makeMap(QStringLiteral("Cool to Warm"), {
        { 0.00000, QColor( 59,  76, 192) },
        { 0.06250, QColor( 74,  94, 200) },
        { 0.12500, QColor( 90, 112, 208) },
        { 0.18750, QColor(105, 130, 216) },
        { 0.25000, QColor(120, 148, 224) },
        { 0.31250, QColor(145, 166, 223) },
        { 0.37500, QColor(170, 184, 222) },
        { 0.43750, QColor(196, 203, 222) },
        { 0.50000, QColor(221, 221, 221) },
        { 0.56250, QColor(227, 205, 197) },
        { 0.62500, QColor(233, 188, 173) },
        { 0.68750, QColor(239, 172, 149) },
        { 0.75000, QColor(245, 156, 125) },
        { 0.81250, QColor(229, 118, 103) },
        { 0.87500, QColor(212,  80,  82) },
        { 0.93750, QColor(196,  42,  60) },
        { 1.00000, QColor(180,   4,  38) }
    }));

    // ParaView "Cool to Warm (Extended)" (Lab-interpolated, 35 control points incl. a step at 0.5; 17 adaptive stops)
    presets.append(makeMap(QStringLiteral("Cool to Warm (Extended)"), {
        { 0.00000, QColor(  0,   0,  89) },
        { 0.15625, QColor( 41,  86, 138) },
        { 0.21875, QColor( 61, 116, 153) },
        { 0.31250, QColor( 99, 167, 191) },
        { 0.37500, QColor(146, 209, 224) },
        { 0.46875, QColor(210, 244, 247) },
        { 0.50000, QColor(252, 245, 230) },
        { 0.50049, QColor(240, 251, 251) },
        { 0.52002, QColor(252, 241, 217) },
        { 0.59375, QColor(242, 187, 150) },
        { 0.68750, QColor(224, 117,  90) },
        { 0.71875, QColor(214,  99,  73) },
        { 0.75000, QColor(194,  75,  54) },
        { 0.84375, QColor(153,  24,  24) },
        { 0.90625, QColor(128,  13,  32) },
        { 0.93750, QColor(115,  14,  44) },
        { 1.00000, QColor( 89,  18,  54) }
    }));

    // ParaView "Black-Body Radiation" (4 control points, piecewise linear RGB; 11 stops)
    presets.append(makeMap(QStringLiteral("Black-Body Radiation"), {
        { 0.00000, QColor(  0,   0,   0) },
        { 0.10000, QColor( 58,   0,   0) },
        { 0.20000, QColor(115,   0,   0) },
        { 0.30000, QColor(173,   0,   0) },
        { 0.40000, QColor(230,   0,   0) },
        { 0.50000, QColor(230,  58,   0) },
        { 0.60000, QColor(230, 115,   0) },
        { 0.70000, QColor(230, 173,   0) },
        { 0.80000, QColor(230, 230,   0) },
        { 0.90000, QColor(243, 243, 128) },
        { 1.00000, QColor(255, 255, 255) }
    }));

    // ParaView "X Ray" (white at 0 -> black at 1; 9 stops)
    presets.append(makeMap(QStringLiteral("X Ray"), {
        { 0.00000, QColor(255, 255, 255) },
        { 0.12500, QColor(223, 223, 223) },
        { 0.25000, QColor(191, 191, 191) },
        { 0.37500, QColor(159, 159, 159) },
        { 0.50000, QColor(128, 128, 128) },
        { 0.62500, QColor( 96,  96,  96) },
        { 0.75000, QColor( 64,  64,  64) },
        { 0.87500, QColor( 32,  32,  32) },
        { 1.00000, QColor(  0,   0,   0) }
    }));

    // matplotlib "inferno" (ParaView ColorMaps.json name: Inferno; 256-point table, 17 adaptive stops)
    presets.append(makeMap(QStringLiteral("Inferno (matplotlib)"), {
        { 0.00000, QColor(  0,   0,   4) },
        { 0.07080, QColor( 13,   8,  41) },
        { 0.11377, QColor( 28,  12,  67) },
        { 0.16846, QColor( 52,  10,  95) },
        { 0.21973, QColor( 74,  12, 107) },
        { 0.28613, QColor(101,  21, 110) },
        { 0.34863, QColor(127,  30, 108) },
        { 0.41602, QColor(154,  40, 101) },
        { 0.56104, QColor(209,  69,  69) },
        { 0.67822, QColor(239, 110,  33) },
        { 0.75293, QColor(249, 142,   9) },
        { 0.78809, QColor(252, 159,   7) },
        { 0.83545, QColor(251, 182,  27) },
        { 0.89404, QColor(247, 211,  64) },
        { 0.92529, QColor(243, 227,  89) },
        { 0.95703, QColor(241, 241, 121) },
        { 1.00000, QColor(252, 255, 164) }
    }));

    // ParaView "Black, Blue and White" (4 control points, piecewise linear RGB; 7 stops)
    presets.append(makeMap(QStringLiteral("Black, Blue and White"), {
        { 0.00000, QColor(  0,   0,   0) },
        { 0.16650, QColor(  0,   0,  64) },
        { 0.33300, QColor(  0,   0, 128) },
        { 0.49950, QColor(  0,  64, 192) },
        { 0.66600, QColor(  0, 128, 255) },
        { 0.83300, QColor(127, 192, 255) },
        { 1.00000, QColor(255, 255, 255) }
    }));

    // ParaView "Blue Orange (divergent)" (Lab-interpolated, 46 control points; 17 adaptive stops)
    presets.append(makeMap(QStringLiteral("Blue Orange (divergent)"), {
        { 0.00000, QColor( 22,   1,  76) },
        { 0.05518, QColor( 27,  13, 130) },
        { 0.07324, QColor( 10,  10, 143) },
        { 0.12988, QColor( 14,  62, 173) },
        { 0.30273, QColor(  6, 181, 212) },
        { 0.35156, QColor( 18, 218, 222) },
        { 0.39209, QColor(111, 240, 222) },
        { 0.43652, QColor(168, 250, 215) },
        { 0.49268, QColor(233, 252, 239) },
        { 0.50098, QColor(254, 255, 248) },
        { 0.53271, QColor(253, 246, 182) },
        { 0.63672, QColor(237, 198,  71) },
        { 0.70020, QColor(224, 158,  43) },
        { 0.82471, QColor(201,  68,  24) },
        { 0.87500, QColor(176,  32,  16) },
        { 0.96680, QColor(102,   1,  26) },
        { 1.00000, QColor( 48,   0,  18) }
    }));

    // matplotlib "viridis" (ParaView ColorMaps.json name: Viridis; 256-point table, 17 adaptive stops)
    presets.append(makeMap(QStringLiteral("Viridis (matplotlib)"), {
        { 0.00000, QColor( 68,   1,  84) },
        { 0.05518, QColor( 72,  22, 104) },
        { 0.11377, QColor( 72,  41, 121) },
        { 0.17236, QColor( 68,  59, 132) },
        { 0.22363, QColor( 62,  75, 137) },
        { 0.35303, QColor( 46, 109, 142) },
        { 0.50586, QColor( 32, 146, 140) },
        { 0.56055, QColor( 31, 159, 136) },
        { 0.60400, QColor( 35, 169, 131) },
        { 0.63525, QColor( 42, 176, 127) },
        { 0.66650, QColor( 53, 183, 121) },
        { 0.74121, QColor( 88, 199, 101) },
        { 0.81982, QColor(134, 213,  73) },
        { 0.90576, QColor(192, 223,  37) },
        { 0.93359, QColor(211, 226,  27) },
        { 0.96484, QColor(231, 228,  25) },
        { 1.00000, QColor(253, 231,  37) }
    }));

    // ParaView "Cold and Hot" (5 control points, piecewise linear RGB; 13 stops)
    presets.append(makeMap(QStringLiteral("Cold and Hot"), {
        { 0.00000, QColor(  0, 255, 255) },
        { 0.10000, QColor(  0, 198, 255) },
        { 0.20000, QColor(  0, 142, 255) },
        { 0.30000, QColor(  0,  85, 255) },
        { 0.40000, QColor(  0,  28, 255) },
        { 0.45000, QColor(  0,   0, 255) },
        { 0.50000, QColor(  0,   0, 128) },
        { 0.55000, QColor(255,   0,   0) },
        { 0.65000, QColor(255,  57,   0) },
        { 0.75000, QColor(255, 113,   0) },
        { 0.85000, QColor(255, 170,   0) },
        { 0.95000, QColor(255, 227,   0) },
        { 1.00000, QColor(255, 255,   0) }
    }));

    // ParaView "Linear Green (Gr4L)" (Lab-interpolated, 21 control points; 17 adaptive stops)
    presets.append(makeMap(QStringLiteral("Linear Green (Gr4L)"), {
        { 0.00000, QColor( 14,  28,  31) },
        { 0.10010, QColor( 22,  59,  56) },
        { 0.14990, QColor( 24,  71,  64) },
        { 0.19971, QColor( 28,  89,  71) },
        { 0.25000, QColor( 29, 102,  71) },
        { 0.30029, QColor( 30, 115,  69) },
        { 0.37598, QColor( 30, 129,  57) },
        { 0.45410, QColor( 28, 141,  38) },
        { 0.50000, QColor( 21, 150,  21) },
        { 0.54980, QColor( 28, 161,  13) },
        { 0.64990, QColor( 81, 184,  29) },
        { 0.69971, QColor(110, 194,  41) },
        { 0.79980, QColor(170, 214,  75) },
        { 0.85010, QColor(200, 224, 101) },
        { 0.89990, QColor(226, 235, 136) },
        { 0.94971, QColor(245, 242, 171) },
        { 1.00000, QColor(255, 251, 230) }
    }));

    // ParaView "Rainbow Desaturated" (8 control points, piecewise linear RGB; 8 stops)
    presets.append(makeMap(QStringLiteral("Rainbow Desaturated"), {
        { 0.00000, QColor( 71,  71, 219) },
        { 0.14300, QColor(  0,   0,  92) },
        { 0.28500, QColor(  0, 255, 255) },
        { 0.42900, QColor(  0, 128,   0) },
        { 0.57100, QColor(255, 255,   0) },
        { 0.71400, QColor(255,  97,   0) },
        { 0.85700, QColor(107,   0,   0) },
        { 1.00000, QColor(224,  77,  77) }
    }));

    // ParaView "Blue - Green - Orange" (CIELAB-interpolated, 50 control points; 17 adaptive stops)
    presets.append(makeMap(QStringLiteral("Blue - Green - Orange"), {
        { 0.00000, QColor(212, 232, 250) },
        { 0.07471, QColor(115, 180, 230) },
        { 0.12500, QColor( 63, 146, 209) },
        { 0.16016, QColor( 38, 125, 191) },
        { 0.25000, QColor( 17,  84, 145) },
        { 0.31982, QColor( 29,  64,  89) },
        { 0.34033, QColor( 27,  77,  67) },
        { 0.39014, QColor( 17,  97,  55) },
        { 0.39990, QColor( 16, 102,  45) },
        { 0.47461, QColor( 31, 120,  30) },
        { 0.62988, QColor(151, 186, 102) },
        { 0.67041, QColor(219, 219, 154) },
        { 0.70020, QColor(235, 213, 148) },
        { 0.75000, QColor(230, 186, 126) },
        { 0.84961, QColor(204, 112,  82) },
        { 0.97510, QColor(122,  21,  12) },
        { 1.00000, QColor(115,   2,   0) }
    }));

    // ParaView "Rainbow Uniform" (43 control points, piecewise linear RGB; 17 adaptive stops)
    presets.append(makeMap(QStringLiteral("Rainbow Uniform"), {
        { 0.00000, QColor(  5,  97, 255) },
        { 0.07178, QColor(  5, 130, 232) },
        { 0.14307, QColor(  5, 158, 203) },
        { 0.21387, QColor(  5, 183, 168) },
        { 0.28564, QColor(  5, 212, 127) },
        { 0.35693, QColor(  4, 237,  75) },
        { 0.38086, QColor( 70, 243,  39) },
        { 0.40479, QColor(126, 245,  28) },
        { 0.42871, QColor(164, 249,  12) },
        { 0.50000, QColor(255, 255,   3) },
        { 0.57178, QColor(255, 221,  55) },
        { 0.71436, QColor(255, 147,  55) },
        { 0.78564, QColor(255, 104,  55) },
        { 0.83350, QColor(252,  66,  49) },
        { 0.85693, QColor(253,  38,  54) },
        { 0.92871, QColor(218,  10,  84) },
        { 1.00000, QColor(174,  13, 106) }
    }));

    // ParaView "Yellow - Gray - Blue" (Lab-interpolated, 55 control points incl. a step at 0.328; 17 adaptive stops)
    presets.append(makeMap(QStringLiteral("Yellow - Gray - Blue"), {
        { 0.00000, QColor( 77,  12,  23) },
        { 0.03271, QColor(126,  14,   9) },
        { 0.08203, QColor(189,  58,   1) },
        { 0.13086, QColor(230, 117,   7) },
        { 0.16357, QColor(236, 148,  20) },
        { 0.21289, QColor(243, 196,  63) },
        { 0.24561, QColor(247, 224, 108) },
        { 0.31104, QColor(252, 252, 192) },
        { 0.32764, QColor(252, 252, 219) },
        { 0.32812, QColor(243, 243, 228) },
        { 0.37891, QColor(198, 195, 173) },
        { 0.46387, QColor(137, 129, 113) },
        { 0.65137, QColor( 51,  37,  35) },
        { 0.66846, QColor( 38,  50,  71) },
        { 0.76807, QColor( 78,  99, 126) },
        { 0.96680, QColor(194, 219, 237) },
        { 1.00000, QColor(227, 244, 251) }
    }));

    return presets;
}

} // namespace

// ─────────────────────────────────────────────────────────────────────────────
// OFColorMap
// ─────────────────────────────────────────────────────────────────────────────
QColor OFColorMap::colorAt(double t, bool inverted) const
{
    if (stops.isEmpty())
        return QColor();

    if (std::isnan(t))
        t = 0.0;
    t = qBound(0.0, t, 1.0);
    if (inverted)
        t = 1.0 - t;

    if (t <= stops.first().pos)
        return stops.first().color;
    if (t >= stops.last().pos)
        return stops.last().color;

    for (int i = 1; i < stops.size(); ++i) {
        const OFColorMapStop &hi = stops.at(i);
        if (t <= hi.pos) {
            const OFColorMapStop &lo = stops.at(i - 1);
            const double span = hi.pos - lo.pos;
            const double f = span > 0.0 ? (t - lo.pos) / span : 0.0;
            return QColor(qRound(lo.color.red() + (hi.color.red() - lo.color.red()) * f),
                          qRound(lo.color.green() + (hi.color.green() - lo.color.green()) * f),
                          qRound(lo.color.blue() + (hi.color.blue() - lo.color.blue()) * f));
        }
    }
    return stops.last().color;
}

// ─────────────────────────────────────────────────────────────────────────────
// OFColorMaps
// ─────────────────────────────────────────────────────────────────────────────
const QList<OFColorMap> &OFColorMaps::presets()
{
    static const QList<OFColorMap> table = buildPresets();
    return table;
}

const OFColorMap *OFColorMaps::find(const QString &name)
{
    const QList<OFColorMap> &table = presets();
    for (const OFColorMap &map : table) {
        if (map.name == name)
            return &map;
    }
    return nullptr;
}

QStringList OFColorMaps::names()
{
    QStringList result;
    const QList<OFColorMap> &table = presets();
    result.reserve(table.size());
    for (const OFColorMap &map : table)
        result.append(map.name);
    return result;
}

QColor OFColorMaps::colorAt(const QString &name, double t, bool inverted)
{
    const OFColorMap *map = find(name);
    if (!map)
        map = find(defaultPresetName());
    return map ? map->colorAt(t, inverted) : QColor();
}

QString OFColorMaps::defaultPresetName()
{
    return QStringLiteral("Cool to Warm");
}

bool OFColorMaps::isKnown(const QString &name)
{
    return find(name) != nullptr;
}
