// Standalone check for the built-in animated GIF encoder (src/ofgifwriter.*).
//
// Builds a set of test animations (a field-view animation, loop / delay /
// scaling / alpha / palette edge cases and a 24-frame 1080p performance run),
// writes them with OFGifWriter, and stores reference PNGs for every frame plus
// a manifest.json.  verify_gif.py then decodes the GIFs with Pillow and checks
// the decoded pixels, frame count, duration, loop flag and file sizes against
// the manifest and reference PNGs.
//
// Run with QT_QPA_PLATFORM=offscreen and QT_QPA_FONTDIR=C:\Windows\Fonts so
// that QPainter text rendering works without a display.  Output goes to
// %TEMP%/ofgifwriter_check by default (override with --out <dir>).

#include "ofgifwriter.h"

#include <QColor>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QFont>
#include <QGuiApplication>
#include <QImage>
#include <QImageReader>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLinearGradient>
#include <QPainter>
#include <QPainterPath>
#include <QPen>
#include <QRectF>
#include <QString>
#include <QTextStream>
#include <QVector>

#include <cmath>

namespace {

constexpr int kBackgroundR = 0x0A;
constexpr int kBackgroundG = 0x16;
constexpr int kBackgroundB = 0x26;

QTextStream &console()
{
    static QTextStream stream(stdout);
    return stream;
}

// ---------------------------------------------------------------------------
// Small test harness
// ---------------------------------------------------------------------------

struct TestContext
{
    QDir outDir;
    QJsonArray cases;
    int checks = 0;
    int failures = 0;

    bool check(bool ok, const QString &what)
    {
        ++checks;
        if (!ok)
            ++failures;
        console() << (ok ? "  [PASS] " : "  [FAIL] ") << what << Qt::endl;
        return ok;
    }
};

// Independent re-statement of the documented delay rule: round delayMs to
// 10 ms (half away from zero), clamp to [20, 655350] ms.
int expectedDelayMs(int delayMs)
{
    const qint64 magnitude = delayMs < 0 ? -qint64(delayMs) : qint64(delayMs);
    qint64 cs = (magnitude + 5) / 10;
    if (delayMs < 0)
        cs = -cs;
    if (cs < 2)
        cs = 2;
    if (cs > 65535)
        cs = 65535;
    return int(cs * 10);
}

// Independent re-statement of the documented geometry rule.
QSize expectedTargetSize(const QSize &firstSize, int maxWidth)
{
    int width = firstSize.width();
    if (maxWidth > 0 && width > maxWidth)
        width = maxWidth;
    int height = int(std::llround(double(firstSize.height()) * double(width) / double(firstSize.width())));
    if (height < 1)
        height = 1;
    return QSize(width, height);
}

// Reference preprocessing built with QPainter (a deliberately different code
// path from the encoder's manual alpha blend): flatten onto #0A1626, then
// scale to the target size with SmoothTransformation.
QImage referenceFrame(const QImage &frame, const QSize &target)
{
    QImage canvas(frame.size(), QImage::Format_ARGB32_Premultiplied);
    canvas.fill(QColor(kBackgroundR, kBackgroundG, kBackgroundB));
    {
        QPainter p(&canvas);
        p.setCompositionMode(QPainter::CompositionMode_SourceOver);
        p.drawImage(0, 0, frame);
    }
    QImage rgb = canvas.convertToFormat(QImage::Format_RGB32);
    if (rgb.size() != target) {
        rgb = rgb.scaled(target, Qt::IgnoreAspectRatio, Qt::SmoothTransformation)
                  .convertToFormat(QImage::Format_RGB32);
    }
    return rgb;
}

double meanAbsError(const QImage &a, const QImage &b)
{
    if (a.size() != b.size() || a.isNull() || b.isNull())
        return -1.0;
    const QImage lhs = a.convertToFormat(QImage::Format_RGB32);
    const QImage rhs = b.convertToFormat(QImage::Format_RGB32);
    quint64 sum = 0;
    for (int y = 0; y < lhs.height(); ++y) {
        const QRgb *la = reinterpret_cast<const QRgb *>(lhs.constScanLine(y));
        const QRgb *lb = reinterpret_cast<const QRgb *>(rhs.constScanLine(y));
        for (int x = 0; x < lhs.width(); ++x) {
            sum += quint64(std::abs(qRed(la[x]) - qRed(lb[x])));
            sum += quint64(std::abs(qGreen(la[x]) - qGreen(lb[x])));
            sum += quint64(std::abs(qBlue(la[x]) - qBlue(lb[x])));
        }
    }
    return double(sum) / (double(lhs.width()) * lhs.height() * 3.0);
}

// ---------------------------------------------------------------------------
// Frame generators
// ---------------------------------------------------------------------------

QRgb jetRgb(double t)
{
    t = qBound(0.0, t, 1.0);
    const auto clamp01 = [](double v) { return qBound(0.0, v, 1.0); };
    const double r = clamp01(1.5 - std::fabs(4.0 * t - 3.0));
    const double g = clamp01(1.5 - std::fabs(4.0 * t - 2.0));
    const double b = clamp01(1.5 - std::fabs(4.0 * t - 1.0));
    return qRgb(int(r * 255.0 + 0.5), int(g * 255.0 + 0.5), int(b * 255.0 + 0.5));
}

// Smooth multi-hue "field" gradient with an optional moving marker and label.
QImage makeGradientFrame(int width, int height, double phase, bool annotated)
{
    QImage img(width, height, QImage::Format_RGB32);
    for (int y = 0; y < height; ++y) {
        QRgb *line = reinterpret_cast<QRgb *>(img.scanLine(y));
        const double fy = height > 1 ? double(y) / double(height - 1) : 0.0;
        for (int x = 0; x < width; ++x) {
            const double fx = width > 1 ? double(x) / double(width - 1) : 0.0;
            double v = 0.5 + 0.30 * std::sin(6.283185307179586 * (fx * 1.4 - phase))
                     + 0.16 * std::cos(6.283185307179586 * (fy * 1.7 + 0.35 * phase));
            v *= (0.72 + 0.28 * (1.0 - fy));
            const double band = std::exp(-std::pow((fy - (0.15 + 0.70 * phase)) / 0.06, 2.0));
            v = qBound(0.0, v + 0.10 * band, 1.0);
            line[x] = jetRgb(v);
        }
    }
    if (annotated) {
        QPainter p(&img);
        p.setRenderHint(QPainter::Antialiasing, true);
        p.setRenderHint(QPainter::TextAntialiasing, true);
        const double minDim = qMin(width, height);
        QFont font(QStringLiteral("Segoe UI"));
        font.setPixelSize(qMax(10, int(height * 0.075)));
        font.setWeight(QFont::DemiBold);
        p.setFont(font);
        const QString title = QStringLiteral("alpha.water   t = %1 s").arg(0.5 * phase, 0, 'f', 2);
        const QRectF textRect(width * 0.04, height * 0.04, width * 0.92, height * 0.14);
        p.setPen(QColor(0, 0, 0, 190));
        p.drawText(textRect.translated(1.5, 1.5), Qt::AlignLeft | Qt::AlignVCenter, title);
        p.setPen(QColor(255, 255, 255));
        p.drawText(textRect, Qt::AlignLeft | Qt::AlignVCenter, title);

        p.setPen(QPen(QColor(255, 255, 255, 235), qMax(2.0, minDim * 0.012)));
        p.setBrush(Qt::NoBrush);
        p.drawEllipse(QPointF((0.14 + 0.72 * phase) * width, 0.80 * height),
                      minDim * 0.055, minDim * 0.055);
        p.end();
    }
    return img;
}

// One frame of the field-view animation: the real workbench screenshot with a
// moving translucent scan band, a probe marker inside the field and a time
// readout badge.  All overlay geometry is expressed as fractions of the frame
// so the same function works for 1806x959 and 1920x1080 inputs.
QImage makeFieldFrame(const QImage &base, double phase)
{
    QImage frame = base.convertToFormat(QImage::Format_ARGB32);
    if (frame.isNull())
        return frame;
    const double w = double(frame.width());
    const double h = double(frame.height());
    const double minDim = qMin(w, h);

    QPainter p(&frame);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::TextAntialiasing, true);

    // Translucent cyan scan band sweeping across the whole scene.
    const double bandWidth = 0.060 * w;
    const double centerX = (-0.08 + 1.16 * phase) * w;
    QLinearGradient band(centerX - bandWidth, 0.0, centerX + bandWidth, 0.0);
    band.setColorAt(0.0, QColor(110, 210, 255, 0));
    band.setColorAt(0.5, QColor(110, 210, 255, 56));
    band.setColorAt(1.0, QColor(110, 210, 255, 0));
    p.fillRect(QRectF(centerX - bandWidth, 0.0, 2.0 * bandWidth, h), band);

    QLinearGradient core(centerX - 0.012 * w, 0.0, centerX + 0.012 * w, 0.0);
    core.setColorAt(0.0, QColor(255, 255, 255, 0));
    core.setColorAt(0.5, QColor(255, 255, 255, 70));
    core.setColorAt(1.0, QColor(255, 255, 255, 0));
    p.fillRect(QRectF(centerX - 0.012 * w, 0.0, 0.024 * w, h), core);

    // Probe marker moving diagonally across the coloured field block.
    const double px = (0.525 + 0.17 * phase) * w;
    const double py = (0.385 + 0.32 * phase) * h;
    const double radius = 0.011 * minDim;
    p.setPen(QPen(QColor(255, 255, 255, 230), qMax(2.0, 0.0028 * minDim)));
    p.setBrush(QColor(255, 255, 255, 36));
    p.drawEllipse(QPointF(px, py), radius, radius);
    p.setPen(QPen(QColor(255, 255, 255, 220), qMax(1.5, 0.0018 * minDim)));
    p.drawLine(QPointF(px - radius * 1.7, py), QPointF(px - radius * 0.55, py));
    p.drawLine(QPointF(px + radius * 0.55, py), QPointF(px + radius * 1.7, py));
    p.drawLine(QPointF(px, py - radius * 1.7), QPointF(px, py - radius * 0.55));
    p.drawLine(QPointF(px, py + radius * 0.55), QPointF(px, py + radius * 1.7));

    QFont labelFont(QStringLiteral("Segoe UI"));
    labelFont.setPixelSize(qMax(10, int(0.021 * h)));
    labelFont.setWeight(QFont::DemiBold);
    p.setFont(labelFont);
    const QString probeText = QStringLiteral("probe  alpha = %1").arg(0.35 + 0.55 * phase, 0, 'f', 2);
    const QRectF probeRect(px + radius * 1.8, py - radius * 2.4, 0.20 * w, 0.045 * h);
    p.setPen(QColor(0, 0, 0, 200));
    p.drawText(probeRect.translated(1.5, 1.5), Qt::AlignLeft | Qt::AlignVCenter, probeText);
    p.setPen(QColor(255, 255, 255));
    p.drawText(probeRect, Qt::AlignLeft | Qt::AlignVCenter, probeText);

    // Time readout badge with a progress bar, bottom centre of the scene.
    const QRectF badge(0.43 * w, 0.905 * h, 0.23 * w, 0.052 * h);
    QPainterPath badgePath;
    badgePath.addRoundedRect(badge, 0.010 * h, 0.010 * h);
    p.fillPath(badgePath, QColor(5, 14, 28, 205));
    p.setPen(QPen(QColor(95, 170, 240, 150), qMax(1.0, 0.0016 * h)));
    p.setBrush(Qt::NoBrush);
    p.drawPath(badgePath);
    p.setPen(Qt::NoPen);

    const QRectF track(badge.left() + 0.010 * w, badge.bottom() - 0.011 * h,
                       badge.width() - 0.020 * w, qMax(2.0, 0.005 * h));
    p.setBrush(QColor(40, 62, 92, 220));
    p.drawRoundedRect(track, track.height() / 2.0, track.height() / 2.0);
    QRectF fill = track;
    fill.setWidth(track.width() * (0.04 + 0.96 * phase));
    p.setBrush(QColor(85, 190, 255, 240));
    p.drawRoundedRect(fill, fill.height() / 2.0, fill.height() / 2.0);

    QFont badgeFont(QStringLiteral("Segoe UI"));
    badgeFont.setPixelSize(qMax(10, int(0.0225 * h)));
    badgeFont.setWeight(QFont::DemiBold);
    p.setFont(badgeFont);
    p.setPen(QColor(232, 242, 255));
    const QString timeText = QStringLiteral("t = %1 s   |   alpha.water").arg(0.5 * phase, 0, 'f', 2);
    p.drawText(QRectF(badge.left() + 0.013 * w, badge.top() + 0.002 * h,
                      badge.width() - 0.026 * w, badge.height() - 0.016 * h),
               Qt::AlignVCenter | Qt::AlignLeft, timeText);
    p.end();
    return frame;
}

// Frames with different sizes / aspect ratios for the "mixed sizes" case.
QImage makeMixedFrame(int width, int height, int variant)
{
    QImage img(width, height, QImage::Format_RGB32);
    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing, true);
    if (variant == 0) {
        p.fillRect(QRectF(0, 0, width * 0.5, height), QColor(176, 48, 48));
        p.fillRect(QRectF(width * 0.5, 0, width * 0.5, height), QColor(32, 128, 128));
        p.fillRect(QRectF(0, height * 0.4, width, height * 0.2), QColor(240, 240, 240));
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(255, 200, 40));
        p.drawEllipse(QPointF(width * 0.25, height * 0.5), height * 0.12, height * 0.12);
    } else if (variant == 1) {
        p.fillRect(QRectF(0, 0, width * 0.5, height), QColor(48, 160, 48));
        p.fillRect(QRectF(width * 0.5, 0, width * 0.5, height), QColor(224, 192, 32));
        p.setPen(QPen(QColor(14, 14, 20), qMax(2.0, height * 0.025)));
        p.drawLine(QPointF(0, 0), QPointF(width, height));
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(20, 20, 28));
        p.drawRect(QRectF(width * 0.42, height * 0.12, width * 0.16, height * 0.22));
    } else {
        for (int i = 0; i < 6; ++i) {
            const QColor color = (i % 3 == 0) ? QColor(92, 48, 160)
                               : (i % 3 == 1 ? QColor(230, 120, 30) : QColor(110, 110, 120));
            p.fillRect(QRectF(width * i / 6.0, 0, width / 6.0 + 1, height), color);
        }
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(250, 250, 250));
        p.drawEllipse(QPointF(width * 0.5, height * 0.5), height * 0.2, height * 0.2);
        p.setBrush(QColor(20, 30, 50));
        p.drawEllipse(QPointF(width * 0.5, height * 0.5), height * 0.09, height * 0.09);
    }
    p.end();
    return img;
}

QImage makeCheckerboard(int width, int height, const QColor &a, const QColor &b, int cell)
{
    QImage img(width, height, QImage::Format_RGB32);
    for (int y = 0; y < height; ++y) {
        QRgb *line = reinterpret_cast<QRgb *>(img.scanLine(y));
        for (int x = 0; x < width; ++x) {
            const bool even = ((x / cell) + (y / cell)) % 2 == 0;
            line[x] = even ? a.rgb() : b.rgb();
        }
    }
    return img;
}

QImage makeStripedFrame(int width, int height, int phase, int stripeWidth)
{
    static const QRgb colors[5] = {
        0xFFE6194B, 0xFF3CB44B, 0xFFFFE119, 0xFF4363D8, 0xFFF58231
    };
    QImage img(width, height, QImage::Format_RGB32);
    for (int y = 0; y < height; ++y) {
        QRgb *line = reinterpret_cast<QRgb *>(img.scanLine(y));
        for (int x = 0; x < width; ++x) {
            int band = ((x + 2 * y) / stripeWidth + phase) % 5;
            if (band < 0)
                band += 5;
            line[x] = colors[band];
        }
    }
    return img;
}

// ---------------------------------------------------------------------------
// Case runner
// ---------------------------------------------------------------------------

QString refFileName(const QString &pattern, int index)
{
    QString name = pattern;
    name.replace(QStringLiteral("%1"), QStringLiteral("%1").arg(index, 2, 10, QLatin1Char('0')));
    return name;
}

void runCase(TestContext &ctx, const QString &name, const QList<QImage> &frames,
             const QString &refPattern, int delayMs, bool loop, int maxWidth,
             const QString &notes = QString(), const QJsonObject &extra = QJsonObject())
{
    console() << Qt::endl
              << "== " << name << ": " << frames.size() << " frames, delayMs=" << delayMs
              << ", loop=" << (loop ? "true" : "false") << ", maxWidth=" << maxWidth
              << Qt::endl;

    const QSize target = expectedTargetSize(frames.first().size(), maxWidth);

    bool refsOk = frames.size() > 0;
    for (int i = 0; refsOk && i < frames.size(); ++i) {
        const QImage ref = referenceFrame(frames.at(i), target);
        const QString refPath = ctx.outDir.filePath(refFileName(refPattern, i));
        if (ref.isNull() || !ref.save(refPath, "PNG"))
            refsOk = false;
    }
    ctx.check(refsOk, QStringLiteral("reference PNGs written (%1 frames, %2x%3)")
                          .arg(frames.size()).arg(target.width()).arg(target.height()));

    const QString gifPath = ctx.outDir.filePath(name + QStringLiteral(".gif"));
    QFile::remove(gifPath);
    QString error = QStringLiteral("stale error text");
    QElapsedTimer timer;
    timer.start();
    const bool ok = OFGifWriter::write(gifPath, frames, delayMs, loop, maxWidth, &error);
    const qint64 elapsedMs = timer.elapsed();
    const qint64 bytes = QFileInfo(gifPath).size();

    ctx.check(ok, ok ? QStringLiteral("OFGifWriter::write returned true")
                     : QStringLiteral("OFGifWriter::write failed: %1").arg(error));
    ctx.check(ok && error.isEmpty(), QStringLiteral("error string cleared on success"));
    ctx.check(ok && bytes > 0, QStringLiteral("wrote %1 bytes (%2 KB) in %3 ms (%4 ms/frame)")
                                   .arg(bytes).arg(bytes / 1024.0, 0, 'f', 1).arg(elapsedMs)
                                   .arg(elapsedMs / double(qMax(1, int(frames.size()))), 0, 'f', 1));
    if (!ok)
        return;

    QJsonObject obj;
    obj.insert(QStringLiteral("name"), name);
    obj.insert(QStringLiteral("file"), name + QStringLiteral(".gif"));
    obj.insert(QStringLiteral("frames"), frames.size());
    obj.insert(QStringLiteral("width"), target.width());
    obj.insert(QStringLiteral("height"), target.height());
    obj.insert(QStringLiteral("inputWidth"), frames.first().width());
    obj.insert(QStringLiteral("inputHeight"), frames.first().height());
    obj.insert(QStringLiteral("delayMs"), delayMs);
    QJsonArray durations;
    for (int i = 0; i < frames.size(); ++i)
        durations.append(expectedDelayMs(delayMs));
    obj.insert(QStringLiteral("durationsMs"), durations);
    obj.insert(QStringLiteral("loop"), loop);
    obj.insert(QStringLiteral("maxWidth"), maxWidth);
    obj.insert(QStringLiteral("reference"), refPattern);
    obj.insert(QStringLiteral("notes"), notes);
    obj.insert(QStringLiteral("elapsedMs"), elapsedMs);
    obj.insert(QStringLiteral("bytes"), bytes);
    for (auto it = extra.constBegin(); it != extra.constEnd(); ++it)
        obj.insert(it.key(), it.value());
    ctx.cases.append(obj);
}

void buildFieldCases(TestContext &ctx, const QImage &source, int perfFrames)
{
    const QImage base = source.convertToFormat(QImage::Format_ARGB32);

    // Main deliverable-style animation: 11 frames, 960x510, 250 ms, looping.
    {
        QList<QImage> frames;
        for (int k = 0; k < 11; ++k)
            frames.append(makeFieldFrame(base, k / 10.0));
        runCase(ctx, QStringLiteral("field_anim"), frames, QStringLiteral("ref/field_%1.png"),
                250, true, 960,
                QStringLiteral("docs/images/field_view.png (1806x959) + moving scan band, probe marker, "
                               "time readout; 11 frames at 960x510, 250 ms, loop"));
    }

    // Same animation with loop=false (no NETSCAPE extension).
    {
        QList<QImage> frames;
        for (int k = 0; k < 5; ++k)
            frames.append(makeFieldFrame(base, k / 4.0));
        runCase(ctx, QStringLiteral("field_once"), frames, QStringLiteral("ref/field_once_%1.png"),
                120, false, 960,
                QStringLiteral("loop=false: no NETSCAPE2.0 extension, plays once; delay 120 ms"));
    }

    // Two frames reused for the maxWidth scaling cases.
    QList<QImage> twoFrames;
    twoFrames << makeFieldFrame(base, 0.0) << makeFieldFrame(base, 0.5);

    runCase(ctx, QStringLiteral("scale_960_2f"), twoFrames, QStringLiteral("ref/scale960_%1.png"),
            100, false, 960,
            QStringLiteral("1806x959 scaled to width 960 -> 960x510 (aspect preserved)"));
    runCase(ctx, QStringLiteral("scale_100"), twoFrames, QStringLiteral("ref/scale100_%1.png"),
            100, false, 100,
            QStringLiteral("1806x959 scaled to width 100 -> 100x53 (qRound(959*100/1806))"));

    // 24 x 1920x1080 performance run.
    if (perfFrames > 0) {
        const QImage perfBase = source.scaled(1920, 1080, Qt::IgnoreAspectRatio, Qt::SmoothTransformation)
                                    .convertToFormat(QImage::Format_ARGB32);
        QList<QImage> frames;
        for (int k = 0; k < perfFrames; ++k)
            frames.append(makeFieldFrame(perfBase, perfFrames > 1 ? k / double(perfFrames - 1) : 0.0));
        runCase(ctx, QStringLiteral("perf_%1x1080p").arg(perfFrames), frames,
                QStringLiteral("ref/perf_%1.png"), 80, true, 960,
                QStringLiteral("%1 source frames of 1920x1080 (SmoothTransformation-scaled field view) "
                               "encoded at 960x540").arg(perfFrames));
    }
}

void buildLayoutCases(TestContext &ctx)
{
    // Delay rounding / clamping: 2 frames each, 96x64.
    const int delays[] = { -500, 0, 5, 24, 25, 26, 100, 249, 250, 254, 255, 700000 };
    for (int delayMs : delays) {
        QList<QImage> frames;
        frames << makeGradientFrame(96, 64, 0.0, false) << makeGradientFrame(96, 64, 0.5, false);
        const QString name = QStringLiteral("delay_%1").arg(delayMs < 0 ? QStringLiteral("neg%1").arg(-delayMs)
                                                                       : QString::number(delayMs));
        runCase(ctx, name, frames, QStringLiteral("ref/%1_%2.png").arg(name).arg(QStringLiteral("%1")),
                delayMs, true, 0,
                QStringLiteral("delayMs=%1 -> expected %2 ms per frame (GCE centiseconds)")
                    .arg(delayMs).arg(expectedDelayMs(delayMs)));
    }

    // maxWidth <= 0 and larger-than-source maxWidth: never upscale.
    {
        QList<QImage> frames;
        frames << makeGradientFrame(320, 180, 0.0, true) << makeGradientFrame(320, 180, 0.5, true);
        runCase(ctx, QStringLiteral("scale_max0"), frames, QStringLiteral("ref/scale_max0_%1.png"),
                100, true, 0, QStringLiteral("maxWidth=0 means no downscale: 320x180 stays 320x180"));
        runCase(ctx, QStringLiteral("scale_4000"), frames, QStringLiteral("ref/scale_4000_%1.png"),
                100, true, 4000, QStringLiteral("maxWidth=4000 > 320: width is never upscaled -> 320x180"));
        runCase(ctx, QStringLiteral("scale_neg5"), frames, QStringLiteral("ref/scale_neg5_%1.png"),
                100, true, -5, QStringLiteral("maxWidth=-5 is treated like 0 (no downscale) -> 320x180"));
        runCase(ctx, QStringLiteral("scale_exact"), frames, QStringLiteral("ref/scale_exact_%1.png"),
                100, true, 320, QStringLiteral("maxWidth equals source width -> unchanged 320x180"));
    }

    // Odd aspect ratio rounding: 321x181 at maxWidth=100 -> 100x56.
    {
        QList<QImage> frames;
        frames << makeGradientFrame(321, 181, 0.1, false) << makeGradientFrame(321, 181, 0.6, false);
        runCase(ctx, QStringLiteral("scale_odd"), frames, QStringLiteral("ref/scale_odd_%1.png"),
                100, true, 100,
                QStringLiteral("321x181 at maxWidth=100 -> 100x56 (round(181*100/321)=56)"));
    }

    // Mismatched frame sizes: output geometry comes from the first frame and
    // every later frame is stretched to it.
    {
        QList<QImage> frames;
        frames << makeMixedFrame(640, 360, 0)
               << makeMixedFrame(300, 300, 1)
               << makeMixedFrame(500, 150, 2)
               << makeMixedFrame(640, 360, 1);
        runCase(ctx, QStringLiteral("mixed_sizes"), frames, QStringLiteral("ref/mixed_%1.png"),
                100, true, 400,
                QStringLiteral("frames 640x360, 300x300, 500x150, 640x360 -> first frame defines "
                               "400x225; all later frames stretched to 400x225"));
    }

    // Alpha handling: frame 0 fully transparent, frame 1 semi-transparent with
    // opaque and translucent shapes, frame 2 opaque RGB32.
    {
        QImage transparent(320, 180, QImage::Format_ARGB32);
        transparent.fill(Qt::transparent);

        QImage semi(320, 180, QImage::Format_ARGB32);
        semi.fill(QColor(0, 180, 255, 128));
        {
            QPainter p(&semi);
            p.setRenderHint(QPainter::Antialiasing, true);
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(255, 255, 255, 255));
            p.drawEllipse(QPointF(90, 90), 48, 48);
            p.setBrush(QColor(255, 220, 0, 90));
            p.drawRoundedRect(QRectF(140, 50, 130, 80), 12, 12);
            p.setPen(QPen(QColor(255, 80, 80, 200), 6));
            p.drawLine(QPointF(20, 160), QPointF(300, 20));
        }

        QImage opaque(320, 180, QImage::Format_RGB32);
        opaque.fill(QColor(0x33, 0x66, 0x99));
        {
            QPainter p(&opaque);
            p.setRenderHint(QPainter::Antialiasing, true);
            p.setRenderHint(QPainter::TextAntialiasing, true);
            p.fillRect(QRectF(40, 40, 240, 100), QColor(0xE8, 0x8A, 0x2E));
            p.setPen(QColor(255, 255, 255));
            QFont font(QStringLiteral("Segoe UI"));
            font.setPixelSize(26);
            font.setWeight(QFont::Bold);
            p.setFont(font);
            p.drawText(QRectF(0, 60, 320, 60), Qt::AlignCenter, QStringLiteral("opaque"));
        }

        QList<QImage> frames;
        frames << transparent << semi << opaque;

        // Sanity: the reference for a fully transparent frame must be exactly
        // the workbench background #0A1626.
        const QImage bgRef = referenceFrame(transparent, QSize(320, 180));
        const QRgb bg = bgRef.isNull() ? 0 : bgRef.pixel(0, 0);
        ctx.check(!bgRef.isNull() && qRed(bg) == kBackgroundR && qGreen(bg) == kBackgroundG
                      && qBlue(bg) == kBackgroundB,
                  QStringLiteral("fully transparent frame composites to #0A1626 (reference: #%1%2%3)")
                      .arg(qRed(bg), 2, 16, QLatin1Char('0'))
                      .arg(qGreen(bg), 2, 16, QLatin1Char('0'))
                      .arg(qBlue(bg), 2, 16, QLatin1Char('0')));

        QJsonObject extra;
        QJsonArray solid;
        solid.append(kBackgroundR);
        solid.append(kBackgroundG);
        solid.append(kBackgroundB);
        extra.insert(QStringLiteral("solidFrame0"), solid);
        runCase(ctx, QStringLiteral("alpha_bg"), frames, QStringLiteral("ref/alpha_%1.png"),
                100, true, 0,
                QStringLiteral("transparent / semi-transparent / opaque ARGB frames flattened onto "
                               "#0A1626"),
                extra);
    }

    // Tiny and low-colour frames exercise small palettes / low LZW code sizes.
    {
        QImage red(1, 1, QImage::Format_RGB32);
        red.fill(QColor(220, 30, 30));
        QImage green(1, 1, QImage::Format_RGB32);
        green.fill(QColor(30, 200, 60));
        QList<QImage> tiny;
        tiny << red << green;
        runCase(ctx, QStringLiteral("tiny_1x1"), tiny, QStringLiteral("ref/tiny_%1.png"),
                100, true, 0,
                QStringLiteral("1x1 frames, 1 colour per frame -> 2-entry local table, LZW min code size 2"));
    }
    {
        QList<QImage> frames;
        frames << makeCheckerboard(320, 180, QColor(0xB0, 0x30, 0x30), QColor(0x20, 0x30, 0x60), 20)
               << makeCheckerboard(320, 180, QColor(0x20, 0x30, 0x60), QColor(0xB0, 0x30, 0x30), 20);
        runCase(ctx, QStringLiteral("two_color"), frames, QStringLiteral("ref/two_color_%1.png"),
                100, false, 0,
                QStringLiteral("2-colour checkerboard -> palette bits=1, table size 2, LZW min code size 2"));
    }
    {
        QList<QImage> frames;
        frames << makeStripedFrame(320, 180, 0, 24) << makeStripedFrame(320, 180, 1, 24);
        runCase(ctx, QStringLiteral("five_color"), frames, QStringLiteral("ref/five_color_%1.png"),
                120, true, 0,
                QStringLiteral("5-colour stripes -> palette bits=3, 8-entry local table, LZW min code size 3"));
    }

    // Non-ARGB32 input formats must be accepted (the encoder converts every
    // frame internally): RGB888, Indexed8 with a colour table, Grayscale8 and
    // premultiplied ARGB32 with semi-transparent content.
    {
        // QPainter cannot paint on Format_RGB888 directly, so paint in ARGB32
        // and convert the finished frame to RGB888.
        QImage rgb888Source(160, 90, QImage::Format_ARGB32);
        rgb888Source.fill(QColor(200, 90, 30));
        {
            QPainter p(&rgb888Source);
            p.fillRect(QRectF(20, 20, 120, 50), QColor(30, 60, 150));
            p.setPen(QColor(255, 255, 255));
            QFont font(QStringLiteral("Segoe UI"));
            font.setPixelSize(18);
            font.setWeight(QFont::Bold);
            p.setFont(font);
            p.drawText(QRectF(0, 20, 160, 50), Qt::AlignCenter, QStringLiteral("RGB888"));
        }
        const QImage rgb888 = rgb888Source.convertToFormat(QImage::Format_RGB888);

        QImage indexed(160, 90, QImage::Format_Indexed8);
        QVector<QRgb> table;
        table << qRgb(10, 22, 38) << qRgb(240, 180, 40) << qRgb(80, 190, 255) << qRgb(230, 60, 80);
        indexed.setColorTable(table);
        for (int y = 0; y < indexed.height(); ++y) {
            for (int x = 0; x < indexed.width(); ++x)
                indexed.setPixel(x, y, ((x / 20) + (y / 15)) % 4);
        }

        QImage gray(160, 90, QImage::Format_Grayscale8);
        for (int y = 0; y < gray.height(); ++y) {
            uchar *line = gray.scanLine(y);
            for (int x = 0; x < gray.width(); ++x)
                line[x] = uchar(qBound(0, (x * 255) / 159 - (y / 4), 255));
        }

        QImage premul(160, 90, QImage::Format_ARGB32_Premultiplied);
        premul.fill(Qt::transparent);
        {
            QPainter p(&premul);
            p.setRenderHint(QPainter::Antialiasing, true);
            p.fillRect(QRectF(10, 10, 90, 60), QColor(255, 80, 40, 160));
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(60, 200, 240, 200));
            p.drawEllipse(QPointF(115, 50), 28, 28);
        }

        QList<QImage> frames;
        frames << rgb888 << indexed << gray << premul;
        runCase(ctx, QStringLiteral("input_formats"), frames, QStringLiteral("ref/formats_%1.png"),
                100, true, 0,
                QStringLiteral("RGB888, Indexed8, Grayscale8 and premultiplied ARGB32 input frames "
                               "(converted to opaque ARGB32 internally)"));
    }

    // Smooth gradient with text: the "field animation" look on a synthetic
    // background, used to judge colour fidelity and gradient recognisability.
    {
        QList<QImage> frames;
        for (int k = 0; k < 3; ++k)
            frames << makeGradientFrame(480, 270, k / 2.0, true);
        runCase(ctx, QStringLiteral("gradient"), frames, QStringLiteral("ref/gradient_%1.png"),
                150, true, 0,
                QStringLiteral("480x270 jet-colourmap gradient + antialiased text, 256-colour median cut"));
    }
}

void testErrors(TestContext &ctx)
{
    console() << Qt::endl << "== error handling" << Qt::endl;
    const QString dir = ctx.outDir.absolutePath();

    // 1. Empty frame list.
    {
        const QString path = ctx.outDir.filePath(QStringLiteral("err_empty.gif"));
        QFile::remove(path);
        QString error = QStringLiteral("stale");
        const bool ok = OFGifWriter::write(path, QList<QImage>(), 100, true, 960, &error);
        ctx.check(!ok && !error.isEmpty() && !QFile::exists(path),
                  QStringLiteral("empty frames -> false, error=\"%1\", no file").arg(error));
    }

    // 2. Null frame inside the list.
    {
        QList<QImage> frames;
        frames << QImage() << QImage(8, 8, QImage::Format_RGB32);
        const QString path = ctx.outDir.filePath(QStringLiteral("err_null.gif"));
        QString error;
        const bool ok = OFGifWriter::write(path, frames, 100, true, 0, &error);
        ctx.check(!ok && !error.isEmpty() && !QFile::exists(path),
                  QStringLiteral("null frame -> false, error=\"%1\", no file").arg(error));
    }

    // 3. Zero-sized frame (QImage(0, 8) is null).
    {
        QList<QImage> frames;
        frames << QImage(0, 8, QImage::Format_RGB32);
        const QString path = ctx.outDir.filePath(QStringLiteral("err_zero.gif"));
        QString error;
        const bool ok = OFGifWriter::write(path, frames, 100, true, 0, &error);
        ctx.check(!ok && !error.isEmpty() && !QFile::exists(path),
                  QStringLiteral("zero-size frame -> false, error=\"%1\", no file").arg(error));
    }

    // 4. Target directory does not exist.
    {
        const QString path = ctx.outDir.filePath(QStringLiteral("no_such_dir/sub/out.gif"));
        QFile::remove(path);
        QString error;
        const bool ok = OFGifWriter::write(path, QList<QImage>() << QImage(16, 16, QImage::Format_RGB32),
                                          100, true, 0, &error);
        ctx.check(!ok && !error.isEmpty() && !QFile::exists(path),
                  QStringLiteral("unwritable path -> false, error=\"%1\"").arg(error));
    }

    // 5. Target path is an existing directory.
    {
        const QString path = ctx.outDir.filePath(QStringLiteral("ref"));
        QString error;
        const bool ok = OFGifWriter::write(path, QList<QImage>() << QImage(16, 16, QImage::Format_RGB32),
                                          100, true, 0, &error);
        ctx.check(!ok && !error.isEmpty() && QDir(path).exists(),
                  QStringLiteral("path is a directory -> false, error=\"%1\"").arg(error));
    }

    // 6. Failure with a null error pointer must not crash.
    {
        const bool ok = OFGifWriter::write(ctx.outDir.filePath(QStringLiteral("err_nullptr.gif")),
                                          QList<QImage>(), 100, true, 0, nullptr);
        ctx.check(!ok && !QFile::exists(ctx.outDir.filePath(QStringLiteral("err_nullptr.gif"))),
                  QStringLiteral("failure with error=nullptr returns false without crashing"));
    }

    // 7. Target larger than the GIF limit (70000 px wide -> error before any
    //    scaling/allocation of palette state).
    {
        QImage wide(70000, 4, QImage::Format_RGB32);
        wide.fill(QColor(10, 20, 30));
        QString error;
        const bool ok = OFGifWriter::write(ctx.outDir.filePath(QStringLiteral("err_too_wide.gif")),
                                          QList<QImage>() << wide, 100, true, 0, &error);
        ctx.check(!ok && !error.isEmpty() && !QFile::exists(ctx.outDir.filePath(QStringLiteral("err_too_wide.gif"))),
                  QStringLiteral("output wider than 65535 -> false, error=\"%1\"").arg(error));
    }

    // 8. Success must clear a stale error string.
    {
        QImage frame(64, 48, QImage::Format_RGB32);
        frame.fill(QColor(40, 90, 140));
        const QString path = ctx.outDir.filePath(QStringLiteral("err_cleared.gif"));
        QFile::remove(path);
        QString error = QStringLiteral("stale");
        const bool ok = OFGifWriter::write(path, QList<QImage>() << frame, 100, false, 0, &error);
        ctx.check(ok && error.isEmpty() && QFileInfo(path).size() > 0,
                  QStringLiteral("success clears a stale error string and writes a valid file"));
        QFile::remove(path);
    }
}

// Decode field_anim.gif with Qt's own GIF reader as a second decoder (the
// Pillow check is the primary one).  Every frame is a full-canvas opaque image,
// so the decoded frames must match the reference PNGs.
void checkQtReadback(TestContext &ctx, const QString &gifName, int expectedFrames,
                     const QSize &expectedSize, const QString &refPattern)
{
    console() << Qt::endl << "== Qt QImageReader readback of " << gifName << Qt::endl;
    const QString gifPath = ctx.outDir.filePath(gifName);
    QImageReader reader(gifPath);
    const int count = reader.imageCount();
    const QSize size = reader.size();
    ctx.check(count == expectedFrames,
              QStringLiteral("imageCount() = %1 (expected %2)").arg(count).arg(expectedFrames));
    ctx.check(size == expectedSize,
              QStringLiteral("canvas = %1x%2 (expected %3x%4)")
                  .arg(size.width()).arg(size.height())
                  .arg(expectedSize.width()).arg(expectedSize.height()));

    int decoded = 0;
    double worstMae = 0.0;
    const int limit = qBound(0, count, expectedFrames);
    for (int i = 0; i < limit; ++i) {
        const QImage img = reader.read();
        if (img.isNull())
            break;
        ++decoded;
        const QImage ref = QImage(ctx.outDir.filePath(refFileName(refPattern, i)));
        const double mae = meanAbsError(img, ref);
        if (mae < 0.0) {
            worstMae = 1e9;
            break;
        }
        worstMae = qMax(worstMae, mae);
    }
    ctx.check(decoded == expectedFrames,
              QStringLiteral("decoded %1/%2 frames").arg(decoded).arg(expectedFrames));
    ctx.check(worstMae < 10.0,
              QStringLiteral("decoded frames match reference PNGs (worst MAE %1)").arg(worstMae, 0, 'f', 3));
}

} // namespace

int main(int argc, char *argv[])
{
    // Make the check runnable headless even when the caller forgets the env.
    if (qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM"))
        qputenv("QT_QPA_PLATFORM", "offscreen");
#ifdef Q_OS_WIN
    if (qEnvironmentVariableIsEmpty("QT_QPA_FONTDIR"))
        qputenv("QT_QPA_FONTDIR", "C:/Windows/Fonts");
#endif

    QGuiApplication app(argc, argv);
    const QStringList args = QCoreApplication::arguments();

    QString outPath = QDir::tempPath() + QStringLiteral("/ofgifwriter_check");
    QString imagePath = QStringLiteral(OFGIF_TEST_SOURCE_DIR) + QStringLiteral("/../../docs/images/field_view.png");
    int perfFrames = 24;
    for (int i = 1; i < args.size(); ++i) {
        const QString &arg = args.at(i);
        if (arg == QLatin1String("--out") && i + 1 < args.size())
            outPath = args.at(++i);
        else if (arg == QLatin1String("--images") && i + 1 < args.size())
            imagePath = args.at(++i);
        else if (arg == QLatin1String("--perf-frames") && i + 1 < args.size())
            perfFrames = qBound(0, args.at(++i).toInt(), 120);
        else if (arg == QLatin1String("--help")) {
            console() << "usage: gif_writer_check [--out DIR] [--images field_view.png] [--perf-frames N]" << Qt::endl;
            return 0;
        }
    }

    imagePath = QFileInfo(imagePath).canonicalFilePath();
    QImage source(imagePath);
    if (source.isNull()) {
        console() << "FATAL: cannot load source image: " << imagePath << Qt::endl;
        return 2;
    }
    console() << "source image: " << imagePath << " (" << source.width() << "x" << source.height()
              << ", " << source.format() << ")" << Qt::endl;

    // Fresh output directory: remove stale GIFs / reference PNGs / decoded PNGs.
    QDir outDir(outPath);
    if (outDir.exists() && !outDir.removeRecursively()) {
        console() << "FATAL: cannot clean output directory: " << outDir.absolutePath() << Qt::endl;
        return 2;
    }
    if (!QDir().mkpath(outDir.absoluteFilePath(QStringLiteral("ref")))) {
        console() << "FATAL: cannot create output directory: " << outDir.absolutePath() << Qt::endl;
        return 2;
    }
    console() << "output directory: " << outDir.absolutePath() << Qt::endl;

    TestContext ctx;
    ctx.outDir = outDir;

    buildFieldCases(ctx, source, perfFrames);
    buildLayoutCases(ctx);
    testErrors(ctx);
    checkQtReadback(ctx, QStringLiteral("field_anim.gif"), 11, QSize(960, 510),
                    QStringLiteral("ref/field_%1.png"));

    // Manifest for verify_gif.py.
    QJsonObject manifest;
    manifest.insert(QStringLiteral("sourceImage"), QFileInfo(imagePath).absoluteFilePath());
    manifest.insert(QStringLiteral("sourceWidth"), source.width());
    manifest.insert(QStringLiteral("sourceHeight"), source.height());
    manifest.insert(QStringLiteral("background"), QStringLiteral("#0A1626"));
    manifest.insert(QStringLiteral("cases"), ctx.cases);
    QJsonObject totals;
    totals.insert(QStringLiteral("checks"), ctx.checks);
    totals.insert(QStringLiteral("failures"), ctx.failures);
    manifest.insert(QStringLiteral("cppChecks"), totals);

    const QString manifestPath = outDir.filePath(QStringLiteral("manifest.json"));
    QFile manifestFile(manifestPath);
    if (!manifestFile.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        console() << "FATAL: cannot write manifest: " << manifestPath << Qt::endl;
        return 2;
    }
    manifestFile.write(QJsonDocument(manifest).toJson(QJsonDocument::Indented));
    manifestFile.close();

    console() << Qt::endl << "C++ checks: " << (ctx.checks - ctx.failures) << "/" << ctx.checks
              << " passed, " << ctx.failures << " failed" << Qt::endl;
    console() << "manifest: " << manifestPath << Qt::endl;
    console() << (ctx.failures == 0 ? "RESULT: PASS" : "RESULT: FAIL") << Qt::endl;
    return ctx.failures == 0 ? 0 : 1;
}
