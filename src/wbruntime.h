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
// Two execution strategies exist for each backend:
//
//   * Persistent command worker (default, low latency).  warmUp() starts one
//     long-lived `bash --noprofile --norc` (inside WSL on Windows) which
//     sources the OpenFOAM bashrc exactly once.  Each run() sends a base64
//     encoded bash script over the worker's stdin; the worker evaluates it in
//     a fresh subshell that is its own process group (job control `set -m`),
//     streams its combined stdout/stderr back over the worker's stdout
//     between \036OFWB_BEGIN_<id>\036 / \036OFWB_END_<id>:<rc>\036 sentinels and
//     reports the exit code.  This removes the per-command wsl.exe start-up and
//     bashrc source cost (hot round trips drop from ~0.7–1.0 s to ~0.02 s).
//     When the command's subshell exits, background children left in its
//     process group are terminated so they cannot leak output into a later
//     command or outlive the command.
//     The worker's own stderr is read separately and discarded so bash job
//     notifications ("Terminated …") never leak into command output.
//
//   * Legacy one-process-per-command path.  Kept as the fallback whenever the
//     worker is not ready yet (first WSL cold start, boot in progress), failed
//     to boot, is unavailable, or does not acknowledge a command in time.
//     Setting the environment variable OFWB_RUNTIME_LEGACY=1 forces the
//     legacy path (used by tests to benchmark the old behaviour and available
//     as an emergency switch; no configuration change is required).
//     Setting OFWB_RUNTIME_DIAGNOSTICS=1 makes run()/warmUp() emit one-line
//     "[worker] …" notes through outputReady (readiness, dispatch path,
//     fallback reason) for diagnosing which path a command took; it is off by
//     default and does not change normal output.
//
// Commands are streamed through outputReady() and execute in their own
// process group.  stop() signals that group so long solver runs can be
// cancelled without terminating the whole WSL distribution or the persistent
// worker.  While a command is running the worker keeps reading its stdin, so
// stop() sends `OFWB_STOP <id>` (and later `OFWB_KILL <id>`) over the existing
// pipe: one short write, no new wsl.exe process and no temp helper script.
// The pidfile helper (run from a temporary script file because wsl.exe mangles
// `$variables` passed through `bash -c` on some WSL builds) remains only as a
// fallback for a worker that cannot read stdin or for the legacy path.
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
    // Windows this starts the persistent command worker inside the configured
    // WSL distribution, which loads the OpenFOAM bashrc once and then serves
    // commands over stdin; this both avoids WSL cold boots and removes the
    // per-command wsl.exe/bashrc cost.  Safe to call repeatedly.  Calling it
    // with a changed runtime configuration (backend, distro, shell or bashrc)
    // restarts the worker; if a worker-managed command is still running the
    // restart is deferred until that command finishes.
    void warmUp();

    // ── Persistent worker diagnostics (read-only) ────────────────────────
    // True once the worker has sourced the OpenFOAM environment and is ready
    // to accept commands.  run() uses the worker only while this is true;
    // otherwise it falls back to the legacy one-process-per-command path.
    bool isWorkerReady() const { return m_workerReady; }
    // "disabled"  — legacy path forced (OFWB_RUNTIME_LEGACY) or unsupported
    // "available" — worker supported for this backend but not started yet
    // "booting"   — worker process started, OpenFOAM environment loading
    // "ready"     — worker idle and able to accept a command
    // "running"   — a command is executing inside the worker
    // "boot-failed" — bashrc source / boot failed, or the worker had to be
    //                 discarded after a command-acknowledgement timeout
    //                 (a cooldown is active before another boot is attempted)
    QString workerMode() const;
    // Human-readable detail for the last worker failure (empty when healthy).
    QString workerError() const { return m_workerError; }
    // Whether the most recent accepted command was dispatched to the worker
    // (true) or executed through the legacy per-command path (false).
    bool lastRunUsedWorker() const { return m_lastRunUsedWorker; }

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

    // Terminate the current process group and clean up.  The persistent
    // worker itself survives a stop(); when the legacy path is in use the
    // per-command process is terminated as before.
    void stop();

    bool isRunning() const { return m_running; }
    // The QProcess of the current legacy command, or nullptr while the worker
    // executes a command (the worker has no per-command QProcess; use
    // isWorkerReady()/workerMode()/lastRunUsedWorker() for diagnostics).
    QProcess *process() const { return m_process; }
    QString lastCommand() const { return m_pendingCommand; }
    QString lastLabel() const { return m_label; }

    // Safe single-quote quoting for POSIX bash.
    static QString shellQuote(const QString &value);

signals:
    void outputReady(const QString &chunk);
    void commandStarted(const QString &label, const QString &displayCommand);
    void finished(int exitCode, bool crashed, const QString &label);
    void runningChanged(bool running);

private:
    enum class WorkerPhase {
        Idle,        // no worker command in flight
        AwaitBegin,  // OFWB_EXEC sent, waiting for \036OFWB_BEGIN_<id>\036
        Streaming,   // between BEGIN and END: command output is streaming
        Finishing    // END prefix seen, waiting for "<rc>\036"
    };

    // ── legacy per-command path ─────────────────────────────────────────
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
    void startLegacyRun(bool alreadyRunning);

    // ── persistent worker ───────────────────────────────────────────────
    bool workerSupported() const;
    bool workerUsable() const;
    bool canSignalPidFile() const;
    QString workerKey() const;
    QString buildWorkerBootstrap() const;
    QString buildWorkerScript(const QString &caseRuntimePath,
                              const QString &command) const;
    void startWorker(const QString &key);
    void stopKeepAlive();
    void onWorkerStdout();
    void onWorkerStderr();
    void onWorkerFinished(int exitCode, QProcess::ExitStatus status);
    void onWorkerError(QProcess::ProcessError error);
    void parseWorkerBuffer();
    void emitWorkerOutput(const QByteArray &bytes);
    void flushWorkerOutputCarry();
    bool sendWorkerStop(bool forceKill);
    void runRuntimeScript(const QString &script, int timeoutMs);
    void killPidInRuntime(qint64 pid, bool forceKill);
    void emitWorkerDiagnostic(const QString &message);
    bool startWorkerRun();
    void finishWorkerRun(int exitCode);
    void finishCurrentRun(int exitCode, bool crashed);
    void discardWorker(const QString &reason, int blockedCooldownMs);
    void killProcessGroupByPidFile(const QString &pidFile, bool forceKill,
                                   int pidWaitMs);

    Config   m_config;
    QProcess *m_process = nullptr;      // legacy per-command process
    QProcess *m_worker = nullptr;       // persistent command worker
    QString   m_workerKey;              // backend/distro/shell/bashrc identity
    qint64    m_workerPid = -1;         // Linux/host PID of the worker bash
    qint64    m_workerStartedAtMs = 0;  // boot timestamp (diagnostics / timeout)
    bool      m_workerReady = false;
    WorkerPhase m_workerPhase = WorkerPhase::Idle;
    QByteArray m_workerBuffer;          // unparsed worker stdout bytes
    QByteArray m_utf8Carry;             // incomplete UTF-8 tail between chunks
    QString   m_workerError;
    QString   m_workerBlockedKey;       // key whose boot failed recently
    qint64    m_workerBlockedAtMs = 0;
    bool      m_workerRestartPending = false;
    bool      m_runOnWorker = false;    // current run is served by m_worker
    bool      m_lastRunUsedWorker = false;
    bool      m_running = false;
    QString   m_runId;
    QString   m_pidFile;        // runtime-visible pidfile path, e.g. /tmp/ofwb-xxxx.pid
    QString   m_scriptFile;     // host path of the temporary runner script
    QString   m_caseDir;
    QString   m_caseRuntimeDir;
    QString   m_pendingCommand;
    QString   m_label;
    bool      m_stopRequested = false;
};

#endif // WBRUNTIME_H
