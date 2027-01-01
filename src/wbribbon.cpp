#include "wbribbon.h"
#include "wbtheme.h"

#include <QButtonGroup>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QStackedWidget>
#include <QToolButton>
#include <QVBoxLayout>

WbRibbon::WbRibbon(QWidget *parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("WbRibbon"));
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);

    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    m_tabStrip = new QWidget(this);
    m_tabStrip->setObjectName(QStringLiteral("WbRibbonTabStrip"));
    m_tabStrip->setFixedHeight(36);
    m_tabLayout = new QHBoxLayout(m_tabStrip);
    m_tabLayout->setContentsMargins(12, 0, 12, 0);
    m_tabLayout->setSpacing(0);
    m_tabLayout->addStretch(1);
    root->addWidget(m_tabStrip);

    m_stack = new QStackedWidget(this);
    m_stack->setFixedHeight(112);
    root->addWidget(m_stack);

    m_tabGroup = new QButtonGroup(this);
    m_tabGroup->setExclusive(true);

    m_toggleBtn = new QToolButton(m_tabStrip);
    m_toggleBtn->setObjectName(QStringLiteral("WbRibbonToggle"));
    m_toggleBtn->setCursor(Qt::PointingHandCursor);
    m_toggleBtn->setFocusPolicy(Qt::NoFocus);
    m_toggleBtn->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    m_toggleBtn->setIconSize(QSize(12, 12));
    m_toggleBtn->setFixedHeight(26);
    m_tabLayout->addWidget(m_toggleBtn, 0, Qt::AlignVCenter);
    connect(m_toggleBtn, &QToolButton::clicked, this, [this]() { setCollapsed(!m_collapsed); });

    setCollapsed(true);
}

WbRibbon::~WbRibbon()
{
    qDeleteAll(m_pages);
    qDeleteAll(m_groups);
}

void WbRibbon::addTabStripWidget(QWidget *widget)
{
    if (!widget)
        return;
    widget->setParent(m_tabStrip);
    m_tabLayout->insertWidget(qMax(0, m_tabLayout->count() - 1), widget, 0, Qt::AlignVCenter);
}

WbRibbon::Page *WbRibbon::page(const QString &id)
{
    auto it = m_pageIndex.find(id);
    return it == m_pageIndex.end() ? nullptr : it.value();
}

WbRibbon::Group *WbRibbon::group(const QString &pageId, const QString &groupId)
{
    const QString key = pageId + QLatin1Char('/') + groupId;
    for (Group *g : m_groups) {
        if (g->key == key) return g;
    }
    return nullptr;
}

void WbRibbon::addPage(const QString &id, const QString &title)
{
    if (page(id)) return;

    auto *tab = new QToolButton(m_tabStrip);
    tab->setObjectName(QStringLiteral("WbRibbonTab"));
    tab->setText(title.toUpper());
    tab->setCheckable(true);
    tab->setCursor(Qt::PointingHandCursor);
    tab->setFixedHeight(36);
    tab->setToolButtonStyle(Qt::ToolButtonTextOnly);
    tab->setToolTip(QStringLiteral("Open %1 commands").arg(title));
    // Layout is [tabs…] [stretch] [Commands toggle]; insert new tabs just
    // before the stretch so the tab row stays left-aligned while the toggle
    // remains pinned to the right edge.
    m_tabLayout->insertWidget(m_tabLayout->count() - 2, tab);
    m_tabGroup->addButton(tab);

    auto *pageWidget = new QWidget(m_stack);
    pageWidget->setObjectName(QStringLiteral("WbRibbonPage"));
    auto *layout = new QHBoxLayout(pageWidget);
    layout->setContentsMargins(12, 4, 12, 4);
    layout->setSpacing(0);
    layout->addStretch(1);
    m_stack->addWidget(pageWidget);

    auto *stored = new Page;
    stored->id = id;
    stored->widget = pageWidget;
    stored->layout = layout;
    stored->tab = tab;
    m_pages.append(stored);
    m_pageIndex.insert(id, stored);

    connect(tab, &QToolButton::clicked, this, [this, id]() {
        if (!m_collapsed && m_currentPage == id) {
            setCollapsed(true);
            return;
        }
        if (m_currentPage != id)
            setCurrentPage(id);
        setCollapsed(false);
    });

    if (m_currentPage.isEmpty()) setCurrentPage(id);
}

void WbRibbon::addGroup(const QString &pageId, const QString &groupId, const QString &title)
{
    Page *p = page(pageId);
    if (!p || group(pageId, groupId)) return;

    auto *frame = new QFrame(p->widget);
    frame->setObjectName(QStringLiteral("WbRibbonGroup"));
    auto *v = new QVBoxLayout(frame);
    v->setContentsMargins(8, 5, 9, 3);
    v->setSpacing(1);

    auto *content = new QHBoxLayout();
    content->setContentsMargins(0, 0, 0, 0);
    content->setSpacing(1);
    content->setAlignment(Qt::AlignLeft | Qt::AlignTop);
    v->addLayout(content);

    auto *caption = new QLabel(title.toUpper(), frame);
    caption->setObjectName(QStringLiteral("WbRibbonGroupTitle"));
    caption->setAlignment(Qt::AlignCenter);
    v->addWidget(caption);

    p->layout->insertWidget(p->layout->count() - 1, frame, 0, Qt::AlignTop);

    auto *storedGroup = new Group;
    storedGroup->key = pageId + QLatin1Char('/') + groupId;
    storedGroup->frame = frame;
    storedGroup->content = content;
    m_groups.append(storedGroup);
}

QToolButton *WbRibbon::makeButton(const WbRibbonCommand &cmd, bool large)
{
    auto *button = new QToolButton(this);
    button->setObjectName(large ? QStringLiteral("WbRibbonLarge") : QStringLiteral("WbRibbonSmall"));
    button->setText(cmd.text);
    button->setToolButtonStyle(large ? Qt::ToolButtonTextUnderIcon : Qt::ToolButtonTextBesideIcon);
    button->setIconSize(large ? QSize(27, 27) : QSize(16, 16));
    button->setAutoRaise(true);
    button->setCursor(Qt::PointingHandCursor);
    button->setEnabled(cmd.enabled);
    if (large) {
        button->setFixedSize(100, 66);
        button->setProperty("accent", cmd.accent);
    } else {
        button->setFixedHeight(26);
        button->setMinimumWidth(142);
    }

    QColor iconColor = QColor(0x35, 0x55, 0x7C);
    if (large) {
        if (cmd.accent == QStringLiteral("orange")) iconColor = QColor(Qt::white);
        else if (cmd.accent == QStringLiteral("red")) iconColor = WbTheme::Red;
        else if (cmd.accent == QStringLiteral("blue")) iconColor = WbTheme::Accent;
    } else {
        iconColor = QColor(0x4F, 0x64, 0x80);
        if (cmd.accent == QStringLiteral("red")) iconColor = WbTheme::Red;
        if (cmd.accent == QStringLiteral("orange")) iconColor = WbTheme::Orange;
    }
    button->setIcon(WbTheme::icon(cmd.icon, iconColor, large ? 28 : 16));

    QString tip = cmd.tooltip;
    if (!cmd.shortcut.isEmpty()) {
        if (!tip.isEmpty()) tip += QStringLiteral("\n");
        tip += cmd.shortcut;
    }
    button->setToolTip(tip);
    m_buttons.insert(cmd.id, button);
    connect(button, &QToolButton::clicked, this, [this, cmd]() {
        // The command area is a transient drawer: pick a command, then get the
        // vertical space back.  Tabs remain available for the next action.
        if (!m_collapsed)
            setCollapsed(true);
        emit commandTriggered(cmd.id);
    });
    return button;
}

void WbRibbon::addCommand(const QString &pageId, const QString &groupId,
                          const WbRibbonCommand &command, bool large)
{
    Group *g = group(pageId, groupId);
    if (!g) return;
    QToolButton *button = makeButton(command, large);
    if (large) {
        g->content->addWidget(button, 0, Qt::AlignTop);
    } else {
        if (!g->smallColumn || g->smallCount >= 3) {
            g->smallColumn = new QVBoxLayout();
            g->smallColumn->setContentsMargins(0, 0, 0, 0);
            g->smallColumn->setSpacing(1);
            g->smallColumn->setAlignment(Qt::AlignTop);
            g->content->addLayout(g->smallColumn);
            g->smallCount = 0;
        }
        g->smallColumn->addWidget(button);
        ++g->smallCount;
    }
}

void WbRibbon::setCurrentPage(const QString &id)
{
    Page *p = page(id);
    if (!p) return;
    m_currentPage = id;
    m_stack->setCurrentWidget(p->widget);
    for (Page *pg : m_pages) {
        if (pg->tab) {
            QSignalBlocker blocker(pg->tab);
            pg->tab->setChecked(pg->id == id);
        }
    }
}

void WbRibbon::setCollapsed(bool collapsed)
{
    m_collapsed = collapsed;
    m_stack->setVisible(!collapsed);
    setFixedHeight(collapsed ? 36 : 148);
    if (m_toggleBtn) {
        m_toggleBtn->setText(collapsed ? QStringLiteral("Commands") : QStringLiteral("Hide"));
        m_toggleBtn->setIcon(WbTheme::icon(collapsed ? QStringLiteral("chevron-down")
                                                     : QStringLiteral("chevron-up"),
                                            QColor(0x3C, 0x5A, 0x7E), 12));
        m_toggleBtn->setToolTip(collapsed ? QStringLiteral("Show the ribbon commands")
                                          : QStringLiteral("Hide the ribbon commands"));
        m_toggleBtn->setAccessibleName(collapsed ? QStringLiteral("Show commands")
                                                 : QStringLiteral("Hide commands"));
    }
    updateGeometry();
}

void WbRibbon::setCommandEnabled(const QString &id, bool enabled)
{
    if (QToolButton *b = m_buttons.value(id)) b->setEnabled(enabled);
}
