#ifndef OFCOLORMAPDIALOG_H
#define OFCOLORMAPDIALOG_H

#include <QDialog>
#include <QRect>
#include <QString>
#include <QStringList>

class QAction;
class QCheckBox;
class QEvent;
class QKeyEvent;
class QLabel;
class QLineEdit;
class QPushButton;
class QShowEvent;
class OFColorMapList;
class OFGradientPreview;

// ParaView-style "Choose Preset" dialog for the Mesh Scene colour ramp.
//
// Light workbench theme (surface #F7FAFD, white cards, accent #146EF5).  The
// dialog shows every OFColorMaps::presets() entry as a two-column card with a
// live-painted gradient bar and its name.  The user can filter by name, toggle
// "Invert" (the cards and the footer preview update immediately), pick a card
// with the mouse or keyboard, and confirm with OK / a double-click / Enter;
// Cancel and Esc reject.
//
// Usage (the constructor never calls exec()):
//     OFColorMapDialog dialog(currentPreset, currentInverted, parent);
//     if (dialog.exec() == QDialog::Accepted) {
//         const QString preset = dialog.selectedPreset();
//         const bool inverted = dialog.inverted();
//         ...
//     }
// selectedPreset() reflects the selection currently shown by the dialog; read
// it after exec() returned QDialog::Accepted.  When the search hides the
// selection, selectedPreset() keeps the last valid name and OK is disabled
// until a card is visible again.  An unknown currentPreset falls back to
// OFColorMaps::defaultPresetName() ("Cool to Warm").
//
// Keyboard: the search box has focus on open; Up/Down/PageUp/PageDown move the
// card selection while any control has focus; Left/Right/Home/End work on the
// card grid; Enter accepts (also from the search box); Esc rejects.  Clicking a
// card selects it, double-clicking a card accepts, the grid scrolls with the
// wheel and the selected card is scrolled into view.  The grid stays two
// columns at every size; long names are elided.
//
// Object names (for QTest::findChild and for styling):
//   OFColorMapDialog          the dialog            (surface #F7FAFD)
//   OFColorMapSearch          QLineEdit             (placeholder "Search …")
//   OFColorMapClear           QAction (trailing ×)  (visible only with text)
//   OFColorMapInvert          QCheckBox "Invert"
//   OFColorMapList            card grid (custom QAbstractScrollArea)
//   OFColorMapListViewport    the grid's viewport     (hover/click in tests)
//   OFColorMapPreview         footer gradient strip
//   OFColorMapSelection       footer preset name
//   OFColorMapInvertTag       "Inverted" pill
//   OFColorMapCount           "N presets" / "N of 16 presets"
//   OFColorMapOk              QPushButton "OK" (default button)
//   OFColorMapCancel          QPushButton "Cancel"
class OFColorMapDialog : public QDialog
{
    Q_OBJECT

public:
    explicit OFColorMapDialog(const QString &currentPreset, bool inverted, QWidget *parent = nullptr);

    // Name of the selected preset.  Always a known preset name (never empty
    // while at least one preset exists).
    QString selectedPreset() const;

    // Current state of the "Invert" checkbox.
    bool inverted() const;

    // ── Helpers, also used by tests/colormap_preview ────────────────────────
    // Set the search text programmatically (same as typing in the search box).
    void setSearchText(const QString &text);
    // Preset names currently listed after filtering, in presets() order.
    QStringList visiblePresets() const;
    // Card rectangle of a preset in the list viewport's coordinates.  Returns a
    // null QRect when the preset is filtered out or currently scrolled out of view.
    QRect presetRect(const QString &presetName) const;

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void showEvent(QShowEvent *event) override;

private slots:
    void onCurrentChanged(const QString &name);
    void onPresetActivated(const QString &name);
    void onInvertToggled(bool checked);
    void onSearchTextChanged(const QString &text);

private:
    void updateFooter();

    QString m_selectedName;          // Last valid selection (kept if the filter hides it).

    OFColorMapList *m_list = nullptr;
    OFGradientPreview *m_preview = nullptr;
    QLineEdit *m_search = nullptr;
    QAction *m_clearAction = nullptr;
    QCheckBox *m_invert = nullptr;
    QLabel *m_countLabel = nullptr;
    QLabel *m_selectionLabel = nullptr;
    QLabel *m_invertTag = nullptr;
    QPushButton *m_okButton = nullptr;
    QPushButton *m_cancelButton = nullptr;
};

#endif // OFCOLORMAPDIALOG_H
