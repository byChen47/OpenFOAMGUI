#ifndef WBTHEME_H
#define WBTHEME_H

#include <QColor>
#include <QFont>
#include <QIcon>
#include <QPixmap>
#include <QString>

// Visual language for the OpenFOAM Workbench (STAR-CCM+ inspired engineering
// cockpit). Everything is deliberately centralised here so the native shell,
// dialogs and custom-painted scenes share one palette and icon set.
namespace WbTheme
{
    inline const QColor Ink(0x18, 0x26, 0x3A);
    inline const QColor InkSoft(0x3A, 0x4A, 0x60);
    inline const QColor Muted(0x68, 0x78, 0x8D);
    inline const QColor Faint(0x95, 0xA2, 0xB4);
    inline const QColor Accent(0x14, 0x6E, 0xF5);
    inline const QColor Orange(0xF4, 0x7B, 0x20);
    inline const QColor Green(0x1E, 0x9B, 0x6A);
    inline const QColor Red(0xD6, 0x45, 0x45);
    inline const QColor Amber(0xC9, 0x86, 0x0A);
    inline const QColor Purple(0x7B, 0x61, 0xE8);
    inline const QColor Cyan(0x22, 0x9E, 0xC8);

    QString uiFontFamily();
    QString monoFontFamily();
    QFont uiFont(int pixelSize, int weight = QFont::Normal);
    QFont monoFont(int pixelSize, int weight = QFont::Normal);

    // Application-wide stylesheet scoped to the workbench shell and its dialogs.
    QString styleSheet();

    // Render a named vector glyph. Icons are cached by name/color/size.
    QPixmap pixmap(const QString &name, const QColor &color, int px, qreal dpr = 1.0);
    QIcon icon(const QString &name, const QColor &color = QColor(0x5A, 0x6B, 0x80), int px = 18);
    QPixmap logo(int px, qreal dpr = 1.0);
    QString iconNameForFile(const QString &fileName);
}

#endif // WBTHEME_H
