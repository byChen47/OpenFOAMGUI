#include "ofcolormapdialog.h"
#include "ofcolormap.h"
#include "wbtheme.h"

#include <QAbstractScrollArea>
#include <QAction>
#include <QCheckBox>
#include <QEvent>
#include <QFontMetricsF>
#include <QFrame>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QLinearGradient>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPen>
#include <QPixmap>
#include <QPushButton>
#include <QResizeEvent>
#include <QScrollBar>
#include <QShowEvent>
#include <QTimer>
#include <QVBoxLayout>
#include <QWheelEvent>

namespace
{

// ── Card geometry (logical pixels) ──────────────────────────────────────────
constexpr int kColumns = 2;       // Fixed two-column preset grid.
constexpr int kListPad = 4;       // Inset around the cards (room for the focus halo).
constexpr int kCardGap = 12;      // Horizontal and vertical gap between cards.
constexpr int kBottomPad = 20;    // Extra space below the last row.
constexpr int kTopReveal = 14;    // Blank space kept above a scrolled-to card.
constexpr int kBottomReveal = 20; // Blank space kept below a scrolled-to card.
constexpr int kFadeTop = 12;      // Soft edge fades that hint at more rows.
constexpr int kFadeBottom = 16;
constexpr int kCardHeight = 78;
constexpr int kCardRadius = 10;
constexpr int kBarInset = 14;     // Gradient bar inset from the card's left/right edges.
constexpr int kBarTop = 12;
constexpr int kBarHeight = 20;
constexpr int kBarRadius = 5;
constexpr int kRampSamples = 256; // colorAt() samples used for every gradient bar.
constexpr int kNameCenterY = 53;  // Vertical centre of the name row inside a card.
constexpr int kBadgeRadius = 9.5;

const QColor kDialogBg(0xF7, 0xFA, 0xFD);
const QColor kCardBorder(0xDD, 0xE5, 0xEF);
const QColor kCardHoverBorder(0x9F, 0xC2, 0xF3);
const QColor kCardHoverFill(0xF8, 0xFB, 0xFF);
const QColor kCardSelectedFill(0xEE, 0xF5, 0xFF);
const QColor kCardSelectedInk(0x0C, 0x3E, 0x86);
const QColor kBadgeInk(0xFF, 0xFF, 0xFF);

// Paint a rounded gradient bar for map.  The ramp is sampled through
// OFColorMap::colorAt() (with the Invert flag) so the bar shows exactly what
// the mesh will use.  A hairline border keeps pale ends (e.g. X Ray, Yellow -
// Gray - Blue) visible on white cards.
void paintRamp(QPainter &p, const QRectF &rect, const OFColorMap &map, bool inverted, qreal radius)
{
    if (rect.width() <= 1.0 || rect.height() <= 1.0)
        return;

    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);

    QPainterPath clip;
    clip.addRoundedRect(rect, radius, radius);
    p.setClipPath(clip);
    p.setPen(Qt::NoPen);

    QLinearGradient gradient(rect.left(), rect.top(), rect.right(), rect.top());
    for (int i = 0; i < kRampSamples; ++i) {
        const qreal f = qreal(i) / qreal(kRampSamples - 1);
        gradient.setColorAt(f, map.colorAt(double(f), inverted));
    }
    p.fillRect(rect, gradient);
    p.restore();

    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(QColor(24, 38, 58, 46), 1.0));
    p.drawRoundedRect(rect.adjusted(0.5, 0.5, -0.5, -0.5), radius, radius);
    p.restore();
}

} // namespace

// A compact gradient strip used in the dialog footer to preview the current
// selection (mirrors the selected card, including the Invert state).
class OFGradientPreview : public QWidget
{
public:
    explicit OFGradientPreview(QWidget *parent = nullptr)
        : QWidget(parent)
    {
        setObjectName(QStringLiteral("OFColorMapPreview"));
        setFixedSize(148, 14);
        setAttribute(Qt::WA_TransparentForMouseEvents, true);
        setAccessibleName(QStringLiteral("Selected color ramp preview"));
    }

    void setGradient(const OFColorMap &map, bool inverted)
    {
        m_map = map;
        m_hasMap = true;
        m_inverted = inverted;
        update();
    }

    void clearGradient()
    {
        m_hasMap = false;
        update();
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing, true);
        if (!m_hasMap) {
            p.setPen(QPen(QColor(0xDD, 0xE4, 0xEC), 1.0));
            p.setBrush(QColor(0xF0, 0xF3, 0xF7));
            p.drawRoundedRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5), 5.0, 5.0);
            return;
        }
        paintRamp(p, QRectF(rect()), m_map, m_inverted, 5.0);
    }

private:
    OFColorMap m_map;
    bool m_hasMap = false;
    bool m_inverted = false;
};

// ─────────────────────────────────────────────────────────────────────────────
// OFColorMapList — the scrollable, two-column card grid.
//
// A custom-painted QAbstractScrollArea rather than a QListWidget: it keeps the
// layout to exactly two columns at every width, lets each card own its rounded
// gradient bar and check badge, and makes hover / selection / keyboard
// navigation straightforward to test.  It is an internal class (not declared
// in the public header); tests reach it through the dialog's helpers.
// ─────────────────────────────────────────────────────────────────────────────
class OFColorMapList : public QAbstractScrollArea
{
    Q_OBJECT

public:
    explicit OFColorMapList(QWidget *parent = nullptr)
        : QAbstractScrollArea(parent)
    {
        setObjectName(QStringLiteral("OFColorMapList"));
        setFrameShape(QFrame::NoFrame);
        setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
        setFocusPolicy(Qt::StrongFocus);
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
        setMinimumHeight(140);
        setAccessibleName(QStringLiteral("Color map presets"));
        setToolTip(QStringLiteral("Click to select a preset; double-click to apply it"));
        viewport()->setObjectName(QStringLiteral("OFColorMapListViewport"));
        viewport()->setMouseTracking(true);
        viewport()->setCursor(Qt::PointingHandCursor);
        viewport()->setAutoFillBackground(false);
        verticalScrollBar()->setSingleStep(kCardHeight + kCardGap);
    }

    // Install the preset table (a full copy; tiny) and select initialPreset
    // when it is known, otherwise the first preset.  Emits currentChanged().
    void setPresets(const QList<OFColorMap> &presets, const QString &initialPreset)
    {
        m_presets = presets;
        m_filter.clear();
        m_visible.clear();
        m_current = -1;
        m_hover = -1;
        verticalScrollBar()->setValue(0);

        QString initial = initialPreset;
        if (!containsPreset(initial))
            initial = OFColorMaps::defaultPresetName();
        if (!containsPreset(initial) && !m_presets.isEmpty())
            initial = m_presets.first().name;
        m_selected = initial;
        refreshVisible();
    }

    // Apply a name substring filter (case-insensitive, surrounding whitespace
    // ignored).  Keeps the selected preset when it is still listed, otherwise
    // selects the first match.  With no match the selection is kept internally
    // and currentChanged(QString()) is emitted so the dialog can disable OK.
    void setFilter(const QString &text)
    {
        const QString trimmed = text.trimmed();
        if (m_filter == trimmed)
            return;
        m_filter = trimmed;
        refreshVisible();
    }

    void setInverted(bool inverted)
    {
        if (m_inverted == inverted)
            return;
        m_inverted = inverted;
        viewport()->update();
    }

    bool inverted() const { return m_inverted; }

    QString currentPresetName() const
    {
        if (m_current < 0 || m_current >= m_visible.size())
            return QString();
        return m_presets.at(m_visible.at(m_current)).name;
    }

    bool currentIsValid() const { return m_current >= 0; }

    QStringList visiblePresets() const
    {
        QStringList names;
        names.reserve(m_visible.size());
        for (int index : m_visible)
            names.append(m_presets.at(index).name);
        return names;
    }

    // Card rectangle in viewport coordinates (empty when filtered out or when
    // the card is currently scrolled outside the viewport).
    QRect presetRect(const QString &name) const
    {
        for (int i = 0; i < m_visible.size(); ++i) {
            if (m_presets.at(m_visible.at(i)).name == name) {
                const QRect r = cardRect(i).translated(0, -verticalScrollBar()->value());
                return r.intersects(viewport()->rect()) ? r : QRect();
            }
        }
        return QRect();
    }

    // Select a visible preset by name (no-op when it is filtered out).
    void selectPreset(const QString &name)
    {
        for (int i = 0; i < m_visible.size(); ++i) {
            if (m_presets.at(m_visible.at(i)).name == name) {
                selectIndex(i);
                return;
            }
        }
    }

    // Move the selection by delta cards (row navigation uses ±kColumns).
    // Clamped to the visible list; when nothing is selected, picks the first
    // or last card depending on the direction.
    void moveSelection(int delta)
    {
        if (m_visible.isEmpty())
            return;
        int next = 0;
        if (m_current < 0)
            next = delta < 0 ? m_visible.size() - 1 : 0;
        else
            next = qBound(0, m_current + delta, m_visible.size() - 1);
        selectIndex(next);
    }

    // Scroll just enough to show the selected card with its halo.  Before the
    // first settled show the viewport still has placeholder sizes from the
    // layout passes, so scrolling is deferred (see showEvent).
    void ensureCurrentVisible()
    {
        if (!m_ready || m_current < 0)
            return;
        const QRect r = cardRect(m_current); // content coordinates
        const int viewportHeight = viewport()->height();
        if (viewportHeight <= 0)
            return;
        QScrollBar *bar = verticalScrollBar();
        int target = bar->value();
        // Keep a little air above / below the revealed card so the soft edge
        // fades never dim the selected card itself.
        if (r.top() - kTopReveal < target)
            target = qMax(0, r.top() - kTopReveal);
        if (r.bottom() + 1 + kBottomReveal > target + viewportHeight)
            target = r.bottom() + 1 + kBottomReveal - viewportHeight;
        target = qBound(bar->minimum(), target, bar->maximum());
        if (target != bar->value())
            bar->setValue(target);
    }

signals:
    void currentChanged(const QString &name);
    void activated(const QString &name);

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(viewport());
        p.setRenderHint(QPainter::Antialiasing, true);
        p.fillRect(viewport()->rect(), kDialogBg);

        if (m_visible.isEmpty()) {
            paintEmptyState(p);
            return;
        }

        const int scroll = verticalScrollBar()->value();
        const QRect exposed = viewport()->rect().adjusted(0, -kCardGap, 0, kCardGap);
        for (int i = 0; i < m_visible.size(); ++i) {
            const QRect r = cardRect(i).translated(0, -scroll);
            if (!r.intersects(exposed))
                continue;
            const OFColorMap &map = m_presets.at(m_visible.at(i));
            paintCard(p, r, map, i == m_current, i == m_hover, hasFocus());
        }

        // Soft fades at the scroll edges: only where there is more content in
        // that direction.  The reveal margins above keep the selected card's
        // text and badge clear of both fades.
        const int maxScroll = verticalScrollBar()->maximum();
        if (maxScroll > 0) {
            const int w = viewport()->width();
            const int h = viewport()->height();
            QColor clear = kDialogBg;
            clear.setAlpha(0);
            if (scroll > 0) {
                QLinearGradient fade(0, 0, 0, kFadeTop);
                fade.setColorAt(0.0, kDialogBg);
                fade.setColorAt(1.0, clear);
                p.fillRect(QRect(0, 0, w, kFadeTop), fade);
            }
            if (scroll < maxScroll) {
                QLinearGradient fade(0, h - kFadeBottom, 0, h);
                fade.setColorAt(0.0, clear);
                fade.setColorAt(1.0, kDialogBg);
                p.fillRect(QRect(0, h - kFadeBottom, w, kFadeBottom), fade);
            }
        }
    }

    void resizeEvent(QResizeEvent *event) override
    {
        QAbstractScrollArea::resizeEvent(event);
        updateScrollRange();
        // Intermediate layout passes during show() can be tiny; scrolling then
        // would leave the grid anchored to the wrong row once the final size
        // arrives.  Only respond to resizes after the first settled show.
        if (m_ready)
            ensureCurrentVisible();
        viewport()->update();
    }

    void showEvent(QShowEvent *event) override
    {
        QAbstractScrollArea::showEvent(event);
        // The first layout pass can still be pending when show() returns; once
        // the event queue has drained, the viewport has its final size.  Only
        // then is the selected card scrolled into view (starting from scroll 0,
        // so a selection in the first visible rows does not push them away).
        QTimer::singleShot(0, this, [this]() {
            m_ready = true;
            updateScrollRange();
            ensureCurrentVisible();
            viewport()->update();
        });
    }

    void mousePressEvent(QMouseEvent *event) override
    {
        if (event->button() == Qt::LeftButton) {
            setFocus(Qt::MouseFocusReason);
            const int index = itemAt(event->position().toPoint());
            if (index >= 0)
                selectIndex(index);
            event->accept();
            return;
        }
        QAbstractScrollArea::mousePressEvent(event);
    }

    void mouseMoveEvent(QMouseEvent *event) override
    {
        const int index = itemAt(event->position().toPoint());
        if (index != m_hover) {
            m_hover = index;
            viewport()->update();
        }
        QAbstractScrollArea::mouseMoveEvent(event);
    }

    void mouseDoubleClickEvent(QMouseEvent *event) override
    {
        if (event->button() == Qt::LeftButton) {
            setFocus(Qt::MouseFocusReason);
            const int index = itemAt(event->position().toPoint());
            if (index >= 0) {
                selectIndex(index);
                emit activated(currentPresetName());
            }
            event->accept();
            return;
        }
        QAbstractScrollArea::mouseDoubleClickEvent(event);
    }

    void leaveEvent(QEvent *event) override
    {
        if (m_hover != -1) {
            m_hover = -1;
            viewport()->update();
        }
        QAbstractScrollArea::leaveEvent(event);
    }

    void keyPressEvent(QKeyEvent *event) override
    {
        switch (event->key()) {
        case Qt::Key_Up:
            moveSelection(-kColumns);
            event->accept();
            return;
        case Qt::Key_Down:
            moveSelection(kColumns);
            event->accept();
            return;
        case Qt::Key_Left:
            moveSelection(-1);
            event->accept();
            return;
        case Qt::Key_Right:
            moveSelection(1);
            event->accept();
            return;
        case Qt::Key_PageUp:
            moveSelection(-kColumns * 3);
            event->accept();
            return;
        case Qt::Key_PageDown:
            moveSelection(kColumns * 3);
            event->accept();
            return;
        case Qt::Key_Home:
            moveSelection(-m_visible.size());
            event->accept();
            return;
        case Qt::Key_End:
            moveSelection(m_visible.size());
            event->accept();
            return;
        case Qt::Key_Return:
        case Qt::Key_Enter:
            if (m_current >= 0) {
                event->accept();
                emit activated(currentPresetName());
            }
            return;
        default:
            break;
        }
        QAbstractScrollArea::keyPressEvent(event); // Esc and everything else bubble to the dialog.
    }

    void wheelEvent(QWheelEvent *event) override
    {
        const int dy = event->angleDelta().y();
        if (dy != 0) {
            QScrollBar *bar = verticalScrollBar();
            bar->setValue(bar->value() - int(dy * 0.75));
            event->accept();
            return;
        }
        QAbstractScrollArea::wheelEvent(event);
    }

private:
    bool containsPreset(const QString &name) const
    {
        for (const OFColorMap &map : m_presets) {
            if (map.name == name)
                return true;
        }
        return false;
    }

    int cardWidth() const
    {
        const int usable = viewport()->width() - 2 * kListPad - kCardGap * (kColumns - 1);
        return qMax(140, usable / kColumns);
    }

    int rowCount() const
    {
        return (m_visible.size() + kColumns - 1) / kColumns;
    }

    // Content coordinates (independent of the current scroll position).
    QRect cardRect(int visibleIndex) const
    {
        const int row = visibleIndex / kColumns;
        const int col = visibleIndex % kColumns;
        return QRect(kListPad + col * (cardWidth() + kCardGap),
                     kListPad + row * (kCardHeight + kCardGap),
                     cardWidth(), kCardHeight);
    }

    int itemAt(const QPoint &viewportPos) const
    {
        const int scroll = verticalScrollBar()->value();
        for (int i = 0; i < m_visible.size(); ++i) {
            if (cardRect(i).translated(0, -scroll).contains(viewportPos))
                return i;
        }
        return -1;
    }

    void updateScrollRange()
    {
        QScrollBar *bar = verticalScrollBar();
        const int rows = rowCount();
        const int contentHeight = rows > 0
            ? kListPad + rows * kCardHeight + (rows - 1) * kCardGap + kBottomPad
            : 0;
        const int viewportHeight = viewport()->height();
        bar->setSingleStep(kCardHeight + kCardGap);
        bar->setPageStep(qMax(1, viewportHeight));
        bar->setRange(0, qMax(0, contentHeight - viewportHeight));
    }

    // Rebuild the visible index list from m_filter.  m_selected is the last
    // valid selection and is kept even when the filter hides it; it is restored
    // when the filter is cleared.
    void refreshVisible()
    {
        const QString oldName = currentPresetName();
        m_visible.clear();
        for (int i = 0; i < m_presets.size(); ++i) {
            if (m_filter.isEmpty() || m_presets.at(i).name.contains(m_filter, Qt::CaseInsensitive))
                m_visible.append(i);
        }

        int next = -1;
        if (!m_visible.isEmpty()) {
            next = 0;
            for (int i = 0; i < m_visible.size(); ++i) {
                if (m_presets.at(m_visible.at(i)).name == m_selected) {
                    next = i;
                    break;
                }
            }
        }
        m_current = next;
        m_hover = -1;
        if (m_current >= 0)
            m_selected = currentPresetName();

        updateScrollRange();
        verticalScrollBar()->setValue(qMin(verticalScrollBar()->value(), verticalScrollBar()->maximum()));
        ensureCurrentVisible();
        viewport()->update();

        const QString newName = currentPresetName();
        if (newName != oldName)
            emit currentChanged(newName);
    }

    void selectIndex(int index)
    {
        if (index < 0 || index >= m_visible.size())
            return;
        const QString name = m_presets.at(m_visible.at(index)).name;
        const bool changed = (index != m_current) || (name != m_selected);
        m_current = index;
        m_selected = name;
        ensureCurrentVisible();
        viewport()->update();
        if (changed)
            emit currentChanged(name);
    }

    void paintEmptyState(QPainter &p) const
    {
        const QRect vr = viewport()->rect();
        const qreal cx = vr.center().x() + 0.5;
        const qreal cy = qMax(128.0, vr.height() * 0.42);

        // Soft disc with the workbench search glyph.
        p.save();
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(0xEC, 0xF2, 0xF8));
        p.drawEllipse(QPointF(cx, cy), 27.0, 27.0);
        const qreal dpr = devicePixelRatioF();
        const QPixmap glyph = WbTheme::pixmap(QStringLiteral("search"), WbTheme::Muted, 24, dpr);
        p.drawPixmap(QPointF(cx - 12.0, cy - 12.0), glyph);
        p.restore();

        p.setFont(WbTheme::uiFont(14, QFont::DemiBold));
        p.setPen(WbTheme::InkSoft);
        p.drawText(QRectF(vr.left(), cy + 34.0, vr.width(), 24.0),
                   Qt::AlignHCenter | Qt::AlignVCenter, QStringLiteral("No presets match"));

        p.setFont(WbTheme::uiFont(12));
        p.setPen(WbTheme::Muted);
        p.drawText(QRectF(vr.left(), cy + 60.0, vr.width(), 20.0),
                   Qt::AlignHCenter | Qt::AlignVCenter, QStringLiteral("Try a different search term."));
    }

    void paintCard(QPainter &p, const QRect &rawRect, const OFColorMap &map,
                   bool selected, bool hover, bool focused) const
    {
        const QRectF rect = QRectF(rawRect).adjusted(0.5, 0.5, -0.5, -0.5);
        p.save();
        p.setRenderHint(QPainter::Antialiasing, true);

        // Focus halo: a soft accent ring around the selected card while the
        // keyboard focus is on the card grid.  Drawn first so the card covers
        // its inner half.
        if (selected && focused) {
            p.setPen(QPen(QColor(20, 110, 245, 64), 2.0));
            p.setBrush(Qt::NoBrush);
            p.drawRoundedRect(rect.adjusted(-1.5, -1.5, 1.5, 1.5),
                              kCardRadius + 2.0, kCardRadius + 2.0);
        }

        // A one-pixel soft shadow gives the white cards some lift on #F7FAFD.
        if (!selected) {
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(24, 38, 58, hover ? 22 : 12));
            p.drawRoundedRect(rect.translated(0.0, 1.0), kCardRadius, kCardRadius);
        }

        QPainterPath path;
        path.addRoundedRect(rect, kCardRadius, kCardRadius);
        QColor fill(0xFF, 0xFF, 0xFF);
        QColor border = kCardBorder;
        qreal borderWidth = 1.0;
        if (selected) {
            fill = kCardSelectedFill;
            border = WbTheme::Accent;
            borderWidth = 2.0;
        } else if (hover) {
            fill = kCardHoverFill;
            border = kCardHoverBorder;
        }
        p.fillPath(path, fill);
        p.strokePath(path, QPen(border, borderWidth));

        // Gradient bar.
        const QRectF bar(rawRect.left() + kBarInset, rawRect.top() + kBarTop,
                         rawRect.width() - 2 * kBarInset, kBarHeight);
        paintRamp(p, bar, map, m_inverted, kBarRadius);

        // Name (elided when a very long name would run under the badge).
        const QFont nameFont = WbTheme::uiFont(13, QFont::DemiBold);
        p.setFont(nameFont);
        const QFontMetricsF fm(nameFont);
        const qreal badgeSpace = 26.0;
        const qreal textX = rawRect.left() + kBarInset;
        const qreal textW = qMax(24.0, rawRect.width() - 2.0 * kBarInset - badgeSpace);
        const QRectF textRect(textX, rawRect.top() + kNameCenterY - 12.0, textW, 24.0);
        p.setPen(selected ? kCardSelectedInk : WbTheme::Ink);
        p.drawText(textRect, Qt::AlignLeft | Qt::AlignVCenter,
                   fm.elidedText(map.name, Qt::ElideRight, textW));

        // Check badge on the selected card.
        if (selected) {
            const QPointF c(rawRect.right() - kBarInset - kBadgeRadius + 0.5,
                            rawRect.top() + kNameCenterY + 0.5);
            p.setPen(Qt::NoPen);
            p.setBrush(WbTheme::Accent);
            p.drawEllipse(c, kBadgeRadius, kBadgeRadius);
            p.setPen(QPen(kBadgeInk, 2.0, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            p.setBrush(Qt::NoBrush);
            p.drawLine(QPointF(c.x() - 4.2, c.y() + 0.3), QPointF(c.x() - 1.3, c.y() + 3.2));
            p.drawLine(QPointF(c.x() - 1.3, c.y() + 3.2), QPointF(c.x() + 4.4, c.y() - 2.9));
        }

        p.restore();
    }

    QList<OFColorMap> m_presets;
    QVector<int> m_visible; // Indices into m_presets that pass the filter.
    QString m_filter;
    QString m_selected;     // Last valid selection; kept while the filter hides it.
    int m_current = -1;     // Index into m_visible; -1 when no preset matches.
    int m_hover = -1;       // Index into m_visible; -1 when the pointer is off the cards.
    bool m_inverted = false;
    bool m_ready = false;   // True once the first settled show has sized the viewport.
};

// ─────────────────────────────────────────────────────────────────────────────
// OFColorMapDialog
// ─────────────────────────────────────────────────────────────────────────────
OFColorMapDialog::OFColorMapDialog(const QString &currentPreset, bool inverted, QWidget *parent)
    : QDialog(parent)
{
    setObjectName(QStringLiteral("OFColorMapDialog"));
    setWindowTitle(QStringLiteral("Choose Preset"));
    setModal(true);
    setSizeGripEnabled(false);
    resize(760, 560);
    setMinimumSize(600, 420);
    setStyleSheet(WbTheme::styleSheet() + QStringLiteral(R"QSS(
QDialog#OFColorMapDialog { background: #F7FAFD; }
QLabel#OFColorMapTitle { color: #14253C; font-size: 21px; font-weight: 700; }
QLabel#OFColorMapSubtitle { color: #64758B; font-size: 12px; }
QLabel#OFColorMapCount { color: #6C7E94; font-size: 11px; font-weight: 600; }
QLineEdit#OFColorMapSearch {
    background: #FFFFFF; border: 1px solid #D5DFEA; border-radius: 8px;
    padding: 0 8px; font-size: 13px; color: #1C2C42;
    selection-background-color: #CFE4FF; selection-color: #10233D;
}
QLineEdit#OFColorMapSearch:focus { border: 1px solid #5A9BF5; }
QFrame#OFColorMapInvertPill { background: #FFFFFF; border: 1px solid #D5DFEA; border-radius: 8px; }
QCheckBox#OFColorMapInvert { color: #2A3B52; font-size: 12px; font-weight: 500; spacing: 7px; }
QCheckBox#OFColorMapInvert:focus { color: #0E55C7; }
QLabel#OFColorMapSelection { color: #16263C; font-size: 13px; font-weight: 600; }
QLabel#OFColorMapInvertTag {
    color: #0E55C7; background: #E8F1FF; border: 1px solid #C9DDFB; border-radius: 8px;
    padding: 2px 8px; font-size: 10px; font-weight: 600;
}
QPushButton#OFColorMapCancel { min-height: 34px; min-width: 86px; }
QPushButton#OFColorMapOk { min-height: 34px; min-width: 92px; }
)QSS"));

    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(22, 18, 22, 16);
    root->setSpacing(0);

    // ── Header: title, preset count, one-line description ──────────────────
    auto *titleRow = new QHBoxLayout();
    titleRow->setContentsMargins(2, 0, 2, 0);
    titleRow->setSpacing(10);
    auto *titleLabel = new QLabel(QStringLiteral("Choose Preset"), this);
    titleLabel->setObjectName(QStringLiteral("OFColorMapTitle"));
    titleRow->addWidget(titleLabel, 0, Qt::AlignLeft | Qt::AlignBaseline);
    titleRow->addStretch(1);
    m_countLabel = new QLabel(this);
    m_countLabel->setObjectName(QStringLiteral("OFColorMapCount"));
    titleRow->addWidget(m_countLabel, 0, Qt::AlignRight | Qt::AlignBaseline);
    root->addLayout(titleRow);
    root->addSpacing(4);

    auto *subtitleLabel = new QLabel(QStringLiteral("Color ramp for the mesh field. Double-click a preset to apply it."), this);
    subtitleLabel->setObjectName(QStringLiteral("OFColorMapSubtitle"));
    subtitleLabel->setContentsMargins(2, 0, 2, 0);
    root->addWidget(subtitleLabel);
    root->addSpacing(14);

    // ── Search + Invert pill ────────────────────────────────────────────────
    auto *searchRow = new QHBoxLayout();
    searchRow->setContentsMargins(0, 0, 0, 0);
    searchRow->setSpacing(10);

    m_search = new QLineEdit(this);
    m_search->setObjectName(QStringLiteral("OFColorMapSearch"));
    m_search->setPlaceholderText(QStringLiteral("Search …"));
    // A themed trailing action instead of QLineEdit's built-in clear button:
    // the native clear glyph is invisible under the offscreen platform (and
    // inconsistent across styles), while the workbench "close" glyph is not.
    m_search->setClearButtonEnabled(false);
    m_search->setFixedHeight(36);
    m_search->setAccessibleName(QStringLiteral("Search presets"));
    m_search->setToolTip(QStringLiteral("Filter presets by name"));
    m_search->addAction(WbTheme::icon(QStringLiteral("search"), WbTheme::Faint, 16),
                        QLineEdit::LeadingPosition);
    m_clearAction = m_search->addAction(WbTheme::icon(QStringLiteral("close"), WbTheme::Muted, 14),
                                        QLineEdit::TrailingPosition);
    m_clearAction->setObjectName(QStringLiteral("OFColorMapClear"));
    m_clearAction->setToolTip(QStringLiteral("Clear the search"));
    m_clearAction->setVisible(false); // Only shown while there is text to clear.
    searchRow->addWidget(m_search, 1);

    auto *invertPill = new QFrame(this);
    invertPill->setObjectName(QStringLiteral("OFColorMapInvertPill"));
    invertPill->setFixedHeight(36);
    invertPill->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    auto *pillLayout = new QHBoxLayout(invertPill);
    pillLayout->setContentsMargins(10, 0, 12, 0);
    pillLayout->setSpacing(0);
    m_invert = new QCheckBox(QStringLiteral("Invert"), invertPill);
    m_invert->setObjectName(QStringLiteral("OFColorMapInvert"));
    m_invert->setCursor(Qt::PointingHandCursor);
    m_invert->setToolTip(QStringLiteral("Reverse the ramp (low ↔ high) in the preview and the mesh"));
    m_invert->setAccessibleName(QStringLiteral("Invert color ramp"));
    pillLayout->addWidget(m_invert);
    searchRow->addWidget(invertPill);
    root->addLayout(searchRow);
    root->addSpacing(12);

    // ── Card grid ──────────────────────────────────────────────────────────
    m_list = new OFColorMapList(this);
    m_list->setAccessibleDescription(QStringLiteral("Choose a ParaView-style color preset"));
    root->addWidget(m_list, 1);
    root->addSpacing(12);

    // ── Footer: live preview of the selection + actions ─────────────────────
    auto *footer = new QHBoxLayout();
    footer->setContentsMargins(2, 0, 0, 0);
    footer->setSpacing(10);

    m_preview = new OFGradientPreview(this);
    footer->addWidget(m_preview, 0, Qt::AlignVCenter);

    m_selectionLabel = new QLabel(this);
    m_selectionLabel->setObjectName(QStringLiteral("OFColorMapSelection"));
    m_selectionLabel->setMinimumWidth(40);
    m_selectionLabel->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Preferred);
    footer->addWidget(m_selectionLabel, 0, Qt::AlignVCenter);

    m_invertTag = new QLabel(QStringLiteral("Inverted"), this);
    m_invertTag->setObjectName(QStringLiteral("OFColorMapInvertTag"));
    m_invertTag->setToolTip(QStringLiteral("The ramp and previews are mirrored"));
    footer->addWidget(m_invertTag, 0, Qt::AlignVCenter);

    footer->addStretch(1);

    m_cancelButton = new QPushButton(QStringLiteral("Cancel"), this);
    m_cancelButton->setObjectName(QStringLiteral("OFColorMapCancel"));
    m_cancelButton->setAutoDefault(false);
    m_cancelButton->setDefault(false);
    m_cancelButton->setCursor(Qt::PointingHandCursor);
    m_cancelButton->setToolTip(QStringLiteral("Close without changing the color ramp (Esc)"));
    m_cancelButton->setAccessibleName(QStringLiteral("Cancel"));
    footer->addWidget(m_cancelButton, 0, Qt::AlignVCenter);

    m_okButton = new QPushButton(QStringLiteral("OK"), this);
    m_okButton->setObjectName(QStringLiteral("OFColorMapOk"));
    m_okButton->setProperty("variant", QStringLiteral("primary"));
    m_okButton->setAutoDefault(true);
    m_okButton->setDefault(true);
    m_okButton->setCursor(Qt::PointingHandCursor);
    m_okButton->setToolTip(QStringLiteral("Apply the selected preset (Enter)"));
    m_okButton->setAccessibleName(QStringLiteral("OK"));
    footer->addWidget(m_okButton, 0, Qt::AlignVCenter);

    root->addLayout(footer);

    connect(m_search, &QLineEdit::textChanged, this, &OFColorMapDialog::onSearchTextChanged);
    connect(m_invert, &QCheckBox::toggled, this, &OFColorMapDialog::onInvertToggled);
    connect(m_list, &OFColorMapList::currentChanged, this, &OFColorMapDialog::onCurrentChanged);
    connect(m_list, &OFColorMapList::activated, this, &OFColorMapDialog::onPresetActivated);
    connect(m_okButton, &QPushButton::clicked, this, &QDialog::accept);
    connect(m_cancelButton, &QPushButton::clicked, this, &QDialog::reject);
    connect(m_clearAction, &QAction::triggered, this, [this]() {
        if (m_search) {
            m_search->clear();
            m_search->setFocus(Qt::OtherFocusReason);
        }
    });

    // Arrow keys move the card selection whichever control has focus; Enter in
    // the search box applies the current match.
    m_search->installEventFilter(this);
    m_invert->installEventFilter(this);
    m_cancelButton->installEventFilter(this);
    m_okButton->installEventFilter(this);

    // Initial state.  The Invert flag goes in first so the grid paints with the
    // right direction from its very first frame.
    m_invert->setChecked(inverted);
    m_invertTag->setVisible(inverted);

    // Resolve the initial selection: exact match, else "Cool to Warm", else the
    // first preset.  The list resolves it identically, so the two stay in sync.
    QString initial = currentPreset;
    if (!OFColorMaps::isKnown(initial))
        initial = OFColorMaps::defaultPresetName();
    if (!OFColorMaps::isKnown(initial) && !OFColorMaps::presets().isEmpty())
        initial = OFColorMaps::presets().first().name;
    m_selectedName = initial;

    m_list->setPresets(OFColorMaps::presets(), initial);
    updateFooter();
}

QString OFColorMapDialog::selectedPreset() const
{
    return m_selectedName;
}

bool OFColorMapDialog::inverted() const
{
    return m_invert && m_invert->isChecked();
}

void OFColorMapDialog::setSearchText(const QString &text)
{
    if (m_search)
        m_search->setText(text);
}

QStringList OFColorMapDialog::visiblePresets() const
{
    return m_list ? m_list->visiblePresets() : QStringList();
}

QRect OFColorMapDialog::presetRect(const QString &presetName) const
{
    return m_list ? m_list->presetRect(presetName) : QRect();
}

bool OFColorMapDialog::eventFilter(QObject *watched, QEvent *event)
{
    if (event->type() == QEvent::KeyPress && m_list) {
        auto *key = static_cast<QKeyEvent *>(event);
        int step = 0;
        switch (key->key()) {
        case Qt::Key_Up: step = -kColumns; break;
        case Qt::Key_Down: step = kColumns; break;
        case Qt::Key_PageUp: step = -kColumns * 6; break;
        case Qt::Key_PageDown: step = kColumns * 6; break;
        default: break;
        }
        if (step != 0) {
            m_list->moveSelection(step);
            return true;
        }
        if (watched == m_search && (key->key() == Qt::Key_Return || key->key() == Qt::Key_Enter)) {
            if (m_list->currentIsValid())
                accept();
            return true;
        }
    }
    return QDialog::eventFilter(watched, event);
}

void OFColorMapDialog::keyPressEvent(QKeyEvent *event)
{
    // Fallback for focusable children that do not have an event filter (and for
    // keyboard events delivered straight to the dialog).
    if (m_list) {
        switch (event->key()) {
        case Qt::Key_Up:
            m_list->moveSelection(-kColumns);
            event->accept();
            return;
        case Qt::Key_Down:
            m_list->moveSelection(kColumns);
            event->accept();
            return;
        case Qt::Key_PageUp:
            m_list->moveSelection(-kColumns * 6);
            event->accept();
            return;
        case Qt::Key_PageDown:
            m_list->moveSelection(kColumns * 6);
            event->accept();
            return;
        default:
            break;
        }
    }
    QDialog::keyPressEvent(event); // Esc -> reject, Enter -> default button.
}

void OFColorMapDialog::showEvent(QShowEvent *event)
{
    QDialog::showEvent(event);
    // Typing should filter immediately; the grid receives Up/Down via the
    // search box's event filter.
    if (m_search) {
        m_search->setFocus(Qt::OtherFocusReason);
        m_search->setCursorPosition(m_search->text().size());
    }
    if (m_list)
        m_list->ensureCurrentVisible();
}

void OFColorMapDialog::onSearchTextChanged(const QString &text)
{
    if (m_clearAction)
        m_clearAction->setVisible(!text.isEmpty());
    if (m_list)
        m_list->setFilter(text);
    updateFooter();
}

void OFColorMapDialog::onInvertToggled(bool checked)
{
    if (m_list)
        m_list->setInverted(checked);
    updateFooter();
}

void OFColorMapDialog::onCurrentChanged(const QString &name)
{
    if (!name.isEmpty())
        m_selectedName = name;
    if (m_okButton)
        m_okButton->setEnabled(!name.isEmpty());
    updateFooter();
}

void OFColorMapDialog::onPresetActivated(const QString &name)
{
    if (name.isEmpty())
        return;
    m_selectedName = name;
    accept();
}

void OFColorMapDialog::updateFooter()
{
    const OFColorMap *map = OFColorMaps::find(m_selectedName);
    if (m_preview) {
        if (map)
            m_preview->setGradient(*map, inverted());
        else
            m_preview->clearGradient();
    }
    if (m_selectionLabel)
        m_selectionLabel->setText(m_selectedName.isEmpty() ? QStringLiteral("No preset selected") : m_selectedName);
    if (m_invertTag)
        m_invertTag->setVisible(inverted());
    if (m_countLabel) {
        const int total = OFColorMaps::presets().size();
        const int shown = m_list ? m_list->visiblePresets().size() : total;
        m_countLabel->setText(shown == total ? QStringLiteral("%1 presets").arg(total)
                                             : QStringLiteral("%1 of %2 presets").arg(shown).arg(total));
    }
}

#include "ofcolormapdialog.moc"
