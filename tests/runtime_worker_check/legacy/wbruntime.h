#ifndef WBRUNTIME_H
#define WBRUNTIME_H

#include <QObject>
#include <QProcess>
#include <QString>
#include <QStringList>

// ---------------------------------------------------------------------------
// OpenFOAM Workbench — execution runtime
//
// WbRuntime owns the bridge between the desktop workbench and an OpenFOAM
// v2606 environment.  Two execution backends are supported:
//
//   * Wsl         — Windows hosts.  Commands are executed through `wsl.exe`
//                   inside a chosen distribution after sourcing the OpenFOAM
//                   bashrc.
//   * LocalShell  — Linux/macOS hosts (or a configured local bash), executing
//                   `bash -lc` directly on the host.
//
// Commands are streamed through outputReady() and execute in their own
// process group.  stop() kills that group (pidfile + setsid) so long solver
// runs can be cancelled without terminating the whole WSL distribution.
// ---------------------------------------------------------------------------

class WbRuntime : public QObject
{
    Q_OBJECT

public:
    enum class Backend {
        Wsl,
        LocalShell
    };

    struct Config
    {
        Backend backend = Backend::Wsl;
        QString distro = QStringLiteral("Ubuntu");
        QString bashrc;                 // e.g. /opt/openfoam2606/etc/bashrc
        QString shell = QStringLiteral("bash");
        QString displayName;            // e.g. "OpenFOAM v2606"
        bool    configured = false;
    };

    explicit WbRuntime(QObject *parent = nullptr);
    ~WbRuntime() override;

    // ── Configuration ───────────────────────────────────────────────────
    Config config() const { return m_config; }
    void setConfig(const Config &config) { m_config = config; }

    void loadSettings();
    void saveSettings();

    // Inspect the host, choose a backend/distro and probe common bashrc
    // locations.  An explicitly configured runtime is preserved as long as it
    // still probes successfully.
    void autoDetect();

    bool isConfigured() const { return m_config.configured; }
    QString statusText() const;          // e.g. "OpenFOAM v2606"
    QString backendDescription() const;  // e.g. "WSL · Ubuntu"
    QString configHint() const;          // short human readable environment line

    // Convert a Windows/host path into the path seen by the runtime.
    QString toRuntimePath(const QString &localPath) const;
    static QString toRuntimePathForConfig(const Config &config,
                                          const QString &localPath);

    // WSL distributions visible on this host (empty when WSL is unavailable
    // or when running on a non-Windows platform).
    QStringList availableDistros() const;
    static QStringList listDistros();

    // Keep the execution environment warm for interactive console use.  On
    // Windows this starts a lightweight idle bash inside the configured WSL
    // distribution so the distro does not go to sleep between commands; the
    // first Tab/command then starts in well under a second instead of paying
    // the multi-second WSL cold boot.  Safe to call repeatedly.
    void warmUp();

    // Find a plausible OpenFOAM bashrc.  On Windows this scans inside the WSL
    // distribution (or the default one when `distro` is empty); elsewhere it
    // scans the local filesystem.
    static QString autoDetectBashrc(const QString &distro = QString());

    // Synchronous environment probe.  Returns true when blockMesh is available
    // and fills `details` with version/executable information.  On failure
    // `error` contains a readable explanation.
    bool probe(QString *details, QString *error) const;
    static bool probeConfig(const Config &config, QString *details, QString *error);

    // ── Execution ───────────────────────────────────────────────────────
    // Run `command` inside `caseDir`.  The command is evaluated by bash after
    // sourcing the configured OpenFOAM environment and changing directory.
    // Only one command may run at a time.
    void run(const QString &caseDir, const QString &command,
             const QString &label = QString());

    // Terminate the current process group and clean up.
    void stop();

    bool isRunning() const { return m_running; }
    QProcess *process() const { return m_process; }
    QString lastCommand() const { return m_lastCommand; }
    QString lastLabel() const { return m_label; }

    // Safe single-quote quoting for POSIX bash.
    static QString shellQuote(const QString &value);

signals:
    void outputReady(const QString &chunk);
    void commandStarted(const QString &label, const QString &displayCommand);
    void finished(int exitCode, bool crashed, const QString &label);
    void runningChanged(bool running);

private:
    void handleProcessFinished(int exitCode, QProcess::ExitStatus status);
    void handleProcessError(QProcess::ProcessError error);
    void cleanupAfterRun();
    QString buildOuterScript(const QString &innerScript) const;
    QString buildInnerScript(const QString &caseRuntimePath,
                             const QString &command) const;
    static QString buildProbeScript(const Config &cfg);
    bool writeRunScript(const QString &content,
                        QString *runtimeScriptPath,
                        QString *error);
    void stopKeepAlive();

    Config   m_config;
    QProcess *m_process = nullptr;
    QProcess *m_keepAlive = nullptr;
    QString   m_keepAliveKey;
    bool      m_running = false;
    QString   m_runId;
    QString   m_pidFile;        // runtime-visible pidfile path, e.g. /tmp/ofwb-xxxx.pid
    QString   m_scriptFile;     // host path of the temporary runner script
    QString   m_scriptRuntimePath;
    QString   m_caseDir;
    QString   m_caseRuntimeDir;
    QString   m_pendingCommand;
    QString   m_label;
    QString   m_lastCommand;
    bool      m_stopRequested = false;
};

#endif // WBRUNTIME_H
