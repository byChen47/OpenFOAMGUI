#ifndef WBCONSOLE_H
#define WBCONSOLE_H

#include <QElapsedTimer>
#include <QStringList>
#include <QWidget>

class QLabel;
class QLineEdit;
class QListWidget;
class QProgressBar;
class QPushButton;
class QTextEdit;
class QTimer;
class QEvent;
class QHideEvent;
class QMouseEvent;

enum class WbLogLevel
{
    Info,
    Command,
    Success,
    Warning,
    Error,
    Dim
};

// Bottom output console: streaming colourful solver log, run status/progress,
// and a command line for calling any OpenFOAM executable in the case context.
class WbConsole : public QWidget
{
    Q_OBJECT

public:
    explicit WbConsole(QWidget *parent = nullptr);

    void appendLog(WbLogLevel level, const QString &text, bool timestamp = true);
    void appendCommandLine(const QString &command);
    void appendSeparator(const QString &title);
    void appendRaw(const QString &chunk);
    void flushRaw();

    void setRunning(bool running, const QString &label = QString());
    void setRunningLabel(const QString &label);
    void setSessionState(const QString &text, WbLogLevel level = WbLogLevel::Info);
    void setProgress(int permille);       // -1 = busy, 0..1000 = progress
    void resetProgress();
    void clearLog();
    void setInputEnabled(bool enabled);
    void setInputPlaceholder(const QString &text);
    void focusCommandInput();
    void setCommandContext(const QString &caseName);
    // Directory used for file/folder Tab completion (the open case).
    void setCaseDirectory(const QString &directory);
    // Replace the console command line and place the cursor at the end.
    void setCommandText(const QString &text);
    QString plainText() const;
    bool isRunning() const { return m_running; }

signals:
    void commandSubmitted(const QString &command);
    void stopRequested();
    void saveLogRequested();
    void hideRequested();

private slots:
    void tick();

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;
    void hideEvent(QHideEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseDoubleClickEvent(QMouseEvent *event) override;

private:
    struct CompletionItem
    {
        QString value;        // token shown in the popup and used for LCP
        QString insert;       // token inserted into the line (may add a space or '/')
        QString description;  // short explanation shown on the right
        QString kind;         // command / option / dir / file / shell
    };

    static WbLogLevel classifyLine(const QString &line);
    void appendFragment(const QString &text, WbLogLevel level);
    void insertRawLines(int count);
    void flushPendingLines(bool drainAll);
    static QColor colorFor(WbLogLevel level);

    QList<CompletionItem> collectCompletions(int *tokenStart, QString *token) const;
    void requestCompletion();
    void showCompletionPopup();
    void previewCompletion(int index);
    void cycleCompletion(int delta);
    void hideCompletionPopup();

    QLabel *m_statusDot = nullptr;
    QLabel *m_statusLabel = nullptr;
    QProgressBar *m_progress = nullptr;
    QPushButton *m_stopBtn = nullptr;
    QPushButton *m_saveBtn = nullptr;
    QPushButton *m_clearBtn = nullptr;
    QPushButton *m_hideBtn = nullptr;
    QTextEdit *m_log = nullptr;
    QLineEdit *m_input = nullptr;
    QPushButton *m_runBtn = nullptr;
    QListWidget *m_completionPopup = nullptr;
    QTimer *m_timer = nullptr;
    QTimer *m_flushTimer = nullptr;
    QElapsedTimer m_elapsed;
    QStringList m_pendingLines;   // complete raw lines waiting for a batched repaint
    QString m_rawBuffer;
    bool m_rawCrPending = false;  // held trailing '\r' (CRLF split across chunks)
    QString m_runLabel;
    QString m_caseName;
    QString m_caseDir;
    QString m_completionBase;
    QString m_completionSuffix;
    QList<CompletionItem> m_completions;
    int m_completionIndex = -1;
    bool m_running = false;
};

#endif // WBCONSOLE_H
