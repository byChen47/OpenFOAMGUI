#include "ofplotdialog.h"
#include "wbtheme.h"

#include <QDir>
#include <QEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QFontMetricsF>
#include <QHash>
#include <QHBoxLayout>
#include <QLabel>
#include <QMessageBox>
#include <QPainter>
#include <QPainterPath>
#include <QPen>
#include <QPushButton>
#include <QResizeEvent>
#include <QSaveFile>
#include <QSet>
#include <QStandardPaths>
#include <QStringList>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>

// ─────────────────────────────────────────────────────────────────────────────
// Small helpers shared by the CSV writer and the chart.
// ─────────────────────────────────────────────────────────────────────────────
namespace
{
// Colour used when a caller leaves OFPlotSeries::color unset, in series order.
QColor paletteColor(int index)
{
    static const QColor colours[] = {
        WbTheme::Accent, WbTheme::Orange, WbTheme::Green, WbTheme::Purple,
        WbTheme::Red, WbTheme::Cyan, WbTheme::Amber, WbTheme::InkSoft
    };
    const int count = int(sizeof(colours) / sizeof(colours[0]));
    return colours[((index % count) + count) % count];
}

// Field name following the dash of a title: "Plot over Time — alpha.water" → "alpha.water".
QString deriveFieldName(const QString &title)
{
    QString raw = title.trimmed();
    const int em = raw.lastIndexOf(QChar(0x2014)); // —
    const int en = raw.lastIndexOf(QChar(0x2013)); // –
    const int cut = qMax(em, en);
    if (cut >= 0) {
        raw = raw.mid(cut + 1).trimmed();
    } else {
        const int sep = raw.lastIndexOf(QStringLiteral(" - "));
        if (sep >= 0)
            raw = raw.mid(sep + 3).trimmed();
    }
    return raw;
}

// A file-name component made from the field name: "U (x)" → "U_x", "alpha.water" stays.
QString sanitizeFileComponent(const QString &raw)
{
    QString out;
    bool lastWasUnderscore = false;
    for (const QChar c : raw) {
        const bool keep = c.isLetterOrNumber() || c == QLatin1Char('.') || c == QLatin1Char('-')
                          || c == QLatin1Char('_');
        QChar ch = keep ? c : QLatin1Char('_');
        if (ch == QLatin1Char('_')) {
            if (lastWasUnderscore || out.isEmpty())
                continue;
            lastWasUnderscore = true;
        } else {
            lastWasUnderscore = false;
        }
        out.append(ch);
    }
    while (out.endsWith(QLatin1Char('_')) || out.endsWith(QLatin1Char('.')))
        out.chop(1);
    if (out.isEmpty() || out == QStringLiteral(".") || out == QStringLiteral(".."))
        return QString();
    return out;
}

// Comments are single-line: never let a title/subtitle inject extra "# " lines.
QString oneLine(const QString &text)
{
    QString s = text;
    s.replace(QLatin1Char('\r'), QLatin1Char(' '));
    s.replace(QLatin1Char('\n'), QLatin1Char(' '));
    return s.simplified();
}

// RFC 4180 quoting: only quote when the value contains a comma, quote or newline.
QString csvField(const QString &value)
{
    if (value.contains(QLatin1Char(',')) || value.contains(QLatin1Char('"'))
        || value.contains(QLatin1Char('\n')) || value.contains(QLatin1Char('\r'))) {
        QString escaped = value;
        escaped.replace(QLatin1Char('"'), QStringLiteral("\"\""));
        return QLatin1Char('"') + escaped + QLatin1Char('"');
    }
    return value;
}

// 15 significant digits: round-trips doubles without printing 0.100000000000000006.
QString formatNumber(double value)
{
    if (value == 0.0)
        value = 0.0; // normalise -0
    return QString::number(value, 'g', 15);
}

QString seriesLabel(const OFPlotSeries &series, int index)
{
    const QString name = oneLine(series.name).trimmed();
    return name.isEmpty() ? QStringLiteral("Series %1").arg(index + 1) : name;
}

// Valid (finite x and y) samples of one series, keyed by time.  Duplicate times keep
// the last sample, matching the drawing order of the chart.
QHash<double, double> valuesByTime(const OFPlotSeries &series)
{
    QHash<double, double> map;
    const int n = qMin(series.x.size(), series.y.size());
    for (int i = 0; i < n; ++i) {
        double x = series.x.at(i);
        const double y = series.y.at(i);
        if (!std::isfinite(x) || !std::isfinite(y))
            continue;
        if (x == 0.0)
            x = 0.0; // normalise -0 so it hashes with 0.0
        map.insert(x, y);
    }
    return map;
}

// Sorted union of every valid sample time across all series.
QVector<double> collectTimes(const QVector<OFPlotSeries> &series)
{
    QSet<double> unique;
    for (int s = 0; s < series.size(); ++s) {
        const OFPlotSeries &item = series.at(s);
        const int n = qMin(item.x.size(), item.y.size());
        for (int i = 0; i < n; ++i) {
            double x = item.x.at(i);
            const double y = item.y.at(i);
            if (!std::isfinite(x) || !std::isfinite(y))
                continue;
            if (x == 0.0)
                x = 0.0;
            unique.insert(x);
        }
    }
    QVector<double> times;
    times.reserve(unique.size());
    for (double t : unique)
        times.append(t);
    std::sort(times.begin(), times.end());
    return times;
}

// ── Nice tick maths (1 / 2 / 5 × 10^n) ──────────────────────────────────────
double niceStep(double rawStep)
{
    if (!(rawStep > 0.0) || !std::isfinite(rawStep))
        return 1.0;
    const double exponent = std::floor(std::log10(rawStep));
    const double base = std::pow(10.0, exponent);
    const double fraction = rawStep / base;
    double nice = 10.0;
    if (fraction <= 1.0 + 1e-9)
        nice = 1.0;
    else if (fraction <= 2.0 + 1e-9)
        nice = 2.0;
    else if (fraction <= 5.0 + 1e-9)
        nice = 5.0;
    return nice * base;
}

int decimalsForStep(double step)
{
    if (!(step > 0.0) || !std::isfinite(step))
        return 0;
    return qBound(0, -int(std::floor(std::log10(step) + 1e-9)), 12);
}
}

// ─────────────────────────────────────────────────────────────────────────────
// OFElidedLabel — status text that never widens the dialog; full text in tooltip.
// ─────────────────────────────────────────────────────────────────────────────
class OFElidedLabel : public QLabel
{
public:
    explicit OFElidedLabel(QWidget *parent = nullptr) : QLabel(parent) {}

    void setFullText(const QString &text, const QString &toolTip = QString())
    {
        m_full = text;
        setToolTip(toolTip.isEmpty() ? text : toolTip);
        updateElided();
    }

    QString fullText() const { return m_full; }

protected:
    void resizeEvent(QResizeEvent *event) override
    {
        QLabel::resizeEvent(event);
        updateElided();
    }

    void changeEvent(QEvent *event) override
    {
        QLabel::changeEvent(event);
        if (event->type() == QEvent::FontChange || event->type() == QEvent::StyleChange)
            updateElided();
    }

private:
    void updateElided()
    {
        const QString shown = m_full.isEmpty()
                                  ? QString()
                                  : fontMetrics().elidedText(m_full, Qt::ElideMiddle, qMax(0, width()));
        if (QLabel::text() != shown)
            QLabel::setText(shown);
    }

    QString m_full;
};

// ─────────────────────────────────────────────────────────────────────────────
// OFPlotCanvas — everything inside the white chart card is painted here: legend,
// grid, axes, tick labels, curves/markers and the empty state.
// ─────────────────────────────────────────────────────────────────────────────
class OFPlotCanvas : public QWidget
{
public:
    explicit OFPlotCanvas(QWidget *parent = nullptr);

    void setSeries(const QVector<OFPlotSeries> &series);
    bool hasData() const { return m_hasData; }
    int plottedSeriesCount() const { return m_plottedSeries; }
    int sampleRowCount() const { return m_sampleRows; }

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    struct Curve
    {
        QString name;
        QColor color;
        // Runs of consecutive finite samples (x ascending).  A non-finite sample
        // starts a new run, so missing values show as a gap instead of a false line.
        QVector<QVector<QPointF>> runs;
    };

    struct Axis
    {
        double lo = 0.0;
        double hi = 1.0;
        double step = 1.0;
        QVector<double> ticks;
    };

    // Padded data limits (5.5 % each side) plus nice 1/2/5 ticks inside them.
    static Axis makeAxis(double dataMin, double dataMax, int targetIntervals);
    static bool axisUsesScientific(const Axis &axis);
    static QString formatTick(double value, double step, bool scientific);
    void paintEmptyState(QPainter &p, const QRectF &card) const;

    QVector<Curve> m_curves;
    bool m_hasData = false;
    int m_plottedSeries = 0;
    int m_sampleRows = 0;
    int m_maxPoints = 0;
    double m_minX = 0.0;
    double m_maxX = 1.0;
    double m_minY = 0.0;
    double m_maxY = 1.0;
};

OFPlotCanvas::OFPlotCanvas(QWidget *parent) : QWidget(parent)
{
    setObjectName(QStringLiteral("OFPlotCanvas"));
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    setMinimumHeight(200);
    setAttribute(Qt::WA_OpaquePaintEvent, true);
}

void OFPlotCanvas::setSeries(const QVector<OFPlotSeries> &series)
{
    m_curves.clear();
    m_curves.reserve(series.size());
    m_hasData = false;
    m_plottedSeries = 0;
    m_sampleRows = 0;
    m_maxPoints = 0;

    double minX = 0.0, maxX = 0.0, minY = 0.0, maxY = 0.0;
    bool first = true;
    QSet<double> times;

    for (int si = 0; si < series.size(); ++si) {
        const OFPlotSeries &source = series.at(si);
        Curve curve;
        const QString displayName = source.name.simplified();
        curve.name = displayName.isEmpty() ? QStringLiteral("Series %1").arg(si + 1) : displayName;
        curve.color = source.color.isValid() ? source.color : paletteColor(si);

        const int n = qMin(source.x.size(), source.y.size());
        QVector<QPointF> run;
        int validPoints = 0;
        const auto flushRun = [&curve, &run]() {
            if (run.isEmpty())
                return;
            std::stable_sort(run.begin(), run.end(),
                             [](const QPointF &a, const QPointF &b) { return a.x() < b.x(); });
            curve.runs.append(run);
            run.clear();
        };
        for (int i = 0; i < n; ++i) {
            const double x = source.x.at(i);
            const double y = source.y.at(i);
            if (!std::isfinite(x) || !std::isfinite(y)) {
                flushRun(); // missing sample: break the polyline here
                continue;
            }
            run.append(QPointF(x, y));
            ++validPoints;
            if (first) {
                minX = maxX = x;
                minY = maxY = y;
                first = false;
            } else {
                minX = qMin(minX, x);
                maxX = qMax(maxX, x);
                minY = qMin(minY, y);
                maxY = qMax(maxY, y);
            }
            times.insert(x == 0.0 ? 0.0 : x);
        }
        flushRun();
        if (validPoints > 0) {
            ++m_plottedSeries;
            m_maxPoints = qMax(m_maxPoints, validPoints);
        }
        m_curves.append(curve);
    }

    m_hasData = !first;
    m_sampleRows = times.size();
    if (m_hasData) {
        m_minX = minX;
        m_maxX = maxX;
        m_minY = minY;
        m_maxY = maxY;
    } else {
        m_minX = 0.0;
        m_maxX = 1.0;
        m_minY = 0.0;
        m_maxY = 1.0;
    }
    update();
}

OFPlotCanvas::Axis OFPlotCanvas::makeAxis(double dataMin, double dataMax, int targetIntervals)
{
    Axis axis;
    if (!std::isfinite(dataMin) || !std::isfinite(dataMax)) {
        dataMin = 0.0;
        dataMax = 1.0;
    }
    if (dataMax < dataMin)
        std::swap(dataMin, dataMax);

    // Generous padding keeps markers and curves off the axis frame, while the
    // ticks stay on "nice" values strictly inside the padded range.
    const double dataSpan = dataMax - dataMin;
    double lo = 0.0, hi = 1.0;
    if (dataSpan <= 0.0) {
        // A single sample or a constant series: centre a readable band on the value.
        const double pad = qAbs(dataMin) > 1e-12 ? qAbs(dataMin) * 0.1 : 0.5;
        lo = dataMin - pad;
        hi = dataMax + pad;
    } else {
        const double margin = dataSpan * 0.055;
        lo = dataMin - margin;
        hi = dataMax + margin;
    }

    targetIntervals = qBound(2, targetIntervals, 12);
    double step = niceStep((hi - lo) / double(targetIntervals));
    double k0 = 0.0, k1 = 0.0;
    for (int attempt = 0; attempt < 12; ++attempt) {
        k0 = std::ceil(lo / step - 1e-9);
        k1 = std::floor(hi / step + 1e-9);
        if (k1 - k0 >= 2.0)
            break;
        const double smaller = niceStep(step * 0.49);
        if (!(smaller > 0.0) || smaller >= step)
            break;
        step = smaller;
    }

    axis.lo = lo;
    axis.hi = hi;
    axis.step = step;
    if (k1 >= k0 && (k1 - k0) <= 64.0) {
        for (double k = k0; k <= k1 + 0.5; k += 1.0) {
            double v = k * step;
            if (v < lo - step * 1e-6 || v > hi + step * 1e-6)
                continue;
            if (qAbs(v) < step * 1e-9)
                v = 0.0;
            axis.ticks.append(v);
        }
    }
    if (axis.ticks.isEmpty()) {
        // Degenerate fallback: never leave the axis without ticks.
        axis.step = (hi - lo) > 0.0 ? (hi - lo) : 1.0;
        axis.ticks = { lo, hi };
    }
    return axis;
}

bool OFPlotCanvas::axisUsesScientific(const Axis &axis)
{
    double maxAbs = 0.0;
    for (double t : axis.ticks)
        maxAbs = qMax(maxAbs, qAbs(t));
    if (maxAbs >= 1e6)
        return true;
    if (maxAbs > 0.0 && maxAbs < 1e-4)
        return true;
    // e.g. 101325.00012: keep the labels narrow by switching the whole axis to e-notation.
    return maxAbs >= 1e4 && decimalsForStep(axis.step) >= 4;
}

QString OFPlotCanvas::formatTick(double value, double step, bool scientific)
{
    if (qAbs(value) < step * 1e-9)
        value = 0.0;
    if (value == 0.0)
        return QStringLiteral("0");

    if (scientific) {
        int exponent = int(std::floor(std::log10(qAbs(value))));
        double mantissa = value / std::pow(10.0, exponent);
        if (qAbs(mantissa) >= 9.9995) {
            // Guard against log10() landing a hair below an exact power of ten.
            ++exponent;
            mantissa /= 10.0;
        }
        const int mdec = qBound(0, decimalsForStep(step / std::pow(10.0, exponent)), 6);
        QString s = QString::number(mantissa, 'f', mdec);
        if (s.toDouble() == 0.0)
            s = QStringLiteral("0");
        return s + QLatin1Char('e') + (exponent < 0 ? QLatin1Char('-') : QLatin1Char('+'))
               + QStringLiteral("%1").arg(qAbs(exponent), 2, 10, QLatin1Char('0'));
    }

    const int dec = qBound(0, decimalsForStep(step), 10);
    QString s = QString::number(value, 'f', dec);
    if (s.startsWith(QLatin1Char('-')) && s.toDouble() == 0.0)
        s.remove(0, 1);
    return s;
}

void OFPlotCanvas::paintEmptyState(QPainter &p, const QRectF &card) const
{
    const QFont titleFont = WbTheme::uiFont(15, QFont::DemiBold);
    const QFont hintFont = WbTheme::uiFont(11);
    const QFontMetricsF titleFm(titleFont);
    const QFontMetricsF hintFm(hintFont);
    const QString title = QStringLiteral("No data");
    const QString hint = QStringLiteral("No time samples are available for this field.");
    const qreal gap = 8.0;
    const qreal total = titleFm.height() + gap + hintFm.height();
    const qreal top = card.center().y() - total / 2.0;

    p.setFont(titleFont);
    p.setPen(QColor(0x52, 0x62, 0x77));
    p.drawText(QRectF(card.left(), top, card.width(), titleFm.height()), Qt::AlignCenter, title);

    p.setFont(hintFont);
    p.setPen(QColor(0x8A, 0x97, 0xA9));
    p.drawText(QRectF(card.left() + 16.0, top + titleFm.height() + gap, card.width() - 32.0, hintFm.height()),
               Qt::AlignCenter, hint);
}

void OFPlotCanvas::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::TextAntialiasing, true);

    // The widget paints its own dialog-coloured background so the rounded white
    // card reads correctly even when grabbed offscreen without a parent window.
    p.fillRect(rect(), QColor(0xF7, 0xFA, 0xFD));
    const QRectF card = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
    QPainterPath cardPath;
    cardPath.addRoundedRect(card, 10.0, 10.0);
    p.fillPath(cardPath, QColor(0xFF, 0xFF, 0xFF));
    p.setPen(QPen(QColor(0xDC, 0xE4, 0xEE), 1.0));
    p.setBrush(Qt::NoBrush);
    p.drawPath(cardPath);

    if (!m_hasData) {
        paintEmptyState(p, card);
        return;
    }

    const qreal padX = 16.0;
    const qreal padY = 12.0;
    const qreal contentLeft = card.left() + padX;
    const qreal contentRight = card.right() - padX;
    const qreal contentTop = card.top() + padY;
    const qreal contentBottom = card.bottom() - padY;
    const qreal contentWidth = qMax(10.0, contentRight - contentLeft);

    // ── Legend: wraps to extra rows when names are long ─────────────────────
    struct LegendEntry
    {
        int curve = -1;
        qreal x = 0.0;
        qreal y = 0.0;
        qreal textW = 0.0;
        QString label;
    };
    const QFont legendFont = WbTheme::uiFont(12);
    const QFontMetricsF legendFm(legendFont);
    const qreal swatchW = 20.0, swatchGap = 6.0, entryGap = 18.0, legendRowH = 21.0;
    QVector<LegendEntry> legend;
    qreal legendX = contentLeft;
    qreal legendY = contentTop;
    int legendRows = 0;
    for (int ci = 0; ci < m_curves.size(); ++ci) {
        if (m_curves.at(ci).runs.isEmpty())
            continue;
        const qreal maxTextW = qMax(24.0, contentWidth - swatchW - swatchGap);
        const QString label = legendFm.elidedText(m_curves.at(ci).name, Qt::ElideRight, maxTextW);
        const qreal textW = qMin(legendFm.horizontalAdvance(label), maxTextW);
        const qreal entryW = swatchW + swatchGap + textW;
        if (legendX > contentLeft + 0.5 && legendX + entryW > contentRight + 0.5) {
            legendX = contentLeft;
            legendY += legendRowH;
        }
        LegendEntry entry;
        entry.curve = ci;
        entry.x = legendX;
        entry.y = legendY;
        entry.textW = textW;
        entry.label = label;
        legend.append(entry);
        legendRows = qMax(legendRows, int(std::floor((legendY - contentTop) / legendRowH + 0.5)) + 1);
        legendX += entryW + entryGap;
    }
    const qreal legendBottom = legendRows > 0 ? contentTop + legendRows * legendRowH : contentTop;

    p.setFont(legendFont);
    for (const LegendEntry &entry : legend) {
        const QColor colour = m_curves.at(entry.curve).color;
        const qreal cy = entry.y + legendRowH / 2.0;
        p.setPen(QPen(colour, 2.0, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.drawLine(QPointF(entry.x + 1.5, cy), QPointF(entry.x + swatchW - 1.5, cy));
        p.setPen(QPen(Qt::white, 1.2));
        p.setBrush(colour);
        p.drawEllipse(QPointF(entry.x + swatchW / 2.0, cy), 3.0, 3.0);
        p.setBrush(Qt::NoBrush);
        p.setPen(QColor(0x33, 0x46, 0x5E));
        p.drawText(QRectF(entry.x + swatchW + swatchGap, entry.y, entry.textW + 2.0, legendRowH),
                   Qt::AlignLeft | Qt::AlignVCenter, entry.label);
    }

    // ── Axes ────────────────────────────────────────────────────────────────
    const QFont tickFont = WbTheme::uiFont(11);
    const QFont axisFont = WbTheme::uiFont(11, QFont::DemiBold);
    const QFontMetricsF tickFm(tickFont);
    const QFontMetricsF axisFm(axisFont);
    const QString xTitle = QStringLiteral("Time");
    const QString yTitle = QStringLiteral("Value");

    const Axis xAxis = makeAxis(m_minX, m_maxX, 7);
    const Axis yAxis = makeAxis(m_minY, m_maxY, 8);
    const bool xScientific = axisUsesScientific(xAxis);
    const bool yScientific = axisUsesScientific(yAxis);

    QStringList xLabels;
    QStringList yLabels;
    qreal lastXW = 0.0;
    qreal maxYLabelW = 0.0;
    for (int i = 0; i < xAxis.ticks.size(); ++i) {
        const QString label = formatTick(xAxis.ticks.at(i), xAxis.step, xScientific);
        xLabels.append(label);
        lastXW = tickFm.horizontalAdvance(label);
    }
    for (double t : yAxis.ticks) {
        const QString label = formatTick(t, yAxis.step, yScientific);
        yLabels.append(label);
        maxYLabelW = qMax(maxYLabelW, tickFm.horizontalAdvance(label));
    }

    const qreal axisTitleH = axisFm.height();
    const qreal tickH = tickFm.height();
    // Left: rotated "Value" title, gap, widest Y tick label, gap, tick marks.
    qreal plotLeft = contentLeft + axisTitleH + 10.0 + maxYLabelW + 8.0;
    // Right: keep the final X tick label inside the card padding.
    qreal plotRight = contentRight - qMax(0.0, lastXW * 0.5 - 14.0);
    qreal plotTop = legendBottom + 10.0;
    qreal plotBottom = contentBottom - axisTitleH - 8.0 - tickH - 6.0;
    if (plotRight - plotLeft < 80.0)
        plotRight = plotLeft + 80.0;
    if (plotBottom - plotTop < 60.0)
        plotBottom = plotTop + 60.0;

    // Snap the frame to pixel centres so the 1 px grid/axis lines stay crisp.
    plotLeft = std::floor(plotLeft) + 0.5;
    plotRight = std::floor(plotRight) + 0.5;
    plotTop = std::floor(plotTop) + 0.5;
    plotBottom = std::floor(plotBottom) + 0.5;
    const QRectF plot(plotLeft, plotTop, plotRight - plotLeft, plotBottom - plotTop);

    const double xSpan = qMax(1e-300, xAxis.hi - xAxis.lo);
    const double ySpan = qMax(1e-300, yAxis.hi - yAxis.lo);
    const auto mapX = [&](double v) { return plot.left() + (v - xAxis.lo) / xSpan * plot.width(); };
    const auto mapY = [&](double v) { return plot.bottom() - (v - yAxis.lo) / ySpan * plot.height(); };

    // ── Grid, axes and tick marks ───────────────────────────────────────────
    const QColor gridColor(0xE8, 0xED, 0xF3);
    const QColor zeroColor(0xD5, 0xDE, 0xE9);
    const QColor axisColor(0xC8, 0xD2, 0xDF);
    const QColor tickColor(0xB4, 0xC1, 0xD0);
    for (double t : xAxis.ticks) {
        const qreal gx = std::floor(mapX(t)) + 0.5;
        const bool zero = qAbs(t) < xAxis.step * 1e-9;
        p.setPen(QPen(zero ? zeroColor : gridColor, 1.0));
        p.drawLine(QPointF(gx, plot.top()), QPointF(gx, plot.bottom()));
    }
    for (double t : yAxis.ticks) {
        const qreal gy = std::floor(mapY(t)) + 0.5;
        const bool zero = qAbs(t) < yAxis.step * 1e-9;
        p.setPen(QPen(zero ? zeroColor : gridColor, 1.0));
        p.drawLine(QPointF(plot.left(), gy), QPointF(plot.right(), gy));
    }
    p.setPen(QPen(axisColor, 1.0));
    p.drawLine(QPointF(plot.left(), plot.top()), QPointF(plot.left(), plot.bottom()));
    p.drawLine(QPointF(plot.left(), plot.bottom()), QPointF(plot.right(), plot.bottom()));
    p.setPen(QPen(tickColor, 1.0));
    for (double t : xAxis.ticks) {
        const qreal gx = std::floor(mapX(t)) + 0.5;
        p.drawLine(QPointF(gx, plot.bottom()), QPointF(gx, plot.bottom() + 4.0));
    }
    for (double t : yAxis.ticks) {
        const qreal gy = std::floor(mapY(t)) + 0.5;
        p.drawLine(QPointF(plot.left() - 4.0, gy), QPointF(plot.left(), gy));
    }

    // ── Curves: all polylines first, then all markers above every line ──────
    p.save();
    p.setClipRect(plot.adjusted(-1.0, -1.0, 1.0, 1.0));
    for (const Curve &curve : m_curves) {
        for (const QVector<QPointF> &run : curve.runs) {
            if (run.size() < 2)
                continue;
            QPainterPath path;
            bool started = false;
            for (const QPointF &pt : run) {
                const QPointF at(mapX(pt.x()), mapY(pt.y()));
                if (!started) {
                    path.moveTo(at);
                    started = true;
                } else {
                    path.lineTo(at);
                }
            }
            p.setPen(QPen(curve.color, 2.0, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            p.setBrush(Qt::NoBrush);
            p.drawPath(path);
        }
    }
    p.restore();

    // Markers shrink for dense sampling so the polyline stays readable.
    const qreal markerRadius = m_maxPoints <= 24 ? 3.3 : (m_maxPoints <= 60 ? 2.7 : (m_maxPoints <= 120 ? 2.0 : 1.6));
    const bool markerHalo = m_maxPoints <= 80;
    for (const Curve &curve : m_curves) {
        for (const QVector<QPointF> &run : curve.runs) {
            for (const QPointF &pt : run) {
                const QPointF at(mapX(pt.x()), mapY(pt.y()));
                p.setPen(markerHalo ? QPen(Qt::white, 1.2) : QPen(Qt::NoPen));
                p.setBrush(curve.color);
                p.drawEllipse(at, markerRadius, markerRadius);
            }
        }
    }

    // ── Tick labels ─────────────────────────────────────────────────────────
    p.setFont(tickFont);
    p.setPen(QColor(0x68, 0x78, 0x8D));
    const qreal yLabelRight = plot.left() - 8.0;
    for (int i = 0; i < yAxis.ticks.size(); ++i) {
        const qreal gy = std::floor(mapY(yAxis.ticks.at(i))) + 0.5;
        p.drawText(QRectF(yLabelRight - maxYLabelW, gy - tickH * 0.5, maxYLabelW, tickH),
                   Qt::AlignRight | Qt::AlignVCenter, yLabels.at(i));
    }
    for (int i = 0; i < xAxis.ticks.size(); ++i) {
        const qreal gx = std::floor(mapX(xAxis.ticks.at(i))) + 0.5;
        p.drawText(QRectF(gx - 100.0, plot.bottom() + 7.0, 200.0, tickH),
                   Qt::AlignHCenter | Qt::AlignTop, xLabels.at(i));
    }

    // ── Axis titles ─────────────────────────────────────────────────────────
    p.setFont(axisFont);
    p.setPen(QColor(0x4E, 0x60, 0x78));
    const qreal yTitleTextW = axisFm.horizontalAdvance(yTitle);
    p.save();
    p.translate(contentLeft + axisTitleH * 0.5, plot.center().y());
    p.rotate(-90.0);
    p.drawText(QRectF(-yTitleTextW * 0.5 - 1.0, -axisTitleH * 0.5, yTitleTextW + 2.0, axisTitleH),
               Qt::AlignCenter, yTitle);
    p.restore();
    p.drawText(QRectF(plot.left(), contentBottom - axisTitleH, plot.width(), axisTitleH),
               Qt::AlignHCenter | Qt::AlignVCenter, xTitle);
}

// ─────────────────────────────────────────────────────────────────────────────
// OFPlotDialog
// ─────────────────────────────────────────────────────────────────────────────
OFPlotDialog::OFPlotDialog(const QString &title, const QString &subtitle,
                           const QVector<OFPlotSeries> &series, QWidget *parent)
    : QDialog(parent)
    , m_title(title)
    , m_subtitle(subtitle)
    , m_fieldName(deriveFieldName(title))
    , m_series(series)
{
    setObjectName(QStringLiteral("OFPlotDialog"));
    setWindowTitle(title.trimmed().isEmpty() ? QStringLiteral("Plot over Time") : title);
    setModal(false);
    setWindowModality(Qt::NonModal);
    setSizeGripEnabled(false);
    resize(760, 520);
    setMinimumSize(600, 420);
    setStyleSheet(WbTheme::styleSheet() + QStringLiteral(R"QSS(
QDialog#OFPlotDialog { background: #F7FAFD; }
QLabel#OFPlotTitle { color: #14253C; font-size: 20px; font-weight: 700; }
QLabel#OFPlotSubtitle { color: #64758B; font-size: 12px; }
QPushButton#OFPlotExport { min-height: 32px; min-width: 112px; }
QPushButton#OFPlotClose { min-height: 32px; min-width: 82px; }
)QSS"));

    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(22, 18, 22, 16);
    root->setSpacing(10);

    auto *head = new QVBoxLayout();
    head->setContentsMargins(2, 0, 2, 0);
    head->setSpacing(3);
    m_titleLabel = new QLabel(this);
    m_titleLabel->setObjectName(QStringLiteral("OFPlotTitle"));
    m_titleLabel->setWordWrap(true);
    m_titleLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    head->addWidget(m_titleLabel);
    m_subtitleLabel = new QLabel(this);
    m_subtitleLabel->setObjectName(QStringLiteral("OFPlotSubtitle"));
    m_subtitleLabel->setWordWrap(true);
    m_subtitleLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    head->addWidget(m_subtitleLabel);
    root->addLayout(head);

    m_canvas = new OFPlotCanvas(this);
    m_canvas->setAccessibleName(QStringLiteral("Plot over Time chart"));
    root->addWidget(m_canvas, 1);

    auto *foot = new QHBoxLayout();
    foot->setContentsMargins(2, 2, 0, 0);
    foot->setSpacing(8);
    m_status = new OFElidedLabel(this);
    m_status->setObjectName(QStringLiteral("OFPlotStatus"));
    m_status->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    m_status->setMinimumWidth(60);
    m_status->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    foot->addWidget(m_status, 1);

    m_exportBtn = new QPushButton(QStringLiteral("Export CSV…"), this);
    m_exportBtn->setObjectName(QStringLiteral("OFPlotExport"));
    m_exportBtn->setProperty("variant", QStringLiteral("primary"));
    m_exportBtn->setAutoDefault(false);
    m_exportBtn->setDefault(false);
    m_exportBtn->setCursor(Qt::PointingHandCursor);
    m_exportBtn->setToolTip(QStringLiteral("Write the plotted series to a CSV file"));
    m_exportBtn->setAccessibleName(QStringLiteral("Export CSV"));
    foot->addWidget(m_exportBtn);

    m_closeBtn = new QPushButton(QStringLiteral("Close"), this);
    m_closeBtn->setObjectName(QStringLiteral("OFPlotClose"));
    m_closeBtn->setAutoDefault(false);
    m_closeBtn->setDefault(false);
    m_closeBtn->setCursor(Qt::PointingHandCursor);
    m_closeBtn->setToolTip(QStringLiteral("Close the plot (Esc)"));
    foot->addWidget(m_closeBtn);
    root->addLayout(foot);

    connect(m_exportBtn, &QPushButton::clicked, this, &OFPlotDialog::exportCsvInteractively);
    connect(m_closeBtn, &QPushButton::clicked, this, &QDialog::reject);

    refreshHeader();
    rebuild();
}

void OFPlotDialog::refreshHeader()
{
    if (m_titleLabel) {
        m_titleLabel->setText(m_title);
        m_titleLabel->setVisible(!m_title.trimmed().isEmpty());
    }
    if (m_subtitleLabel) {
        m_subtitleLabel->setText(m_subtitle);
        m_subtitleLabel->setVisible(!m_subtitle.trimmed().isEmpty());
    }
    setWindowTitle(m_title.trimmed().isEmpty() ? QStringLiteral("Plot over Time") : m_title);
    if (m_canvas) {
        m_canvas->setAccessibleDescription(m_subtitle);
        m_canvas->setToolTip(m_subtitle);
    }
}

void OFPlotDialog::rebuild()
{
    if (m_canvas)
        m_canvas->setSeries(m_series);
    if (m_exportBtn)
        m_exportBtn->setEnabled(m_canvas && m_canvas->hasData());
    updateStatus();
}

void OFPlotDialog::setSeries(const QVector<OFPlotSeries> &series, const QString &subtitle)
{
    m_series = series;
    if (!subtitle.trimmed().isEmpty() && subtitle != m_subtitle) {
        m_subtitle = subtitle;
        refreshHeader();
    }
    m_lastExportPath.clear(); // a new data set invalidates the old "Exported …" note
    rebuild();
}

QVector<OFPlotSeries> OFPlotDialog::series() const
{
    return m_series;
}

void OFPlotDialog::setFieldName(const QString &fieldName)
{
    const QString trimmed = fieldName.trimmed();
    m_fieldName = trimmed.isEmpty() ? deriveFieldName(m_title) : trimmed;
}

QString OFPlotDialog::fieldName() const
{
    return m_fieldName;
}

QString OFPlotDialog::suggestedCsvFileName() const
{
    const QString safe = sanitizeFileComponent(m_fieldName);
    if (safe.isEmpty())
        return QStringLiteral("plot.csv");
    return QStringLiteral("plot_%1.csv").arg(safe);
}

void OFPlotDialog::updateStatus()
{
    if (!m_lastExportPath.isEmpty())
        return;
    if (!m_canvas || !m_canvas->hasData()) {
        setStatus(QString(), QStringLiteral("quiet"));
        return;
    }
    const int rows = m_canvas->sampleRowCount();
    const int curves = m_canvas->plottedSeriesCount();
    setStatus(QStringLiteral("%1 series · %2 time %3")
                  .arg(curves)
                  .arg(rows)
                  .arg(rows == 1 ? QStringLiteral("point") : QStringLiteral("points")),
              QStringLiteral("quiet"));
}

void OFPlotDialog::setStatus(const QString &text, const QString &state, const QString &toolTip)
{
    if (!m_status)
        return;
    QString colour = QStringLiteral("#8493A6");
    if (state == QLatin1String("ok"))
        colour = QStringLiteral("#157A54");
    else if (state == QLatin1String("error"))
        colour = QStringLiteral("#C0392B");
    m_status->setStyleSheet(QStringLiteral("color: %1; font-size: 11px;").arg(colour));
    m_status->setFullText(text, toolTip);
}

void OFPlotDialog::exportCsvInteractively()
{
    if (!m_canvas || !m_canvas->hasData())
        return;

    QString directory = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
    if (directory.isEmpty() || !QDir(directory).exists())
        directory = QDir::homePath();
    const QString start = QDir(directory).filePath(suggestedCsvFileName());
    const QString filter = QStringLiteral("CSV files (*.csv);;All files (*)");
    QString path = QFileDialog::getSaveFileName(this, QStringLiteral("Export plot data"), start, filter);
    if (path.isEmpty())
        return;
    if (QFileInfo(path).suffix().isEmpty())
        path += QStringLiteral(".csv");

    QString error;
    if (!exportCsv(path, &error)) {
        QMessageBox::warning(this, QStringLiteral("Export CSV"),
                             error.isEmpty() ? QStringLiteral("The CSV file could not be written.") : error);
    }
}

bool OFPlotDialog::exportCsv(const QString &filePath, QString *errorMessage)
{
    if (errorMessage)
        errorMessage->clear();
    QString error;
    if (!writeCsv(filePath, m_series, m_fieldName, m_title, m_subtitle, &error)) {
        if (errorMessage)
            *errorMessage = error;
        m_lastExportPath.clear();
        updateStatus(); // restore the quiet series/rows note underneath
        setStatus(QStringLiteral("Export failed — the file was not written"), QStringLiteral("error"), error);
        return false;
    }

    m_lastExportPath = filePath;
    const int curves = m_canvas ? m_canvas->plottedSeriesCount() : 0;
    const int rows = m_canvas ? m_canvas->sampleRowCount() : 0;
    const QString fileName = QFileInfo(filePath).fileName();
    setStatus(QStringLiteral("Exported %1 series · %2 %3 → %4")
                  .arg(curves)
                  .arg(rows)
                  .arg(rows == 1 ? QStringLiteral("row") : QStringLiteral("rows"))
                  .arg(fileName),
              QStringLiteral("ok"), QDir::toNativeSeparators(filePath));
    return true;
}

bool OFPlotDialog::writeCsv(const QString &filePath, const QVector<OFPlotSeries> &series,
                            const QString &fieldName, const QString &title,
                            const QString &subtitle, QString *errorMessage)
{
    if (errorMessage)
        errorMessage->clear();

    QString field = oneLine(fieldName).trimmed();
    if (field.isEmpty())
        field = oneLine(deriveFieldName(title)).trimmed();
    if (field.isEmpty())
        field = QStringLiteral("plot");
    const QString titleLine = oneLine(title).trimmed();
    const QString subtitleLine = oneLine(subtitle).trimmed();

    QStringList names;
    QVector<QHash<double, double>> columns;
    names.reserve(series.size());
    columns.reserve(series.size());
    for (int i = 0; i < series.size(); ++i) {
        names.append(seriesLabel(series.at(i), i));
        columns.append(valuesByTime(series.at(i)));
    }
    const QVector<double> times = collectTimes(series);

    QString out;
    out += QStringLiteral("# field: ") + field + QLatin1Char('\n');
    if (!titleLine.isEmpty())
        out += QStringLiteral("# title: ") + titleLine + QLatin1Char('\n');
    if (!subtitleLine.isEmpty())
        out += QStringLiteral("# subtitle: ") + subtitleLine + QLatin1Char('\n');
    out += QStringLiteral("time");
    for (const QString &name : names)
        out += QLatin1Char(',') + csvField(name);
    out += QLatin1Char('\n');

    for (double t : times) {
        QStringList cells;
        cells.reserve(1 + columns.size());
        cells.append(formatNumber(t));
        for (const QHash<double, double> &map : columns) {
            const auto it = map.constFind(t);
            cells.append(it != map.constEnd() ? formatNumber(it.value()) : QString());
        }
        out += cells.join(QLatin1Char(',')) + QLatin1Char('\n');
    }

    QSaveFile file(filePath);
    if (!file.open(QIODevice::WriteOnly)) {
        if (errorMessage)
            *errorMessage = QStringLiteral("Cannot open \"%1\" for writing: %2")
                                .arg(QDir::toNativeSeparators(filePath), file.errorString());
        return false;
    }
    const QByteArray bytes = out.toUtf8();
    if (file.write(bytes) != bytes.size()) {
        if (errorMessage)
            *errorMessage = QStringLiteral("Cannot write \"%1\": %2")
                                .arg(QDir::toNativeSeparators(filePath), file.errorString());
        file.cancelWriting();
        return false;
    }
    if (!file.commit()) {
        if (errorMessage)
            *errorMessage = QStringLiteral("Cannot save \"%1\": %2")
                                .arg(QDir::toNativeSeparators(filePath), file.errorString());
        return false;
    }
    return true;
}
