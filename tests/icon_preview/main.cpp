#include <QGuiApplication>
#include <QImage>
#include <QPainter>
#include <QSvgRenderer>

// Render src/icons/openfoam-workbench.svg to PNG sizes for docs and for the
// Windows .ico build (tools/make_app_icon.py packs the PNGs with Pillow).
//   icon_preview <svg> <out-dir> [size ...]
int main(int argc, char **argv)
{
    QGuiApplication app(argc, argv);
    const QStringList args = app.arguments();
    if (args.size() < 3) {
        qWarning("usage: icon_preview <svg> <out-dir> [size ...]");
        return 2;
    }
    const QString svgPath = args.at(1);
    const QString outDir = args.at(2);
    QVector<int> sizes;
    for (int i = 3; i < args.size(); ++i)
        sizes.append(args.at(i).toInt());
    if (sizes.isEmpty())
        sizes = { 16, 24, 32, 48, 64, 128, 256, 512 };

    QSvgRenderer renderer(svgPath);
    if (!renderer.isValid()) {
        qWarning("cannot load SVG: %s", qPrintable(svgPath));
        return 3;
    }
    for (const int px : sizes) {
        if (px <= 0)
            continue;
        QImage image(px, px, QImage::Format_ARGB32_Premultiplied);
        image.fill(Qt::transparent);
        QPainter painter(&image);
        painter.setRenderHint(QPainter::Antialiasing, true);
        painter.setRenderHint(QPainter::SmoothPixmapTransform, true);
        renderer.render(&painter, QRectF(0, 0, px, px));
        painter.end();
        const QString out = QStringLiteral("%1/openfoam-workbench-%2.png").arg(outDir).arg(px);
        if (!image.save(out, "PNG")) {
            qWarning("cannot save %s", qPrintable(out));
            return 4;
        }
    }
    return 0;
}
