#include "wbconsole.h"
#include "wbcommandref.h"
#include "wbtheme.h"

#include <QAbstractItemView>
#include <QApplication>
#include <QDateTime>
#include <QDir>
#include <QFrame>
#include <QHash>
#include <QHBoxLayout>
#include <QHideEvent>
#include <QFileInfo>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMouseEvent>
#include <QPainter>
#include <QProgressBar>
#include <QPushButton>
#include <QRegularExpression>
#include <QScrollBar>
#include <QSet>
#include <QStyledItemDelegate>
#include <QStyleOptionViewItem>
#include <QTextBlock>
#include <QTextCharFormat>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextEdit>
#include <QTimer>
#include <QVector>
#include <QVBoxLayout>

#include <algorithm>
#include <functional>
#include <utility>

namespace
{
// Scrollback cap and batched-output tuning.  Raw solver output is queued and
// rendered in batches: one cursor operation, one trim and one scrollbar update
// per batch instead of per line.  The 16 ms coalescing window keeps the
// console visually live (~60 fps) while collapsing bursts of tiny chunks.
constexpr int kMaxLogBlocks = 7000;
constexpr int kTrimToBlocks = kMaxLogBlocks - 1500;
constexpr int kOutputFlushMs = 16;
constexpr int kMaxLinesPerFlush = 1000;

// Drop the oldest paragraphs so the log keeps at most kTrimToBlocks blocks.
// Selection is computed by block number, not by visual lines: with line
// wrapping a "Down N lines" selection would remove far fewer blocks than
// intended and the scrollback would keep growing.
void trimLogDocument(QTextDocument *doc)
{
    if (!doc || doc->blockCount() <= kMaxLogBlocks)
        return;
    const int removeBlocks = doc->blockCount() - kTrimToBlocks;
    const QTextBlock firstKept = doc->findBlockByNumber(removeBlocks);
    if (!firstKept.isValid())
        return;
    QTextCursor trim(doc);
    trim.setPosition(firstKept.position());
    trim.movePosition(QTextCursor::Start, QTextCursor::KeepAnchor);
    trim.removeSelectedText();
}

class ConsoleLineEdit : public QLineEdit
{
public:
    explicit ConsoleLineEdit(QWidget *parent = nullptr) : QLineEdit(parent) {}

    std::function<void(const QString&)> submitted;

protected:
    void keyPressEvent(QKeyEvent *e) override
    {
        if (e->key() == Qt::Key_Return || e->key() == Qt::Key_Enter) {
            const QString text = this->text().trimmed();
            if (!text.isEmpty() && submitted) {
                if (m_history.isEmpty() || m_history.last() != text) m_history.append(text);
                m_historyPos = m_history.size();
                clear();
                submitted(text);
            }
            e->accept();
            return;
        }
        if (e->key() == Qt::Key_Up) {
            if (!m_history.isEmpty() && m_historyPos > 0) {
                --m_historyPos;
                setText(m_history.at(m_historyPos));
                end(false);
            }
            e->accept();
            return;
        }
        if (e->key() == Qt::Key_Down) {
            if (m_historyPos < m_history.size() - 1) {
                ++m_historyPos;
                setText(m_history.at(m_historyPos));
            } else {
                m_historyPos = m_history.size();
                clear();
            }
            e->accept();
            return;
        }
        QLineEdit::keyPressEvent(e);
    }

private:
    QStringList m_history;
    int m_historyPos = 0;
};

QString optionSummary(const QString &option)
{
    static const QHash<QString, QString> descriptions = {
        { QStringLiteral("-case"), QStringLiteral("Case directory to operate on") },
        { QStringLiteral("-parallel"), QStringLiteral("Run in parallel on decomposed data") },
        { QStringLiteral("-latestTime"), QStringLiteral("Use the latest time directory") },
        { QStringLiteral("-time"), QStringLiteral("Select a specific time directory") },
        { QStringLiteral("-overwrite"), QStringLiteral("Overwrite existing output") },
        { QStringLiteral("-noZero"), QStringLiteral("Skip the constant/0 directories") },
        { QStringLiteral("-region"), QStringLiteral("Select a mesh region") },
        { QStringLiteral("-func"), QStringLiteral("Run a function object") },
        { QStringLiteral("-fields"), QStringLiteral("Fields to process") },
        { QStringLiteral("-noFunctionObjects"), QStringLiteral("Skip function objects") },
        { QStringLiteral("-newTimes"), QStringLiteral("Process new times only") },
        { QStringLiteral("-force"), QStringLiteral("Force the operation") },
        { QStringLiteral("-dict"), QStringLiteral("Alternative dictionary file") },
        { QStringLiteral("-help"), QStringLiteral("Show usage and exit") },
        { QStringLiteral("-version"), QStringLiteral("Show version and exit") },
        { QStringLiteral("-allGeometry"), QStringLiteral("Check every geometry aspect") },
        { QStringLiteral("-allTopology"), QStringLiteral("Check every topology aspect") },
        { QStringLiteral("-writeSets"), QStringLiteral("Write sets for problem cells") },
        { QStringLiteral("-writeAllFields"), QStringLiteral("Write all fields to disk") },
        { QStringLiteral("-entry"), QStringLiteral("Dictionary entry to query") },
        { QStringLiteral("-value"), QStringLiteral("New value for the entry") },
        { QStringLiteral("-set"), QStringLiteral("Set the entry value") },
        { QStringLiteral("-add"), QStringLiteral("Add a dictionary entry") },
        { QStringLiteral("-remove"), QStringLiteral("Remove a dictionary entry") },
        { QStringLiteral("-expand"), QStringLiteral("Expand included dictionaries") },
        { QStringLiteral("-keywords"), QStringLiteral("List matching keywords") },
        { QStringLiteral("-np"), QStringLiteral("Number of MPI processes") },
        { QStringLiteral("-n"), QStringLiteral("Number of MPI processes / lines") },
        { QStringLiteral("-hostfile"), QStringLiteral("MPI host file") },
        { QStringLiteral("-host"), QStringLiteral("MPI host list") },
        { QStringLiteral("-wd"), QStringLiteral("Working directory") },
        { QStringLiteral("-l"), QStringLiteral("Long listing format") },
        { QStringLiteral("-a"), QStringLiteral("Show all entries") },
        { QStringLiteral("-h"), QStringLiteral("Human readable sizes") },
        { QStringLiteral("-R"), QStringLiteral("Recurse into directories") },
        { QStringLiteral("-r"), QStringLiteral("Recurse / recursive copy") },
        { QStringLiteral("-f"), QStringLiteral("Force / follow") },
        { QStringLiteral("-i"), QStringLiteral("Case-insensitive match") },
    };
    return descriptions.value(option, QStringLiteral("Option"));
}

// Draws a compact two-column completion row: coloured kind dot, monospaced
// token and a dim right-hand explanation.
class CompletionDelegate : public QStyledItemDelegate
{
public:
    using QStyledItemDelegate::QStyledItemDelegate;

    QSize sizeHint(const QStyleOptionViewItem &, const QModelIndex &) const override
    {
        return QSize(360, 28);
    }

    void paint(QPainter *painter, const QStyleOptionViewItem &option,
               const QModelIndex &index) const override
    {
        painter->save();
        painter->setRenderHint(QPainter::Antialiasing, true);
        const QRectF r = QRectF(option.rect).adjusted(0.0, 1.0, 0.0, -1.0);
        const bool selected = option.state & QStyle::State_Selected;
        const bool hover = option.state & QStyle::State_MouseOver;
        if (selected) {
            painter->setPen(Qt::NoPen);
            painter->setBrush(QColor(0x1D, 0x4B, 0x7E));
            painter->drawRoundedRect(r, 5.0, 5.0);
        } else if (hover) {
            painter->setPen(Qt::NoPen);
            painter->setBrush(QColor(0x16, 0x30, 0x50));
            painter->drawRoundedRect(r, 5.0, 5.0);
        }

        const QString kind = index.data(Qt::UserRole + 2).toString();
        QColor dot("#6DB6FF");
        if (kind == QLatin1String("option"))
            dot = QColor("#F2C46B");
        else if (kind == QLatin1String("dir"))
            dot = QColor("#67D4EA");
        else if (kind == QLatin1String("file"))
            dot = QColor("#94AECB");
        else if (kind == QLatin1String("shell"))
            dot = QColor("#8FD6B4");
        painter->setPen(Qt::NoPen);
        painter->setBrush(dot);
        painter->drawEllipse(QPointF(r.left() + 12.5, r.center().y()), 2.6, 2.6);

        const QFont nameFont = WbTheme::monoFont(12, QFont::DemiBold);
        const QFontMetricsF nameFm(nameFont);
        const QString name = index.data(Qt::DisplayRole).toString();
        const double nameW = nameFm.horizontalAdvance(name);
        painter->setFont(nameFont);
        painter->setPen(selected ? QColor("#FFFFFF") : QColor("#E3EEFB"));
        painter->drawText(QRectF(r.left() + 23.0, r.top(), nameW + 2.0, r.height()),
                          Qt::AlignLeft | Qt::AlignVCenter, name);

        const QFont descFont = WbTheme::uiFont(11);
        const QFontMetricsF descFm(descFont);
        const double descLeft = r.left() + 23.0 + nameW + 18.0;
        const double descWidth = r.right() - descLeft - 8.0;
        const QString desc = index.data(Qt::UserRole + 1).toString();
        if (descWidth > 24.0 && !desc.isEmpty()) {
            painter->setFont(descFont);
            painter->setPen(selected ? QColor("#CFE1F7") : QColor("#7F97B6"));
            painter->drawText(QRectF(descLeft, r.top(), descWidth, r.height()),
                              Qt::AlignLeft | Qt::AlignVCenter,
                              descFm.elidedText(desc, Qt::ElideRight, descWidth));
        }
        painter->restore();
    }
};
}

WbConsole::WbConsole(QWidget *parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("WbConsoleRoot"));
    setMinimumHeight(160);
    setFocusPolicy(Qt::ClickFocus);

    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    // Header
    auto *header = new QWidget(this);
    header->setObjectName(QStringLiteral("WbConsoleHeader"));
    header->setFixedHeight(36);
    auto *hl = new QHBoxLayout(header);
    hl->setContentsMargins(12, 0, 8, 0);
    hl->setSpacing(8);

    auto *tab = new QLabel(QStringLiteral("OUTPUT"), header);
    tab->setObjectName(QStringLiteral("WbConsoleTab"));
    hl->addWidget(tab);
    auto *consoleTag = new QLabel(QStringLiteral("CONSOLE"), header);
    consoleTag->setObjectName(QStringLiteral("WbConsoleStatus"));
    consoleTag->setStyleSheet(QStringLiteral("color:#A7B2C1; font-size:10px; font-weight:700;"));
    hl->addWidget(consoleTag);
    hl->addSpacing(8);

    m_statusDot = new QLabel(QStringLiteral("●"), header);
    m_statusDot->setStyleSheet(QStringLiteral("color:#8B9AAF; font-size:12px;"));
    hl->addWidget(m_statusDot);
    m_statusLabel = new QLabel(QStringLiteral("Idle"), header);
    m_statusLabel->setObjectName(QStringLiteral("WbConsoleStatus"));
    hl->addWidget(m_statusLabel);
    hl->addStretch(1);

    m_progress = new QProgressBar(header);
    m_progress->setObjectName(QStringLiteral("WbConsoleProgress"));
    m_progress->setTextVisible(false);
    m_progress->setFixedWidth(150);
    m_progress->setRange(0, 1000);
    m_progress->setValue(0);
    m_progress->setVisible(false);
    hl->addWidget(m_progress);

    auto makeIconBtn = [&](const QString &icon, const QString &tip, QColor color) {
        auto *b = new QPushButton(header);
        b->setObjectName(QStringLiteral("WbConsoleIconButton"));
        b->setIcon(WbTheme::icon(icon, color, 15));
        b->setIconSize(QSize(15, 15));
        b->setFixedSize(27, 27);
        b->setCursor(Qt::PointingHandCursor);
        b->setFocusPolicy(Qt::NoFocus);
        b->setToolTip(tip);
        return b;
    };
    m_stopBtn = makeIconBtn(QStringLiteral("stop"), QStringLiteral("Stop the running command"), WbTheme::Red);
    m_stopBtn->setEnabled(false);
    m_saveBtn = makeIconBtn(QStringLiteral("download"), QStringLiteral("Save output log…"), QColor(0x4B, 0x64, 0x82));
    m_clearBtn = makeIconBtn(QStringLiteral("trash"), QStringLiteral("Clear output"), QColor(0x4B, 0x64, 0x82));
    m_hideBtn = makeIconBtn(QStringLiteral("chevron-down"), QStringLiteral("Hide output panel (Ctrl+`)"), QColor(0x4B, 0x64, 0x82));
    hl->addWidget(m_stopBtn);
    hl->addWidget(m_saveBtn);
    hl->addWidget(m_clearBtn);
    hl->addWidget(m_hideBtn);
    root->addWidget(header);

    // Log surface
    m_log = new QTextEdit(this);
    m_log->setObjectName(QStringLiteral("WbConsoleLog"));
    m_log->setReadOnly(true);
    m_log->setUndoRedoEnabled(false); // read-only log: undo history is pure overhead
    m_log->setFrameShape(QFrame::NoFrame);
    m_log->setLineWrapMode(QTextEdit::WidgetWidth);
    m_log->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_log->setFont(WbTheme::monoFont(12));
    m_log->setToolTip(QStringLiteral("Click anywhere in the console to type. Shift+drag selects log text."));
    m_log->viewport()->installEventFilter(this);
    m_log->document()->setDocumentMargin(2);
    root->addWidget(m_log, 1);

    // Input bar
    auto *inputBar = new QFrame(this);
    inputBar->setObjectName(QStringLiteral("WbConsoleInputBar"));
    auto *il = new QHBoxLayout(inputBar);
    il->setContentsMargins(12, 5, 8, 6);
    il->setSpacing(6);
    auto *prompt = new QLabel(QStringLiteral("›"), inputBar);
    prompt->setObjectName(QStringLiteral("WbConsolePrompt"));
    il->addWidget(prompt);
    auto *edit = new ConsoleLineEdit(inputBar);
    edit->setObjectName(QStringLiteral("WbConsoleInput"));
    edit->setPlaceholderText(QStringLiteral("Type an OpenFOAM command and press Enter — Tab completes commands, options and paths"));
    edit->setFont(WbTheme::monoFont(12));
    edit->setToolTip(QStringLiteral("Tab completes commands, -options, files and folders. Up/Down recalls history. Enter runs the command."));
    edit->submitted = [this](const QString &cmd) { emit commandSubmitted(cmd); };
    m_input = edit;
    m_input->installEventFilter(this);
    setFocusProxy(m_input);
    il->addWidget(edit, 1);
    m_runBtn = new QPushButton(QStringLiteral("Run"), inputBar);
    m_runBtn->setObjectName(QStringLiteral("WbConsoleRun"));
    m_runBtn->setCursor(Qt::PointingHandCursor);
    m_runBtn->setFocusPolicy(Qt::NoFocus);
    m_runBtn->setToolTip(QStringLiteral("Run the command in the current case"));
    il->addWidget(m_runBtn);
    root->addWidget(inputBar);

    // Tab-completion popup.  It is reparented to the top-level window on
    // first use so it can extend above the (short) console panel without
    // being clipped, while keyboard focus stays in the command line.  Being a
    // child of the workbench window keeps it inside the app (no stray taskbar
    // entry) and lets it repaint with the window.
    m_completionPopup = new QListWidget(this);
    m_completionPopup->setObjectName(QStringLiteral("WbConsoleCompletions"));
    m_completionPopup->setAccessibleName(QStringLiteral("Command completion suggestions"));
    m_completionPopup->setAttribute(Qt::WA_ShowWithoutActivating, true);
    m_completionPopup->setFocusPolicy(Qt::NoFocus);
    m_completionPopup->setMouseTracking(true);
    m_completionPopup->setUniformItemSizes(true);
    m_completionPopup->setSelectionMode(QAbstractItemView::SingleSelection);
    m_completionPopup->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_completionPopup->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    m_completionPopup->setItemDelegate(new CompletionDelegate(m_completionPopup));
    m_completionPopup->viewport()->setAutoFillBackground(false);
    m_completionPopup->setStyleSheet(QStringLiteral(R"QSS(
        QListWidget#WbConsoleCompletions {
            background-color: #0F1E33;
            border: 1px solid #2B4567;
            border-radius: 8px;
            outline: 0;
            padding: 4px;
            color: #E3EEFB;
        }
        QListWidget#WbConsoleCompletions QScrollBar:vertical {
            background: transparent; width: 8px; margin: 2px;
        }
        QListWidget#WbConsoleCompletions QScrollBar::handle:vertical {
            background: #2E4A6B; border-radius: 3px; min-height: 24px;
        }
        QListWidget#WbConsoleCompletions QScrollBar::add-line:vertical,
        QListWidget#WbConsoleCompletions QScrollBar::sub-line:vertical { height: 0; }
        QListWidget#WbConsoleCompletions QScrollBar::add-page:vertical,
        QListWidget#WbConsoleCompletions QScrollBar::sub-page:vertical { background: transparent; }
    )QSS"));
    m_completionPopup->hide();
    connect(m_completionPopup, &QListWidget::itemClicked, this, [this](QListWidgetItem *item) {
        if (!item || !m_completionPopup)
            return;
        const int row = m_completionPopup->row(item);
        if (row >= 0 && row < m_completions.size()) {
            previewCompletion(row);
            hideCompletionPopup();
            m_input->setFocus(Qt::OtherFocusReason);
        }
    });
    connect(m_input, &QLineEdit::textEdited, this, [this]() {
        if (m_completionPopup && m_completionPopup->isVisible())
            hideCompletionPopup();
    });

    m_timer = new QTimer(this);
    m_timer->setInterval(500);
    connect(m_timer, &QTimer::timeout, this, &WbConsole::tick);
    m_flushTimer = new QTimer(this);
    m_flushTimer->setSingleShot(true);
    m_flushTimer->setInterval(kOutputFlushMs);
    connect(m_flushTimer, &QTimer::timeout, this, [this]() { flushPendingLines(false); });
    connect(m_stopBtn, &QPushButton::clicked, this, &WbConsole::stopRequested);
    connect(m_saveBtn, &QPushButton::clicked, this, &WbConsole::saveLogRequested);
    connect(m_hideBtn, &QPushButton::clicked, this, &WbConsole::hideRequested);
    connect(m_clearBtn, &QPushButton::clicked, this, [this]() { clearLog(); });
    // Toolbar buttons should never pull keyboard focus away from the prompt;
    // clicking one returns the cursor to the command line ready for typing.
    auto refocusAfterClick = [this](QPushButton *button) {
        connect(button, &QPushButton::clicked, this, [this]() {
            QTimer::singleShot(0, this, [this]() {
                if (m_input && m_input->isEnabled())
                    focusCommandInput();
            });
        });
    };
    refocusAfterClick(m_stopBtn);
    refocusAfterClick(m_saveBtn);
    refocusAfterClick(m_clearBtn);
    connect(m_runBtn, &QPushButton::clicked, this, [this]() {
        hideCompletionPopup();
        const QString text = m_input->text().trimmed();
        if (!text.isEmpty()) {
            // Reuse the same submit path as Enter, including history.
            auto *ce = static_cast<ConsoleLineEdit*>(m_input);
            QKeyEvent ev(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier);
            QApplication::sendEvent(ce, &ev);
        }
    });
    setSessionState(QStringLiteral("Idle"), WbLogLevel::Dim);
}

QColor WbConsole::colorFor(WbLogLevel level)
{
    switch (level) {
    case WbLogLevel::Command: return QColor(0x76, 0xBC, 0xFF);
    case WbLogLevel::Success: return QColor(0x6A, 0xDB, 0xA8);
    case WbLogLevel::Warning: return QColor(0xF2, 0xC4, 0x6B);
    case WbLogLevel::Error:   return QColor(0xFF, 0x92, 0x88);
    case WbLogLevel::Dim:     return QColor(0x7F, 0x93, 0xAC);
    case WbLogLevel::Info:
    default:                  return QColor(0xD6, 0xE0, 0xEC);
    }
}

void WbConsole::appendFragment(const QString &text, WbLogLevel level)
{
    if (text.isEmpty()) return;
    QScrollBar *sb = m_log->verticalScrollBar();
    const bool follow = sb->value() >= sb->maximum() - 4;
    QTextCursor c(m_log->document());
    c.movePosition(QTextCursor::End);
    if (m_log->document()->characterCount() > 2 && !m_log->document()->isEmpty()) {
        const QChar last = m_log->document()->characterAt(m_log->document()->characterCount() - 2);
        if (last != QLatin1Char('\n')) c.insertText(QStringLiteral("\n"));
    }
    QTextCharFormat fmt;
    fmt.setForeground(colorFor(level));
    fmt.setFont(WbTheme::monoFont(12));
    c.insertText(text, fmt);

    // Keep the console responsive during long solver logs.
    QTextDocument *doc = m_log->document();
    trimLogDocument(doc);
    if (follow) sb->setValue(sb->maximum());
}

void WbConsole::appendLog(WbLogLevel level, const QString &text, bool timestamp)
{
    if (text.isEmpty()) return;
    // Keep ordering deterministic: render raw output that arrived before this
    // log line first, then insert the log line synchronously as before.
    flushPendingLines(true);
    const QStringList lines = text.split(QLatin1Char('\n'));
    for (const QString &line : lines) {
        QString prefix;
        if (timestamp) prefix = QDateTime::currentDateTime().toString(QStringLiteral("HH:mm:ss "));
        if (prefix.isEmpty()) {
            appendFragment(line, level);
        } else {
            // Timestamp in a dimmer tone, message in the requested colour.
            QScrollBar *sb = m_log->verticalScrollBar();
            const bool follow = sb->value() >= sb->maximum() - 4;
            QTextCursor c(m_log->document());
            c.movePosition(QTextCursor::End);
            if (!m_log->document()->isEmpty()
                && m_log->document()->characterAt(m_log->document()->characterCount() - 2) != QLatin1Char('\n'))
                c.insertText(QStringLiteral("\n"));
            QTextCharFormat tf;
            tf.setForeground(QColor(0x59, 0x6F, 0x8B));
            tf.setFont(WbTheme::monoFont(11));
            c.insertText(prefix, tf);
            QTextCharFormat mf;
            mf.setForeground(colorFor(level));
            mf.setFont(WbTheme::monoFont(12));
            c.insertText(line, mf);
            if (follow) sb->setValue(sb->maximum());
            continue;
        }
    }
}

void WbConsole::appendCommandLine(const QString &command)
{
    flushPendingLines(true);
    appendFragment(QStringLiteral("› ") + command, WbLogLevel::Command);
}

void WbConsole::appendSeparator(const QString &title)
{
    flushPendingLines(true);
    appendFragment(QStringLiteral("────  ") + title + QStringLiteral("  ────"), WbLogLevel::Dim);
}

void WbConsole::appendRaw(const QString &chunk)
{
    if (chunk.isEmpty())
        return;

    // Normalise line endings on the incoming chunk only.  A trailing '\r' is
    // held back so a CRLF split across two reads still yields one line break.
    QString clean = chunk;
    if (m_rawCrPending) {
        clean.prepend(QLatin1Char('\r'));
        m_rawCrPending = false;
    }
    if (clean.endsWith(QLatin1Char('\r'))) {
        clean.chop(1);
        m_rawCrPending = true;
    }
    if (clean.contains(QLatin1Char('\r'))) {
        clean.replace(QStringLiteral("\r\n"), QStringLiteral("\n"));
        clean.replace(QLatin1Char('\r'), QLatin1Char('\n'));
    }

    m_rawBuffer += clean;
    // Split the newly arrived text in a single pass.  The previous code called
    // remove(0, n) once per line, which is O(n^2) for large chunks.
    int start = 0;
    int nl = -1;
    while ((nl = m_rawBuffer.indexOf(QLatin1Char('\n'), start)) >= 0) {
        const QString line = m_rawBuffer.mid(start, nl - start);
        if (!line.isEmpty())
            m_pendingLines.append(line);
        start = nl + 1;
    }
    if (start > 0)
        m_rawBuffer.remove(0, start);

    if (!m_pendingLines.isEmpty() && !m_flushTimer->isActive())
        m_flushTimer->start();
}

void WbConsole::flushRaw()
{
    // A pending CR at the very end terminates the last line.
    if (m_rawCrPending) {
        m_rawBuffer += QLatin1Char('\n');
        m_rawCrPending = false;
    }
    int nl = -1;
    while ((nl = m_rawBuffer.indexOf(QLatin1Char('\n'))) >= 0) {
        const QString line = m_rawBuffer.left(nl);
        m_rawBuffer.remove(0, nl + 1);
        if (!line.isEmpty())
            m_pendingLines.append(line);
    }
    if (!m_rawBuffer.isEmpty()) {
        m_pendingLines.append(m_rawBuffer);
        m_rawBuffer.clear();
    }
    flushPendingLines(true);
}

void WbConsole::flushPendingLines(bool drainAll)
{
    m_flushTimer->stop();
    if (m_pendingLines.isEmpty())
        return;

    const int count = drainAll ? m_pendingLines.size()
                               : qMin(m_pendingLines.size(), kMaxLinesPerFlush);
    insertRawLines(count);
    m_pendingLines.erase(m_pendingLines.begin(), m_pendingLines.begin() + count);

    if (!m_pendingLines.isEmpty()) {
        // A large burst is rendered over consecutive frames so the event loop
        // can repaint and stay responsive while output keeps arriving.
        m_flushTimer->start(drainAll ? 0 : kOutputFlushMs);
    }
}

void WbConsole::insertRawLines(int count)
{
    if (count <= 0 || m_pendingLines.isEmpty())
        return;

    QTextDocument *doc = m_log->document();
    QScrollBar *sb = m_log->verticalScrollBar();
    const bool follow = sb->value() >= sb->maximum() - 4;
    QTextCursor c(doc);
    c.movePosition(QTextCursor::End);
    if (doc->characterCount() > 1 && !doc->isEmpty()) {
        const QChar last = doc->characterAt(doc->characterCount() - 2);
        if (last != QLatin1Char('\n'))
            c.insertText(QStringLiteral("\n"));
    }

    // Classify once per line, then insert each run of same-coloured lines in
    // one cursor operation.  This replaces one cursor + one scrollbar update
    // per line with one per run.
    QVector<WbLogLevel> levels;
    levels.reserve(count);
    for (int i = 0; i < count; ++i)
        levels.append(classifyLine(m_pendingLines.at(i)));

    int i = 0;
    while (i < count) {
        const WbLogLevel level = levels.at(i);
        int j = i + 1;
        while (j < count && levels.at(j) == level)
            ++j;
        QString run;
        for (int k = i; k < j; ++k) {
            if (k > i)
                run += QLatin1Char('\n');
            run += m_pendingLines.at(k);
        }
        QTextCharFormat fmt;
        fmt.setForeground(colorFor(level));
        fmt.setFont(WbTheme::monoFont(12));
        c.insertText(run, fmt);
        i = j;
        if (i < count)
            c.insertText(QStringLiteral("\n"));
    }

    // Trim the oldest blocks once per batch, keeping the same scrollback cap.
    trimLogDocument(doc);
    if (follow)
        sb->setValue(sb->maximum());
}

WbLogLevel WbConsole::classifyLine(const QString &line)
{
    const QString trimmed = line.trimmed();
    if (trimmed.contains(QStringLiteral("OFWB_ERROR")) || trimmed.contains(QStringLiteral("FOAM FATAL"))
        || trimmed.contains(QStringLiteral("FATAL ERROR"))
        || trimmed.contains(QStringLiteral("Error:"), Qt::CaseInsensitive)
        || trimmed.contains(QStringLiteral("command not found"))
        || trimmed.contains(QStringLiteral("No such file or directory")))
        return WbLogLevel::Error;
    if (trimmed.startsWith(QStringLiteral("Time = ")))
        return WbLogLevel::Command;
    if (trimmed.startsWith(QStringLiteral("WARNING")) || trimmed.startsWith(QStringLiteral("Warning")))
        return WbLogLevel::Warning;
    if (trimmed.contains(QStringLiteral("Mesh OK")) || trimmed.startsWith(QStringLiteral("End"))
        || trimmed.startsWith(QStringLiteral("ExecutionTime")) || trimmed.startsWith(QStringLiteral("done")))
        return WbLogLevel::Success;
    if (trimmed.startsWith(QStringLiteral("OpenFOAM")) || trimmed.startsWith(QStringLiteral("Build"))
        || trimmed.startsWith(QStringLiteral("Exec")))
        return WbLogLevel::Dim;
    return WbLogLevel::Info;
}

void WbConsole::setRunning(bool running, const QString &label)
{
    if (m_running && !running) flushRaw();
    m_running = running;
    m_stopBtn->setEnabled(running);
    if (running) {
        m_runLabel = label;
        m_elapsed.start();
        m_timer->start();
        m_statusDot->setStyleSheet(QStringLiteral("color:#4AA3FF; font-size:12px;"));
        tick();
    } else {
        m_timer->stop();
    }
}

void WbConsole::setRunningLabel(const QString &label)
{
    m_runLabel = label;
    if (m_running) tick();
}

void WbConsole::tick()
{
    if (!m_running) return;
    const qint64 secs = m_elapsed.elapsed() / 1000;
    const QString elapsed = QStringLiteral("%1:%2").arg(secs / 60, 2, 10, QLatin1Char('0'))
                                .arg(secs % 60, 2, 10, QLatin1Char('0'));
    m_statusLabel->setText(QStringLiteral("Running  ·  %1  ·  %2").arg(m_runLabel.isEmpty() ? QStringLiteral("command") : m_runLabel, elapsed));
}

void WbConsole::setSessionState(const QString &text, WbLogLevel level)
{
    QColor c = colorFor(level);
    m_statusDot->setStyleSheet(QStringLiteral("color:%1; font-size:12px;").arg(c.name()));
    m_statusLabel->setText(text);
}

void WbConsole::setProgress(int permille)
{
    if (permille < 0) {
        if (m_progress->minimum() != 0 || m_progress->maximum() != 0)
            m_progress->setRange(0, 0);
        if (m_progress->isHidden())
            m_progress->setVisible(true);
        return;
    }
    // Called for every "Time = ..." line while a solver runs; skip redundant
    // style/layout work when the bar is already in the requested state.
    if (m_progress->maximum() != 1000)
        m_progress->setRange(0, 1000);
    const int value = qBound(0, permille, 1000);
    if (m_progress->value() != value)
        m_progress->setValue(value);
    if (m_progress->isHidden())
        m_progress->setVisible(true);
}

void WbConsole::resetProgress()
{
    m_progress->setRange(0, 1000);
    m_progress->setValue(0);
    m_progress->setVisible(false);
}

void WbConsole::clearLog()
{
    m_flushTimer->stop();
    m_pendingLines.clear();
    m_rawBuffer.clear();
    m_rawCrPending = false;
    m_log->clear();
    resetProgress();
}

void WbConsole::setInputEnabled(bool enabled)
{
    if (!enabled)
        hideCompletionPopup();
    m_input->setEnabled(enabled);
    m_runBtn->setEnabled(enabled);
}

void WbConsole::setInputPlaceholder(const QString &text)
{
    m_input->setPlaceholderText(text);
}

void WbConsole::focusCommandInput()
{
    m_input->setFocus(Qt::OtherFocusReason);
}

void WbConsole::setCommandContext(const QString &caseName)
{
    m_caseName = caseName;
    setInputPlaceholder(caseName.isEmpty()
        ? QStringLiteral("Open a case to run OpenFOAM commands…")
        : QStringLiteral("Run a command in %1 — press Tab to complete commands, options and paths").arg(caseName));
}

void WbConsole::setCaseDirectory(const QString &directory)
{
    m_caseDir = directory;
    hideCompletionPopup();
}

void WbConsole::setCommandText(const QString &text)
{
    hideCompletionPopup();
    m_input->setText(text);
    m_input->setCursorPosition(text.size());
}

void WbConsole::hideEvent(QHideEvent *event)
{
    hideCompletionPopup();
    QWidget::hideEvent(event);
}

void WbConsole::mousePressEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton && m_input && m_input->isEnabled()) {
        focusCommandInput();
        event->accept();
        return;
    }
    QWidget::mousePressEvent(event);
}

void WbConsole::mouseDoubleClickEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton && m_input && m_input->isEnabled()) {
        focusCommandInput();
        event->accept();
        return;
    }
    QWidget::mouseDoubleClickEvent(event);
}

// ═══════════════════════════════════════════════════════════════════════════
// Command-line Tab completion
// ═══════════════════════════════════════════════════════════════════════════

bool WbConsole::eventFilter(QObject *watched, QEvent *event)
{
    // Terminal-style click-to-type: a left click on the log focuses the
    // command line instead of selecting output.  Shift+drag is left alone so
    // log text can still be selected and copied.  While a command is running
    // the input is disabled, so the log keeps its usual selection behaviour.
    if (m_log && watched == m_log->viewport()) {
        if (event->type() == QEvent::MouseButtonPress || event->type() == QEvent::MouseButtonDblClick) {
            auto *me = static_cast<QMouseEvent *>(event);
            if (me->button() == Qt::LeftButton && !(me->modifiers() & Qt::ShiftModifier)
                && m_input && m_input->isEnabled()) {
                focusCommandInput();
                event->accept();
                return true;
            }
        }
    }
    if (watched == m_input) {
        if (event->type() == QEvent::KeyPress) {
            auto *e = static_cast<QKeyEvent *>(event);
            const bool popupVisible = m_completionPopup && m_completionPopup->isVisible();
            if (popupVisible) {
                switch (e->key()) {
                case Qt::Key_Tab:
                    cycleCompletion((e->modifiers() & Qt::ShiftModifier) ? -1 : 1);
                    return true;
                case Qt::Key_Backtab:
                    cycleCompletion(-1);
                    return true;
                case Qt::Key_Down:
                    cycleCompletion(1);
                    return true;
                case Qt::Key_Up:
                    cycleCompletion(-1);
                    return true;
                case Qt::Key_Escape:
                    hideCompletionPopup();
                    return true;
                case Qt::Key_Return:
                case Qt::Key_Enter: {
                    // Commit the current text and run it.
                    hideCompletionPopup();
                    QKeyEvent ret(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier);
                    QApplication::sendEvent(m_input, &ret);
                    return true;
                }
                case Qt::Key_Backspace:
                case Qt::Key_Delete:
                    hideCompletionPopup();
                    return false;
                default:
                    if (!e->text().isEmpty() && e->text().at(0).isPrint())
                        hideCompletionPopup();
                    return false;
                }
            }
            if (e->key() == Qt::Key_Tab) {
                requestCompletion();
                return true;
            }
        } else if (event->type() == QEvent::FocusOut) {
            QTimer::singleShot(0, this, [this]() {
                if (m_completionPopup && m_completionPopup->isVisible()
                    && !m_input->hasFocus() && !m_completionPopup->underMouse()) {
                    hideCompletionPopup();
                }
            });
        }
    }
    return QWidget::eventFilter(watched, event);
}

QList<WbConsole::CompletionItem> WbConsole::collectCompletions(int *tokenStart, QString *tokenOut) const
{
    QList<CompletionItem> out;
    const QString text = m_input->text();
    const int pos = m_input->cursorPosition();
    int start = pos;
    while (start > 0) {
        const QChar ch = text.at(start - 1);
        if (ch.isSpace() || ch == QLatin1Char(';') || ch == QLatin1Char('|') || ch == QLatin1Char('&')
            || ch == QLatin1Char('(') || ch == QLatin1Char(')') || ch == QLatin1Char('<')
            || ch == QLatin1Char('>')) {
            break;
        }
        --start;
    }
    *tokenStart = start;
    const QString token = text.mid(start, pos - start);
    *tokenOut = token;

    if (token.startsWith(QLatin1Char('$')) || token.startsWith(QLatin1Char('~'))
        || token.startsWith(QLatin1Char('"'))) {
        return out;
    }

    const QString before = text.left(start);
    int segStart = 0;
    for (int i = before.size() - 1; i >= 0; --i) {
        const QChar ch = before.at(i);
        if (ch == QLatin1Char(';') || ch == QLatin1Char('|') || ch == QLatin1Char('&')
            || ch == QLatin1Char('(') || ch == QLatin1Char(')')) {
            segStart = i + 1;
            break;
        }
    }
    const QStringList words = before.mid(segStart).trimmed().split(
        QRegularExpression(QStringLiteral("\\s+")), Qt::SkipEmptyParts);

    // Skip leading environment assignments: FOO=1 mpirun ...
    int cmdIdx = 0;
    while (cmdIdx < words.size() && words.at(cmdIdx).contains(QLatin1Char('='))
           && !words.at(cmdIdx).startsWith(QLatin1Char('-'))) {
        ++cmdIdx;
    }
    const bool commandPosition = cmdIdx >= words.size();
    const QString cmd = commandPosition ? QString() : words.at(cmdIdx);
    const QString prev = (words.size() > cmdIdx + 1) ? words.last() : QString();
    const bool tokenIsOption = token.startsWith(QLatin1Char('-'));

    auto isWrapper = [](const QString &c) {
        return c == QLatin1String("mpirun") || c == QLatin1String("mpiexec")
               || c == QLatin1String("foamJob") || c == QLatin1String("runApplication")
               || c == QLatin1String("runParallel");
    };
    auto valueKind = [](const QString &p) {
        // 0 = not a value option, 1 = file, 2 = directory
        if (p == QLatin1String("-case") || p == QLatin1String("-wd"))
            return 2;
        if (p == QLatin1String("-dict") || p == QLatin1String("-time")
            || p == QLatin1String("-hostfile") || p == QLatin1String("-machinefile")) {
            return 1;
        }
        return 0;
    };
    auto valueWithoutCompletion = [](const QString &p) {
        static const QSet<QString> names = {
            QStringLiteral("-entry"), QStringLiteral("-value"), QStringLiteral("-set"),
            QStringLiteral("-add"), QStringLiteral("-remove"), QStringLiteral("-expand"),
            QStringLiteral("-keywords"), QStringLiteral("-func"), QStringLiteral("-fields"),
            QStringLiteral("-region"), QStringLiteral("-mapMethod"), QStringLiteral("-sourceTime"),
            QStringLiteral("-targetTime"), QStringLiteral("-np"), QStringLiteral("-n"),
            QStringLiteral("-host"), QStringLiteral("-x")
        };
        return names.contains(p);
    };

    auto appendCommands = [&](bool includeShell) {
        QList<CompletionItem> tmp;
        for (const WbCommandRef &entry : WbCommandReference::commands()) {
            if (!includeShell && entry.category == QLatin1String("Shell"))
                continue;
            if (!entry.name.startsWith(token))
                continue;
            tmp.append(CompletionItem{ entry.name, entry.name + QLatin1Char(' '), entry.summary,
                                       entry.category == QLatin1String("Shell")
                                           ? QStringLiteral("shell") : QStringLiteral("command") });
        }
        if (tmp.isEmpty() && !token.isEmpty()) {
            for (const WbCommandRef &entry : WbCommandReference::commands()) {
                if (!includeShell && entry.category == QLatin1String("Shell"))
                    continue;
                if (!entry.name.startsWith(token, Qt::CaseInsensitive))
                    continue;
                tmp.append(CompletionItem{ entry.name, entry.name + QLatin1Char(' '), entry.summary,
                                           entry.category == QLatin1String("Shell")
                                               ? QStringLiteral("shell") : QStringLiteral("command") });
            }
        }
        std::stable_sort(tmp.begin(), tmp.end(), [](const CompletionItem &a, const CompletionItem &b) {
            return a.value.compare(b.value, Qt::CaseInsensitive) < 0;
        });
        out += tmp;
    };

    auto appendOptions = [&]() {
        QList<CompletionItem> tmp;
        const QStringList options = WbCommandReference::optionsFor(cmd);
        for (const QString &option : options) {
            if (!option.startsWith(token))
                continue;
            tmp.append(CompletionItem{ option, option + QLatin1Char(' '), optionSummary(option),
                                       QStringLiteral("option") });
        }
        if (tmp.isEmpty() && !token.isEmpty()) {
            for (const QString &option : options) {
                if (!option.startsWith(token, Qt::CaseInsensitive))
                    continue;
                tmp.append(CompletionItem{ option, option + QLatin1Char(' '), optionSummary(option),
                                           QStringLiteral("option") });
            }
        }
        std::stable_sort(tmp.begin(), tmp.end(), [](const CompletionItem &a, const CompletionItem &b) {
            return a.value.compare(b.value, Qt::CaseInsensitive) < 0;
        });
        out += tmp;
    };

    // Complete entries from the case directory.  token may carry a relative
    // path ("0/U", "constant/", "../other/"); the unchanged prefix is kept.
    auto appendFiles = [&](bool dirsOnly) {
        if (m_caseDir.isEmpty())
            return;
        QString dirPart;
        QString prefix = token;
        const int slash = token.lastIndexOf(QLatin1Char('/'));
        if (slash >= 0) {
            dirPart = token.left(slash + 1);
            prefix = token.mid(slash + 1);
        }
        QString base;
        if (dirPart.startsWith(QLatin1Char('/')))
            base = dirPart;
        else
            base = QDir(m_caseDir).filePath(dirPart);
        QDir dir(base);
        if (!dir.exists())
            return;
        QDir::Filters filters = QDir::AllEntries | QDir::NoDotAndDotDot;
        const QFileInfoList infos = dir.entryInfoList(filters, QDir::DirsFirst | QDir::Name | QDir::IgnoreCase);

        auto gather = [&](bool insensitive) {
            QList<CompletionItem> tmp;
            for (const QFileInfo &info : infos) {
                const QString name = info.fileName();
                if (name.startsWith(QLatin1Char('.')) && !prefix.startsWith(QLatin1Char('.')))
                    continue;
                if (!info.isDir() && dirsOnly)
                    continue;
                const Qt::CaseSensitivity cs = insensitive ? Qt::CaseInsensitive : Qt::CaseSensitive;
                if (!name.startsWith(prefix, cs))
                    continue;
                const bool isDir = info.isDir();
                const QString value = dirPart + name + (isDir ? QStringLiteral("/") : QString());
                QString desc = QStringLiteral("file");
                if (isDir)
                    desc = QStringLiteral("directory");
                else if (info.isExecutable())
                    desc = QStringLiteral("executable");
                tmp.append(CompletionItem{ value, isDir ? value : value + QLatin1Char(' '), desc,
                                           isDir ? QStringLiteral("dir") : QStringLiteral("file") });
                if (tmp.size() >= 250)
                    break;
            }
            return tmp;
        };

        QList<CompletionItem> tmp = gather(false);
        if (tmp.isEmpty() && !prefix.isEmpty())
            tmp = gather(true);
        out += tmp;
    };

    // ── Command position ────────────────────────────────────────────────
    if (commandPosition) {
        if (tokenIsOption)
            return out;
        if (token.contains(QLatin1Char('/'))) {
            appendFiles(false);
            return out;
        }
        appendCommands(true);
        return out;
    }

    // ── Argument position ───────────────────────────────────────────────
    const int vk = valueKind(prev);
    if (tokenIsOption) {
        appendOptions();
        return out;
    }
    if (vk == 1 || vk == 2) {
        appendFiles(vk == 2);
        return out;
    }
    if (valueWithoutCompletion(prev))
        return out;

    if (cmd == QLatin1String("which")) {
        appendCommands(true);
        return out;
    }
    if (cmd == QLatin1String("cd")) {
        appendFiles(true);
        return out;
    }
    if (isWrapper(cmd)) {
        if (token.isEmpty()) {
            appendOptions();
            appendCommands(false);
            return out;
        }
        if (!token.contains(QLatin1Char('/')))
            appendCommands(false);
        if (token.contains(QLatin1Char('/')) || out.isEmpty())
            appendFiles(false);
        return out;
    }

    if (token.isEmpty()) {
        appendOptions();
        appendFiles(false);
        return out;
    }
    appendFiles(false);
    return out;
}

void WbConsole::requestCompletion()
{
    int tokenStart = 0;
    QString token;
    const QList<CompletionItem> items = collectCompletions(&tokenStart, &token);
    if (items.isEmpty()) {
        hideCompletionPopup();
        QApplication::beep();
        return;
    }

    const QString text = m_input->text();
    m_completionBase = text.left(tokenStart);
    m_completionSuffix = text.mid(m_input->cursorPosition());
    m_completions = items;
    m_completionIndex = -1;

    if (m_completions.size() == 1) {
        previewCompletion(0);
        hideCompletionPopup();
        return;
    }

    // Longest common prefix, terminal style.  Only rewrite the line when the
    // prefix actually grows; otherwise just reveal the candidate list.
    QString lcp = m_completions.first().value;
    for (const CompletionItem &item : std::as_const(m_completions)) {
        while (!lcp.isEmpty() && !item.value.startsWith(lcp))
            lcp.chop(1);
        if (lcp.isEmpty())
            break;
    }
    if (lcp.size() > token.size()) {
        m_input->setText(m_completionBase + lcp + m_completionSuffix);
        m_input->setCursorPosition(m_completionBase.size() + lcp.size());
    }
    showCompletionPopup();
}

void WbConsole::previewCompletion(int index)
{
    if (index < 0 || index >= m_completions.size())
        return;
    const CompletionItem &item = m_completions.at(index);
    m_completionIndex = index;
    m_input->setText(m_completionBase + item.insert + m_completionSuffix);
    m_input->setCursorPosition(m_completionBase.size() + item.insert.size());
    if (m_completionPopup && m_completionPopup->isVisible() && index < m_completionPopup->count()) {
        m_completionPopup->setCurrentRow(index);
        m_completionPopup->scrollToItem(m_completionPopup->item(index), QAbstractItemView::EnsureVisible);
    }
}

void WbConsole::cycleCompletion(int delta)
{
    if (!m_completionPopup || !m_completionPopup->isVisible() || m_completions.isEmpty())
        return;
    const int n = m_completions.size();
    int index = m_completionIndex;
    if (index < 0)
        index = (delta > 0) ? 0 : n - 1;
    else
        index = (index + delta + n) % n;
    previewCompletion(index);
}

void WbConsole::showCompletionPopup()
{
    if (!m_completionPopup || m_completions.isEmpty())
        return;
    m_completionPopup->clear();
    const QFont nameFont = WbTheme::monoFont(12, QFont::DemiBold);
    const QFont descFont = WbTheme::uiFont(11);
    const QFontMetricsF nameFm(nameFont);
    const QFontMetricsF descFm(descFont);
    double maxName = 0.0;
    double maxDesc = 0.0;
    for (const CompletionItem &item : std::as_const(m_completions)) {
        auto *row = new QListWidgetItem(item.value, m_completionPopup);
        row->setData(Qt::UserRole + 1, item.description);
        row->setData(Qt::UserRole + 2, item.kind);
        row->setToolTip(item.description);
        maxName = std::max(maxName, nameFm.horizontalAdvance(item.value));
        maxDesc = std::max(maxDesc, descFm.horizontalAdvance(item.description));
    }
    const int width = qBound(330, int(24.0 + maxName + 18.0 + std::min(maxDesc, 310.0) + 18.0), 600);
    const int rowH = 28;
    const int visible = qMin(int(m_completions.size()), 10);
    const int height = visible * rowH + 12;
    m_completionPopup->setFixedWidth(width);
    m_completionPopup->setFixedHeight(height);
    m_completionPopup->setCurrentRow(-1);
    m_completionPopup->clearSelection();

    QWidget *host = window();
    if (host && m_completionPopup->parentWidget() != host) {
        m_completionPopup->setParent(host);
        m_completionPopup->setWindowFlags(Qt::Widget);
    }
    const QWidget *reference = host ? host : this;
    const QPoint anchor = m_input->mapTo(reference, QPoint(0, 0));
    int px = anchor.x();
    int py = anchor.y() - height - 4;
    if (host) {
        if (py < 8)
            py = anchor.y() + m_input->height() + 4;
        px = qBound(8, px, qMax(8, host->width() - width - 8));
        py = qBound(8, py, qMax(8, host->height() - height - 8));
    }
    m_completionPopup->move(px, py);
    m_completionPopup->show();
    m_completionPopup->raise();
}

void WbConsole::hideCompletionPopup()
{
    if (m_completionPopup && m_completionPopup->isVisible())
        m_completionPopup->hide();
    m_completionIndex = -1;
    m_completions.clear();
}

QString WbConsole::plainText() const
{
    // Include output that is still queued for the next batched repaint.
    const_cast<WbConsole *>(this)->flushPendingLines(true);
    return m_log->toPlainText() + (m_rawBuffer.isEmpty() ? QString() : QLatin1Char('\n') + m_rawBuffer);
}
