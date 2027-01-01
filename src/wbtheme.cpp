#include "wbtheme.h"

#include <QApplication>
#include <QDir>
#include <QFile>
#include <QFontDatabase>
#include <QHash>
#include <QPainter>
#include <QSvgRenderer>
#include <QFileInfo>

namespace
{
struct IconCacheKey
{
    QString name;
    QRgb color;
    int px;
    qreal dpr;
    bool operator==(const IconCacheKey &o) const
    {
        return name == o.name && color == o.color && px == o.px && qFuzzyCompare(dpr, o.dpr);
    }
};

size_t qHash(const IconCacheKey &k, size_t seed = 0) noexcept
{
    return ::qHash(k.name, seed) ^ ::qHash(k.color, seed + 1) ^ ::qHash(k.px, seed + 2);
}

QHash<IconCacheKey, QPixmap> &pixmapCache()
{
    static QHash<IconCacheKey, QPixmap> cache;
    return cache;
}

QString iconBody(const QString &name)
{
    static const QHash<QString, QString> bodies = {
        { "new-case",     R"SVG(<path d="M14 3H7a2 2 0 0 0-2 2v14a2 2 0 0 0 2 2h10a2 2 0 0 0 2-2V8z"/><path d="M14 3v5h5"/><path d="M12 12v6M9 15h6"/>)SVG" },
        { "open-case",    R"SVG(<path d="M3 7a2 2 0 0 1 2-2h4l2 2h8a2 2 0 0 1 2 2v1"/><path d="M3 7v10a2 2 0 0 0 2 2h14a2 2 0 0 0 1.9-1.4l1.6-5A1 1 0 0 0 21.6 11H7.2a1 1 0 0 0-1 .8L4.6 19"/>)SVG" },
        { "folder",       R"SVG(<path d="M3 7a2 2 0 0 1 2-2h4l2 2h8a2 2 0 0 1 2 2v8a2 2 0 0 1-2 2H5a2 2 0 0 1-2-2z"/>)SVG" },
        { "folder-open",  R"SVG(<path d="M3 7a2 2 0 0 1 2-2h4l2 2h8a2 2 0 0 1 2 2v1"/><path d="M3 7v10a2 2 0 0 0 2 2h14a2 2 0 0 0 1.9-1.4l1.6-5A1 1 0 0 0 21.6 11H7.2a1 1 0 0 0-1 .8L4.6 19"/>)SVG" },
        { "save",         R"SVG(<path d="M5 3h11l3 3v13a2 2 0 0 1-2 2H5a2 2 0 0 1-2-2V5a2 2 0 0 1 2-2z"/><path d="M7 3v6h8V3"/><path d="M7 21v-7h10v7"/>)SVG" },
        { "save-all",     R"SVG(<rect x="7" y="7" width="13" height="13" rx="2"/><path d="M7 11h9v4H7z"/><path d="M4 17V5a2 2 0 0 1 2-2h10"/>)SVG" },
        { "close",        R"SVG(<path d="M6 6l12 12M18 6L6 18"/>)SVG" },
        { "settings",     R"SVG(<circle cx="12" cy="12" r="3"/><path d="M19.4 15a1.7 1.7 0 0 0 .3 1.9l.1.1a2 2 0 1 1-2.8 2.8l-.1-.1a1.7 1.7 0 0 0-1.9-.3 1.7 1.7 0 0 0-1 1.5V21a2 2 0 1 1-4 0v-.1a1.7 1.7 0 0 0-1.1-1.6 1.7 1.7 0 0 0-1.9.3l-.1.1a2 2 0 1 1-2.8-2.8l.1-.1a1.7 1.7 0 0 0 .3-1.9 1.7 1.7 0 0 0-1.5-1H3a2 2 0 1 1 0-4h.1a1.7 1.7 0 0 0 1.6-1.1 1.7 1.7 0 0 0-.3-1.9l-.1-.1a2 2 0 1 1 2.8-2.8l.1.1a1.7 1.7 0 0 0 1.9.3H9a1.7 1.7 0 0 0 1-1.5V3a2 2 0 1 1 4 0v.1a1.7 1.7 0 0 0 1 1.5 1.7 1.7 0 0 0 1.9-.3l.1-.1a2 2 0 1 1 2.8 2.8l-.1.1a1.7 1.7 0 0 0-.3 1.9V9a1.7 1.7 0 0 0 1.5 1H21a2 2 0 1 1 0 4h-.1a1.7 1.7 0 0 0-1.5 1z"/>)SVG" },
        { "exit",         R"SVG(<path d="M9 4H5a2 2 0 0 0-2 2v12a2 2 0 0 0 2 2h4"/><path d="M15 8l4 4-4 4M19 12H9"/>)SVG" },
        { "search",       R"SVG(<circle cx="11" cy="11" r="7"/><path d="M20 20l-3.5-3.5"/>)SVG" },
        { "command",      R"SVG(<path d="M5 7l5 5-5 5"/><path d="M12 17h7"/>)SVG" },
        { "terminal",     R"SVG(<rect x="3" y="4" width="18" height="16" rx="2"/><path d="M7 9l3 3-3 3M12 15h5"/>)SVG" },
        { "play",         R"SVG(<path d="M8 5.2v13.6L19 12z" fill="$C" stroke="$C"/>)SVG" },
        { "play-circle",  R"SVG(<circle cx="12" cy="12" r="9"/><path d="M10 8.2l6 3.8-6 3.8z" fill="$C" stroke="$C"/>)SVG" },
        { "stop",         R"SVG(<rect x="6" y="6" width="12" height="12" rx="2" fill="$C" stroke="$C"/>)SVG" },
        { "check",        R"SVG(<path d="M5 12.5l4.5 4.5L19 7"/>)SVG" },
        { "check-circle", R"SVG(<circle cx="12" cy="12" r="9"/><path d="M8 12.3l2.7 2.7L16 9.5"/>)SVG" },
        { "refresh",      R"SVG(<path d="M20 11a8 8 0 0 0-14.5-4.3L4 9"/><path d="M4 4v5h5"/><path d="M4 13a8 8 0 0 0 14.5 4.3L20 15"/><path d="M20 20v-5h-5"/>)SVG" },
        { "cube",         R"SVG(<path d="M12 3l8 4.5v9L12 21l-8-4.5v-9z"/><path d="M4 7.5l8 4.5 8-4.5M12 12v9"/>)SVG" },
        { "mesh",         R"SVG(<path d="M12 3l8 4.5v9L12 21l-8-4.5v-9z"/><path d="M4 7.5l8 4.5 8-4.5M12 12v9M8 5.2v9L4 12M16 5.2v9l4-2.2"/>)SVG" },
        { "atom",         R"SVG(<circle cx="12" cy="12" r="1.8" fill="$C"/><ellipse cx="12" cy="12" rx="9" ry="4"/><ellipse cx="12" cy="12" rx="9" ry="4" transform="rotate(60 12 12)"/><ellipse cx="12" cy="12" rx="9" ry="4" transform="rotate(120 12 12)"/>)SVG" },
        { "wind",         R"SVG(<path d="M3 8h11a3 3 0 1 0-3-3"/><path d="M3 12h15a3 3 0 1 1-3 3"/><path d="M3 16h7a2.5 2.5 0 1 1-2.5 2.5"/>)SVG" },
        { "layers",       R"SVG(<path d="M12 3l9 5-9 5-9-5z"/><path d="M3 13l9 5 9-5"/><path d="M3 17l9 5 9-5"/>)SVG" },
        { "grid",         R"SVG(<rect x="3" y="3" width="18" height="18" rx="2"/><path d="M3 9h18M3 15h18M9 3v18M15 3v18"/>)SVG" },
        { "sliders",      R"SVG(<path d="M4 6h10M18 6h2M4 12h2M10 12h10M4 18h7M15 18h5"/><circle cx="16" cy="6" r="2"/><circle cx="8" cy="12" r="2"/><circle cx="13" cy="18" r="2"/>)SVG" },
        { "calculator",   R"SVG(<rect x="5" y="3" width="14" height="18" rx="2"/><path d="M8 7h8M8 11h2M12 11h2M16 11h.01M8 15h2M12 15h2M16 15h.01M8 18h2M12 18h6"/>)SVG" },
        { "file",         R"SVG(<path d="M14 3H7a2 2 0 0 0-2 2v14a2 2 0 0 0 2 2h10a2 2 0 0 0 2-2V8z"/><path d="M14 3v5h5"/>)SVG" },
        { "file-text",    R"SVG(<path d="M14 3H7a2 2 0 0 0-2 2v14a2 2 0 0 0 2 2h10a2 2 0 0 0 2-2V8z"/><path d="M14 3v5h5"/><path d="M8 13h8M8 17h6M8 9h3"/>)SVG" },
        { "file-code",    R"SVG(<path d="M14 3H7a2 2 0 0 0-2 2v14a2 2 0 0 0 2 2h10a2 2 0 0 0 2-2V8z"/><path d="M14 3v5h5"/><path d="M10 12l-2 2 2 2M14 12l2 2-2 2"/>)SVG" },
        { "file-dict",    R"SVG(<path d="M14 3H7a2 2 0 0 0-2 2v14a2 2 0 0 0 2 2h10a2 2 0 0 0 2-2V8z"/><path d="M14 3v5h5"/><path d="M10.3 12.4c-.9 0-1.2.8-1.2 2.2s-.5 2.2-1.4 2.2M13.7 12.4c.9 0 1.2.8 1.2 2.2s.5 2.2 1.4 2.2"/>)SVG" },
        { "file-field",   R"SVG(<path d="M14 3H7a2 2 0 0 0-2 2v14a2 2 0 0 0 2 2h10a2 2 0 0 0 2-2V8z"/><path d="M14 3v5h5"/><path d="M12 10.4c-1.5 1.8-2.7 3.2-2.7 4.7a2.7 2.7 0 0 0 5.4 0c0-1.5-1.2-2.9-2.7-4.7z"/>)SVG" },
        { "file-mesh",    R"SVG(<path d="M14 3H7a2 2 0 0 0-2 2v14a2 2 0 0 0 2 2h10a2 2 0 0 0 2-2V8z"/><path d="M14 3v5h5"/><path d="M8.4 12.6h7.2M8.4 16.4h7.2M12 10.4v8"/>)SVG" },
        { "file-script",  R"SVG(<path d="M14 3H7a2 2 0 0 0-2 2v14a2 2 0 0 0 2 2h10a2 2 0 0 0 2-2V8z"/><path d="M14 3v5h5"/><path d="M9 12.4l2 2-2 2M13 16.4h3"/>)SVG" },
        { "file-foam",    R"SVG(<path d="M14 3H7a2 2 0 0 0-2 2v14a2 2 0 0 0 2 2h10a2 2 0 0 0 2-2V8z"/><path d="M14 3v5h5"/><path d="M8 13.2c1.3-1.2 2.3 1.2 3.6 0s2.3 1.2 3.6 0M8 16.4c1.3-1.2 2.3 1.2 3.6 0s2.3 1.2 3.6 0"/>)SVG" },
        { "droplet",      R"SVG(<path d="M12 3.2c-3 3.8-6 7.1-6 10.2a6 6 0 0 0 12 0c0-3.1-3-6.4-6-10.2z"/><path d="M9.4 14.2a2.8 2.8 0 0 0 2.2 2.7"/>)SVG" },
        { "code",         R"SVG(<path d="M8 7l-5 5 5 5M16 7l5 5-5 5M13 5l-2 14"/>)SVG" },
        { "camera",       R"SVG(<path d="M4 8h3l1.5-2h7L17 8h3a1 1 0 0 1 1 1v9a2 2 0 0 1-2 2H5a2 2 0 0 1-2-2V9a1 1 0 0 1 1-1z"/><circle cx="12" cy="13.5" r="3.5"/>)SVG" },
        { "fit",          R"SVG(<path d="M4 9V4h5M20 9V4h-5M4 15v5h5M20 15v5h-5"/>)SVG" },
        { "wireframe",    R"SVG(<path d="M12 3l8 4.5v9L12 21l-8-4.5v-9z"/><path d="M4 7.5l8 4.5 8-4.5M12 12v9M8 5.2v9L4 12M16 5.2v9l4-2.2"/>)SVG" },
        { "rotate",       R"SVG(<path d="M3 12a9 9 0 1 0 3-6.7L3 8"/><path d="M3 4v4h4"/>)SVG" },
        { "trash",        R"SVG(<path d="M4 7h16M9 7V4h6v3M6 7l1 13h10l1-13M10 11v5M14 11v5"/>)SVG" },
        { "download",     R"SVG(<path d="M12 3v12M7 10l5 5 5-5M4 20h16"/>)SVG" },
        { "arrow-right",  R"SVG(<path d="M5 12h14M13 6l6 6-6 6"/>)SVG" },
        { "chevron-down", R"SVG(<path d="M6 9l6 6 6-6"/>)SVG" },
        { "chevron-right",R"SVG(<path d="M9 6l6 6-6 6"/>)SVG" },
        { "external",     R"SVG(<path d="M14 4h6v6M20 4l-9 9M18 14v5a1 1 0 0 1-1 1H5a1 1 0 0 1-1-1V7a1 1 0 0 1 1-1h5"/>)SVG" },
        { "info",         R"SVG(<circle cx="12" cy="12" r="9"/><path d="M12 11v5M12 8h.01"/>)SVG" },
        { "warning",      R"SVG(<path d="M10.3 4.3L2.6 18a2 2 0 0 0 1.7 3h15.4a2 2 0 0 0 1.7-3L13.7 4.3a2 2 0 0 0-3.4 0z"/><path d="M12 9v4M12 17h.01"/>)SVG" },
        { "cpu",          R"SVG(<rect x="7" y="7" width="10" height="10" rx="2"/><rect x="4" y="4" width="16" height="16" rx="3"/><path d="M9 2v2M15 2v2M9 20v2M15 20v2M2 9h2M2 15h2M20 9h2M20 15h2"/>)SVG" },
        { "clock",        R"SVG(<circle cx="12" cy="12" r="9"/><path d="M12 7v5l3 2"/>)SVG" },
        { "book",         R"SVG(<path d="M4 5a2 2 0 0 1 2-2h13v16H6a2 2 0 0 0-2 2z"/><path d="M4 19a2 2 0 0 1 2-2h13"/>)SVG" },
        { "panel-left",   R"SVG(<rect x="3" y="4" width="18" height="16" rx="2"/><path d="M9 4v16"/>)SVG" },
        { "panel-right",  R"SVG(<rect x="3" y="4" width="18" height="16" rx="2"/><path d="M15 4v16"/>)SVG" },
        { "panel-bottom", R"SVG(<rect x="3" y="4" width="18" height="16" rx="2"/><path d="M3 14h18"/>)SVG" },
        { "palette",      R"SVG(<path d="M12 3a9 9 0 0 0 0 18h1.5a2 2 0 0 0 0-4H12a1.5 1.5 0 0 1 0-3h3a6 6 0 0 0 6-6c0-3-4-5-9-5z"/><circle cx="7.5" cy="10" r=".7" fill="$C"/><circle cx="10" cy="7" r=".7" fill="$C"/><circle cx="14.5" cy="7" r=".7" fill="$C"/>)SVG" },
        { "plus",         R"SVG(<path d="M12 5v14M5 12h14"/>)SVG" },
        { "dots",         R"SVG(<circle cx="5" cy="12" r="1.2" fill="$C"/><circle cx="12" cy="12" r="1.2" fill="$C"/><circle cx="19" cy="12" r="1.2" fill="$C"/>)SVG" },
        { "monitor",      R"SVG(<rect x="3" y="4" width="18" height="13" rx="2"/><path d="M8 21h8M12 17v4"/><path d="M6 13l3-3 2.5 2 4-5 2.5 3"/>)SVG" },
        { "filter",       R"SVG(<path d="M3 5h18l-7 8v5l-4 2v-7z"/>)SVG" },
        { "sync",         R"SVG(<path d="M4 9a8 8 0 0 1 14-4l2 2M20 4v4h-4M20 15a8 8 0 0 1-14 4l-2-2M4 20v-4h4"/>)SVG" },
        { "help",         R"SVG(<circle cx="12" cy="12" r="9"/><path d="M9.5 9a2.5 2.5 0 1 1 4.2 1.8c-.8.7-1.7 1.2-1.7 2.7M12 17h.01"/>)SVG" },
        { "zap",          R"SVG(<path d="M13 2L4 14h7l-1 8 9-12h-7z"/>)SVG" },
        { "decompose",    R"SVG(<rect x="3" y="4" width="7" height="7" rx="1.5"/><rect x="14" y="13" width="7" height="7" rx="1.5"/><path d="M10 7.5h4a2 2 0 0 1 2 2V13M6 11v3.5a2 2 0 0 0 2 2h4"/>)SVG" },
        { "reconstruct",  R"SVG(<rect x="3" y="4" width="7" height="7" rx="1.5"/><rect x="14" y="4" width="7" height="7" rx="1.5"/><path d="M6 11v2.5a2 2 0 0 0 2 2h8a2 2 0 0 0 2-2V11M8 20h8"/>)SVG" },
        { "flag",         R"SVG(<path d="M5 21V4M5 5h11l-2 3.5L16 12H5"/>)SVG" },
        { "eye",          R"SVG(<path d="M2.5 12S6 5.5 12 5.5 21.5 12 21.5 12 18 18.5 12 18.5 2.5 12 2.5 12z"/><circle cx="12" cy="12" r="3"/>)SVG" },
    };
    return bodies.value(name);
}

QString logoMarkup()
{
    // The master icon lives in src/icons/openfoam-workbench.svg and is also
    // rasterised into bychen.ico for the Windows shell/taskbar.
    QFile file(QStringLiteral(":/icons/openfoam-workbench.svg"));
    if (file.open(QIODevice::ReadOnly))
        return QString::fromUtf8(file.readAll());
    return QString::fromUtf8(
        R"SVG(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 256 256"><rect x="8" y="8" width="240" height="240" rx="56" fill="#0D7BFF"/><path d="M122 50 L188 88 L188 164 L122 202 L56 164 L56 88 Z" fill="none" stroke="#fff" stroke-width="10" stroke-linejoin="round"/><path d="M56 88 L122 126 L188 88 M122 126 L122 202" fill="none" stroke="#fff" stroke-width="8.5" stroke-linecap="round"/></svg>)SVG");
}
}

namespace WbTheme
{
QString uiFontFamily()
{
    static QString family;
    if (family.isEmpty()) {
        const QStringList candidates = { "Segoe UI", "Microsoft YaHei UI", "Noto Sans", "Inter", "DejaVu Sans" };
        const QStringList available = QFontDatabase::families();
        for (const QString &c : candidates) {
            if (available.contains(c, Qt::CaseInsensitive)) { family = c; break; }
        }
        if (family.isEmpty()) family = "Sans Serif";
    }
    return family;
}

QString monoFontFamily()
{
    static QString family;
    if (family.isEmpty()) {
        const QStringList candidates = { "Cascadia Mono", "Cascadia Code", "Consolas", "JetBrains Mono", "DejaVu Sans Mono" };
        const QStringList available = QFontDatabase::families();
        for (const QString &c : candidates) {
            if (available.contains(c, Qt::CaseInsensitive)) { family = c; break; }
        }
        if (family.isEmpty()) family = "Monospace";
    }
    return family;
}

QFont uiFont(int pixelSize, int weight)
{
    QFont f(uiFontFamily());
    f.setPixelSize(pixelSize);
    f.setWeight(QFont::Weight(weight));
    return f;
}

QFont monoFont(int pixelSize, int weight)
{
    QFont f(monoFontFamily());
    f.setPixelSize(pixelSize);
    f.setWeight(QFont::Weight(weight));
    f.setStyleHint(QFont::Monospace);
    return f;
}

QPixmap pixmap(const QString &name, const QColor &color, int px, qreal dpr)
{
    IconCacheKey key{name, color.rgb(), px, dpr};
    auto &cache = pixmapCache();
    auto it = cache.constFind(key);
    if (it != cache.constEnd()) return it.value();

    QString markup;
    if (name == "logo") {
        markup = logoMarkup();
    } else {
        QString body = iconBody(name);
        if (body.isEmpty()) body = iconBody("file");
        markup = QString(
            R"(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24" fill="none" stroke="%1" stroke-width="1.8" stroke-linecap="round" stroke-linejoin="round">%2</svg>)")
            .arg(color.name(), body);
        markup.replace("$C", color.name());
    }

    const int physical = qMax(1, int(qRound(px * dpr)));
    QPixmap pm(physical, physical);
    pm.fill(Qt::transparent);
    QSvgRenderer renderer(markup.toUtf8());
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    if (renderer.isValid()) renderer.render(&p, QRectF(0, 0, physical, physical));
    p.end();
    pm.setDevicePixelRatio(dpr);

    if (cache.size() > 1500) cache.clear();
    cache.insert(key, pm);
    return pm;
}

QIcon icon(const QString &name, const QColor &color, int px)
{
    QIcon ic;
    const qreal dpr = qApp ? qApp->devicePixelRatio() : 1.0;
    ic.addPixmap(pixmap(name, color, px, dpr), QIcon::Normal, QIcon::Off);
    ic.addPixmap(pixmap(name, color, px, dpr), QIcon::Normal, QIcon::On);
    ic.addPixmap(pixmap(name, QColor(0xA8, 0xB2, 0xC1), px, dpr), QIcon::Disabled, QIcon::Off);
    ic.addPixmap(pixmap(name, QColor(0xA8, 0xB2, 0xC1), px, dpr), QIcon::Disabled, QIcon::On);
    return ic;
}

QPixmap logo(int px, qreal dpr)
{
    return pixmap("logo", QColor(Qt::white), px, dpr);
}

QString iconNameForFile(const QString &fileName)
{
    const QString base = QFileInfo(fileName).fileName();
    const QString name = base.toLower();
    const QString suffix = QFileInfo(name).suffix().toLower();
    if (name == "allrun" || name == "allclean" || name == "allmesh" || name == "alltest"
        || name.startsWith("allrun") || name.startsWith("allclean"))
        return "file-script";
    if (suffix == "foam")
        return "file-foam";
    if (name == "controldict" || name == "fvschemes" || name == "fvsolution"
        || name == "blockmeshdict" || name == "decomposepardict" || name == "snappyhexmeshdict"
        || name == "toposetdict" || name == "setfieldsdict" || name == "createpatchdict"
        || name == "surfacefeatureextractdict" || name == "transportproperties"
        || name == "turbulenceproperties" || name == "thermophysicalproperties"
        || name == "physicalproperties" || name == "momentumtransport" || name == "dynamicmeshdict"
        || name == "fvoptions" || name == "fvmodels" || name == "fvconstraints"
        || name == "g" || name == "gravity" || name == "probes" || name == "sampledict"
        || name == "surfaces" || name == "functionobjects" || suffix == "dict"
        || suffix == "properties")
        return "file-dict";
    if (name == "points" || name == "faces" || name == "owner" || name == "neighbour"
        || name == "boundary" || name == "celllevel" || name == "pointlevel")
        return "file-mesh";
    if (name == "u" || name == "p" || name == "p_rgh" || name == "t" || name == "k"
        || name == "epsilon" || name == "omega" || name == "nut" || name == "alphat"
        || name == "nutilda" || name == "rho" || name == "phi" || name == "alpha"
        || name.startsWith("alpha.") || name == "yij" || name == "reaction")
        return "file-field";
    if (suffix == "c" || suffix == "h" || suffix == "hpp" || suffix == "cpp" || suffix == "py"
        || suffix == "sh" || suffix == "json")
        return "file-code";
    if (suffix == "png" || suffix == "jpg" || suffix == "jpeg" || suffix == "svg" || suffix == "webp")
        return "camera";
    return "file-text";
}

QString styleSheet()
{
    QString qss = QStringLiteral(R"QSS(
* { outline: 0; }
QWidget#WbRoot {
    background: #EEF2F6;
    color: #18263A;
    font-family: "$FONT";
    font-size: 13px;
}
QMainWindow#WbMainWindow {
    background: #FFFFFF;
    color: #18263A;
    font-family: "$FONT";
    font-size: 13px;
}
/* v3.8: the ribbon is the QMainWindow menu widget and the Workspace panel is
   a left dock.  Keep the dock separators as thin 1 px rules like the old
   QSplitter handles instead of the default 4 px gap. */
QMainWindow#WbMainWindow::separator { background: #DCE3EB; width: 1px; height: 1px; }
QMainWindow#WbMainWindow::separator:hover { background: #B9C9DC; }
QWidget#WbStripExtras { background: transparent; }
QLabel#WbStripCase { color: #263A52; font-size: 12px; font-weight: 600; }
QLabel#WbStripCaseIcon { background: transparent; }
QLabel#WbStripSep { background: #E1E8F0; border: none; }
QPushButton#WbRuntimeChip {
    color: #40566F; background: #F5F8FC;
    border: 1px solid #DCE4EE; border-radius: 13px;
    padding: 0px 11px; font-size: 11px; font-weight: 600; text-align: left;
}
QPushButton#WbRuntimeChip:hover { background: #EEF5FF; border-color: #BCD5F7; color: #0E55C7; }
QPushButton#WbRuntimeChip[state="ok"] { color: #157A54; background: #EDF9F4; border-color: #C5EBDD; }
QPushButton#WbRuntimeChip[state="ok"]:hover { color: #0E6545; background: #E3F6EF; border-color: #A8E0CB; }
QPushButton#WbRuntimeChip[state="warn"] { color: #A5670A; background: #FFF7E8; border-color: #F1DDB8; }
QPushButton#WbRuntimeChip[state="warn"]:hover { color: #8A5505; background: #FFF1D8; border-color: #E9CE9E; }
QPushButton#WbRuntimeChip[state="busy"] { color: #146EF5; background: #EDF5FF; border-color: #C9DFFF; }
QPushButton#WbStripSearch {
    color: #5A6B80; background: #F5F8FC;
    border: 1px solid #DCE4EE; border-radius: 7px;
    padding: 0px 9px; font-size: 11px; text-align: left;
}
QPushButton#WbStripSearch:hover { background: #EEF5FF; border-color: #BCD5F7; color: #0E55C7; }

QWidget#WbRibbon { background: #FFFFFF; border-bottom: 1px solid #DCE3EB; }
QWidget#WbRibbonTabStrip { background: #FFFFFF; border-bottom: 1px solid #E3E9F0; }
QToolButton#WbRibbonTab {
    background: transparent; border: none; border-bottom: 2px solid transparent;
    color: #627187; font-size: 11px; font-weight: 700; padding: 0 15px; height: 35px;
}
QToolButton#WbRibbonTab:hover { color: #1A2D46; background: #F5F8FC; }
QToolButton#WbRibbonTab:checked { color: #146EF5; border-bottom: 2px solid #146EF5; background: #FFFFFF; }
QToolButton#WbRibbonToggle {
    background: transparent; border: 1px solid transparent; border-radius: 6px;
    color: #3C5A7E; font-size: 11px; font-weight: 600; padding: 3px 9px;
}
QToolButton#WbRibbonToggle:hover { background: #EEF6FF; color: #0E55C7; border-color: #D2E5FC; }
QWidget#WbRibbonPage { background: #FFFFFF; }
QFrame#WbRibbonGroup { border: none; border-right: 1px solid #E7ECF2; border-radius: 0; }
QLabel#WbRibbonGroupTitle { color: #8794A7; font-size: 10px; font-weight: 600; padding: 1px 4px 5px 4px; }
QToolButton#WbRibbonLarge {
    background: transparent; border: 1px solid transparent; border-radius: 8px;
    padding: 6px 4px 4px 4px; color: #24364F; font-size: 12px; font-weight: 500;
}
QToolButton#WbRibbonLarge:hover { background: #EEF6FF; border-color: #D2E5FC; color: #0E55C7; }
QToolButton#WbRibbonLarge:pressed { background: #DFEEFF; }
QToolButton#WbRibbonLarge:disabled { color: #A5AFBC; }
QToolButton#WbRibbonLarge[accent="orange"] { background: #F47B20; color: #FFFFFF; border: 1px solid #E56D13; font-weight: 600; }
QToolButton#WbRibbonLarge[accent="orange"]:hover { background: #E86F15; border-color: #D9630C; color: #FFFFFF; }
QToolButton#WbRibbonLarge[accent="orange"]:disabled { background: #F5C7A4; border-color: #F5C7A4; color: #FFFFFF; }
QToolButton#WbRibbonLarge[accent="red"] { color: #C33B3B; }
QToolButton#WbRibbonLarge[accent="red"]:hover { background: #FFF1F0; border-color: #F6D2CF; color: #B42F2F; }
QToolButton#WbRibbonLarge[accent="blue"] { color: #1260D8; }
QToolButton#WbRibbonSmall {
    background: transparent; border: 1px solid transparent; border-radius: 5px;
    padding: 2px 7px; color: #2C3D55; font-size: 12px; text-align: left; height: 27px;
}
QToolButton#WbRibbonSmall:hover { background: #EEF6FF; color: #0E55C7; }
QToolButton#WbRibbonSmall:pressed { background: #DFEEFF; }
QToolButton#WbRibbonSmall:disabled { color: #A9B3C0; }

QFrame#WbSidePanel { background: #FAFBFD; border: none; border-right: 1px solid #DCE3EB; }
/* WbSimulationTree is a QWidget (not a QFrame); style it by its real class so
   the Workspace dock gets the same #FAFBFD surface once it is a QDockWidget. */
WbSimulationTree#WbSidePanel { background: #FAFBFD; border: none; }
QLabel#WbPanelEyebrow { color: #8996A9; font-size: 10px; font-weight: 700; }
QPushButton#WbModeTab {
    background: transparent; border: 1px solid transparent; border-radius: 6px;
    color: #6B7A8E; font-size: 11px; font-weight: 600; padding: 6px 7px;
}
QPushButton#WbModeTab:hover { color: #20334C; background: #F0F5FA; }
QPushButton#WbModeTab:checked { color: #0E55C7; background: #E8F1FF; border-color: #D1E3FC; }
QPushButton#WbSmallIconButton { background: transparent; border: none; border-radius: 5px; padding: 4px; }
QPushButton#WbSmallIconButton:hover { background: #EDF3FA; }
QLineEdit {
    background: #FFFFFF; border: 1px solid #D7DFE8; border-radius: 6px;
    padding: 6px 9px; color: #1C2C42; selection-background-color: #BFDBFF; selection-color: #0B2748;
}
QLineEdit:hover { border-color: #BCC9D8; }
QLineEdit:focus { border: 1px solid #5A9BF5; background: #FFFFFF; }
QLineEdit:disabled { background: #F5F7FA; color: #9AA5B4; }
QLineEdit#WbFilterEdit { background: #FFFFFF; border: 1px solid #E2E8EF; border-radius: 6px; padding: 6px 9px; font-size: 12px; }
QTreeWidget {
    background: transparent; border: none; color: #26364C; font-size: 12px;
    show-decoration-selected: 0; outline: 0;
}
QTreeWidget::item { height: 24px; padding: 0 4px; border-radius: 5px; margin: 0 5px; }
QTreeWidget::item:hover { background: #F0F5FB; }
QTreeWidget::item:selected { background: #E4EFFF; color: #0C3E86; }
QTreeWidget::branch { background: transparent; }
QTreeWidget#WbFileTree {
    background: transparent; border: none; color: #34465C; font-size: 12px;
    outline: 0; show-decoration-selected: 1; padding-top: 2px;
}
QTreeWidget#WbFileTree::item { height: 23px; padding: 0px 4px; margin: 0px 3px; border-radius: 4px; }
QTreeWidget#WbFileTree::item:hover { background: #EEF4FB; }
QTreeWidget#WbFileTree::item:selected { background: #E4F0FF; color: #0B3B7E; }
QTreeWidget#WbFileTree::branch { background: transparent; }
QTreeWidget#WbFileTree::branch:has-children:!has-siblings:closed,
QTreeWidget#WbFileTree::branch:closed:has-children:has-siblings {
    image: url(:/icons/chevron-right.svg);
}
QTreeWidget#WbFileTree::branch:open:has-children:!has-siblings,
QTreeWidget#WbFileTree::branch:open:has-children:has-siblings {
    image: url(:/icons/chevron-down.svg);
}
QFrame#WbRightPanel { background: #FFFFFF; border: none; border-left: 1px solid #DCE3EB; }
QFrame#WbSideSheet { background: #FFFFFF; border: none; border-bottom: 1px solid #E6EBF1; }
QPushButton#WbSheetTab {
    background: transparent; border: none; border-bottom: 2px solid transparent;
    color: #7A8799; font-size: 10px; font-weight: 700; padding: 0 4px; height: 34px;
}
QPushButton#WbSheetTab:hover { color: #2B3C53; }
QPushButton#WbSheetTab:checked { color: #146EF5; border-bottom: 2px solid #146EF5; }
QFrame#WbInspectorHeader { background: #FFFFFF; border: none; border-bottom: 1px solid #EDF1F5; }
QLabel#WbInspectorTitle { color: #17273C; font-size: 17px; font-weight: 700; }
QLabel#WbInspectorSubtitle { color: #77869A; font-size: 11px; }
QLabel#WbInspectorBadge { color: #0F5DCC; background: #E8F1FF; border-radius: 8px; padding: 2px 8px; font-size: 10px; font-weight: 600; }
QScrollArea#WbInspectorScroll { background: transparent; border: none; }
QWidget#WbInspectorContent { background: #FFFFFF; }
QFrame#WbPropCard {
    background: #FFFFFF; border: 1px solid #E6EBF2; border-radius: 9px;
}
QLabel#WbPropCardTitle { color: #526277; font-size: 10px; font-weight: 700; }
QLabel#WbPropLabel { color: #7B889A; font-size: 11px; }
QLabel#WbPropValue { color: #1D2C42; font-size: 12px; }
QLabel#WbPropValueMono { color: #1D2C42; font-size: 11px; font-family: "$MONO"; }
QFrame#WbPropSep { background: #EEF2F6; border: none; max-height: 1px; min-height: 1px; }
QLabel#WbEmptyHint { color: #8A97A9; font-size: 12px; }
QScrollArea { background: transparent; border: none; }
QScrollArea > QWidget > QWidget { background: transparent; }
QScrollBar:vertical { background: transparent; width: 9px; margin: 2px; }
QScrollBar::handle:vertical { background: #C9D3DF; border-radius: 4px; min-height: 28px; }
QScrollBar::handle:vertical:hover { background: #AEBCCA; }
QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical { height: 0; }
QScrollBar::add-page:vertical, QScrollBar::sub-page:vertical { background: transparent; }
QScrollBar:horizontal { background: transparent; height: 9px; margin: 2px; }
QScrollBar::handle:horizontal { background: #C9D3DF; border-radius: 4px; min-width: 28px; }
QScrollBar::handle:horizontal:hover { background: #AEBCCA; }
QScrollBar::add-line:horizontal, QScrollBar::sub-line:horizontal { width: 0; }
QScrollBar::add-page:horizontal, QScrollBar::sub-page:horizontal { background: transparent; }
QSplitter::handle { background: #DCE3EB; }
QSplitter::handle:hover { background: #B9C9DC; }
QSplitter::handle:horizontal { width: 1px; }
QSplitter::handle:vertical { height: 1px; }

/* Left Workspace dock: no title bar (the panel has its own header), so the
   only divider is the 1 px QMainWindow separator on its right edge. */
QDockWidget#WbWorkspaceDock { background: #FAFBFD; border: none; }
QWidget#WbWorkspaceDockTitle { background: transparent; border: none; }

QTabWidget#CentralTabs::pane { border: none; background: #FFFFFF; }
QTabWidget#CentralTabs QTabBar { background: #FFFFFF; }
QTabWidget#CentralTabs QTabBar::tab {
    background: #F3F6F9; color: #5F6F84; border: none; border-right: 1px solid #DCE3EB;
    padding: 8px 30px 8px 15px; margin: 0; min-width: 74px; font-size: 12px; font-weight: 500;
}
QTabWidget#CentralTabs QTabBar::tab:hover { background: #EDF4FC; color: #1B3558; }
QTabWidget#CentralTabs QTabBar::tab:selected { background: #FFFFFF; color: #0E55C7; border-bottom: 2px solid #146EF5; font-weight: 600; }
QTabWidget#CentralTabs QTabBar::close-button {
    image: url(:/icons/tab-close.svg); subcontrol-position: right; width: 16px; height: 16px;
    margin-right: 5px; border-radius: 4px;
}
QTabWidget#CentralTabs QTabBar::close-button:hover { image: url(:/icons/tab-close-hover.svg); background: #FDECEA; }
/* "+" button pinned to the right end of the central tab bar (New Mesh Scene). */
QWidget#WbAddSceneCorner { background: transparent; }
QToolButton#WbAddSceneButton {
    background: transparent; border: 1px solid transparent; border-radius: 6px;
    color: #51667F; font-size: 18px; font-weight: 500; padding: 0px;
}
QToolButton#WbAddSceneButton:hover { background: #EEF5FF; border-color: #D2E5FC; color: #0E55C7; }
QToolButton#WbAddSceneButton:pressed { background: #DFEEFF; }
/* Explicit close button attached to scene tabs while more than one scene is
   open (editor tabs keep QTabWidget's built-in close button). */
QTabBar QToolButton#WbSceneCloseButton {
    background: transparent; border: none; border-radius: 4px; padding: 0px; margin: 0px;
}
QTabBar QToolButton#WbSceneCloseButton:hover { background: #FDECEA; }
QTabBar QToolButton#WbSceneCloseButton:pressed { background: #F9D9D6; }
QPlainTextEdit#WbCodeEditor {
    background: #FFFFFF; color: #1D2C42; border: none; padding: 8px 10px;
    selection-background-color: #CFE4FF; selection-color: #10233D;
}

QFrame#WbConsoleRoot { background: #0B1627; border: none; }
QDockWidget#WbConsoleDock { color: #2C4A70; font-family: "Segoe UI"; font-size: 11px; }
QDockWidget#WbConsoleDock::title {
    background: #EEF3F9; color: #2C4A70; padding: 3px 8px; text-align: left;
    border: 1px solid #DCE3EB; border-bottom: none;
}
QWidget#WbConsoleHeader { background: #FFFFFF; border: none; border-top: 1px solid #DCE3EB; border-bottom: 1px solid #DCE3EB; }
QLabel#WbConsoleTab { color: #146EF5; font-size: 10px; font-weight: 700; border-bottom: 2px solid #146EF5; padding: 7px 2px 5px 2px; }
QLabel#WbConsoleStatus { color: #6B7A8F; font-size: 11px; }
QPushButton#WbConsoleIconButton { background: transparent; border: none; border-radius: 5px; padding: 4px; }
QPushButton#WbConsoleIconButton:hover { background: #EEF4FB; }
QProgressBar#WbConsoleProgress { background: #E8EDF3; border: none; border-radius: 3px; max-height: 6px; min-height: 6px; text-align: center; color: transparent; }
QProgressBar#WbConsoleProgress::chunk { background: #146EF5; border-radius: 3px; }
QTextEdit#WbConsoleLog {
    background: #0B1627; color: #D4DEEB; border: none; padding: 8px 12px;
    selection-background-color: #234B7A; selection-color: #FFFFFF; font-family: "$MONO"; font-size: 12px;
}
QFrame#WbConsoleInputBar { background: #0E1C30; border: none; border-top: 1px solid #1B2E47; }
QLabel#WbConsolePrompt { color: #58B0FF; font-family: "$MONO"; font-size: 13px; font-weight: 600; }
QLineEdit#WbConsoleInput {
    background: transparent; border: none; color: #E2ECF8; font-family: "$MONO"; font-size: 12px; padding: 4px 4px;
    selection-background-color: #234B7A;
}
QLineEdit#WbConsoleInput:focus { border: none; }
QPushButton#WbConsoleRun {
    background: #1B3659; color: #D4E6FF; border: 1px solid #2A4C78; border-radius: 5px;
    padding: 4px 10px; font-size: 11px; font-weight: 600;
}
QPushButton#WbConsoleRun:hover { background: #24466F; }
QPushButton#WbConsoleRun:disabled { color: #68809C; background: #14273F; border-color: #1E3552; }

QPushButton {
    background: #FFFFFF; border: 1px solid #D3DCE6; border-radius: 6px;
    padding: 6px 14px; color: #21344D; font-weight: 500;
}
QPushButton:hover { background: #F4F9FF; border-color: #9FC2F3; color: #0E55C7; }
QPushButton:pressed { background: #E6F0FE; }
QPushButton:disabled { color: #A4AEBB; background: #F7F9FB; border-color: #E7ECF2; }
QPushButton[variant="primary"] { background: #146EF5; color: #FFFFFF; border: 1px solid #146EF5; font-weight: 600; }
QPushButton[variant="primary"]:hover { background: #0E60DD; border-color: #0E60DD; color: #FFFFFF; }
QPushButton[variant="primary"]:pressed { background: #0C54C4; }
QPushButton[variant="primary"]:disabled { background: #A9C8F7; border-color: #A9C8F7; color: #FFFFFF; }
QPushButton[variant="orange"] { background: #F47B20; color: #FFFFFF; border: 1px solid #E56D13; font-weight: 600; }
QPushButton[variant="orange"]:hover { background: #E86F15; border-color: #D9630C; color: #FFFFFF; }
QPushButton[variant="orange"]:disabled { background: #F5C7A4; border-color: #F5C7A4; color: #FFFFFF; }
QPushButton[variant="danger"] { background: #FFFFFF; color: #C43C3C; border: 1px solid #F0C9C6; }
QPushButton[variant="danger"]:hover { background: #FFF2F1; border-color: #E7ADA8; color: #B32D2D; }
QPushButton[variant="ghost"] { background: transparent; border: 1px solid transparent; color: #146EF5; padding: 5px 8px; }
QPushButton[variant="ghost"]:hover { background: #EEF5FF; }
QPushButton[variant="link"] { background: transparent; border: none; color: #146EF5; padding: 2px 4px; font-weight: 600; }
QPushButton[variant="link"]:hover { color: #0C54C4; text-decoration: underline; }
QPushButton#WbCardButton { text-align: left; background: #FFFFFF; border: 1px solid #DCE4ED; border-radius: 10px; padding: 14px 16px; }
QPushButton#WbCardButton:hover { border-color: #7FB0F2; background: #F7FBFF; }

QComboBox, QSpinBox, QDoubleSpinBox {
    background: #FFFFFF; border: 1px solid #D7DFE8; border-radius: 6px;
    padding: 5px 8px; color: #1C2C42; min-height: 20px;
}
QComboBox:hover, QSpinBox:hover, QDoubleSpinBox:hover { border-color: #B9C8D9; }
QComboBox:focus, QSpinBox:focus, QDoubleSpinBox:focus { border: 1px solid #5A9BF5; }
QComboBox:disabled, QSpinBox:disabled, QDoubleSpinBox:disabled { background: #F5F7FA; color: #98A3B2; }
QComboBox::drop-down { border: none; width: 22px; }
QComboBox QAbstractItemView {
    background: #FFFFFF; border: 1px solid #CBD7E5; border-radius: 6px; padding: 4px;
    selection-background-color: #E7F1FF; selection-color: #0B3B7A; outline: 0;
}
QCheckBox { color: #2A3B52; spacing: 7px; font-size: 12px; }
QCheckBox:disabled { color: #9CA8B7; }

QFrame#WbRunCard { background: #FFFFFF; border: 1px solid #E6EBF2; border-radius: 9px; }
QLabel#WbRunCardTitle { color: #526277; font-size: 10px; font-weight: 700; }
QLabel#WbRunHint { color: #8390A2; font-size: 11px; }
QWidget#WbRuntimePanel { background: transparent; }
QFrame#WbRuntimeStatusCard { background: #FFFFFF; border: 1px solid #E3E9F1; border-radius: 10px; }
QFrame#WbRuntimeStatusCard[state="ok"] { background: #F7FCF9; border-color: #CDE9DB; }
QFrame#WbRuntimeStatusCard[state="busy"] { background: #F6FAFF; border-color: #CFE2FB; }
QFrame#WbRuntimeStatusCard[state="warn"] { background: #FFFBF3; border-color: #F0DFC2; }
QLabel#WbRuntimeStatusTitle { color: #17273C; font-size: 13px; font-weight: 700; }
QLabel#WbRuntimeStatusText { color: #6B7B8F; font-size: 11px; }
QLabel#WbRuntimeSectionLabel { color: #7C8A9C; font-size: 10px; font-weight: 700; }
QLabel#WbRuntimeDirty { color: #B87912; font-size: 11px; }
QLabel#WbRuntimeNote { color: #7B8A9D; font-size: 11px; }
QPlainTextEdit#WbCommandPreview {
    background: #0C192B; color: #CFE2F7; border: 1px solid #1B314E; border-radius: 6px;
    padding: 7px 9px; font-family: "$MONO"; font-size: 11px;
    selection-background-color: #234B7A;
}
QLabel#WbRuntimeCard { color: #455A73; background: #F5F8FC; border: 1px solid #E2E9F1; border-radius: 7px; padding: 8px 10px; font-size: 11px; }
QLabel#WbDialogTitle { color: #16263C; font-size: 22px; font-weight: 700; }
QLabel#WbDialogSubtitle { color: #758398; font-size: 12px; }
QLabel#WbFieldLabel { color: #4D5F76; font-size: 11px; font-weight: 600; }
QLabel#WbErrorLabel { color: #C0392B; font-size: 11px; }
QLabel#WbDialogNote { color: #77869A; font-size: 11px; }
QFrame#WbTemplateCard { background: #FFFFFF; border: 1.5px solid #DDE5EF; border-radius: 11px; }
QFrame#WbTemplateCard:hover { border-color: #A9C8F2; background: #FAFCFF; }
QFrame#WbTemplateCard[selected="true"] { border: 2px solid #146EF5; background: #F6FAFF; }
QLabel#WbTemplateTitle { color: #182A42; font-size: 13px; font-weight: 700; }
QLabel#WbTemplateTag { color: #68809D; font-size: 10px; }
QLabel#WbTemplateDesc { color: #637389; font-size: 11px; }
QLabel#WbTemplateMeta { color: #146EF5; font-size: 10px; font-weight: 600; }
QDialog { background: #FFFFFF; color: #18263A; font-family: "$FONT"; font-size: 13px; }
QMessageBox { background: #FFFFFF; }
QMenu { background: #FFFFFF; border: 1px solid #D5DEE9; border-radius: 8px; padding: 5px; }
QMenu::item { padding: 6px 24px 6px 12px; border-radius: 5px; color: #24364D; }
QMenu::item:selected { background: #E9F2FF; color: #0C4AA2; }
QMenu::separator { height: 1px; background: #E6ECF3; margin: 4px 6px; }
QToolTip { background: #10243D; color: #E7F0FB; border: 1px solid #2A4B72; padding: 5px 8px; font-size: 11px; }
QStatusBar#WbStatusBar { background: #FFFFFF; border-top: 1px solid #DCE3EB; color: #6E7C8F; font-size: 11px; }
QStatusBar#WbStatusBar::item { border: none; }
QLabel#WbStatusText { color: #6E7C8F; font-size: 11px; }
QLabel#WbStatusStrong { color: #22364F; font-size: 11px; font-weight: 600; }
QLabel#WbStatusDot { color: #1E9B6A; font-size: 11px; }
QPushButton#WbStatusToggle {
    background: transparent; border: 1px solid transparent; border-radius: 5px;
    color: #52667F; font-size: 11px; font-weight: 600; padding: 2px 8px;
}
QPushButton#WbStatusToggle:hover { background: #EEF5FF; color: #0E55C7; }
QPushButton#WbStatusToggle:checked { background: #E8F1FF; color: #0E55C7; border-color: #D1E3FC; }
QFrame#WbStatusSep { background: #DDE4EC; border: none; max-width: 1px; min-width: 1px; }
QWidget#WbPaletteRoot { background: #FFFFFF; border: 1px solid #C9D5E4; border-radius: 12px; }
QLineEdit#WbPaletteSearch { border: none; border-bottom: 1px solid #E5EBF2; border-radius: 0; padding: 14px 12px; font-size: 15px; }
QListWidget#WbPaletteList { background: #FFFFFF; border: none; outline: 0; padding: 5px 6px; }
QListWidget#WbPaletteList::item { height: 42px; border-radius: 7px; padding: 0 8px; color: #273950; }
QListWidget#WbPaletteList::item:hover { background: #F2F7FD; }
QListWidget#WbPaletteList::item:selected { background: #E7F1FF; color: #0C4AA2; }
QLabel#WbPaletteDesc { color: #758499; font-size: 11px; padding: 9px 14px; border-top: 1px solid #E8EDF3; }
QFrame#WbPaletteFooter { background: #FAFBFD; border: none; border-top: 1px solid #E8EDF3; }
QLabel#WbPaletteKey { color: #76869A; font-size: 10px; }
QFrame#WbPaletteKeyCap { background: #FFFFFF; border: 1px solid #D8E0E9; border-radius: 4px; padding: 1px 5px; color: #67778B; font-size: 10px; }

QDialog#WbCommandReferenceDialog { background: #F6F8FB; }
QLabel#WbRefTitle { color: #14253C; font-size: 21px; font-weight: 700; }
QLabel#WbRefSubtitle { color: #64758B; font-size: 12px; line-height: 150%; }
QLineEdit#WbRefSearch {
    background: #FFFFFF; border: 1px solid #D5DFEA; border-radius: 8px;
    padding: 7px 12px; font-size: 13px; color: #1C2C42;
}
QLineEdit#WbRefSearch:focus { border: 1px solid #5A9BF5; }
QLabel#WbRefCount { color: #6C7E94; font-size: 11px; font-weight: 600; }
QLabel#WbRefEmpty { color: #7B8A9E; font-size: 12px; padding: 22px 8px; }
QFrame#WbRefCard { background: #FFFFFF; border: 1px solid #DCE4EE; border-radius: 10px; }
QTreeWidget#WbRefTree {
    background: #FFFFFF; border: none; border-radius: 9px; padding: 4px;
    color: #26364C; font-size: 12px; outline: 0;
}
QTreeWidget#WbRefTree::item { height: 29px; padding: 0 6px; border-radius: 5px; margin: 0 3px; }
QTreeWidget#WbRefTree::item:hover { background: #F1F6FC; }
QTreeWidget#WbRefTree::item:selected { background: #E4EFFF; color: #0C3E86; }
QTreeWidget#WbRefTree::item:selected:active { background: #DCEBFF; color: #0A3577; }
QTreeWidget#WbRefTree::branch { background: transparent; }
QTreeWidget#WbRefTree QHeaderView::section {
    background: #F5F8FC; color: #6C7E94; border: none; border-bottom: 1px solid #E8EEF5;
    padding: 7px 8px; font-size: 10px; font-weight: 700;
}
QTreeWidget#WbRefTree QHeaderView::section:first { border-top-left-radius: 7px; }
QTreeWidget#WbRefTree QHeaderView::section:last { border-top-right-radius: 7px; }
QLabel#WbRefCommon { color: #7A899C; font-size: 10px; }
QPushButton#WbRefClose { min-height: 32px; }
QPushButton#WbRefInsert { min-height: 32px; }
)QSS");

    qss.replace("$FONT", uiFontFamily());
    qss.replace("$MONO", monoFontFamily());
    return qss;
}
}
