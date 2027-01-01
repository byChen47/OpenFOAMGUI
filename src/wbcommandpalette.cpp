#include "wbcommandpalette.h"
#include "wbtheme.h"

#include <QEvent>
#include <QFrame>
#include <QGraphicsDropShadowEffect>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QRegularExpression>
#include <QShowEvent>
#include <QVBoxLayout>

#include <algorithm>

WbCommandPalette::WbCommandPalette(QWidget *parent)
    : QDialog(parent, Qt::Popup | Qt::FramelessWindowHint)
{
    setAttribute(Qt::WA_TranslucentBackground);
    setModal(true);
    setWindowTitle(QStringLiteral("Command Palette"));
    setStyleSheet(WbTheme::styleSheet() + QStringLiteral("\nQDialog { background: transparent; }\n"));
    setFixedSize(676, 474);

    auto *outer = new QVBoxLayout(this);
    outer->setContentsMargins(12, 12, 12, 12);

    auto *root = new QWidget(this);
    root->setObjectName(QStringLiteral("WbPaletteRoot"));
    root->setAttribute(Qt::WA_StyledBackground, true);
    auto *shadow = new QGraphicsDropShadowEffect(root);
    shadow->setBlurRadius(34);
    shadow->setOffset(0, 9);
    shadow->setColor(QColor(4, 15, 31, 95));
    root->setGraphicsEffect(shadow);
    auto *v = new QVBoxLayout(root);
    v->setContentsMargins(0, 0, 0, 0);
    v->setSpacing(0);
    outer->addWidget(root);

    m_search = new QLineEdit(root);
    m_search->setObjectName(QStringLiteral("WbPaletteSearch"));
    m_search->setPlaceholderText(QStringLiteral("Search commands, actions and case files…"));
    m_search->setClearButtonEnabled(true);
    m_search->addAction(WbTheme::icon(QStringLiteral("search"), WbTheme::Faint, 18), QLineEdit::LeadingPosition);
    m_search->installEventFilter(this);
    v->addWidget(m_search);

    m_list = new QListWidget(root);
    m_list->setObjectName(QStringLiteral("WbPaletteList"));
    m_list->setFrameShape(QFrame::NoFrame);
    m_list->setSelectionMode(QAbstractItemView::SingleSelection);
    m_list->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_list->setUniformItemSizes(true);
    m_list->setFocusPolicy(Qt::NoFocus);
    v->addWidget(m_list, 1);

    m_desc = new QLabel(root);
    m_desc->setObjectName(QStringLiteral("WbPaletteDesc"));
    m_desc->setWordWrap(true);
    m_desc->setMinimumHeight(42);
    m_desc->setMaximumHeight(58);
    v->addWidget(m_desc);

    auto *footer = new QFrame(root);
    footer->setObjectName(QStringLiteral("WbPaletteFooter"));
    auto *fh = new QHBoxLayout(footer);
    fh->setContentsMargins(13, 7, 13, 7);
    fh->setSpacing(6);
    auto addKey = [&](const QString &key, const QString &label) {
        auto *cap = new QLabel(key, footer);
        cap->setObjectName(QStringLiteral("WbPaletteKeyCap"));
        fh->addWidget(cap);
        auto *lab = new QLabel(label, footer);
        lab->setObjectName(QStringLiteral("WbPaletteKey"));
        fh->addWidget(lab);
        fh->addSpacing(7);
    };
    addKey(QStringLiteral("↑ ↓"), QStringLiteral("Navigate"));
    addKey(QStringLiteral("↵"), QStringLiteral("Run"));
    addKey(QStringLiteral("Esc"), QStringLiteral("Close"));
    fh->addStretch(1);
    auto *hint = new QLabel(QStringLiteral("OpenFOAM Workbench"), footer);
    hint->setObjectName(QStringLiteral("WbPaletteKey"));
    fh->addWidget(hint);
    v->addWidget(footer);

    connect(m_search, &QLineEdit::textChanged, this, &WbCommandPalette::onTextChanged);
    connect(m_list, &QListWidget::currentRowChanged, this, &WbCommandPalette::onCurrentRowChanged);
    connect(m_list, &QListWidget::itemActivated, this, [this](QListWidgetItem *) { activateCurrent(); });
    connect(m_list, &QListWidget::itemClicked, this, [this](QListWidgetItem *) { activateCurrent(); });
    onCurrentRowChanged(-1);
}

void WbCommandPalette::setEntries(const QVector<WbPaletteEntry> &entries)
{
    m_entries = entries;
    m_search->clear();
    rebuild();
    m_search->setFocus(Qt::PopupFocusReason);
}

void WbCommandPalette::showEvent(QShowEvent *event)
{
    QDialog::showEvent(event);
    if (QWidget *p = parentWidget()) {
        const QPoint topLeft = p->mapToGlobal(QPoint(0, 0));
        const int x = topLeft.x() + (p->width() - width()) / 2;
        const int y = topLeft.y() + qMin(128, qMax(70, p->height() / 9));
        move(x, y);
    }
    m_search->setFocus(Qt::PopupFocusReason);
}

bool WbCommandPalette::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == m_search && event->type() == QEvent::KeyPress) {
        auto *ke = static_cast<QKeyEvent*>(event);
        if (ke->key() == Qt::Key_Down) {
            chooseRow(m_list->currentRow() + 1);
            return true;
        }
        if (ke->key() == Qt::Key_Up) {
            chooseRow(m_list->currentRow() - 1);
            return true;
        }
        if (ke->key() == Qt::Key_Return || ke->key() == Qt::Key_Enter) {
            activateCurrent();
            return true;
        }
        if (ke->key() == Qt::Key_Escape) {
            reject();
            return true;
        }
    }
    return QDialog::eventFilter(watched, event);
}

void WbCommandPalette::chooseRow(int row)
{
    if (m_visible.isEmpty()) return;
    row = qBound(0, row, m_visible.size() - 1);
    m_list->setCurrentRow(row);
}

void WbCommandPalette::onTextChanged(const QString &)
{
    rebuild();
}

void WbCommandPalette::rebuild()
{
    const QString query = m_search->text().trimmed().toLower();
    const QStringList tokens = query.split(QRegularExpression(QStringLiteral("\\s+")), Qt::SkipEmptyParts);

    struct Match { int index; int score; };
    QVector<Match> matches;
    for (int i = 0; i < m_entries.size(); ++i) {
        const WbPaletteEntry &e = m_entries.at(i);
        const QString title = e.title.toLower();
        const QString hay = (e.title + QLatin1Char(' ') + e.category + QLatin1Char(' ') + e.description + QLatin1Char(' ') + e.id).toLower();
        bool all = true;
        int score = 0;
        for (const QString &token : tokens) {
            if (!hay.contains(token)) { all = false; break; }
            if (title.startsWith(token)) score += 40;
            else if (title.contains(token)) score += 18;
            else if (e.category.toLower().contains(token)) score += 8;
            else score += 2;
        }
        if (!all) continue;
        matches.append({ i, score });
    }
    if (!tokens.isEmpty()) {
        std::stable_sort(matches.begin(), matches.end(), [](const Match &a, const Match &b) { return a.score > b.score; });
    }

    m_visible.clear();
    m_list->clear();
    for (const Match &m : matches) {
        const WbPaletteEntry &e = m_entries.at(m.index);
        m_visible.append(m.index);
        auto *item = new QListWidgetItem(m_list);
        item->setData(Qt::UserRole, m.index);
        item->setSizeHint(QSize(0, 50));

        auto *row = new QWidget(m_list);
        row->setAttribute(Qt::WA_TransparentForMouseEvents, true);
        row->setStyleSheet(QStringLiteral("background: transparent;"));
        auto *h = new QHBoxLayout(row);
        h->setContentsMargins(8, 3, 8, 3);
        h->setSpacing(10);
        auto *ico = new QLabel(row);
        ico->setFixedSize(24, 24);
        ico->setPixmap(WbTheme::pixmap(e.icon.isEmpty() ? QStringLiteral("command") : e.icon, e.color, 18, devicePixelRatioF()));
        ico->setAlignment(Qt::AlignCenter);
        ico->setStyleSheet(QStringLiteral("background: transparent;"));
        h->addWidget(ico, 0, Qt::AlignVCenter);
        auto *col = new QVBoxLayout();
        col->setContentsMargins(0, 0, 0, 0);
        col->setSpacing(1);
        auto *title = new QLabel(e.title, row);
        title->setStyleSheet(QStringLiteral("color:#1D3049; font-size:12px; font-weight:600; background: transparent;"));
        auto *sub = new QLabel(e.category + QStringLiteral("  ·  ") + e.description, row);
        sub->setStyleSheet(QStringLiteral("color:#7B8A9E; font-size:10px; background: transparent;"));
        sub->setTextFormat(Qt::PlainText);
        col->addWidget(title);
        col->addWidget(sub);
        h->addLayout(col, 1);
        m_list->setItemWidget(item, row);
    }
    if (!m_visible.isEmpty()) {
        m_list->setCurrentRow(0);
    } else {
        onCurrentRowChanged(-1);
    }
}

void WbCommandPalette::onCurrentRowChanged(int row)
{
    int entryIndex = -1;
    if (row >= 0 && row < m_visible.size()) entryIndex = m_visible.at(row);
    if (entryIndex < 0) {
        m_desc->setText(m_search->text().trimmed().isEmpty()
            ? QStringLiteral("Type to search OpenFOAM commands, workspace actions and case files.")
            : QStringLiteral("No matches. Try “mesh”, “run”, “boundary” or a file name such as controlDict."));
        return;
    }
    const WbPaletteEntry &e = m_entries.at(entryIndex);
    m_desc->setText(e.description.isEmpty() ? e.category : e.description);
}

QString WbCommandPalette::selectedId() const
{
    QListWidgetItem *item = m_list->currentItem();
    if (!item) return QString();
    const int idx = item->data(Qt::UserRole).toInt();
    return (idx >= 0 && idx < m_entries.size()) ? m_entries.at(idx).id : QString();
}

void WbCommandPalette::activateCurrent()
{
    const QString id = selectedId();
    if (id.isEmpty()) return;
    accept();
}
