#ifndef WBCOMMANDPALETTE_H
#define WBCOMMANDPALETTE_H

#include <QColor>
#include <QDialog>
#include <QVector>

class QLabel;
class QLineEdit;
class QListWidget;

struct WbPaletteEntry
{
    QString id;
    QString title;
    QString description;
    QString category;
    QString icon;
    QColor color;
};

// Searchable command palette (Ctrl+K) over OpenFOAM commands, workspace
// actions, recent cases and case files.
class WbCommandPalette : public QDialog
{
    Q_OBJECT

public:
    explicit WbCommandPalette(QWidget *parent = nullptr);

    void setEntries(const QVector<WbPaletteEntry> &entries);
    QString selectedId() const;

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;
    void showEvent(QShowEvent *event) override;

private slots:
    void onTextChanged(const QString &text);
    void onCurrentRowChanged(int row);
    void activateCurrent();

private:
    void rebuild();
    void chooseRow(int row);

    QLineEdit *m_search = nullptr;
    QListWidget *m_list = nullptr;
    QLabel *m_desc = nullptr;
    QVector<WbPaletteEntry> m_entries;
    QVector<int> m_visible;
};

#endif // WBCOMMANDPALETTE_H
