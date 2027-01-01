// Developer utility for OFColorMaps / OFColorMapDialog.
//
// It renders the "Choose Preset" dialog and reference colour sheets offscreen
// to PNG and self-tests the preset table, the dialog defaults, search/invert
// behaviour, painted previews, mouse/keyboard interaction and accept/reject.
//
// Usage (from tests/colormap_preview; the tool forces the offscreen platform
// when QT_QPA_PLATFORM is not already set):
//   colormap_preview --selftest
//   colormap_preview --screenshots [outdir]           (default outdir: screenshots)
//   colormap_preview --overview <out.png>
//   colormap_preview --swatches <outdir>              (16 x 256x16 PNGs + montage)
//   colormap_preview --dialog <out.png> [--preset NAME] [--invert] [--search TEXT]
//                                      [--size WxH] [--hover NAME] [--select NAME]
//
// Offscreen run (Windows):
//   $env:PATH='D:\3.Wpsandother\Qt\setting\6.10.3\mingw_64\bin;D:\3.Wpsandother\Qt\setting\Tools\mingw1310_64\bin;'+$env:PATH
//   $env:QT_QPA_PLATFORM='offscreen'; $env:QT_QPA_FONTDIR='C:\Windows\Fonts'
//   .\release\colormap_preview.exe --selftest
#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QCoreApplication>
#include <QDir>
#include <QEventLoop>
#include <QFileInfo>
#include <QFont>
#include <QFontMetricsF>
#include <QImage>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QLinearGradient>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>
#include <QPushButton>
#include <QRect>
#include <QScrollBar>
#include <QSet>
#include <QSize>
#include <QStringList>
#include <QTest>
#include <QTextStream>
#include <QTimer>
#include <QWheelEvent>
#include <QWidget>

#include <limits>

#include "ofcolormap.h"
#include "ofcolormapdialog.h"
#include "wbtheme.h"

namespace
{

int g_checks = 0;
int g_failures = 0;
QStringList g_failedChecks;

void say(const QString &text)
{
    QTextStream stream(stdout);
    stream << text << '\n';
}

void section(const QString &title)
{
    say(QString());
    say(QStringLiteral("== %1 ==").arg(title));
}

void check(bool ok, const QString &what)
{
    ++g_checks;
    if (ok) {
        say(QStringLiteral("  ok     %1").arg(what));
    } else {
        ++g_failures;
        g_failedChecks.append(what);
        say(QStringLiteral("  FAIL   %1").arg(what));
    }
}

void info(const QString &text)
{
    say(QStringLiteral("  info   %1").arg(text));
}

// Give queued layouts, zero-timers and posted events a chance to run.  The
// offscreen platform needs no real waiting.
void settle(int rounds = 8)
{
    for (int i = 0; i < rounds; ++i) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    }
}

QString rgbText(const QColor &c)
{
    return QStringLiteral("#%1%2%3")
        .arg(c.red(), 2, 16, QChar('0'))
        .arg(c.green(), 2, 16, QChar('0'))
        .arg(c.blue(), 2, 16, QChar('0'))
        .toUpper();
}

bool sameRgb(const QColor &a, const QColor &b)
{
    return a.isValid() && b.isValid() && a.red() == b.red() && a.green() == b.green() && a.blue() == b.blue();
}

bool near(const QColor &a, const QColor &b, int tolerance)
{
    if (!a.isValid() || !b.isValid())
        return false;
    return qAbs(a.red() - b.red()) <= tolerance && qAbs(a.green() - b.green()) <= tolerance
           && qAbs(a.blue() - b.blue()) <= tolerance;
}

// Independent reference implementation of the documented interpolation rule,
// used to cross-check OFColorMap::colorAt().
QColor referenceColor(const OFColorMap &map, double t, bool inverted)
{
    if (map.stops.isEmpty())
        return QColor();
    double x = qBound(0.0, t, 1.0);
    if (inverted)
        x = 1.0 - x;
    if (x <= map.stops.first().pos)
        return map.stops.first().color;
    if (x >= map.stops.last().pos)
        return map.stops.last().color;
    for (int i = 1; i < map.stops.size(); ++i) {
        const OFColorMapStop &hi = map.stops.at(i);
        if (x <= hi.pos) {
            const OFColorMapStop &lo = map.stops.at(i - 1);
            const double f = (x - lo.pos) / (hi.pos - lo.pos);
            return QColor(qRound(lo.color.red() + (hi.color.red() - lo.color.red()) * f),
                          qRound(lo.color.green() + (hi.color.green() - lo.color.green()) * f),
                          qRound(lo.color.blue() + (hi.color.blue() - lo.color.blue()) * f));
        }
    }
    return map.stops.last().color;
}

// The five-stop ramp from wbmeshscene.cpp (fieldColorAt), copied verbatim so
// the test does not depend on the scene compiling here.
QColor legacyFieldColorAt(double t)
{
    struct Stop
    {
        double p;
        int r, g, b;
    };
    static const Stop stops[] = {
        { 0.00, 59, 76, 192 },
        { 0.25, 120, 148, 224 },
        { 0.50, 221, 221, 221 },
        { 0.75, 245, 156, 125 },
        { 1.00, 180, 4, 38 },
    };
    const double x = qBound(0.0, t, 1.0);
    for (int i = 0; i < 4; ++i) {
        if (x <= stops[i + 1].p) {
            const double f = (x - stops[i].p) / (stops[i + 1].p - stops[i].p);
            return QColor(int(stops[i].r + (stops[i + 1].r - stops[i].r) * f),
                          int(stops[i].g + (stops[i + 1].g - stops[i].g) * f),
                          int(stops[i].b + (stops[i + 1].b - stops[i].b) * f));
        }
    }
    return QColor(stops[4].r, stops[4].g, stops[4].b);
}

QString slugFor(const QString &name)
{
    QString slug;
    for (const QChar c : name) {
        if (c.isLetterOrNumber()) {
            slug.append(c.toLower());
        } else if (!slug.isEmpty() && !slug.endsWith(QLatin1Char('_'))) {
            slug.append(QLatin1Char('_'));
        }
    }
    while (slug.endsWith(QLatin1Char('_')))
        slug.chop(1);
    return slug;
}

// Read a pixel from a grab using logical widget coordinates (handles dpr != 1).
QColor pixelAt(const QImage &image, const QPointF &logical)
{
    const qreal dpr = image.devicePixelRatio();
    const int x = qBound(0, int(logical.x() * dpr), image.width() - 1);
    const int y = qBound(0, int(logical.y() * dpr), image.height() - 1);
    return image.pixelColor(x, y);
}

// QTest::mouseMove() only moves the cursor for button-less moves, which does
// not produce a hover event offscreen; deliver the same QMouseEvent directly.
void hoverViewport(QWidget *viewport, const QPoint &pos)
{
    QMouseEvent move(QEvent::MouseMove, QPointF(pos), QPointF(viewport->mapToGlobal(pos)),
                     Qt::NoButton, Qt::NoButton, Qt::NoModifier);
    QCoreApplication::sendEvent(viewport, &move);
    settle();
}

// QAbstractScrollArea owns both a vertical and a horizontal scroll bar; the
// first QScrollBar child is not necessarily the vertical one.
QScrollBar *verticalBarOf(QWidget *list)
{
    if (!list)
        return nullptr;
    const QList<QScrollBar *> bars = list->findChildren<QScrollBar *>();
    for (QScrollBar *bar : bars) {
        if (bar->orientation() == Qt::Vertical)
            return bar;
    }
    return nullptr;
}

// Paint a rounded ramp bar (same recipe as the dialog: 256 colorAt() samples).
void paintRampBar(QPainter &p, const QRectF &rect, const OFColorMap &map, bool inverted, qreal radius)
{
    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);
    QPainterPath clip;
    clip.addRoundedRect(rect, radius, radius);
    p.setClipPath(clip);
    QLinearGradient gradient(rect.left(), rect.top(), rect.right(), rect.top());
    for (int i = 0; i < 256; ++i) {
        const qreal f = qreal(i) / 255.0;
        gradient.setColorAt(f, map.colorAt(double(f), inverted));
    }
    p.fillRect(rect, gradient);
    p.restore();

    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(QColor(24, 38, 58, 46), 1.0));
    p.drawRoundedRect(rect.adjusted(0.5, 0.5, -0.5, -0.5), radius, radius);
    p.restore();
}

bool saveImage(const QImage &image, const QString &path, QString *error)
{
    const QFileInfo fi(path);
    if (!fi.absolutePath().isEmpty() && !QDir().mkpath(fi.absolutePath())) {
        *error = QStringLiteral("cannot create output directory %1").arg(fi.absolutePath());
        return false;
    }
    if (!image.save(path, "PNG")) {
        *error = QStringLiteral("cannot write %1").arg(path);
        return false;
    }
    return true;
}

// ─────────────────────────────────────────────────────────────────────────────
// Reference data
// ─────────────────────────────────────────────────────────────────────────────

const QStringList &expectedNames()
{
    static const QStringList names = {
        QStringLiteral("Fast"),
        QStringLiteral("Turbo"),
        QStringLiteral("Cool to Warm"),
        QStringLiteral("Cool to Warm (Extended)"),
        QStringLiteral("Black-Body Radiation"),
        QStringLiteral("X Ray"),
        QStringLiteral("Inferno (matplotlib)"),
        QStringLiteral("Black, Blue and White"),
        QStringLiteral("Blue Orange (divergent)"),
        QStringLiteral("Viridis (matplotlib)"),
        QStringLiteral("Cold and Hot"),
        QStringLiteral("Linear Green (Gr4L)"),
        QStringLiteral("Rainbow Desaturated"),
        QStringLiteral("Blue - Green - Orange"),
        QStringLiteral("Rainbow Uniform"),
        QStringLiteral("Yellow - Gray - Blue"),
    };
    return names;
}

// Expected colorAt(0.5) for every preset, sampled from the ParaView LUTs.
struct ExpectedMid
{
    const char *name;
    int r, g, b;
};
const ExpectedMid kExpectedMid[] = {
    { "Fast", 229, 241, 196 },
    { "Turbo", 163, 253, 60 },
    { "Cool to Warm", 221, 221, 221 },
    { "Cool to Warm (Extended)", 252, 245, 230 },
    { "Black-Body Radiation", 230, 58, 0 },
    { "X Ray", 128, 128, 128 },
    { "Inferno (matplotlib)", 186, 57, 82 },
    { "Black, Blue and White", 0, 64, 192 },
    { "Blue Orange (divergent)", 252, 255, 247 },
    { "Viridis (matplotlib)", 33, 145, 140 },
    { "Cold and Hot", 0, 0, 128 },
    { "Linear Green (Gr4L)", 21, 150, 21 },
    { "Rainbow Desaturated", 128, 192, 0 },
    { "Blue - Green - Orange", 51, 131, 42 },
    { "Rainbow Uniform", 255, 255, 3 },
    { "Yellow - Gray - Blue", 120, 111, 98 },
};

// ─────────────────────────────────────────────────────────────────────────────
// Self-tests
// ─────────────────────────────────────────────────────────────────────────────

void testPresetData()
{
    section("Preset data (OFColorMaps / OFColorMap)");
    const QList<OFColorMap> &presets = OFColorMaps::presets();
    check(presets.size() == 16, "16 presets registered");
    check(OFColorMaps::names() == expectedNames(), "names() matches the 16 ParaView names in screenshot order");
    check(OFColorMaps::defaultPresetName() == QStringLiteral("Cool to Warm"), "defaultPresetName() == \"Cool to Warm\"");

    QSet<QString> unique;
    bool duplicate = false;
    for (const QString &name : OFColorMaps::names()) {
        if (unique.contains(name))
            duplicate = true;
        unique.insert(name);
    }
    check(!duplicate, "preset names are unique");

    bool countOk = true;
    bool boundsOk = true;
    bool sortedOk = true;
    bool rgbOk = true;
    for (const OFColorMap &map : presets) {
        countOk = countOk && map.stops.size() >= 7 && map.stops.size() <= 17;
        boundsOk = boundsOk && !map.stops.isEmpty() && map.stops.first().pos == 0.0 && map.stops.last().pos == 1.0;
        for (int i = 0; i < map.stops.size(); ++i) {
            const OFColorMapStop &stop = map.stops.at(i);
            rgbOk = rgbOk && stop.color.isValid() && stop.color.alpha() == 255;
            if (stop.pos < 0.0 || stop.pos > 1.0)
                boundsOk = false;
            if (i > 0 && !(map.stops.at(i - 1).pos < stop.pos))
                sortedOk = false;
        }
        info(QStringLiteral("%1: %2 stops, %3 -> %4")
                 .arg(map.name)
                 .arg(map.stops.size())
                 .arg(rgbText(map.stops.first().color))
                 .arg(rgbText(map.stops.last().color)));
    }
    check(countOk, "every preset has 7..17 stops");
    check(boundsOk, "stops start at 0, end at 1 and stay inside [0, 1]");
    check(sortedOk, "stop positions strictly increase");
    check(rgbOk, "all stop colours are valid and opaque");

    bool findOk = true;
    for (int i = 0; i < presets.size(); ++i) {
        const OFColorMap *found = OFColorMaps::find(presets.at(i).name);
        findOk = findOk && found == &presets.at(i) && OFColorMaps::isKnown(presets.at(i).name);
    }
    check(findOk, "find() returns the stored preset for every name and isKnown() agrees");
    check(OFColorMaps::find(QStringLiteral("Not A Preset")) == nullptr, "find() returns nullptr for an unknown name");
    check(OFColorMaps::find(QStringLiteral("turbo")) == nullptr, "find() is case-sensitive (\"turbo\" -> nullptr)");
    check(OFColorMaps::find(QString()) == nullptr, "find(\"\") -> nullptr");
    check(!OFColorMaps::isKnown(QStringLiteral("Cool to warm")) && !OFColorMaps::isKnown(QString()), "isKnown() rejects wrong case and empty names");
    check(OFColorMaps::find(QStringLiteral("Black, Blue and White")) != nullptr, "names containing a comma work (\"Black, Blue and White\")");
    check(OFColorMaps::find(QStringLiteral("Blue - Green - Orange")) != nullptr, "names containing spaced hyphens work (\"Blue - Green - Orange\")");

    bool endsOk = true;
    for (const OFColorMap &map : presets) {
        endsOk = endsOk && map.colorAt(0.0) == map.stops.first().color && map.colorAt(1.0) == map.stops.last().color;
    }
    check(endsOk, "colorAt(0) / colorAt(1) equal the first / last stop for every preset");

    check(sameRgb(OFColorMaps::colorAt(QStringLiteral("Cool to Warm"), 0.0), QColor(59, 76, 192)), "Cool to Warm at 0 == legacy (59, 76, 192)");
    check(sameRgb(OFColorMaps::colorAt(QStringLiteral("Cool to Warm"), 0.5), QColor(221, 221, 221)), "Cool to Warm at 0.5 == legacy (221, 221, 221)");
    check(sameRgb(OFColorMaps::colorAt(QStringLiteral("Cool to Warm"), 1.0), QColor(180, 4, 38)), "Cool to Warm at 1 == legacy (180, 4, 38)");
    check(sameRgb(OFColorMaps::colorAt(QStringLiteral("Turbo"), 0.0), QColor(48, 18, 59))
              && sameRgb(OFColorMaps::colorAt(QStringLiteral("Turbo"), 1.0), QColor(122, 4, 3)),
          "Turbo endpoints match #30123B / #7A0403");
    check(sameRgb(OFColorMaps::colorAt(QStringLiteral("Viridis (matplotlib)"), 0.0), QColor(68, 1, 84))
              && sameRgb(OFColorMaps::colorAt(QStringLiteral("Viridis (matplotlib)"), 1.0), QColor(253, 231, 37)),
          "Viridis endpoints match #440154 / #FDE725");
    check(sameRgb(OFColorMaps::colorAt(QStringLiteral("Inferno (matplotlib)"), 0.0), QColor(0, 0, 4))
              && sameRgb(OFColorMaps::colorAt(QStringLiteral("Inferno (matplotlib)"), 1.0), QColor(252, 255, 164)),
          "Inferno endpoints match #000004 / #FCFFA4");
    check(sameRgb(OFColorMaps::colorAt(QStringLiteral("X Ray"), 0.0), QColor(255, 255, 255))
              && sameRgb(OFColorMaps::colorAt(QStringLiteral("X Ray"), 1.0), QColor(0, 0, 0)),
          "X Ray runs white at 0 -> black at 1 (ParaView direction)");
    check(sameRgb(OFColorMaps::colorAt(QStringLiteral("Cold and Hot"), 0.45), QColor(0, 0, 255))
              && sameRgb(OFColorMaps::colorAt(QStringLiteral("Cold and Hot"), 0.5), QColor(0, 0, 128))
              && sameRgb(OFColorMaps::colorAt(QStringLiteral("Cold and Hot"), 0.55), QColor(255, 0, 0)),
          "Cold and Hot keeps its sharp 0.45 / 0.5 / 0.55 control points");
    check(sameRgb(OFColorMaps::colorAt(QStringLiteral("Black, Blue and White"), 0.333), QColor(0, 0, 128))
              && sameRgb(OFColorMaps::colorAt(QStringLiteral("Black, Blue and White"), 0.666), QColor(0, 128, 255)),
          "Black, Blue and White keeps its control nodes (0,0,128) and (0,128,255)");

    bool midOk = true;
    QStringList badMids;
    for (const ExpectedMid &expected : kExpectedMid) {
        const OFColorMap *map = OFColorMaps::find(QString::fromLatin1(expected.name));
        const QColor actual = map ? map->colorAt(0.5) : QColor();
        if (!map || !sameRgb(actual, QColor(expected.r, expected.g, expected.b))) {
            midOk = false;
            badMids.append(QString::fromLatin1(expected.name));
        }
    }
    check(midOk, QStringLiteral("colorAt(0.5) matches the expected LUT midpoint for all 16 presets%1")
                    .arg(badMids.isEmpty() ? QString() : QStringLiteral(" [bad: ") + badMids.join(QStringLiteral(", ")) + QLatin1Char(']')));

    bool interpOk = true;
    for (const OFColorMap &map : presets) {
        for (double t : { 0.1, 0.3, 0.6, 0.9, 0.999 }) {
            if (!sameRgb(map.colorAt(t), referenceColor(map, t, false)))
                interpOk = false;
        }
    }
    check(interpOk, "colorAt() linearly interpolates adjacent stops (5 positions x 16 presets vs reference)");

    check(sameRgb(OFColorMaps::colorAt(QStringLiteral("Turbo"), -0.5), OFColorMaps::colorAt(QStringLiteral("Turbo"), 0.0))
              && sameRgb(OFColorMaps::colorAt(QStringLiteral("Turbo"), 1.5), OFColorMaps::colorAt(QStringLiteral("Turbo"), 1.0)),
          "t is clamped to [0, 1]");
    check(sameRgb(OFColorMaps::colorAt(QStringLiteral("Turbo"), std::numeric_limits<double>::quiet_NaN()),
                  OFColorMaps::colorAt(QStringLiteral("Turbo"), 0.0)),
          "NaN t is treated as 0");

    bool invOk = true;
    const double symmetric[] = { 0.0, 0.125, 0.25, 0.5, 0.75, 0.875, 1.0 };
    for (const OFColorMap &map : presets) {
        for (double t : symmetric)
            invOk = invOk && sameRgb(map.colorAt(t, true), map.colorAt(1.0 - t, false));
    }
    check(invOk, "inverted colorAt(t) == colorAt(1 - t) at 7 positions x 16 presets");
    check(sameRgb(OFColorMaps::colorAt(QStringLiteral("Turbo"), 0.0, true), QColor(122, 4, 3))
              && sameRgb(OFColorMaps::colorAt(QStringLiteral("Turbo"), 1.0, true), QColor(48, 18, 59)),
          "inverted Turbo swaps the endpoint colours");
    check(sameRgb(OFColorMaps::colorAt(QStringLiteral("X Ray"), 0.0, true), QColor(0, 0, 0))
              && sameRgb(OFColorMaps::colorAt(QStringLiteral("X Ray"), 1.0, true), QColor(255, 255, 255)),
          "inverted X Ray runs black -> white");
    check(sameRgb(OFColorMaps::colorAt(QStringLiteral("Cool to Warm"), 0.5, true), QColor(221, 221, 221)),
          "inverting Cool to Warm leaves its midpoint unchanged");

    bool fallbackOk = true;
    for (double t : { 0.0, 0.2, 0.37, 0.5, 0.81, 1.0 }) {
        fallbackOk = fallbackOk && sameRgb(OFColorMaps::colorAt(QStringLiteral("No Such Preset"), t), OFColorMaps::colorAt(QStringLiteral("Cool to Warm"), t));
        fallbackOk = fallbackOk && sameRgb(OFColorMaps::colorAt(QStringLiteral("No Such Preset"), t, true), OFColorMaps::colorAt(QStringLiteral("Cool to Warm"), t, true));
        fallbackOk = fallbackOk && sameRgb(OFColorMaps::colorAt(QStringLiteral("turbo"), t), OFColorMaps::colorAt(QStringLiteral("Cool to Warm"), t));
    }
    check(fallbackOk, "unknown names (incl. wrong case) fall back to Cool to Warm, also when inverted");

    int maxDiff = 0;
    int differing = 0;
    for (int i = 0; i <= 1000; ++i) {
        const double t = i / 1000.0;
        const QColor legacy = legacyFieldColorAt(t);
        const QColor now = OFColorMaps::colorAt(QStringLiteral("Cool to Warm"), t);
        const int d = qMax(qAbs(legacy.red() - now.red()),
                           qMax(qAbs(legacy.green() - now.green()), qAbs(legacy.blue() - now.blue())));
        maxDiff = qMax(maxDiff, d);
        if (d != 0)
            ++differing;
    }
    bool keyExact = true;
    for (double t : { 0.0, 0.25, 0.5, 0.75, 1.0 })
        keyExact = keyExact && sameRgb(OFColorMaps::colorAt(QStringLiteral("Cool to Warm"), t), legacyFieldColorAt(t));
    check(keyExact, "Cool to Warm equals legacy fieldColorAt() exactly at 0, 0.25, 0.5, 0.75 and 1");
    check(maxDiff <= 1, QStringLiteral("Cool to Warm stays within 1/255 of legacy fieldColorAt() across 1001 samples (max diff %1; %2 samples differ by 1)").arg(maxDiff).arg(differing));
}

void testDialogConstruction()
{
    section("Dialog construction, defaults and sizing");
    {
        OFColorMapDialog dlg(QStringLiteral("Viridis (matplotlib)"), false);
        check(dlg.objectName() == QStringLiteral("OFColorMapDialog"), "objectName is OFColorMapDialog");
        check(dlg.windowTitle() == QStringLiteral("Choose Preset"), "windowTitle is \"Choose Preset\"");
        check(dlg.isModal(), "dialog is modal (exec()-friendly)");
        check(dlg.size() == QSize(760, 560), QStringLiteral("default size is 760x560 (got %1x%2)").arg(dlg.width()).arg(dlg.height()));
        check(dlg.minimumSize() == QSize(600, 420), "minimum size is 600x420");
        check(!dlg.isVisible(), "constructor neither shows nor blocks");
        check(dlg.selectedPreset() == QStringLiteral("Viridis (matplotlib)"), "selectedPreset() defaults to currentPreset");
        check(!dlg.inverted(), "inverted() defaults to false");

        auto *search = dlg.findChild<QLineEdit *>(QStringLiteral("OFColorMapSearch"));
        check(search != nullptr, "search QLineEdit exists");
        check(search && search->placeholderText() == QStringLiteral("Search …"), "search placeholder is \"Search …\"");
        QAction *clearAction = dlg.findChild<QAction *>(QStringLiteral("OFColorMapClear"));
        check(clearAction != nullptr, "search has a themed clear action (OFColorMapClear)");
        check(clearAction && !clearAction->isVisible(), "clear action is hidden while the search box is empty");
        auto *invert = dlg.findChild<QCheckBox *>(QStringLiteral("OFColorMapInvert"));
        check(invert && invert->text() == QStringLiteral("Invert") && !invert->isChecked(), "Invert checkbox exists and starts unchecked");
        auto *ok = dlg.findChild<QPushButton *>(QStringLiteral("OFColorMapOk"));
        auto *cancel = dlg.findChild<QPushButton *>(QStringLiteral("OFColorMapCancel"));
        check(ok && ok->text() == QStringLiteral("OK") && cancel && cancel->text() == QStringLiteral("Cancel"), "OK and Cancel buttons exist with the right labels");
        check(ok && ok->isDefault() && ok->isEnabled(), "OK is the default button and starts enabled");
        check(cancel && !cancel->isDefault(), "Cancel is not the default button");
        auto *count = dlg.findChild<QLabel *>(QStringLiteral("OFColorMapCount"));
        check(count && count->text() == QStringLiteral("16 presets"), "header count starts at \"16 presets\"");
        check(dlg.findChild<QWidget *>(QStringLiteral("OFColorMapList")) != nullptr, "custom card grid exists");
        check(dlg.findChild<QWidget *>(QStringLiteral("OFColorMapListViewport")) != nullptr, "card grid viewport exists");
        check(dlg.findChild<QWidget *>(QStringLiteral("OFColorMapPreview")) != nullptr, "footer gradient preview exists");
        check(dlg.visiblePresets() == OFColorMaps::names(), "all 16 presets are listed in presets() order");

        dlg.show();
        settle();
        check(dlg.isVisible(), "show() displays the dialog without exec()");
        check(dlg.focusWidget() == search, "search box receives the initial keyboard focus");
        check(dlg.presetRect(QStringLiteral("Viridis (matplotlib)")).isValid(), "the current preset's card is visible on open");
        auto *tag = dlg.findChild<QLabel *>(QStringLiteral("OFColorMapInvertTag"));
        check(tag && !tag->isVisible(), "Inverted tag is hidden while not inverted");
    }
    {
        OFColorMapDialog dlg(QStringLiteral("Not A Preset"), false);
        check(dlg.selectedPreset() == QStringLiteral("Cool to Warm"), "unknown currentPreset falls back to Cool to Warm");
        check(dlg.visiblePresets() == OFColorMaps::names(), "fallback still lists all 16 presets");
    }
    {
        OFColorMapDialog dlg(QStringLiteral("turbo"), true);
        check(dlg.selectedPreset() == QStringLiteral("Cool to Warm"), "wrong-case currentPreset falls back to Cool to Warm");
        check(dlg.inverted(), "inverted=true is reported by inverted()");
        auto *invert = dlg.findChild<QCheckBox *>(QStringLiteral("OFColorMapInvert"));
        check(invert && invert->isChecked(), "inverted=true checks the Invert checkbox");
    }
    {
        OFColorMapDialog dlg(QString(), false);
        check(dlg.selectedPreset() == QStringLiteral("Cool to Warm"), "empty currentPreset falls back to Cool to Warm");
    }
    {
        OFColorMapDialog dlg(QStringLiteral("Yellow - Gray - Blue"), true);
        check(dlg.selectedPreset() == QStringLiteral("Yellow - Gray - Blue") && dlg.inverted(), "constructor honours the last preset and inverted=true");
        dlg.show();
        settle();
        auto *tag = dlg.findChild<QLabel *>(QStringLiteral("OFColorMapInvertTag"));
        check(tag && tag->isVisible(), "Inverted tag is visible when the dialog opens inverted");
        check(dlg.presetRect(QStringLiteral("Yellow - Gray - Blue")).isValid(), "the last preset is scrolled into view on open");
    }
}

void testSearchFiltering()
{
    section("Search and filtering");
    {
        OFColorMapDialog dlg(QStringLiteral("Cool to Warm"), false);
        dlg.show();
        settle();
        auto *search = dlg.findChild<QLineEdit *>(QStringLiteral("OFColorMapSearch"));
        auto *ok = dlg.findChild<QPushButton *>(QStringLiteral("OFColorMapOk"));
        auto *count = dlg.findChild<QLabel *>(QStringLiteral("OFColorMapCount"));
        auto *vp = dlg.findChild<QWidget *>(QStringLiteral("OFColorMapListViewport"));
        check(search && ok && count && vp, "search, OK, count and viewport found");

        const QStringList blue = {
            QStringLiteral("Black, Blue and White"),
            QStringLiteral("Blue Orange (divergent)"),
            QStringLiteral("Blue - Green - Orange"),
            QStringLiteral("Yellow - Gray - Blue"),
        };

        search->setText(QStringLiteral("blue"));
        settle();
        check(dlg.visiblePresets() == blue, "search \"blue\" -> 4 presets in presets() order");
        check(dlg.selectedPreset() == QStringLiteral("Black, Blue and White"), "hidden selection moves to the first match");
        check(count->text() == QStringLiteral("4 of 16 presets"), "header count reads \"4 of 16 presets\"");
        check(ok->isEnabled(), "OK is enabled while matches exist");

        search->setText(QStringLiteral("BLUE"));
        settle();
        check(dlg.visiblePresets() == blue, "search is case-insensitive (\"BLUE\" matches)");
        check(dlg.selectedPreset() == QStringLiteral("Black, Blue and White"), "selection survives a case-only search change");

        search->setText(QStringLiteral("green"));
        settle();
        check(dlg.visiblePresets() == QStringList({ QStringLiteral("Linear Green (Gr4L)"), QStringLiteral("Blue - Green - Orange") }),
              "search \"green\" -> Linear Green, Blue - Green - Orange (preset order)");
        check(dlg.selectedPreset() == QStringLiteral("Linear Green (Gr4L)"), "filter change picks the first match");

        search->setText(QStringLiteral("warm"));
        settle();
        check(dlg.visiblePresets() == QStringList({ QStringLiteral("Cool to Warm"), QStringLiteral("Cool to Warm (Extended)") }),
              "search \"warm\" -> both Cool to Warm variants");
        search->setText(QStringLiteral("matplotlib"));
        settle();
        check(dlg.visiblePresets() == QStringList({ QStringLiteral("Inferno (matplotlib)"), QStringLiteral("Viridis (matplotlib)") }),
              "search \"matplotlib\" -> Inferno and Viridis");
        search->setText(QStringLiteral("  rainbow  "));
        settle();
        check(dlg.visiblePresets() == QStringList({ QStringLiteral("Rainbow Desaturated"), QStringLiteral("Rainbow Uniform") }),
              "surrounding whitespace is ignored (\"  rainbow  \")");
        search->setText(QStringLiteral("x ray"));
        settle();
        check(dlg.visiblePresets() == QStringList({ QStringLiteral("X Ray") }), "search \"x ray\" finds \"X Ray\"");
        search->setText(QStringLiteral("X-Ray"));
        settle();
        check(dlg.visiblePresets().isEmpty(), "punctuation is not normalised (\"X-Ray\" -> no match)");
        check(dlg.selectedPreset() == QStringLiteral("X Ray"), "selection is kept while the filter hides everything");

        search->setText(QStringLiteral("zzzz"));
        settle();
        check(dlg.visiblePresets().isEmpty(), "search \"zzzz\" -> no presets");
        check(!ok->isEnabled(), "OK is disabled when nothing matches");
        check(count->text() == QStringLiteral("0 of 16 presets"), "header count reads \"0 of 16 presets\"");
        check(dlg.selectedPreset() == QStringLiteral("X Ray") && OFColorMaps::isKnown(dlg.selectedPreset()), "last valid selection stays readable while the list is empty");
        QTest::keyClick(search, Qt::Key_Return);
        settle();
        check(dlg.isVisible() && dlg.result() == QDialog::Rejected, "Enter with no match does not accept");
        ok->click();
        settle();
        check(dlg.isVisible(), "clicking the disabled OK does nothing");

        search->clear();
        settle();
        check(dlg.visiblePresets() == OFColorMaps::names(), "clearing the search restores all 16 presets");
        check(dlg.selectedPreset() == QStringLiteral("X Ray"), "the previous selection is restored after a no-match search");
        check(ok->isEnabled() && count->text() == QStringLiteral("16 presets"), "OK is re-enabled and the count returns to \"16 presets\"");

        // Keep the selection when it is still listed after a filter change.
        search->setText(QStringLiteral("blue"));
        settle();
        check(dlg.selectedPreset() == QStringLiteral("Black, Blue and White"), "filter change moves to the first match when current is hidden");
        const QRect orangeRect = dlg.presetRect(QStringLiteral("Blue Orange (divergent)"));
        check(orangeRect.isValid(), "Blue Orange (divergent) card is visible in the \"blue\" results");
        if (orangeRect.isValid()) {
            QTest::mouseClick(vp, Qt::LeftButton, Qt::NoModifier, orangeRect.center());
            settle();
        }
        check(dlg.selectedPreset() == QStringLiteral("Blue Orange (divergent)"), "clicking a filtered card selects it");
        search->setText(QStringLiteral("orange"));
        settle();
        check(dlg.visiblePresets() == QStringList({ QStringLiteral("Blue Orange (divergent)"), QStringLiteral("Blue - Green - Orange") }),
              "search \"orange\" -> Blue Orange, Blue - Green - Orange");
        check(dlg.selectedPreset() == QStringLiteral("Blue Orange (divergent)"), "selection is kept when it still matches the new filter");
        search->setText(QString());
        settle();
        check(dlg.visiblePresets().size() == 16 && dlg.selectedPreset() == QStringLiteral("Blue Orange (divergent)"),
              "clearing the filter keeps the selection");
    }
    {
        OFColorMapDialog dlg(QStringLiteral("Cool to Warm"), false);
        dlg.show();
        settle();
        auto *search = dlg.findChild<QLineEdit *>(QStringLiteral("OFColorMapSearch"));
        dlg.setSearchText(QStringLiteral("rainbow"));
        settle();
        check(dlg.visiblePresets() == QStringList({ QStringLiteral("Rainbow Desaturated"), QStringLiteral("Rainbow Uniform") })
                  && dlg.selectedPreset() == QStringLiteral("Rainbow Desaturated"),
              "setSearchText() filters and auto-selects the first match");
        QTest::keyClick(search, Qt::Key_Return);
        settle();
        check(dlg.result() == QDialog::Accepted && !dlg.isVisible(), "Enter in the search box accepts the dialog");
        check(dlg.selectedPreset() == QStringLiteral("Rainbow Desaturated"), "the accepted preset is the first search match");
    }
    {
        OFColorMapDialog dlg(QStringLiteral("Turbo"), false);
        dlg.show();
        settle();
        auto *search = dlg.findChild<QLineEdit *>(QStringLiteral("OFColorMapSearch"));
        search->setText(QStringLiteral("inferno"));
        settle();
        check(dlg.visiblePresets() == QStringList({ QStringLiteral("Inferno (matplotlib)") }), "search \"inferno\" -> Inferno (matplotlib)");
        QAction *clearAction = search->findChild<QAction *>(QStringLiteral("OFColorMapClear"));
        check(clearAction != nullptr && clearAction->isVisible(), "clear button appears once the search box has text");
        if (clearAction) {
            clearAction->trigger();
            settle();
        }
        check(search->text().isEmpty(), "clicking the clear button empties the search box");
        check(dlg.visiblePresets() == OFColorMaps::names(), "the clear button restores all 16 presets");
        check(dlg.selectedPreset() == QStringLiteral("Inferno (matplotlib)") && dlg.presetRect(QStringLiteral("Inferno (matplotlib)")).isValid(),
              "the kept selection stays selected after using the clear button");
    }
}

void testInvertAndPaintedPreview()
{
    section("Invert state, painted cards and footer preview");
    OFColorMapDialog dlg(QStringLiteral("Turbo"), false);
    dlg.show();
    settle();
    auto *invert = dlg.findChild<QCheckBox *>(QStringLiteral("OFColorMapInvert"));
    auto *tag = dlg.findChild<QLabel *>(QStringLiteral("OFColorMapInvertTag"));
    auto *preview = dlg.findChild<QWidget *>(QStringLiteral("OFColorMapPreview"));
    auto *vp = dlg.findChild<QWidget *>(QStringLiteral("OFColorMapListViewport"));
    check(invert && tag && preview && vp, "Invert checkbox, Inverted tag, preview strip and viewport found");
    check(!tag->isVisible(), "Inverted tag is hidden before ticking Invert");

    const QRect turboRect = dlg.presetRect(QStringLiteral("Turbo"));
    const QRect fastRect = dlg.presetRect(QStringLiteral("Fast"));
    check(turboRect.isValid() && fastRect.isValid(), "Turbo (selected) and Fast (unselected) cards are visible");
    const QPoint vpOrigin = vp->mapTo(&dlg, QPoint(0, 0));

    auto rampSample = [&](const QImage &image, const QRect &card, QColor *left, QColor *mid, QColor *right) {
        const qreal barLeft = vpOrigin.x() + card.left() + 14.0;
        const qreal barW = card.width() - 28.0;
        const qreal y = vpOrigin.y() + card.top() + 12.0 + 10.0;
        *left = pixelAt(image, QPointF(barLeft + 4.5, y));
        *mid = pixelAt(image, QPointF(barLeft + barW / 2.0, y));
        *right = pixelAt(image, QPointF(barLeft + barW - 4.5, y));
    };
    const QImage normal = dlg.grab().toImage();
    const qreal barW = turboRect.width() - 28.0;
    const qreal tL = 4.5 / barW;
    const qreal tR = 1.0 - tL;
    QColor l, m, r;
    rampSample(normal, turboRect, &l, &m, &r);
    check(near(l, OFColorMaps::colorAt(QStringLiteral("Turbo"), tL), 12),
          QStringLiteral("painted bar left end matches Turbo at t=%1 (%2 vs %3)").arg(tL, 0, 'f', 3).arg(rgbText(l), rgbText(OFColorMaps::colorAt(QStringLiteral("Turbo"), tL))));
    check(near(m, OFColorMaps::colorAt(QStringLiteral("Turbo"), 0.5), 10),
          QStringLiteral("painted bar midpoint matches Turbo at 0.5 (%1 vs %2)").arg(rgbText(m), rgbText(OFColorMaps::colorAt(QStringLiteral("Turbo"), 0.5))));
    check(near(r, OFColorMaps::colorAt(QStringLiteral("Turbo"), tR), 12),
          QStringLiteral("painted bar right end matches Turbo at t=%1 (%2 vs %3)").arg(tR, 0, 'f', 3).arg(rgbText(r), rgbText(OFColorMaps::colorAt(QStringLiteral("Turbo"), tR))));

    const QColor selectedFill = pixelAt(normal, QPointF(vpOrigin.x() + turboRect.left() + 30.0, vpOrigin.y() + turboRect.top() + 6.0));
    const QColor plainFill = pixelAt(normal, QPointF(vpOrigin.x() + fastRect.left() + 30.0, vpOrigin.y() + fastRect.top() + 6.0));
    check(near(selectedFill, QColor(0xEE, 0xF5, 0xFF), 3), QStringLiteral("selected card is tinted accent-soft (%1)").arg(rgbText(selectedFill)));
    check(near(plainFill, QColor(0xFF, 0xFF, 0xFF), 3), QStringLiteral("unselected card stays white (%1)").arg(rgbText(plainFill)));

    const QPoint previewOrigin = preview->mapTo(&dlg, QPoint(0, 0));
    const QColor previewMid = pixelAt(normal, QPointF(previewOrigin.x() + preview->width() / 2.0, previewOrigin.y() + preview->height() / 2.0));
    check(near(previewMid, OFColorMaps::colorAt(QStringLiteral("Turbo"), 0.5), 12),
          QStringLiteral("footer preview shows the selected ramp (%1)").arg(rgbText(previewMid)));

    QTest::mouseClick(invert, Qt::LeftButton);
    settle();
    check(dlg.inverted() && invert->isChecked(), "clicking Invert checks the checkbox and sets inverted() to true");
    check(tag->isVisible(), "Inverted tag becomes visible");
    check(dlg.selectedPreset() == QStringLiteral("Turbo"), "toggling Invert does not change the selected preset");

    const QImage flipped = dlg.grab().toImage();
    QColor l2, m2, r2;
    rampSample(flipped, turboRect, &l2, &m2, &r2);
    check(near(l2, OFColorMaps::colorAt(QStringLiteral("Turbo"), tL, true), 12),
          QStringLiteral("inverted bar left end matches Turbo at 1-t (%1 vs %2)").arg(rgbText(l2), rgbText(OFColorMaps::colorAt(QStringLiteral("Turbo"), tL, true))));
    check(near(r2, OFColorMaps::colorAt(QStringLiteral("Turbo"), tR, true), 12),
          QStringLiteral("inverted bar right end matches Turbo at 1-t (%1 vs %2)").arg(rgbText(r2), rgbText(OFColorMaps::colorAt(QStringLiteral("Turbo"), tR, true))));
    check(near(m2, OFColorMaps::colorAt(QStringLiteral("Turbo"), 0.5), 10), "inverting leaves the Turbo midpoint colour unchanged");
    check(qAbs(l2.red() - l.red()) > 40, QStringLiteral("bar pixels visibly change when inverted (left red %1 -> %2)").arg(l.red()).arg(l2.red()));
    const QColor previewMidInv = pixelAt(flipped, QPointF(previewOrigin.x() + preview->width() / 2.0, previewOrigin.y() + preview->height() / 2.0));
    check(near(previewMidInv, OFColorMaps::colorAt(QStringLiteral("Turbo"), 0.5, true), 12), "footer preview follows the Invert state");

    invert->setChecked(false);
    settle();
    check(!dlg.inverted() && !tag->isVisible(), "unticking Invert hides the tag and reports false");
    const QImage restored = dlg.grab().toImage();
    QColor l3, m3, r3;
    rampSample(restored, turboRect, &l3, &m3, &r3);
    check(near(l3, l, 2) && near(r3, r, 2), "unticking Invert restores the original ramp pixels");

    OFColorMapDialog dlg2(QStringLiteral("X Ray"), true);
    dlg2.show();
    settle();
    check(dlg2.inverted() && dlg2.findChild<QCheckBox *>(QStringLiteral("OFColorMapInvert"))->isChecked(),
          "constructor inverted=true is reflected in the checkbox");
    check(dlg2.findChild<QLabel *>(QStringLiteral("OFColorMapInvertTag"))->isVisible(), "Inverted tag is visible on an inverted dialog");
    const QRect xray = dlg2.presetRect(QStringLiteral("X Ray"));
    check(xray.isValid(), "X Ray card is visible");
    if (xray.isValid()) {
        auto *vp2 = dlg2.findChild<QWidget *>(QStringLiteral("OFColorMapListViewport"));
        const QPoint origin2 = vp2->mapTo(&dlg2, QPoint(0, 0));
        const QImage image2 = dlg2.grab().toImage();
        const qreal y = origin2.y() + xray.top() + 22.0;
        const QColor left2 = pixelAt(image2, QPointF(origin2.x() + xray.left() + 14.0 + 4.5, y));
        const QColor right2 = pixelAt(image2, QPointF(origin2.x() + xray.left() + xray.width() - 14.0 - 4.5, y));
        check(near(left2, QColor(0, 0, 0), 10) && near(right2, QColor(255, 255, 255), 10),
              QStringLiteral("opened inverted, X Ray preview runs black -> white (%1 -> %2)").arg(rgbText(left2), rgbText(right2)));
    }
}

void testMouseAndKeyboard()
{
    section("Mouse, keyboard and accept/reject");
    {
        OFColorMapDialog dlg(QStringLiteral("Cool to Warm"), false);
        dlg.show();
        settle();
        auto *list = dlg.findChild<QWidget *>(QStringLiteral("OFColorMapList"));
        auto *vp = dlg.findChild<QWidget *>(QStringLiteral("OFColorMapListViewport"));
        auto *search = dlg.findChild<QLineEdit *>(QStringLiteral("OFColorMapSearch"));
        check(dlg.focusWidget() == search, "search box starts with keyboard focus");

        const QRect hoverRect = dlg.presetRect(QStringLiteral("Black-Body Radiation"));
        check(hoverRect.isValid(), "Black-Body Radiation card is visible");
        if (hoverRect.isValid())
            hoverViewport(vp, hoverRect.center());
        check(dlg.selectedPreset() == QStringLiteral("Cool to Warm"), "hovering another card does not change the selection");

        QTest::keyClick(search, Qt::Key_Down);
        settle();
        check(dlg.selectedPreset() == QStringLiteral("Black-Body Radiation"), "Down in the search box moves one row down (Cool to Warm -> Black-Body Radiation)");
        QTest::keyClick(search, Qt::Key_Up);
        settle();
        check(dlg.selectedPreset() == QStringLiteral("Cool to Warm"), "Up in the search box moves one row up");

        const QRect turboRect = dlg.presetRect(QStringLiteral("Turbo"));
        check(turboRect.isValid(), "Turbo card is visible");
        if (turboRect.isValid()) {
            QTest::mouseClick(vp, Qt::LeftButton, Qt::NoModifier, turboRect.center());
            settle();
        }
        check(dlg.selectedPreset() == QStringLiteral("Turbo"), "left click selects a card");
        check(dlg.focusWidget() == list, "clicking a card moves keyboard focus to the grid");

        QTest::keyClick(list, Qt::Key_Right);
        settle();
        check(dlg.selectedPreset() == QStringLiteral("Cool to Warm"), "Right moves one card forward (Turbo -> Cool to Warm)");
        QTest::keyClick(list, Qt::Key_Left);
        settle();
        check(dlg.selectedPreset() == QStringLiteral("Turbo"), "Left moves one card back");
        QTest::keyClick(list, Qt::Key_Down);
        settle();
        check(dlg.selectedPreset() == QStringLiteral("Cool to Warm (Extended)"), "Down moves one row (Turbo -> Cool to Warm (Extended))");
        QTest::keyClick(list, Qt::Key_Up);
        settle();
        check(dlg.selectedPreset() == QStringLiteral("Turbo"), "Up moves one row back");
        QTest::keyClick(list, Qt::Key_Home);
        settle();
        check(dlg.selectedPreset() == QStringLiteral("Fast") && dlg.presetRect(QStringLiteral("Fast")).isValid(), "Home selects Fast and keeps it visible");
        QTest::keyClick(list, Qt::Key_End);
        settle();
        check(dlg.selectedPreset() == QStringLiteral("Yellow - Gray - Blue") && dlg.presetRect(QStringLiteral("Yellow - Gray - Blue")).isValid(),
              "End selects the last preset and scrolls it into view");
        QTest::keyClick(list, Qt::Key_Return);
        settle();
        check(dlg.result() == QDialog::Accepted && !dlg.isVisible(), "Enter on the grid accepts the dialog");
        check(dlg.selectedPreset() == QStringLiteral("Yellow - Gray - Blue"), "the accepted selection is the highlighted preset");
    }
    {
        OFColorMapDialog dlg(QStringLiteral("Turbo"), false);
        dlg.show();
        settle();
        auto *invert = dlg.findChild<QCheckBox *>(QStringLiteral("OFColorMapInvert"));
        invert->setFocus(Qt::TabFocusReason);
        settle();
        QTest::keyClick(invert, Qt::Key_Down);
        settle();
        check(dlg.selectedPreset() == QStringLiteral("Cool to Warm (Extended)"), "Down with focus on Invert moves the card selection");
        QTest::keyClick(invert, Qt::Key_Up);
        settle();
        check(dlg.selectedPreset() == QStringLiteral("Turbo"), "Up with focus on Invert moves the selection back");
        QTest::keyClick(invert, Qt::Key_Space);
        settle();
        check(dlg.inverted() && dlg.selectedPreset() == QStringLiteral("Turbo"), "Space toggles Invert and keeps the selection");
    }
    {
        OFColorMapDialog dlg(QStringLiteral("Viridis (matplotlib)"), false);
        dlg.show();
        settle();
        auto *search = dlg.findChild<QLineEdit *>(QStringLiteral("OFColorMapSearch"));
        search->setFocus(Qt::TabFocusReason);
        settle();
        QTest::keyClick(search, Qt::Key_Escape);
        settle();
        check(dlg.result() == QDialog::Rejected && !dlg.isVisible(), "Esc in the search box rejects the dialog");
        check(dlg.selectedPreset() == QStringLiteral("Viridis (matplotlib)"), "rejecting leaves the original selection readable");
    }
    {
        OFColorMapDialog dlg(QStringLiteral("Viridis (matplotlib)"), false);
        dlg.show();
        settle();
        auto *vp = dlg.findChild<QWidget *>(QStringLiteral("OFColorMapListViewport"));
        auto *list = dlg.findChild<QWidget *>(QStringLiteral("OFColorMapList"));
        // Viridis is the current preset, so its card is guaranteed on screen
        // (Fast is scrolled out at the default 760x560 with Viridis selected).
        const QRect rect = dlg.presetRect(QStringLiteral("Viridis (matplotlib)"));
        if (rect.isValid()) {
            QTest::mouseClick(vp, Qt::LeftButton, Qt::NoModifier, rect.center());
            settle();
        }
        check(dlg.focusWidget() == list, "the grid is focused after clicking a card");
        QTest::keyClick(list, Qt::Key_Escape);
        settle();
        check(dlg.result() == QDialog::Rejected && !dlg.isVisible(), "Esc on the grid rejects the dialog");
    }
    {
        OFColorMapDialog dlg(QStringLiteral("Cool to Warm"), false);
        dlg.show();
        settle();
        auto *cancel = dlg.findChild<QPushButton *>(QStringLiteral("OFColorMapCancel"));
        QTest::mouseClick(cancel, Qt::LeftButton);
        settle();
        check(dlg.result() == QDialog::Rejected && !dlg.isVisible(), "clicking Cancel rejects");
    }
    {
        OFColorMapDialog dlg(QStringLiteral("Cool to Warm"), false);
        dlg.show();
        settle();
        auto *vp = dlg.findChild<QWidget *>(QStringLiteral("OFColorMapListViewport"));
        auto *ok = dlg.findChild<QPushButton *>(QStringLiteral("OFColorMapOk"));
        const QRect rect = dlg.presetRect(QStringLiteral("Inferno (matplotlib)"));
        check(rect.isValid(), "Inferno card is visible for the OK-click test");
        if (rect.isValid()) {
            QTest::mouseClick(vp, Qt::LeftButton, Qt::NoModifier, rect.center());
            settle();
        }
        check(dlg.selectedPreset() == QStringLiteral("Inferno (matplotlib)"), "clicking Inferno selects it");
        QTest::mouseClick(ok, Qt::LeftButton);
        settle();
        check(dlg.result() == QDialog::Accepted && !dlg.isVisible(), "clicking OK accepts");
        check(dlg.selectedPreset() == QStringLiteral("Inferno (matplotlib)"), "OK returns the clicked preset");
    }
    {
        OFColorMapDialog dlg(QStringLiteral("Cool to Warm"), false);
        dlg.show();
        settle();
        auto *vp = dlg.findChild<QWidget *>(QStringLiteral("OFColorMapListViewport"));
        const QRect rect = dlg.presetRect(QStringLiteral("Inferno (matplotlib)"));
        check(rect.isValid(), "Inferno card is visible for the double-click test");
        if (rect.isValid()) {
            QTest::mouseDClick(vp, Qt::LeftButton, Qt::NoModifier, rect.center());
            settle();
        }
        check(dlg.result() == QDialog::Accepted && !dlg.isVisible(), "double-clicking a card accepts");
        check(dlg.selectedPreset() == QStringLiteral("Inferno (matplotlib)"), "double-click applies the double-clicked preset");
    }
    {
        OFColorMapDialog dlg(QStringLiteral("Cool to Warm"), false);
        dlg.show();
        settle();
        auto *vp = dlg.findChild<QWidget *>(QStringLiteral("OFColorMapListViewport"));
        const QRect left = dlg.presetRect(QStringLiteral("Fast"));
        const QRect right = dlg.presetRect(QStringLiteral("Turbo"));
        if (left.isValid() && right.isValid()) {
            const QPoint gap((left.right() + right.left()) / 2, left.center().y());
            QTest::mouseDClick(vp, Qt::LeftButton, Qt::NoModifier, gap);
            settle();
            check(dlg.isVisible() && dlg.selectedPreset() == QStringLiteral("Cool to Warm"), "double-clicking the gap between cards accepts nothing");
        } else {
            check(false, "Fast and Turbo cards visible for the gap double-click test");
        }
    }
    {
        // The calling pattern the Mesh Scene will use: exec() in a local loop.
        OFColorMapDialog dlg(QStringLiteral("Viridis (matplotlib)"), false);
        QTimer::singleShot(0, &dlg, [&dlg]() { dlg.accept(); });
        const int rc = dlg.exec();
        check(rc == QDialog::Accepted, "exec() returns Accepted once accepted");
        check(dlg.selectedPreset() == QStringLiteral("Viridis (matplotlib)"), "selectedPreset() is readable after exec()");
    }
    {
        OFColorMapDialog dlg(QStringLiteral("Cold and Hot"), true);
        QTimer::singleShot(0, &dlg, [&dlg]() { dlg.reject(); });
        const int rc = dlg.exec();
        check(rc == QDialog::Rejected && dlg.inverted(), "exec() returns Rejected on reject() and inverted() survives");
    }
}

void testScrollingAndLayout()
{
    section("Layout, resizing, scrolling");
    {
        OFColorMapDialog dlg(QStringLiteral("Cool to Warm"), false);
        dlg.show();
        settle();
        auto *list = dlg.findChild<QWidget *>(QStringLiteral("OFColorMapList"));
        auto *vp = dlg.findChild<QWidget *>(QStringLiteral("OFColorMapListViewport"));
        auto *bar = verticalBarOf(list);
        check(bar != nullptr, "card grid owns a vertical scroll bar");
        check(bar && bar->maximum() > 0, "16 cards overflow the default 760x560 grid (scroll range > 0)");

        const QRect r0 = dlg.presetRect(QStringLiteral("Fast"));
        const QRect r1 = dlg.presetRect(QStringLiteral("Turbo"));
        const QRect r2 = dlg.presetRect(QStringLiteral("Cool to Warm"));
        check(r0.isValid() && r1.isValid() && r2.isValid(), "Fast, Turbo and Cool to Warm are visible at the default size");
        check(r0.top() == r1.top() && r0.left() < r1.left(), "cards 0 and 1 share the first row (two columns)");
        check(r2.left() == r0.left() && r2.top() > r0.top(), "card 2 starts a new row under card 0");
        check(r0.height() == 78 && r0.width() > 280, QStringLiteral("card size is sensible (width %1, height %2)").arg(r0.width()).arg(r0.height()));
        check(r0.left() >= 4 && r1.right() < vp->width(), "both columns fit in the viewport with a margin for the halo");
        check(r0.top() >= 4, "the first row leaves room for the focus halo");
        check(vp->mapTo(&dlg, QPoint(0, 0)).x() >= 20, "the grid is inset from the dialog edge");
        check(r1.left() - r0.right() - 1 >= 12, "there is a clear gap between the columns");

        if (bar) {
            bar->setValue(0);
            settle();
            const QPoint vpCenter(vp->width() / 2, vp->height() / 2);
            QWheelEvent wheel(QPointF(vpCenter), QPointF(vp->mapToGlobal(vpCenter)), QPoint(), QPoint(0, -120),
                              Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
            QCoreApplication::sendEvent(vp, &wheel);
            settle();
            check(bar->value() > 0, "the mouse wheel scrolls the grid down");
            bar->setValue(0); // Back to the top so the resize checks see row 0.
            settle();
        }

        dlg.resize(1000, 700);
        settle();
        check(dlg.size() == QSize(1000, 700), "dialog resizes to 1000x700");
        const QRect w0 = dlg.presetRect(QStringLiteral("Fast"));
        const QRect w1 = dlg.presetRect(QStringLiteral("Turbo"));
        check(w0.isValid() && w1.isValid() && w0.width() > r0.width() + 80, "cards widen when the dialog grows");
        check(w0.top() == w1.top() && w1.left() > w0.right(), "still exactly two columns when wide");

        dlg.resize(600, 420);
        settle();
        check(dlg.size() == QSize(600, 420), "dialog shrinks to the 600x420 minimum");
        const QRect m0 = dlg.presetRect(QStringLiteral("Fast"));
        const QRect m1 = dlg.presetRect(QStringLiteral("Turbo"));
        check(m0.isValid() && m1.isValid() && m0.top() == m1.top(), "two columns remain at the minimum size");
        check(m0.width() < w0.width() && m1.right() < vp->width(), "cards shrink to fit the minimum width");
        check(verticalBarOf(list) && verticalBarOf(list)->maximum() > 0, "the grid still scrolls at the minimum size");
        check(dlg.presetRect(QStringLiteral("Cool to Warm")).isValid(), "selected Cool to Warm remains visible at the minimum height");

        dlg.resize(300, 200);
        settle();
        check(dlg.size().width() >= 600 && dlg.size().height() >= 420, "requests below 600x420 are clamped to the minimum");
    }
    {
        OFColorMapDialog dlg(QStringLiteral("Yellow - Gray - Blue"), false);
        dlg.show();
        settle();
        auto *list = dlg.findChild<QWidget *>(QStringLiteral("OFColorMapList"));
        auto *vp = dlg.findChild<QWidget *>(QStringLiteral("OFColorMapListViewport"));
        auto *bar = verticalBarOf(list);
        check(dlg.selectedPreset() == QStringLiteral("Yellow - Gray - Blue"), "the bottom preset is the current selection");
        const QRect r = dlg.presetRect(QStringLiteral("Yellow - Gray - Blue"));
        check(r.isValid() && r.top() >= 0 && r.bottom() < vp->height(), "the default selection is scrolled into view");
        check(r.left() > vp->width() / 2, "the last card sits in the right column");
        check(bar && bar->value() > 0, "the grid is scrolled down for the last preset");
        check(dlg.presetRect(QStringLiteral("Fast")).isNull(), "cards scrolled out of view report a null rect");

        dlg.resize(760, 1200);
        settle();
        check(dlg.presetRect(QStringLiteral("Fast")).isValid() && dlg.presetRect(QStringLiteral("Yellow - Gray - Blue")).isValid(),
              "all 16 cards fit at a tall size");
        check(bar && bar->maximum() == 0, "no scrolling is needed when all cards fit");
        check(bar && bar->value() == 0, "the scroll position returns to the top when content fits");
    }
}

// ─────────────────────────────────────────────────────────────────────────────
// Reference sheets and dialog screenshots
// ─────────────────────────────────────────────────────────────────────────────

bool renderOverview(const QString &path, QString *error)
{
    const QList<OFColorMap> &presets = OFColorMaps::presets();
    const int width = 940;
    const int margin = 28;
    const int rowHeight = 42;
    const int headerHeight = 96;
    const int height = headerHeight + presets.size() * rowHeight + 28;

    QImage image(width, height, QImage::Format_RGB32);
    image.fill(QColor(0xFF, 0xFF, 0xFF));
    QPainter p(&image);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::TextAntialiasing, true);

    p.setPen(WbTheme::Ink);
    p.setFont(WbTheme::uiFont(20, QFont::DemiBold));
    p.drawText(QPointF(margin, 42), QStringLiteral("OFColorMaps — 16 ParaView-style presets"));
    p.setPen(WbTheme::Muted);
    p.setFont(WbTheme::uiFont(11));
    p.drawText(QPointF(margin, 65), QStringLiteral("In presets() order. Each bar is sampled from OFColorMap::colorAt(); the label shows the stop count and the 0 → 1 endpoint colours."));
    p.setPen(QPen(QColor(0xE6, 0xEC, 0xF3), 1.0));
    p.drawLine(QPointF(margin, 80.5), QPointF(width - margin, 80.5));

    const int barX = 320;
    const int barW = width - margin - barX;
    for (int i = 0; i < presets.size(); ++i) {
        const OFColorMap &map = presets.at(i);
        const qreal top = headerHeight + i * rowHeight;

        p.setPen(WbTheme::Ink);
        p.setFont(WbTheme::uiFont(12, QFont::DemiBold));
        p.drawText(QPointF(margin, top + 17), map.name);

        p.setPen(WbTheme::Muted);
        p.setFont(WbTheme::uiFont(10));
        const QString detail = QStringLiteral("%1 stops  ·  %2 → %3")
                                   .arg(map.stops.size())
                                   .arg(rgbText(map.stops.first().color), rgbText(map.stops.last().color));
        p.drawText(QPointF(margin, top + 32), detail);

        paintRampBar(p, QRectF(barX, top + 9, barW, 22), map, false, 6.0);
    }
    p.end();
    return saveImage(image, path, error);
}

bool renderSwatches(const QString &dir, QString *error)
{
    const QList<OFColorMap> &presets = OFColorMaps::presets();
    QDir outDir(dir);
    if (!QDir().mkpath(dir)) {
        *error = QStringLiteral("cannot create %1").arg(dir);
        return false;
    }

    QVector<QImage> strips;
    strips.reserve(presets.size());
    for (const OFColorMap &map : presets) {
        QImage strip(256, 16, QImage::Format_RGB32);
        for (int x = 0; x < 256; ++x) {
            const QRgb rgb = map.colorAt(x / 255.0, false).rgb();
            for (int y = 0; y < 16; ++y)
                strip.setPixel(x, y, rgb);
        }
        strips.append(strip);
        if (!saveImage(strip, outDir.filePath(slugFor(map.name) + QStringLiteral(".png")), error))
            return false;
    }

    // Montage: 2 columns x 8 rows, strips drawn 1:1 (256x16, no scaling).
    const int margin = 26;
    const int colW = 256;
    const int colGap = 40;
    const int labelH = 22;
    const int stripH = 16;
    const int rowGap = 16;
    const int cols = 2;
    const int rows = (presets.size() + cols - 1) / cols;
    const int headerH = 84;
    const int width = margin * 2 + cols * colW + (cols - 1) * colGap;
    const int height = margin + headerH + rows * (labelH + stripH + rowGap) - rowGap + margin;

    QImage montage(width, height, QImage::Format_RGB32);
    montage.fill(QColor(0xFA, 0xFB, 0xFD));
    QPainter p(&montage);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::TextAntialiasing, true);

    p.setPen(WbTheme::Ink);
    p.setFont(WbTheme::uiFont(17, QFont::DemiBold));
    p.drawText(QPointF(margin, margin + 22), QStringLiteral("OFColorMaps — 256 × 16 swatches"));
    p.setPen(WbTheme::Muted);
    p.setFont(WbTheme::uiFont(11));
    p.drawText(QPointF(margin, margin + 44), QStringLiteral("16 presets · every strip is sampled from colorAt(x / 255) at 1:1 pixels (no scaling)"));
    p.setPen(QPen(QColor(0xE2, 0xE9, 0xF1), 1.0));
    p.drawLine(QPointF(margin, margin + 58.5), QPointF(width - margin, margin + 58.5));

    const qreal rowStart = margin + headerH;
    for (int i = 0; i < presets.size(); ++i) {
        const int col = i % cols;
        const int row = i / cols;
        const qreal x = margin + col * (colW + colGap);
        const qreal y = rowStart + row * (labelH + stripH + rowGap);

        p.setPen(WbTheme::Ink);
        p.setFont(WbTheme::uiFont(12, QFont::DemiBold));
        p.drawText(QPointF(x, y + 15), presets.at(i).name);
        p.setPen(WbTheme::Muted);
        p.setFont(WbTheme::uiFont(10));
        p.drawText(QRectF(x, y + 3, colW, 14), Qt::AlignRight | Qt::AlignVCenter,
                   QStringLiteral("%1 stops").arg(presets.at(i).stops.size()));

        p.drawImage(QPointF(x, y + labelH), strips.at(i));
        p.setPen(QPen(QColor(24, 38, 58, 40), 1.0));
        p.setBrush(Qt::NoBrush);
        p.drawRect(QRectF(x - 0.5, y + labelH - 0.5, colW + 1.0, stripH + 1.0));
    }
    p.end();
    return saveImage(montage, outDir.filePath(QStringLiteral("swatches_256x16.png")), error);
}

struct DialogRequest
{
    QString preset = QStringLiteral("Cool to Warm");
    bool inverted = false;
    QString search;
    QSize size;
    QString select;
    QString hover;
};

bool captureDialog(const DialogRequest &request, const QString &path, QString *error)
{
    OFColorMapDialog dlg(request.preset, request.inverted);
    if (request.size.isValid())
        dlg.resize(request.size);
    dlg.show();
    settle();
    if (!request.search.isEmpty()) {
        dlg.setSearchText(request.search);
        settle();
    }
    auto *viewport = dlg.findChild<QWidget *>(QStringLiteral("OFColorMapListViewport"));
    if (!request.select.isEmpty()) {
        const QRect rect = dlg.presetRect(request.select);
        if (rect.isValid() && viewport) {
            QTest::mouseClick(viewport, Qt::LeftButton, Qt::NoModifier, rect.center());
            settle();
        }
    }
    if (!request.hover.isEmpty() && viewport) {
        const QRect rect = dlg.presetRect(request.hover);
        if (rect.isValid())
            hoverViewport(viewport, rect.center());
    }
    const QPixmap pixmap = dlg.grab();
    const QImage image = pixmap.toImage();
    if (!saveImage(image, path, error))
        return false;
    say(QStringLiteral("  wrote %1  (%2x%3)  preset=%4 inverted=%5 search=%6")
            .arg(QDir::toNativeSeparators(path))
            .arg(image.width())
            .arg(image.height())
            .arg(dlg.selectedPreset(), dlg.inverted() ? QStringLiteral("true") : QStringLiteral("false"),
                 request.search.isEmpty() ? QStringLiteral("(none)") : QStringLiteral("\"%1\"").arg(request.search)));
    return true;
}

bool renderAllScreenshots(const QString &dir, QString *error)
{
    if (!QDir().mkpath(dir)) {
        *error = QStringLiteral("cannot create %1").arg(dir);
        return false;
    }
    say(QStringLiteral("Rendering reference sheets and dialog screenshots into %1").arg(QDir::toNativeSeparators(QDir(dir).absolutePath())));

    if (!renderOverview(QDir(dir).filePath(QStringLiteral("presets_overview.png")), error))
        return false;
    say(QStringLiteral("  wrote %1  (presets overview)").arg(QDir::toNativeSeparators(QDir(dir).filePath(QStringLiteral("presets_overview.png")))));

    if (!renderSwatches(QDir(dir).filePath(QStringLiteral("swatches")), error))
        return false;
    say(QStringLiteral("  wrote 16 x 256x16 swatches + swatches_256x16.png into %1")
            .arg(QDir::toNativeSeparators(QDir(dir).filePath(QStringLiteral("swatches")))));

    QVector<QPair<QString, DialogRequest>> requests;
    {
        DialogRequest r;
        r.preset = QStringLiteral("Cool to Warm");
        requests.append({ QStringLiteral("dialog_default.png"), r });
    }
    {
        DialogRequest r;
        r.preset = QStringLiteral("Cool to Warm");
        r.search = QStringLiteral("blue");
        requests.append({ QStringLiteral("dialog_search.png"), r });
    }
    {
        DialogRequest r;
        r.preset = QStringLiteral("Turbo");
        r.inverted = true;
        requests.append({ QStringLiteral("dialog_invert.png"), r });
    }
    {
        DialogRequest r;
        r.preset = QStringLiteral("Cool to Warm");
        r.search = QStringLiteral("zzz");
        requests.append({ QStringLiteral("dialog_empty.png"), r });
    }
    {
        DialogRequest r;
        r.preset = QStringLiteral("Cool to Warm");
        r.size = QSize(600, 420);
        requests.append({ QStringLiteral("dialog_min.png"), r });
    }
    {
        DialogRequest r;
        r.preset = QStringLiteral("Yellow - Gray - Blue");
        requests.append({ QStringLiteral("dialog_bottom.png"), r });
    }
    {
        DialogRequest r;
        r.preset = QStringLiteral("Cool to Warm");
        r.hover = QStringLiteral("Black-Body Radiation");
        requests.append({ QStringLiteral("dialog_hover.png"), r });
    }
    {
        DialogRequest r;
        r.preset = QStringLiteral("Viridis (matplotlib)");
        r.size = QSize(1000, 700);
        requests.append({ QStringLiteral("dialog_wide.png"), r });
    }
    for (const auto &entry : requests) {
        if (!captureDialog(entry.second, QDir(dir).filePath(entry.first), error))
            return false;
    }
    return true;
}

void printUsage()
{
    say(QStringLiteral("colormap_preview — OFColorMaps / OFColorMapDialog developer utility"));
    say(QString());
    say(QStringLiteral("Usage:"));
    say(QStringLiteral("  colormap_preview --selftest"));
    say(QStringLiteral("  colormap_preview --screenshots [outdir]        (default outdir: screenshots)"));
    say(QStringLiteral("  colormap_preview --overview <out.png>"));
    say(QStringLiteral("  colormap_preview --swatches <outdir>"));
    say(QStringLiteral("  colormap_preview --dialog <out.png> [--preset NAME] [--invert] [--search TEXT] [--size WxH] [--hover NAME] [--select NAME]"));
    say(QString());
    say(QStringLiteral("The tool defaults QT_QPA_PLATFORM to \"offscreen\" and QT_QPA_FONTDIR to C:\\Windows\\Fonts when unset."));
}

} // namespace

int main(int argc, char **argv)
{
    // Offscreen by default: this is a headless preview / test tool.  Honour an
    // explicit QT_QPA_PLATFORM so it can also be run interactively if wanted.
    if (qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM"))
        qputenv("QT_QPA_PLATFORM", "offscreen");
    if (qEnvironmentVariableIsEmpty("QT_QPA_FONTDIR") && QDir(QStringLiteral("C:/Windows/Fonts")).exists())
        qputenv("QT_QPA_FONTDIR", "C:/Windows/Fonts");

    QApplication app(argc, argv);
    const QStringList args = QCoreApplication::arguments();

    bool selftest = false;
    QString screenshotsDir;
    bool screenshots = false;
    QString overviewPath;
    QString swatchesDir;
    QString dialogOut;
    DialogRequest request;

    for (int i = 1; i < args.size(); ++i) {
        const QString arg = args.at(i);
        auto nextValue = [&](const QString &flag) -> QString {
            if (i + 1 < args.size() && !args.at(i + 1).startsWith(QStringLiteral("--")))
                return args.at(++i);
            say(QStringLiteral("Missing value for %1").arg(flag));
            return QString();
        };
        if (arg == QStringLiteral("--selftest")) {
            selftest = true;
        } else if (arg == QStringLiteral("--screenshots")) {
            screenshots = true;
            if (i + 1 < args.size() && !args.at(i + 1).startsWith(QStringLiteral("--")))
                screenshotsDir = args.at(++i);
            else
                screenshotsDir = QStringLiteral("screenshots");
        } else if (arg == QStringLiteral("--overview")) {
            overviewPath = nextValue(arg);
        } else if (arg == QStringLiteral("--swatches")) {
            swatchesDir = nextValue(arg);
        } else if (arg == QStringLiteral("--dialog")) {
            dialogOut = nextValue(arg);
        } else if (arg == QStringLiteral("--preset")) {
            request.preset = nextValue(arg);
        } else if (arg == QStringLiteral("--invert")) {
            request.inverted = true;
        } else if (arg == QStringLiteral("--search")) {
            request.search = nextValue(arg);
        } else if (arg == QStringLiteral("--hover")) {
            request.hover = nextValue(arg);
        } else if (arg == QStringLiteral("--select")) {
            request.select = nextValue(arg);
        } else if (arg == QStringLiteral("--size")) {
            const QStringList parts = nextValue(arg).split(QLatin1Char('x'), Qt::SkipEmptyParts);
            if (parts.size() == 2)
                request.size = QSize(parts.at(0).toInt(), parts.at(1).toInt());
        } else if (arg == QStringLiteral("--help") || arg == QStringLiteral("-h")) {
            printUsage();
            return 0;
        } else {
            say(QStringLiteral("Unknown argument: %1").arg(arg));
            printUsage();
            return 2;
        }
    }

    QString error;
    bool ok = true;
    bool didSomething = false;

    if (selftest) {
        didSomething = true;
        say(QStringLiteral("OFColorMaps / OFColorMapDialog self-test"));
        say(QStringLiteral("Qt %1, platform %2, font family %3").arg(QString::fromLatin1(qVersion()), QGuiApplication::platformName(), WbTheme::uiFontFamily()));
        testPresetData();
        testDialogConstruction();
        testSearchFiltering();
        testInvertAndPaintedPreview();
        testMouseAndKeyboard();
        testScrollingAndLayout();
        say(QString());
        if (g_failures == 0)
            say(QStringLiteral("SELFTEST OK (%1 checks)").arg(g_checks));
        else
            say(QStringLiteral("SELFTEST FAILED: %1 of %2 checks failed").arg(g_failures).arg(g_checks));
        for (const QString &failed : g_failedChecks)
            say(QStringLiteral("  - %1").arg(failed));
        if (g_failures != 0)
            ok = false;
    }

    if (screenshots) {
        didSomething = true;
        if (!renderAllScreenshots(screenshotsDir, &error)) {
            say(QStringLiteral("ERROR: %1").arg(error));
            ok = false;
        }
    }
    if (!overviewPath.isEmpty()) {
        didSomething = true;
        if (renderOverview(overviewPath, &error))
            say(QStringLiteral("  wrote %1  (presets overview)").arg(QDir::toNativeSeparators(overviewPath)));
        else {
            say(QStringLiteral("ERROR: %1").arg(error));
            ok = false;
        }
    }
    if (!swatchesDir.isEmpty()) {
        didSomething = true;
        if (renderSwatches(swatchesDir, &error))
            say(QStringLiteral("  wrote 16 x 256x16 swatches + swatches_256x16.png into %1").arg(QDir::toNativeSeparators(swatchesDir)));
        else {
            say(QStringLiteral("ERROR: %1").arg(error));
            ok = false;
        }
    }
    if (!dialogOut.isEmpty()) {
        didSomething = true;
        if (!captureDialog(request, dialogOut, &error)) {
            say(QStringLiteral("ERROR: %1").arg(error));
            ok = false;
        }
    }

    if (!didSomething) {
        printUsage();
        return 0;
    }
    return ok ? 0 : 1;
}
