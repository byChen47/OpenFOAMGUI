#include "wbcommandreferencedialog.h"
#include "wbcommandref.h"
#include "wbtheme.h"

#include <QFontMetrics>
#include <QFrame>
#include <QHBoxLayout>
#include <QHash>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QRegularExpression>
#include <QTreeWidget>
#include <QTreeWidgetItem>
#include <QVBoxLayout>

namespace
{
struct CategoryInfo
{
    const char *key;
    const char *hint;
};

const CategoryInfo kCategories[] = {
    { "Mesh", "Generate, convert, inspect and clean up meshes" },
    { "Parallel", "Decompose, redistribute and reconstruct parallel cases" },
    { "Solver", "Classic OpenFOAM applications (icoFoam, simpleFoam, pimpleFoam, …)" },
    { "Post", "Sampling, image/data export and visualisation" },
    { "Utility", "Dictionaries, fields and case data" },
    { "Script", "Helpers provided by the OpenFOAM bashrc (Allrun scripts)" },
    { "Shell", "Built-ins that work directly in the console" },
};

QString categoryLabel(const QString &key)
{
    return key;
}
}

WbCommandReferenceDialog::WbCommandReferenceDialog(QWidget *parent)
    : QDialog(parent)
{
    setObjectName(QStringLiteral("WbCommandReferenceDialog"));
    setWindowTitle(QStringLiteral("OpenFOAM Command Reference"));
    setModal(true);
    setSizeGripEnabled(false);
    resize(1120, 700);
    setMinimumSize(820, 520);
    setStyleSheet(WbTheme::styleSheet());

    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(24, 20, 24, 18);
    root->setSpacing(10);

    auto *title = new QLabel(QStringLiteral("OpenFOAM Command Reference"), this);
    title->setObjectName(QStringLiteral("WbRefTitle"));
    root->addWidget(title);

    auto *subtitle = new QLabel(
        QStringLiteral("Common OpenFOAM utilities, classic solvers, Allrun helpers and shell built-ins. "
                       "Search by command, option or description, then double-click a row or press "
                       "Insert to put it into the console. Tab completion in the console uses the same catalogue."),
        this);
    subtitle->setObjectName(QStringLiteral("WbRefSubtitle"));
    subtitle->setWordWrap(true);
    root->addWidget(subtitle);

    auto *searchRow = new QHBoxLayout();
    searchRow->setContentsMargins(0, 4, 0, 2);
    searchRow->setSpacing(12);
    m_search = new QLineEdit(this);
    m_search->setObjectName(QStringLiteral("WbRefSearch"));
    m_search->setPlaceholderText(QStringLiteral("Search commands, options or descriptions…  e.g. checkMesh, -case, parallel, decompose"));
    m_search->setClearButtonEnabled(true);
    m_search->setAccessibleName(QStringLiteral("Search commands"));
    m_search->setMinimumHeight(38);
    searchRow->addWidget(m_search, 1);
    m_count = new QLabel(this);
    m_count->setObjectName(QStringLiteral("WbRefCount"));
    m_count->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    m_count->setMinimumWidth(150);
    searchRow->addWidget(m_count);
    root->addLayout(searchRow);

    auto *card = new QFrame(this);
    card->setObjectName(QStringLiteral("WbRefCard"));
    auto *cardLayout = new QVBoxLayout(card);
    cardLayout->setContentsMargins(6, 6, 6, 6);
    cardLayout->setSpacing(0);

    m_tree = new QTreeWidget(card);
    m_tree->setObjectName(QStringLiteral("WbRefTree"));
    m_tree->setAccessibleName(QStringLiteral("Command reference"));
    m_tree->setColumnCount(3);
    m_tree->setHeaderLabels({ QStringLiteral("Command"), QStringLiteral("Usage"),
                              QStringLiteral("Description") });
    m_tree->setRootIsDecorated(true);
    m_tree->setAlternatingRowColors(false);
    m_tree->setUniformRowHeights(false);
    m_tree->setSelectionMode(QAbstractItemView::SingleSelection);
    m_tree->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_tree->setAllColumnsShowFocus(true);
    m_tree->setExpandsOnDoubleClick(false);
    m_tree->setAnimated(false);
    m_tree->setFocusPolicy(Qt::StrongFocus);
    m_tree->header()->setStretchLastSection(true);
    m_tree->header()->setSectionResizeMode(0, QHeaderView::Interactive);
    m_tree->header()->setSectionResizeMode(1, QHeaderView::Interactive);
    m_tree->header()->setSectionResizeMode(2, QHeaderView::Stretch);
    m_tree->setColumnWidth(0, 245);
    m_tree->setColumnWidth(1, 450);
    cardLayout->addWidget(m_tree);
    root->addWidget(card, 1);

    m_empty = new QLabel(QStringLiteral("No commands match this search. Try a shorter term, or search for an option such as -case."), this);
    m_empty->setObjectName(QStringLiteral("WbRefEmpty"));
    m_empty->setAlignment(Qt::AlignCenter);
    m_empty->setVisible(false);
    root->addWidget(m_empty);

    auto *footer = new QHBoxLayout();
    footer->setContentsMargins(0, 4, 0, 0);
    footer->setSpacing(10);
    auto *common = new QLabel(
        QStringLiteral("Common OpenFOAM flags:  -case  ·  -parallel  ·  -latestTime  ·  -time  ·  -overwrite  ·  -noZero  ·  "
                       "-region  ·  -func  ·  -fields  ·  -noFunctionObjects  ·  -help"),
        this);
    common->setObjectName(QStringLiteral("WbRefCommon"));
    common->setWordWrap(true);
    footer->addWidget(common, 1);

    auto *closeBtn = new QPushButton(QStringLiteral("Close"), this);
    closeBtn->setObjectName(QStringLiteral("WbRefClose"));
    closeBtn->setAutoDefault(false);
    closeBtn->setMinimumWidth(88);
    closeBtn->setMinimumHeight(34);
    m_insert = new QPushButton(QStringLiteral("Insert into console"), this);
    m_insert->setObjectName(QStringLiteral("WbRefInsert"));
    m_insert->setProperty("variant", QStringLiteral("primary"));
    m_insert->setDefault(true);
    m_insert->setAutoDefault(true);
    m_insert->setMinimumWidth(156);
    m_insert->setMinimumHeight(34);
    m_insert->setEnabled(false);
    footer->addWidget(closeBtn);
    footer->addWidget(m_insert);
    root->addLayout(footer);

    connect(closeBtn, &QPushButton::clicked, this, &QDialog::reject);
    connect(m_insert, &QPushButton::clicked, this, &WbCommandReferenceDialog::insertSelected);
    connect(m_search, &QLineEdit::textChanged, this, &WbCommandReferenceDialog::applyFilter);
    connect(m_search, &QLineEdit::returnPressed, this, &WbCommandReferenceDialog::focusFirstResult);
    connect(m_tree, &QTreeWidget::currentItemChanged, this, &WbCommandReferenceDialog::updateSelection);
    connect(m_tree, &QTreeWidget::itemSelectionChanged, this, &WbCommandReferenceDialog::updateSelection);
    connect(m_tree, &QTreeWidget::itemActivated, this, &WbCommandReferenceDialog::insertSelected);
    connect(m_tree, &QTreeWidget::itemDoubleClicked, this, &WbCommandReferenceDialog::insertSelected);

    populate();
    applyFilter();
    m_search->setFocus();
    updateSelection();
}

void WbCommandReferenceDialog::populate()
{
    const QVector<WbCommandRef> &commands = WbCommandReference::commands();
    m_total = commands.size();

    auto makeCategory = [this](const QString &title, const QString &hint) {
        auto *item = new QTreeWidgetItem(m_tree);
        item->setText(0, title);
        item->setText(1, hint);
        item->setText(2, QString());
        item->setFlags(Qt::ItemIsEnabled);
        QFont f = item->font(0);
        f.setBold(true);
        f.setPixelSize(12);
        item->setFont(0, f);
        item->setForeground(0, QColor("#146EF5"));
        item->setForeground(1, QColor("#7C8CA1"));
        item->setData(0, Qt::UserRole, QString()); // group marker
        item->setData(0, Qt::UserRole + 2, title);
        return item;
    };

    auto addCommand = [this](QTreeWidgetItem *parent, const WbCommandRef &entry) {
        auto *item = new QTreeWidgetItem(parent);
        item->setText(0, entry.name);
        item->setText(1, entry.usage);
        item->setText(2, entry.summary);
        item->setData(0, Qt::UserRole, entry.name);
        QString haystack = entry.name + QLatin1Char(' ') + entry.usage + QLatin1Char(' ') + entry.summary
                           + QLatin1Char(' ') + entry.category + QLatin1Char(' ') + entry.options.join(QLatin1Char(' '));
        item->setData(0, Qt::UserRole + 1, haystack.toLower());
        item->setToolTip(0, entry.name);
        item->setToolTip(1, entry.usage);
        QString tip = entry.summary;
        if (!entry.options.isEmpty())
            tip += QStringLiteral("\nOptions: ") + entry.options.join(QStringLiteral("  "));
        tip += QStringLiteral("\nDouble-click to insert into the console.");
        item->setToolTip(2, tip);
        QFont mono = QFont(WbTheme::monoFontFamily());
        mono.setPixelSize(12);
        mono.setWeight(QFont::DemiBold);
        item->setFont(0, mono);
        return item;
    };

    QHash<QString, QTreeWidgetItem *> groups;
    for (const CategoryInfo &cat : kCategories) {
        const QString key = QString::fromLatin1(cat.key);
        groups.insert(key, makeCategory(categoryLabel(key), QString::fromLatin1(cat.hint)));
    }

    for (const WbCommandRef &entry : commands) {
        QTreeWidgetItem *group = groups.value(entry.category, nullptr);
        if (!group) {
            group = groups.value(QStringLiteral("__other__"), nullptr);
            if (!group) {
                group = makeCategory(QStringLiteral("Other"), QStringLiteral("Additional commands"));
                groups.insert(QStringLiteral("__other__"), group);
            }
        }
        addCommand(group, entry);
    }

    // Put the command count into each heading, then drop empty groups.
    for (int i = m_tree->topLevelItemCount() - 1; i >= 0; --i) {
        QTreeWidgetItem *group = m_tree->topLevelItem(i);
        const int n = group->childCount();
        if (n == 0) {
            delete m_tree->takeTopLevelItem(i);
            continue;
        }
        group->setText(0, QStringLiteral("%1  ·  %2").arg(group->data(0, Qt::UserRole + 2).toString()).arg(n));
    }
    m_tree->expandAll();
}

void WbCommandReferenceDialog::applyFilter()
{
    const QString raw = m_search->text().trimmed().toLower();
    const QStringList terms = raw.split(QRegularExpression(QStringLiteral("\\s+")), Qt::SkipEmptyParts);
    int visible = 0;

    for (int i = 0; i < m_tree->topLevelItemCount(); ++i) {
        QTreeWidgetItem *group = m_tree->topLevelItem(i);
        int groupVisible = 0;
        for (int j = 0; j < group->childCount(); ++j) {
            QTreeWidgetItem *item = group->child(j);
            const QString haystack = item->data(0, Qt::UserRole + 1).toString();
            bool match = true;
            for (const QString &term : terms) {
                if (!haystack.contains(term)) {
                    match = false;
                    break;
                }
            }
            item->setHidden(!match);
            if (match)
                ++groupVisible;
        }
        group->setHidden(groupVisible == 0);
        group->setText(0, QStringLiteral("%1  ·  %2")
                              .arg(group->data(0, Qt::UserRole + 2).toString())
                              .arg(groupVisible));
        if (groupVisible > 0)
            group->setExpanded(true);
        visible += groupVisible;
    }

    if (raw.isEmpty())
        m_count->setText(QStringLiteral("%1 commands").arg(m_total));
    else
        m_count->setText(QStringLiteral("%1 of %2 commands").arg(visible).arg(m_total));
    m_empty->setVisible(visible == 0);
    m_tree->viewport()->update();
    updateSelection();
}

void WbCommandReferenceDialog::updateSelection()
{
    QTreeWidgetItem *item = m_tree->currentItem();
    if (!item || !item->isSelected()) {
        const QList<QTreeWidgetItem *> selected = m_tree->selectedItems();
        if (!selected.isEmpty())
            item = selected.first();
    }
    const bool valid = item && item->isSelected() && !item->isHidden()
                       && !item->data(0, Qt::UserRole).toString().isEmpty();
    m_chosen = valid ? item->data(0, Qt::UserRole).toString() : QString();
    if (m_insert)
        m_insert->setEnabled(valid);
}

void WbCommandReferenceDialog::insertSelected()
{
    QTreeWidgetItem *item = m_tree->currentItem();
    if (!item || item->isHidden())
        return;
    const QString name = item->data(0, Qt::UserRole).toString();
    if (name.isEmpty())
        return;
    m_chosen = name;
    accept();
}

void WbCommandReferenceDialog::focusFirstResult()
{
    for (int i = 0; i < m_tree->topLevelItemCount(); ++i) {
        QTreeWidgetItem *group = m_tree->topLevelItem(i);
        if (group->isHidden())
            continue;
        for (int j = 0; j < group->childCount(); ++j) {
            QTreeWidgetItem *item = group->child(j);
            if (!item->isHidden()) {
                m_tree->setCurrentItem(item);
                m_tree->scrollToItem(item);
                m_tree->setFocus();
                return;
            }
        }
    }
}
