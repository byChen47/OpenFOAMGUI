#include "wbinspector.h"
#include "wbtheme.h"

#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QVBoxLayout>

WbInspector::WbInspector(QWidget *parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("WbInspector"));
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    auto *header = new QFrame(this);
    header->setObjectName(QStringLiteral("WbInspectorHeader"));
    auto *hl = new QHBoxLayout(header);
    hl->setContentsMargins(16, 14, 16, 14);
    hl->setSpacing(11);

    m_iconLabel = new QLabel(header);
    m_iconLabel->setFixedSize(36, 36);
    m_iconLabel->setAlignment(Qt::AlignCenter);
    hl->addWidget(m_iconLabel, 0, Qt::AlignTop);

    auto *textCol = new QVBoxLayout();
    textCol->setContentsMargins(0, 0, 0, 0);
    textCol->setSpacing(2);
    auto *titleRow = new QHBoxLayout();
    titleRow->setContentsMargins(0, 0, 0, 0);
    titleRow->setSpacing(8);
    m_titleLabel = new QLabel(header);
    m_titleLabel->setObjectName(QStringLiteral("WbInspectorTitle"));
    m_titleLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    titleRow->addWidget(m_titleLabel, 0);
    m_badgeLabel = new QLabel(header);
    m_badgeLabel->setObjectName(QStringLiteral("WbInspectorBadge"));
    titleRow->addWidget(m_badgeLabel, 0, Qt::AlignVCenter);
    titleRow->addStretch(1);
    textCol->addLayout(titleRow);

    m_subtitleLabel = new QLabel(header);
    m_subtitleLabel->setObjectName(QStringLiteral("WbInspectorSubtitle"));
    m_subtitleLabel->setWordWrap(true);
    m_subtitleLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    textCol->addWidget(m_subtitleLabel);
    hl->addLayout(textCol, 1);
    root->addWidget(header);

    m_scroll = new QScrollArea(this);
    m_scroll->setObjectName(QStringLiteral("WbInspectorScroll"));
    m_scroll->setWidgetResizable(true);
    m_scroll->setFrameShape(QFrame::NoFrame);
    m_scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_content = new QWidget(m_scroll);
    m_content->setObjectName(QStringLiteral("WbInspectorContent"));
    m_contentLayout = new QVBoxLayout(m_content);
    m_contentLayout->setContentsMargins(12, 12, 12, 18);
    m_contentLayout->setSpacing(9);
    m_contentLayout->addStretch(1);
    m_scroll->setWidget(m_content);
    root->addWidget(m_scroll, 1);

    setHeader(QStringLiteral("No case open"),
              QStringLiteral("Open an OpenFOAM case to inspect its setup and results."),
              QStringLiteral("cube"), WbTheme::Accent);
}

void WbInspector::setHeader(const QString &title, const QString &subtitle,
                            const QString &icon, const QColor &color, const QString &badge)
{
    m_titleLabel->setText(title);
    m_subtitleLabel->setText(subtitle);
    m_iconLabel->setPixmap(WbTheme::pixmap(icon, color, 20, devicePixelRatioF()));
    m_iconLabel->setStyleSheet(QStringLiteral(
        "QLabel { background: rgba(%1,%2,%3,0.11); border-radius: 9px; }")
        .arg(color.red()).arg(color.green()).arg(color.blue()));
    m_badgeLabel->setText(badge);
    m_badgeLabel->setVisible(!badge.isEmpty());
}

void WbInspector::clearContent()
{
    while (QLayoutItem *item = m_contentLayout->takeAt(0)) {
        if (QWidget *w = item->widget()) w->deleteLater();
        delete item;
    }
}

QWidget *WbInspector::makeCard(const WbPropSection &section)
{
    auto *card = new QFrame(m_content);
    card->setObjectName(QStringLiteral("WbPropCard"));
    auto *v = new QVBoxLayout(card);
    v->setContentsMargins(12, 10, 12, 11);
    v->setSpacing(7);

    auto *heading = new QHBoxLayout();
    heading->setContentsMargins(0, 0, 0, 1);
    heading->setSpacing(6);
    auto *ico = new QLabel(card);
    ico->setPixmap(WbTheme::pixmap(section.icon.isEmpty() ? QStringLiteral("sliders") : section.icon,
                                    section.color, 13, devicePixelRatioF()));
    heading->addWidget(ico);
    auto *title = new QLabel(section.title.toUpper(), card);
    title->setObjectName(QStringLiteral("WbPropCardTitle"));
    heading->addWidget(title, 1);
    v->addLayout(heading);

    if (section.items.isEmpty() && section.actions.isEmpty()) {
        auto *none = new QLabel(QStringLiteral("No data available."), card);
        none->setObjectName(QStringLiteral("WbEmptyHint"));
        v->addWidget(none);
    }

    for (int i = 0; i < section.items.size(); ++i) {
        const WbPropItem &it = section.items.at(i);
        auto *row = new QWidget(card);
        auto *grid = new QGridLayout(row);
        grid->setContentsMargins(0, 0, 0, 0);
        grid->setHorizontalSpacing(8);
        grid->setVerticalSpacing(3);
        grid->setColumnMinimumWidth(0, 98);
        grid->setColumnStretch(1, 1);
        auto *lab = new QLabel(it.label, row);
        lab->setObjectName(QStringLiteral("WbPropLabel"));
        lab->setAlignment(Qt::AlignLeft | Qt::AlignTop);
        lab->setWordWrap(true);
        auto *val = new QLabel(it.value.isEmpty() ? QStringLiteral("—") : it.value, row);
        val->setObjectName(it.mono ? QStringLiteral("WbPropValueMono") : QStringLiteral("WbPropValue"));
        val->setTextFormat(Qt::PlainText);
        val->setTextInteractionFlags(Qt::TextSelectableByMouse);
        val->setWordWrap(true);
        val->setAlignment(Qt::AlignLeft | Qt::AlignTop);
        grid->addWidget(lab, 0, 0);
        grid->addWidget(val, 0, 1);
        v->addWidget(row);
        if (i + 1 < section.items.size()) {
            auto *sep = new QFrame(card);
            sep->setObjectName(QStringLiteral("WbPropSep"));
            sep->setFrameShape(QFrame::NoFrame);
            sep->setFixedHeight(1);
            v->addWidget(sep);
        }
    }

    if (!section.actions.isEmpty()) {
        if (!section.items.isEmpty()) {
            auto *sep = new QFrame(card);
            sep->setObjectName(QStringLiteral("WbPropSep"));
            sep->setFrameShape(QFrame::NoFrame);
            sep->setFixedHeight(1);
            v->addWidget(sep);
        }
        auto *grid = new QGridLayout();
        grid->setContentsMargins(0, 2, 0, 0);
        grid->setHorizontalSpacing(6);
        grid->setVerticalSpacing(6);
        for (int i = 0; i < section.actions.size(); ++i) {
            const WbPropAction &a = section.actions.at(i);
            auto *btn = new QPushButton(a.text, card);
            if (!a.variant.isEmpty()) btn->setProperty("variant", a.variant);
            if (!a.icon.isEmpty()) {
                const QColor ic = (a.variant == QStringLiteral("primary") || a.variant == QStringLiteral("orange"))
                    ? QColor(Qt::white) : QColor(0x35, 0x55, 0x7C);
                btn->setIcon(WbTheme::icon(a.icon, ic, 15));
                btn->setIconSize(QSize(15, 15));
            }
            btn->setEnabled(a.enabled);
            btn->setCursor(Qt::PointingHandCursor);
            btn->setMinimumHeight(30);
            btn->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
            connect(btn, &QPushButton::clicked, this, [this, id = a.id]() { emit actionTriggered(id); });
            if (section.actions.size() == 1 && a.variant == QStringLiteral("primary"))
                grid->addWidget(btn, 0, 0, 1, 2);
            else
                grid->addWidget(btn, i / 2, i % 2);
        }
        grid->setColumnStretch(0, 1);
        grid->setColumnStretch(1, 1);
        v->addLayout(grid);
    }
    return card;
}

void WbInspector::setSections(const QVector<WbPropSection> &sections)
{
    clearContent();
    for (const WbPropSection &s : sections) {
        if (s.items.isEmpty() && s.actions.isEmpty()) continue;
        m_contentLayout->addWidget(makeCard(s));
    }
    m_contentLayout->addStretch(1);
    m_scroll->verticalScrollBar()->setValue(0);
}

void WbInspector::setEmpty(const QString &title, const QString &subtitle)
{
    setHeader(title, subtitle, QStringLiteral("cube"), WbTheme::Accent);
    clearContent();
    WbPropSection sec;
    sec.title = QStringLiteral("Quick actions");
    sec.icon = QStringLiteral("zap");
    sec.color = WbTheme::Accent;
    sec.actions = {
        { QStringLiteral("openCase"), QStringLiteral("Open case"), QStringLiteral("open-case"), QStringLiteral("primary"), true },
        { QStringLiteral("newCase"), QStringLiteral("New case"), QStringLiteral("new-case"), QString(), true },
        { QStringLiteral("sampleCase"), QStringLiteral("Explore lid-driven cavity"), QStringLiteral("cube"), QString(), true }
    };
    m_contentLayout->addWidget(makeCard(sec));
    WbPropSection tips;
    tips.title = QStringLiteral("Workflow");
    tips.icon = QStringLiteral("layers");
    tips.color = WbTheme::Muted;
    tips.items = {
        { QStringLiteral("1 · Setup"), QStringLiteral("Open a case; edit blockMeshDict and physics dictionaries."), false },
        { QStringLiteral("2 · Mesh"), QStringLiteral("Generate with blockMesh / snappyHexMesh and inspect the 3D mesh scene."), false },
        { QStringLiteral("3 · Solve"), QStringLiteral("Choose a solver in Run Setup and start a solver or the full workflow."), false },
        { QStringLiteral("4 · Review"), QStringLiteral("Open ParaView, write VTK, or post-process the latest results."), false }
    };
    m_contentLayout->addWidget(makeCard(tips));
    m_contentLayout->addStretch(1);
    m_scroll->verticalScrollBar()->setValue(0);
}
