#ifndef WBRIBBON_H
#define WBRIBBON_H

#include <QHash>
#include <QWidget>

class QButtonGroup;
class QFrame;
class QHBoxLayout;
class QLabel;
class QStackedWidget;
class QToolButton;
class QVBoxLayout;

struct WbRibbonCommand
{
    QString id;
    QString text;
    QString icon;
    QString tooltip;
    QString shortcut;
    QString accent;   // "", "orange", "red", "blue"
    bool enabled = true;
};

// STAR-CCM+ style command ribbon: a row of category tabs over large/small
// command groups. It is purely presentational; the window handles commands.
// The command area is collapsed by default so only the tab strip occupies the
// top of the window; picking a tab opens its commands, and the Commands button
// (or clicking the active tab again) collapses it.
class WbRibbon : public QWidget
{
    Q_OBJECT

public:
    explicit WbRibbon(QWidget *parent = nullptr);
    ~WbRibbon() override;

    void addPage(const QString &id, const QString &title);
    void addGroup(const QString &pageId, const QString &groupId, const QString &title);
    void addCommand(const QString &pageId, const QString &groupId,
                    const WbRibbonCommand &command, bool large = true);
    // Add a compact control to the right side of the tab strip, before the
    // Commands toggle (runtime chip, search button, case name, ...).
    void addTabStripWidget(QWidget *widget);

    void setCurrentPage(const QString &id);
    bool isCollapsed() const { return m_collapsed; }
    void setCollapsed(bool collapsed);
    void setCommandEnabled(const QString &id, bool enabled);

signals:
    void commandTriggered(const QString &id);

private:
    struct Page
    {
        QString id;
        QWidget *widget = nullptr;
        QHBoxLayout *layout = nullptr;
        QToolButton *tab = nullptr;
    };
    struct Group
    {
        QString key;
        QFrame *frame = nullptr;
        QHBoxLayout *content = nullptr;
        QVBoxLayout *smallColumn = nullptr;
        int smallCount = 0;
    };

    Page *page(const QString &id);
    Group *group(const QString &pageId, const QString &groupId);
    QToolButton *makeButton(const WbRibbonCommand &command, bool large);

    QWidget *m_tabStrip = nullptr;
    QHBoxLayout *m_tabLayout = nullptr;
    QStackedWidget *m_stack = nullptr;
    QButtonGroup *m_tabGroup = nullptr;
    QToolButton *m_toggleBtn = nullptr;
    bool m_collapsed = true;
    QVector<Page*> m_pages;
    QVector<Group*> m_groups;
    QHash<QString, QToolButton*> m_buttons;
    QHash<QString, Page*> m_pageIndex;
    QString m_currentPage;
};

#endif // WBRIBBON_H
