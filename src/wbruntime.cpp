#include "wbruntime.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QPointer>
#include <QRegularExpression>
#include <QSettings>
#include <QThread>
#include <QTimer>
#include <QUuid>
#include <algorithm>

// ---------------------------------------------------------------------------
// Small process helpers
// ---------------------------------------------------------------------------

namespace
{

// Protocol sentinels.  ASCII RS (0x1e) cannot appear in normal terminal text,
// and every sentinel carries the per-run id, so solver output cannot be
// confused with the framing even if it contains raw control characters.
constexpr char kRs = '\036';
constexpr int  kWorkerBeginTimeoutMs = 6000;   // OFWB_EXEC -> BEGIN
constexpr int  kStopEscalateMs = 1500;         // TERM -> KILL -> abandon
constexpr int  kStopKillFallbackMs = 250;      // in-band KILL -> pidfile helper (wedged worker)
constexpr int  kWorkerBlockedCooldownMs = 15000;
constexpr int  kPidPollMs = 500;               // wait for pidfile on stop()

bool isWindowsHost()
{
#ifdef Q_OS_WIN
    return true;
#else
    return false;
#endif
}

// OFWB_RUNTIME_LEGACY=1 forces the legacy one-process-per-command path.
bool legacyModeForced()
{
    const QByteArray value = qgetenv("OFWB_RUNTIME_LEGACY").trimmed().toLower();
    return !value.isEmpty() && value != "0" && value != "false" && value != "off";
}

// OFWB_RUNTIME_DIAGNOSTICS=1 makes the runtime emit one-line "[worker] ..."
// notes through outputReady (console) about worker readiness and the dispatch
// path of each command.  Off by default so normal output stays clean.
bool diagnosticsEnabled()
{
    const QByteArray value = qgetenv("OFWB_RUNTIME_DIAGNOSTICS").trimmed().toLower();
    return !value.isEmpty() && value != "0" && value != "false" && value != "off";
}

// Longest suffix of `buffer` that is a proper prefix of `marker` (i.e. bytes
// that may be the beginning of a sentinel split across two reads).
int partialMarkerSuffix(const QByteArray &buffer, const QByteArray &marker)
{
    const int max = qMin(buffer.size(), marker.size() - 1);
    for (int k = max; k > 0; --k) {
        if (buffer.endsWith(marker.left(k)))
            return k;
    }
    return 0;
}

struct SyncResult
{
    bool started = false;
    bool finished = false;
    bool timedOut = false;
    int exitCode = -1;
    QProcess::ExitStatus exitStatus = QProcess::CrashExit;
    QByteArray output;
    QString error;
};

// Run a program to completion with a hard timeout.  stdout/stderr are merged
// because OpenFOAM (and WSL itself) frequently report useful diagnostics on
// stderr.
SyncResult runSync(const QString &program,
                   const QStringList &args,
                   int timeoutMs,
                   const QString &workingDir = QString())
{
    SyncResult result;
    QProcess proc;
    proc.setProcessChannelMode(QProcess::MergedChannels);
    if (!workingDir.isEmpty())
        proc.setWorkingDirectory(workingDir);

    proc.start(program, args);
    if (!proc.waitForStarted(4000)) {
        result.error = proc.errorString();
        return result;
    }
    result.started = true;

    if (!proc.waitForFinished(timeoutMs)) {
        result.timedOut = true;
        proc.kill();
        proc.waitForFinished(1200);
        result.finished = false;
        result.output = proc.readAll();
        result.error = QStringLiteral("Timed out after %1 ms.").arg(timeoutMs);
        return result;
    }

    result.finished = true;
    result.exitCode = proc.exitCode();
    result.exitStatus = proc.exitStatus();
    result.output = proc.readAll();
    return result;
}

// `wsl.exe -l -q` can emit UTF-16LE (with NUL bytes) on Windows.  Decode that
// form when detected, otherwise treat output as UTF-8 and drop stray NULs.
QString decodeWslOutput(const QByteArray &data)
{
    if (data.isEmpty())
        return QString();

    if (data.contains('\0')) {
        int zerosAtOdd = 0;
        int zerosAtEven = 0;
        for (int i = 0; i < data.size(); ++i) {
            if (data.at(i) == '\0') {
                if (i % 2)
                    ++zerosAtOdd;
                else
                    ++zerosAtEven;
            }
        }
        if (zerosAtOdd > zerosAtEven && data.size() % 2 == 0) {
            return QString::fromUtf16(
                reinterpret_cast<const char16_t *>(data.constData()),
                data.size() / 2);
        }
        QString text = QString::fromUtf8(data);
        text.remove(QChar('\0'));
        return text;
    }

    return QString::fromUtf8(data);
}

QStringList parseDistroList(const QByteArray &raw)
{
    const QString text = decodeWslOutput(raw);
    QStringList distros;
    const QStringList lines = text.split(QRegularExpression(QStringLiteral("[\\r\\n]+")),
                                         Qt::SkipEmptyParts);
    // Localised `wsl -l -q` output may still contain a header such as
    // "Windows Subsystem for Linux Distributions:" and a "(默认值)" marker on
    // the default row.  Strip both before exposing distribution names.
    static const QRegularExpression defaultSuffix(
        QStringLiteral("\\s*\\(\\s*(?:Default|Standard|Standardeinstellung|"
                       "Par défaut|Predeterminado|Predefinito|Standaard|"
                       "默认值?|デフォルト|기본값|По умолчанию)\\s*\\)\\s*$"),
        QRegularExpression::CaseInsensitiveOption);
    for (QString line : lines) {
        line = line.trimmed();
        if (line.isEmpty())
            continue;
        if (line.startsWith(QStringLiteral("Windows Subsystem"), Qt::CaseInsensitive))
            continue;
        if (line.startsWith(QStringLiteral("No installed distributions"), Qt::CaseInsensitive))
            continue;
        if (line.endsWith(QLatin1Char(':')) || line.endsWith(QChar(0xFF1A)))
            continue;
        // `wsl.exe -l` (legacy) marks the default distribution with a leading '*'
        // and can append "(Default)".
        while (line.startsWith(QLatin1Char('*')))
            line = line.mid(1).trimmed();
        line.remove(defaultSuffix);
        line = line.trimmed();
        if (line.isEmpty())
            continue;
        if (!distros.contains(line))
            distros.append(line);
    }
    return distros;
}

QStringList wslBaseArgs(const QString &distro)
{
    QStringList args;
    const QString d = distro.trimmed();
    if (!d.isEmpty())
        args << QStringLiteral("-d") << d;
    // Stop option parsing so the Linux command and its own flags are passed
    // through untouched.
    args << QStringLiteral("--");
    return args;
}

QString versionDisplayName(const QString &bashrc, const QString &probeDetails)
{
    static const QRegularExpression versionRe(
        QStringLiteral("WM_PROJECT_VERSION=([^\\r\\n]+)"));
    const auto match = versionRe.match(probeDetails);
    const QString version = match.hasMatch() ? match.captured(1).trimmed() : QString();

    if (version.contains(QStringLiteral("2606")))
        return QStringLiteral("OpenFOAM v2606");
    if (!version.isEmpty() && version.compare(QStringLiteral("unknown"), Qt::CaseInsensitive) != 0)
        return QStringLiteral("OpenFOAM") + QLatin1Char(' ') + version;
    if (bashrc.contains(QStringLiteral("2606")))
        return QStringLiteral("OpenFOAM v2606");
    return QStringLiteral("OpenFOAM runtime");
}

QString defaultBackendName()
{
#ifdef Q_OS_WIN
    return QStringLiteral("wsl");
#else
    return QStringLiteral("local");
#endif
}

} // namespace

// ---------------------------------------------------------------------------
// Construction / configuration
// ---------------------------------------------------------------------------

WbRuntime::WbRuntime(QObject *parent)
    : QObject(parent)
{
    m_config.backend = isWindowsHost() ? Backend::Wsl : Backend::LocalShell;
    loadSettings();
}

WbRuntime::~WbRuntime()
{
    // A legacy command may still be running if the runtime is destroyed
    // without stop() (application shutdown, tests).  Signal its process group
    // first so a solver does not survive the workbench.  Worker-managed
    // commands are handled inside stopKeepAlive().
    const bool destroyingLegacyRun = m_running && !m_runOnWorker && !m_pidFile.isEmpty()
                                     && canSignalPidFile();
    if (destroyingLegacyRun)
        killProcessGroupByPidFile(m_pidFile, false, 150);
    stopKeepAlive();
    if (m_process) {
        // Avoid emitting finished() from a half-destroyed object.
        m_process->disconnect(this);
        m_process->terminate();
        if (!m_process->waitForFinished(800)) {
            m_process->kill();
            m_process->waitForFinished(400);
        }
    }
    if (destroyingLegacyRun)
        killProcessGroupByPidFile(m_pidFile, true, 0);
    // Remove the legacy runner script / local pidfile even when the runtime is
    // destroyed in the middle of a command (no finished() path runs then).
    cleanupAfterRun();
}

void WbRuntime::loadSettings()
{
    QSettings settings;
    const QString backendName =
        settings.value(QStringLiteral("runtime/backend"), defaultBackendName())
            .toString()
            .trimmed()
            .toLower();
    m_config.backend = (backendName == QStringLiteral("local"))
                           ? Backend::LocalShell
                           : Backend::Wsl;

    m_config.distro = settings.value(QStringLiteral("runtime/distro"),
                                     isWindowsHost() ? QStringLiteral("Ubuntu") : QString())
                          .toString()
                          .trimmed();
    m_config.bashrc = settings.value(QStringLiteral("runtime/bashrc")).toString().trimmed();
    m_config.shell = settings.value(QStringLiteral("runtime/shell"),
                                    QStringLiteral("bash"))
                         .toString()
                         .trimmed();
    if (m_config.shell.isEmpty())
        m_config.shell = QStringLiteral("bash");
    m_config.displayName =
        settings.value(QStringLiteral("runtime/displayName")).toString().trimmed();
    m_config.configured = settings.value(QStringLiteral("runtime/configured"), false).toBool();
}

void WbRuntime::saveSettings()
{
    QSettings settings;
    settings.setValue(QStringLiteral("runtime/backend"),
                      m_config.backend == Backend::Wsl ? QStringLiteral("wsl")
                                                       : QStringLiteral("local"));
    settings.setValue(QStringLiteral("runtime/distro"), m_config.distro);
    settings.setValue(QStringLiteral("runtime/bashrc"), m_config.bashrc);
    settings.setValue(QStringLiteral("runtime/shell"), m_config.shell);
    settings.setValue(QStringLiteral("runtime/displayName"), m_config.displayName);
    settings.setValue(QStringLiteral("runtime/configured"), m_config.configured);
    settings.sync();
}

QString WbRuntime::statusText() const
{
    if (!m_config.configured)
        return QStringLiteral("Runtime not configured");
    if (!m_config.displayName.trimmed().isEmpty())
        return m_config.displayName.trimmed();
    return QStringLiteral("OpenFOAM runtime");
}

QString WbRuntime::backendDescription() const
{
    if (m_config.backend == Backend::Wsl) {
        const QString distro =
            m_config.distro.trimmed().isEmpty() ? QStringLiteral("default distro")
                                                : m_config.distro.trimmed();
        return QStringLiteral("WSL · ") + distro;
    }
    QString shell = m_config.shell.trimmed();
    if (shell.isEmpty())
        shell = QStringLiteral("bash");
    return QStringLiteral("Local shell · ") + shell;
}

QString WbRuntime::configHint() const
{
    const QString env = m_config.bashrc.trimmed().isEmpty()
                            ? QStringLiteral("environment from login shell")
                            : m_config.bashrc.trimmed();

    if (!m_config.configured) {
        if (env == QStringLiteral("environment from login shell"))
            return QStringLiteral("No OpenFOAM runtime configured — select your v2606 bashrc in Runtime Settings.");
        return QStringLiteral("Not verified — %1 · %2").arg(backendDescription(), env);
    }
    return QStringLiteral("%1 · %2").arg(backendDescription(), env);
}

// ---------------------------------------------------------------------------
// Environment discovery / probing
// ---------------------------------------------------------------------------

QStringList WbRuntime::listDistros()
{
    if (!isWindowsHost())
        return QStringList();

    // Querying immediately after another WSL invocation can occasionally
    // return an empty first response while the VM is waking up.  Retry once.
    for (int attempt = 0; attempt < 2; ++attempt) {
        SyncResult result = runSync(QStringLiteral("wsl.exe"),
                                    {QStringLiteral("-l"), QStringLiteral("-q")},
                                    10000);
        if (result.started && result.finished && result.exitCode == 0) {
            const QStringList distros = parseDistroList(result.output);
            if (!distros.isEmpty())
                return distros;
        }
        if (attempt == 0)
            QThread::msleep(350);
    }

    // Fallback for older WSL builds without `-l -q`.
    SyncResult legacy = runSync(QStringLiteral("wsl.exe"),
                                {QStringLiteral("-l")},
                                10000);
    if (!legacy.started || !legacy.finished || legacy.exitCode != 0)
        return QStringList();

    QStringList result2;
    const QString text = decodeWslOutput(legacy.output);
    const QStringList lines = text.split(QRegularExpression(QStringLiteral("[\\r\\n]+")),
                                         Qt::SkipEmptyParts);
    for (QString line : lines) {
        line = line.trimmed();
        if (line.isEmpty())
            continue;
        if (line.startsWith(QStringLiteral("Windows Subsystem"), Qt::CaseInsensitive))
            continue;
        if (line.endsWith(QLatin1Char(':')) || line.endsWith(QChar(0xFF1A)))
            continue;
        while (line.startsWith(QLatin1Char('*')))
            line = line.mid(1).trimmed();
        // Legacy rows look like "Ubuntu    Running    2" or "Ubuntu (Default)".
        static const QRegularExpression rowRe(
            QStringLiteral("^(.+?)(?:\\s{2,}(?:Running|Stopped|Installing|"
                           "Uninstalling|Converting|Starting|Updating|Version\\b).*)?$"),
            QRegularExpression::CaseInsensitiveOption);
        const auto m = rowRe.match(line);
        if (!m.hasMatch())
            continue;
        QString name = m.captured(1).trimmed();
        name.remove(QRegularExpression(
            QStringLiteral("\\s*\\([^()]*(?:Default|默认|デフォルト|기본값)[^()]*\\)\\s*$"),
            QRegularExpression::CaseInsensitiveOption));
        name = name.trimmed();
        if (!name.isEmpty() && !result2.contains(name))
            result2.append(name);
    }
    return result2;
}

QStringList WbRuntime::availableDistros() const
{
    return listDistros();
}

QString WbRuntime::autoDetectBashrc(const QString &distro)
{
    // On Windows, inspect inside WSL.  Explicit v2606 locations come first so
    // they win over older installed versions.
    if (isWindowsHost()) {
        static const QString script = QStringLiteral(
            "for f in /opt/openfoam2606/etc/bashrc "
            "/usr/lib/openfoam/openfoam2606/etc/bashrc "
            "\"$HOME\"/OpenFOAM/OpenFOAM-v2606/etc/bashrc "
            "\"$HOME\"/OpenFOAM/openfoam2606/etc/bashrc "
            "/opt/openfoam*/etc/bashrc "
            "/usr/lib/openfoam/*/etc/bashrc "
            "\"$HOME\"/OpenFOAM/OpenFOAM-v*/etc/bashrc; do\n"
            "  if [ -f \"$f\" ]; then printf '%s\\n' \"$f\"; exit 0; fi\n"
            "done\n"
            "exit 1\n");

        // WSL re-parses `wsl.exe ... bash -c "<script>"`, which mangles loops
        // and quoting.  Run a temporary script file instead (the same pattern
        // used by probeConfig).  This is also deliberately not a login shell:
        // user profiles can be slow or block, and the scan only needs `test`.
        const QString hostPath =
            QDir(QDir::tempPath())
                .filePath(QStringLiteral("ofwb-detect-") +
                          QUuid::createUuid().toString(QUuid::WithoutBraces).remove(QLatin1Char('-')) +
                          QStringLiteral(".sh"));
        {
            QFile scriptFile(hostPath);
            if (!scriptFile.open(QIODevice::WriteOnly | QIODevice::Truncate))
                return QString();
            scriptFile.write(script.toUtf8());
            scriptFile.close();
        }
        Config probeConfig;
        probeConfig.backend = Backend::Wsl;
        probeConfig.distro = distro;
        const QString runtimePath = toRuntimePathForConfig(probeConfig, hostPath);

        QStringList args = wslBaseArgs(distro);
        args << QStringLiteral("bash") << runtimePath;
        SyncResult result = runSync(QStringLiteral("wsl.exe"), args, 20000);
        QFile::remove(hostPath);
        if (!result.started || !result.finished || result.exitCode != 0)
            return QString();

        const QString output = decodeWslOutput(result.output);
        const QStringList lines = output.split(QRegularExpression(QStringLiteral("[\\r\\n]+")),
                                               Qt::SkipEmptyParts);
        for (const QString &line : lines) {
            const QString candidate = line.trimmed();
            if (candidate.startsWith(QLatin1Char('/')))
                return candidate;
        }
        return QString();
    }

    // Local filesystem scan (Linux/macOS).
    const QString envDir = qEnvironmentVariable("WM_PROJECT_DIR").trimmed();
    if (!envDir.isEmpty()) {
        const QString envBashrc = QDir(envDir).filePath(QStringLiteral("etc/bashrc"));
        if (QFileInfo::exists(envBashrc))
            return envBashrc;
    }

    const QStringList exactCandidates = {
        QStringLiteral("/opt/openfoam2606/etc/bashrc"),
        QStringLiteral("/usr/lib/openfoam/openfoam2606/etc/bashrc")
    };
    for (const QString &candidate : exactCandidates) {
        if (QFileInfo::exists(candidate))
            return candidate;
    }

    const auto scanDirs = [](const QString &base, const QString &dirPattern) -> QString {
        QDir dir(base);
        if (!dir.exists())
            return QString();
        QStringList entries = dir.entryList({dirPattern},
                                            QDir::Dirs | QDir::NoDotAndDotDot,
                                            QDir::Name);
        std::sort(entries.begin(), entries.end(), std::greater<QString>());
        for (const QString &entry : entries) {
            const QString candidate =
                QDir(base).filePath(entry + QStringLiteral("/etc/bashrc"));
            if (QFileInfo::exists(candidate))
                return candidate;
        }
        return QString();
    };

    if (const QString found = scanDirs(QStringLiteral("/opt"), QStringLiteral("openfoam*"));
        !found.isEmpty())
        return found;
    if (const QString found = scanDirs(QStringLiteral("/usr/lib/openfoam"), QStringLiteral("*"));
        !found.isEmpty())
        return found;
    if (const QString found = scanDirs(QDir::homePath() + QStringLiteral("/OpenFOAM"),
                                       QStringLiteral("OpenFOAM-v*"));
        !found.isEmpty())
        return found;

    return QString();
}

QString WbRuntime::buildProbeScript(const Config &cfg)
{
    QString script;
    if (!cfg.bashrc.trimmed().isEmpty()) {
        const QString q = shellQuote(cfg.bashrc.trimmed());
        script += QStringLiteral("source ") + q + QStringLiteral(" >/dev/null 2>&1") +
                  QStringLiteral(" || { printf 'OFWB_ERROR: Failed to source OpenFOAM environment: %s\\n' ") +
                  q + QStringLiteral(" >&2; exit 127; }\n");
    }

    // Raw string keeps the shell's $ expansions untouched.
    script += QStringLiteral(R"(echo "WM_PROJECT_VERSION=${WM_PROJECT_VERSION:-unknown}"
echo "WM_PROJECT_DIR=${WM_PROJECT_DIR:-unknown}"
for c in blockMesh checkMesh snappyHexMesh decomposePar simpleFoam icoFoam; do
  p=$(command -v "$c" 2>/dev/null || true)
  if [ -n "$p" ]; then echo "FOUND $c=$p"; fi
done
if command -v blockMesh >/dev/null 2>&1; then
  echo "OFWB_PROBE_OK"
else
  echo "OFWB_PROBE_FAIL: blockMesh is not on PATH"
fi
)");
    return script;
}

bool WbRuntime::probeConfig(const Config &cfg, QString *details, QString *error)
{
    if (details)
        details->clear();
    if (error)
        error->clear();

    const QString script = buildProbeScript(cfg);
    const QString probeHostPath =
        QDir(QDir::tempPath())
            .filePath(QStringLiteral("ofwb-probe-") +
                      QUuid::createUuid().toString(QUuid::WithoutBraces).remove(QLatin1Char('-')) +
                      QStringLiteral(".sh"));
    {
        QFile probeFile(probeHostPath);
        if (!probeFile.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
            if (error)
                *error = QStringLiteral("Could not create temporary probe script: %1")
                             .arg(probeFile.errorString());
            return false;
        }
        probeFile.write(script.toUtf8());
        probeFile.close();
    }

    QString program;
    QStringList args;

    if (cfg.backend == Backend::Wsl && isWindowsHost()) {
        program = QStringLiteral("wsl.exe");
        args = wslBaseArgs(cfg.distro);
        args << QStringLiteral("bash")
             << toRuntimePathForConfig(cfg, probeHostPath);
    } else {
        program = cfg.shell.trimmed().isEmpty() ? QStringLiteral("bash")
                                                : cfg.shell.trimmed();
        args << probeHostPath;
    }

    // WSL can be asleep when the user first tests the environment; a cold
    // start may take well over ten seconds on a busy machine.
    const SyncResult result = runSync(program, args, 30000);
    QFile::remove(probeHostPath);
    const QString text = decodeWslOutput(result.output);
    if (details)
        *details = text;

    if (!result.started) {
        if (error) {
            *error = QStringLiteral("Could not start %1: %2")
                         .arg(program, result.error.isEmpty()
                                             ? QStringLiteral("executable not found")
                                             : result.error);
        }
        return false;
    }
    if (result.timedOut) {
        if (error)
            *error = QStringLiteral("Environment probe timed out after 30 s. "
                                    "If WSL is asleep, run `wsl -d %1 -- true` once and retry.")
                         .arg(cfg.distro.trimmed().isEmpty() ? QStringLiteral("Ubuntu")
                                                              : cfg.distro.trimmed());
        return false;
    }

    if (result.finished && result.exitCode == 0 && text.contains(QStringLiteral("OFWB_PROBE_OK")))
        return true;

    const QStringList lines = text.split(QRegularExpression(QStringLiteral("[\\r\\n]+")),
                                         Qt::SkipEmptyParts);
    QString diagnostic;
    for (const QString &raw : lines) {
        const QString line = raw.trimmed();
        if (line.startsWith(QStringLiteral("OFWB_ERROR:")) ||
            line.startsWith(QStringLiteral("OFWB_PROBE_FAIL:"))) {
            diagnostic = line;
            break;
        }
    }
    if (diagnostic.isEmpty()) {
        if (result.finished && result.exitCode != 0) {
            diagnostic = QStringLiteral("Environment probe exited with code %1.").arg(result.exitCode);
            if (result.exitStatus == QProcess::CrashExit)
                diagnostic = QStringLiteral("Environment probe terminated abnormally.");
        } else {
            diagnostic = QStringLiteral("blockMesh was not found on PATH. "
                                        "Check the OpenFOAM bashrc path and try again.");
        }
    }
    if (error)
        *error = diagnostic;
    return false;
}

bool WbRuntime::probe(QString *details, QString *error) const
{
    return probeConfig(m_config, details, error);
}

void WbRuntime::autoDetect()
{
    // Never overwrite an explicitly configured runtime, even if a transient
    // probe failure occurs (for example WSL is still starting up).  The
    // Settings dialog lets the user re-test or reconfigure it.
    if (m_config.configured) {
        QString details;
        QString error;
        probe(&details, &error);
        return;
    }

    // A previously saved but unverified configuration (for example after
    // editing the Settings dialog and restarting) is worth probing before we
    // fall back to generic discovery.
    if (!m_config.bashrc.trimmed().isEmpty() || !m_config.distro.trimmed().isEmpty()) {
        QString details;
        QString error;
        if (probeConfig(m_config, &details, &error)) {
            m_config.configured = true;
            if (m_config.displayName.trimmed().isEmpty())
                m_config.displayName = versionDisplayName(m_config.bashrc, details);
            saveSettings();
            return;
        }
    }

    Config candidate = m_config;
    if (isWindowsHost()) {
        candidate.backend = Backend::Wsl;
        candidate.shell = QStringLiteral("bash");

        const QStringList distros = listDistros();
        if (!distros.isEmpty()) {
            // Prefer the currently selected distribution if it still exists,
            // otherwise Ubuntu, otherwise the first installed one.
            if (candidate.distro.trimmed().isEmpty() ||
                !distros.contains(candidate.distro.trimmed())) {
                int pick = distros.indexOf(QStringLiteral("Ubuntu"));
                if (pick < 0)
                    pick = 0;
                candidate.distro = distros.at(pick);
            }
            candidate.bashrc = autoDetectBashrc(candidate.distro);
        } else {
            candidate.distro.clear();
            candidate.bashrc = autoDetectBashrc(QString());
        }
    } else {
        candidate.backend = Backend::LocalShell;
        QString shell = qEnvironmentVariable("SHELL").trimmed();
        if (shell.isEmpty())
            shell = QStringLiteral("bash");
        candidate.shell = shell;
        candidate.bashrc = autoDetectBashrc(QString());
    }

    QString details;
    QString error;
    if (probeConfig(candidate, &details, &error)) {
        candidate.configured = true;
        candidate.displayName = versionDisplayName(candidate.bashrc, details);
        m_config = candidate;
        saveSettings();
        return;
    }

    // Record discovered locations for the Settings dialog, but remain honest:
    // a runtime that did not pass the probe is not marked configured.
    candidate.configured = false;
    candidate.displayName.clear();
    m_config = candidate;
    saveSettings();
}

// ---------------------------------------------------------------------------
// Persistent command worker
//
// Wire protocol (all sentinels are ASCII RS = \036 wrapped, no newlines):
//
//   worker -> host   \036OFWB_READY:<pid>\036      bashrc loaded, loop running
//                    \036OFWB_BOOT_FAIL\036        bashrc source failed, exiting 127
//   host -> worker   OFWB_EXEC <id> <pidfile> <base64-script>\n
//   worker -> host   \036OFWB_BEGIN_<id>\036       child process group created
//                    <raw command stdout+stderr bytes>
//                    \036OFWB_END_<id>:<rc>\036    wait() returned rc (143 = SIGTERM)
//
// The worker loop is fed over stdin after `bash --noprofile --norc` starts.
// Commands are only written after READY has been observed, so bash's parser
// cannot read ahead into command traffic.  Each script is evaluated inside a
// background subshell with job control (`set -m`) so the subshell is its own
// process group; stop() signals that group through the pidfile without
// touching the worker.  The worker writes the pidfile from `$!` immediately
// after the fork, which removes the race between stop() and command startup.
// ---------------------------------------------------------------------------

bool WbRuntime::workerSupported() const
{
    if (m_config.backend == Backend::Wsl)
        return isWindowsHost();
    // A POSIX local shell (Linux/macOS) can host the worker; a Windows
    // "local" shell (e.g. Git Bash) keeps the legacy path because stop()
    // cannot signal a process group reliably from the Windows host.
    return !isWindowsHost();
}

bool WbRuntime::canSignalPidFile() const
{
    // WSL pidfiles live in the Linux filesystem and are signalled through a
    // short-lived wsl.exe invocation.  Local POSIX shells can do the same
    // directly.  Windows local shells have no reliable POSIX kill.
    return isWindowsHost() ? (m_config.backend == Backend::Wsl) : true;
}

QString WbRuntime::workerKey() const
{
    if (m_config.backend == Backend::Wsl) {
        return QStringLiteral("wsl|") + m_config.distro.trimmed() +
               QLatin1Char('|') + m_config.bashrc.trimmed();
    }
    QString shell = m_config.shell.trimmed();
    if (shell.isEmpty())
        shell = QStringLiteral("bash");
    return QStringLiteral("local|") + shell + QLatin1Char('|') + m_config.bashrc.trimmed();
}

bool WbRuntime::workerUsable() const
{
    if (legacyModeForced() || !workerSupported())
        return false;
    if (!m_worker || !m_workerReady || m_worker->state() != QProcess::Running)
        return false;
    return m_workerKey == workerKey();
}

QString WbRuntime::workerMode() const
{
    if (legacyModeForced())
        return QStringLiteral("disabled");
    if (!workerSupported())
        return QStringLiteral("unavailable");
    const QString key = workerKey();
    if (m_worker) {
        if (m_workerReady)
            return (m_running && m_runOnWorker) ? QStringLiteral("running")
                                                : QStringLiteral("ready");
        if (!m_workerBlockedKey.isEmpty() && m_workerBlockedKey == m_workerKey)
            return QStringLiteral("boot-failed");
        return QStringLiteral("booting");
    }
    if (!m_workerBlockedKey.isEmpty() && m_workerBlockedKey == key)
        return QStringLiteral("boot-failed");
    return QStringLiteral("available");
}

QString WbRuntime::buildWorkerBootstrap() const
{
    QString script;
    if (!m_config.bashrc.trimmed().isEmpty()) {
        const QString q = shellQuote(m_config.bashrc.trimmed());
        script += QStringLiteral("source ") + q + QStringLiteral(" >/dev/null 2>&1") +
                  QStringLiteral(" || { printf '\\036OFWB_BOOT_FAIL\\036'; exit 127; }\n");
    }
    script += QStringLiteral("printf '\\036OFWB_READY:%d\\036' $$\n");
    // Enable job control once.  In a non-interactive shell this makes every
    // background job its own process group (pgid == $!), which is what stop()
    // needs.  Bash prints job notifications to stderr, which is read and
    // discarded on the host side.
    script += QStringLiteral("set -m\n");
    script += QStringLiteral(R"OFWB(while IFS= read -r line; do
  case "$line" in
    OFWB_EXEC\ *)
      rest=${line#OFWB_EXEC }
      rid=${rest%% *}
      rest=${rest#* }
      pidfile=${rest%% *}
      b64=${rest#* }
      script=$(printf '%s' "$b64" | base64 -d 2>/dev/null) || script=$(printf '%s' "$b64" | base64 -D 2>/dev/null) || { printf '\036OFWB_BEGIN_%s\036OFWB_ERROR: Could not decode command payload.\n\036OFWB_END_%s:126\036' "$rid" "$rid"; continue; }
      printf '\036OFWB_BEGIN_%s\036' "$rid"
      ( eval "$script" ) </dev/null 2>&1 &
      child=$!
      printf '%s\n' "$child" > "$pidfile" 2>/dev/null || true
      # While the command runs, a tiny reader keeps listening on stdin so
      # stop() can send OFWB_STOP / OFWB_KILL over the existing pipe instead
      # of spawning a separate wsl.exe helper (a full WSL round trip that
      # blocks the UI thread).  The main shell stays in `wait`, so short
      # commands report END immediately with no polling delay.  The reader is
      # stopped before END is printed so it can never consume the next EXEC.
      (
        while IFS= read -r ctl; do
          case "$ctl" in
            OFWB_STOP\ *) kill -TERM -"$child" 2>/dev/null || kill -TERM "$child" 2>/dev/null || true ;;
            OFWB_KILL\ *) kill -KILL -"$child" 2>/dev/null || kill -KILL "$child" 2>/dev/null || true ;;
          esac
        done
      ) &
      stopreader=$!
      wait "$child"; rc=$?
      kill "$stopreader" 2>/dev/null || true
      wait "$stopreader" 2>/dev/null || true
      kill -0 -"$child" 2>/dev/null && { kill -TERM -"$child" 2>/dev/null || true; kill -KILL -"$child" 2>/dev/null || true; }
      rm -f "$pidfile" 2>/dev/null || true
      printf '\036OFWB_END_%s:%d\036' "$rid" "$rc"
      ;;
  esac
done
)OFWB");
    return script;
}

QString WbRuntime::buildWorkerScript(const QString &caseRuntimePath,
                                     const QString &command) const
{
    // Unlike buildInnerScript() this does not source the bashrc: the worker
    // already did that once at start-up.
    QString script;
    if (!m_pidFile.isEmpty()) {
        script += QStringLiteral("trap 'rm -f ") + shellQuote(m_pidFile) +
                  QStringLiteral("' EXIT\n");
    }
    const QString caseQ = shellQuote(caseRuntimePath);
    script += QStringLiteral("cd -- ") + caseQ +
              QStringLiteral(" || { printf 'OFWB_ERROR: Case directory not found: %s\\n' ") +
              caseQ + QStringLiteral(" >&2; exit 1; }\n");
    script += command;
    if (!command.endsWith(QLatin1Char('\n')))
        script += QLatin1Char('\n');
    return script;
}

void WbRuntime::startWorker(const QString &key)
{
    m_workerStartedAtMs = QDateTime::currentMSecsSinceEpoch();
    auto *proc = new QProcess(this);
    proc->setProcessChannelMode(QProcess::SeparateChannels);
    m_worker = proc;
    m_workerKey = key;
    m_workerPid = -1;
    m_workerReady = false;
    m_workerPhase = WorkerPhase::Idle;
    m_workerBuffer.clear();
    m_utf8Carry.clear();
    m_workerError.clear();

    connect(proc, &QProcess::readyReadStandardOutput, this, &WbRuntime::onWorkerStdout);
    connect(proc, &QProcess::readyReadStandardError, this, &WbRuntime::onWorkerStderr);
    connect(proc, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished),
            this, &WbRuntime::onWorkerFinished);
    connect(proc, &QProcess::errorOccurred, this, &WbRuntime::onWorkerError);

    if (m_config.backend == Backend::Wsl && isWindowsHost()) {
        QStringList args = wslBaseArgs(m_config.distro);
        args << QStringLiteral("bash") << QStringLiteral("--noprofile")
             << QStringLiteral("--norc");
        proc->start(QStringLiteral("wsl.exe"), args);
    } else {
        QString shell = m_config.shell.trimmed();
        if (shell.isEmpty())
            shell = QStringLiteral("bash");
        proc->start(shell, { QStringLiteral("--noprofile"), QStringLiteral("--norc") });
    }

    // Feed the bootstrap and command loop over stdin; no wsl.exe command-line
    // quoting is involved, so the loop's $variables survive intact.
    const QByteArray bootstrap = buildWorkerBootstrap().toUtf8();
    if (proc->write(bootstrap) != bootstrap.size()) {
        m_workerError = QStringLiteral("Could not send the bootstrap script to the command worker: %1")
                            .arg(proc->errorString());
    }

    // WSL cold starts can take well over ten seconds, so the worker boot
    // timeout is generous; commands issued meanwhile use the legacy path.
    const int bootTimeoutMs = (m_config.backend == Backend::Wsl && isWindowsHost())
                                  ? 30000
                                  : 8000;
    QPointer<QProcess> guard(proc);
    QTimer::singleShot(bootTimeoutMs, this, [this, guard, bootTimeoutMs]() {
        if (!guard || guard.data() != m_worker || m_workerReady)
            return;
        // Parse anything already sitting in the pipe before declaring timeout.
        onWorkerStdout();
        if (!guard || guard.data() != m_worker || m_workerReady)
            return;
        m_workerError = QStringLiteral("The OpenFOAM command worker did not become ready within %1 ms "
                                       "(bashrc: %2).")
                            .arg(bootTimeoutMs)
                            .arg(m_config.bashrc.trimmed());
        emitWorkerDiagnostic(QStringLiteral("boot failed: %1").arg(m_workerError));
        discardWorker(m_workerError, kWorkerBlockedCooldownMs);
    });
}

void WbRuntime::emitWorkerDiagnostic(const QString &message)
{
    if (!diagnosticsEnabled())
        return;
    emit outputReady(QStringLiteral("[worker] ") + message + QLatin1Char('\n'));
}

void WbRuntime::stopKeepAlive()
{
    // If a worker-managed command is still running (destructor without
    // stop()), terminate its process group before tearing the worker down.
    // The destructor path is decisive: TERM first, then KILL, so a solver
    // cannot survive the workbench.
    if (m_running && m_runOnWorker && !m_pidFile.isEmpty() && canSignalPidFile()) {
        killProcessGroupByPidFile(m_pidFile, false, 200);
        killProcessGroupByPidFile(m_pidFile, true, 0);
    }

    if (!m_worker) {
        m_workerKey.clear();
        m_workerPid = -1;
        m_workerReady = false;
        m_workerPhase = WorkerPhase::Idle;
        m_workerBuffer.clear();
        m_utf8Carry.clear();
        return;
    }
    QProcess *proc = m_worker;
    m_worker = nullptr;
    m_workerKey.clear();
    m_workerReady = false;
    m_workerPhase = WorkerPhase::Idle;
    m_workerBuffer.clear();
    m_utf8Carry.clear();
    proc->disconnect(this);
    // Closing stdin lets the non-interactive bash loop exit cleanly once idle;
    // terminate/kill is only a fallback and avoids leaving a WSL process
    // behind.
    proc->closeWriteChannel();
    if (proc->state() != QProcess::NotRunning) {
        if (!proc->waitForFinished(600)) {
            // Closing stdin did not make bash exit (busy/stopped).  Kill the
            // worker bash in the runtime namespace, then the host process.
            killPidInRuntime(m_workerPid, true);
            proc->terminate();
            if (!proc->waitForFinished(500)) {
                proc->kill();
                proc->waitForFinished(300);
            }
        }
    }
    m_workerPid = -1;
    proc->deleteLater();
}

void WbRuntime::discardWorker(const QString &reason, int blockedCooldownMs)
{
    if (!reason.isEmpty())
        m_workerError = reason;
    if (!m_worker)
        return;
    QProcess *proc = m_worker;
    const QString key = m_workerKey;
    m_worker = nullptr;
    m_workerReady = false;
    m_workerKey.clear();
    m_workerPhase = WorkerPhase::Idle;
    m_workerBuffer.clear();
    m_utf8Carry.clear();
    proc->disconnect(this);
    // The worker may be unresponsive (protocol timeout) or stopped; kill its
    // bash process directly so it cannot linger inside WSL after wsl.exe dies.
    killPidInRuntime(m_workerPid, true);
    m_workerPid = -1;
    proc->closeWriteChannel();
    if (proc->state() != QProcess::NotRunning) {
        proc->terminate();
        if (!proc->waitForFinished(300)) {
            proc->kill();
            proc->waitForFinished(300);
        }
    }
    proc->deleteLater();
    if (blockedCooldownMs > 0 && !key.isEmpty()) {
        m_workerBlockedKey = key;
        m_workerBlockedAtMs = QDateTime::currentMSecsSinceEpoch();
    }
}

void WbRuntime::onWorkerStdout()
{
    if (!m_worker)
        return;
    const QByteArray data = m_worker->readAllStandardOutput();
    if (data.isEmpty())
        return;
    m_workerBuffer += data;
    parseWorkerBuffer();
}

void WbRuntime::onWorkerStderr()
{
    if (!m_worker)
        return;
    // The worker's own stderr carries bash job-control notifications such as
    // "[1]+ Terminated ..." and diagnostics.  Drain and discard it so it never
    // mixes into command output and the pipe cannot fill up and block the
    // worker.
    m_worker->readAllStandardError();
}

void WbRuntime::emitWorkerOutput(const QByteArray &bytes)
{
    if (bytes.isEmpty())
        return;
    QByteArray combined = m_utf8Carry;
    combined += bytes;
    m_utf8Carry.clear();

    // Hold back an incomplete trailing UTF-8 sequence so a multi-byte
    // character split across two reads is not turned into replacement chars.
    int keep = 0;
    for (int back = 1; back <= 3 && back <= combined.size(); ++back) {
        const unsigned char c = static_cast<unsigned char>(combined.at(combined.size() - back));
        if ((c & 0xC0) == 0x80)
            continue; // continuation byte: keep looking for the lead byte
        int need = 0;
        if ((c & 0xE0) == 0xC0)
            need = 2;
        else if ((c & 0xF0) == 0xE0)
            need = 3;
        else if ((c & 0xF8) == 0xF0)
            need = 4;
        if (need > 0 && back < need)
            keep = back;
        break;
    }
    if (keep > 0) {
        m_utf8Carry = combined.right(keep);
        combined.chop(keep);
    }
    if (!combined.isEmpty())
        emit outputReady(QString::fromUtf8(combined));
}

void WbRuntime::flushWorkerOutputCarry()
{
    if (m_utf8Carry.isEmpty())
        return;
    const QByteArray tail = m_utf8Carry;
    m_utf8Carry.clear();
    emit outputReady(QString::fromUtf8(tail));
}

void WbRuntime::parseWorkerBuffer()
{
    const QByteArray rs(1, kRs);
    for (;;) {
        if (!m_workerReady) {
            // Boot phase: only the READY / BOOT_FAIL sentinels matter.
            static const QByteArray readyPrefix = rs + "OFWB_READY:";
            static const QByteArray failMark = rs + "OFWB_BOOT_FAIL" + rs;
            const int iReady = m_workerBuffer.indexOf(readyPrefix);
            const int iFail = m_workerBuffer.indexOf(failMark);
            if (iFail >= 0 && (iReady < 0 || iFail < iReady)) {
                m_workerBuffer.remove(0, iFail + failMark.size());
                m_workerReady = false;
                m_workerError = QStringLiteral("Failed to source the OpenFOAM environment: %1")
                                    .arg(m_config.bashrc.trimmed());
                m_workerBlockedKey = m_workerKey;
                m_workerBlockedAtMs = QDateTime::currentMSecsSinceEpoch();
                m_workerBuffer.clear();
                emitWorkerDiagnostic(QStringLiteral("boot failed: %1").arg(m_workerError));
                return;
            }
            if (iReady >= 0) {
                // READY carries the worker bash PID so an unresponsive worker
                // can be killed in the Linux/host namespace even if killing
                // wsl.exe alone would leave it behind.
                const int end = m_workerBuffer.indexOf(kRs, iReady + readyPrefix.size());
                if (end < 0) {
                    if (iReady > 0)
                        m_workerBuffer.remove(0, iReady);
                    return; // wait for the rest of the sentinel
                }
                bool pidOk = false;
                const qint64 pid = m_workerBuffer.mid(iReady + readyPrefix.size(),
                                                      end - (iReady + readyPrefix.size()))
                                       .toLongLong(&pidOk);
                m_workerBuffer.remove(0, end + 1);
                m_workerPid = pidOk ? pid : -1;
                m_workerReady = true;
                m_workerError.clear();
                m_workerBlockedKey.clear();
                emitWorkerDiagnostic(QStringLiteral("ready pid=%1 after %2 ms (bashrc=%3)")
                                         .arg(m_workerPid)
                                         .arg(QDateTime::currentMSecsSinceEpoch() - m_workerStartedAtMs)
                                         .arg(m_config.bashrc.trimmed()));
                continue;
            }
            if (m_workerBuffer.size() > 256)
                m_workerBuffer = m_workerBuffer.right(256);
            return;
        }

        if (m_workerPhase == WorkerPhase::AwaitBegin) {
            if (!m_runOnWorker) {
                m_workerBuffer.clear();
                return;
            }
            const QByteArray beginMark = rs + "OFWB_BEGIN_" + m_runId.toLatin1() + rs;
            const int i = m_workerBuffer.indexOf(beginMark);
            if (i < 0) {
                // Bytes before BEGIN are protocol noise and are discarded.
                const int keep = partialMarkerSuffix(m_workerBuffer, beginMark);
                if (m_workerBuffer.size() > keep)
                    m_workerBuffer = m_workerBuffer.right(keep);
                return;
            }
            m_workerBuffer.remove(0, i + beginMark.size());
            m_workerPhase = WorkerPhase::Streaming;
            // A stop() that raced command start-up already queued OFWB_STOP
            // behind OFWB_EXEC on the worker's stdin; the worker loop reads it
            // as soon as the child has been forked and reports END.  No extra
            // wsl.exe helper is needed here (the fallback in stop() covers a
            // pipe write that failed).
            continue;
        }

        if (m_workerPhase == WorkerPhase::Finishing) {
            const int rsPos = m_workerBuffer.indexOf(kRs);
            if (rsPos < 0) {
                if (m_workerBuffer.size() > 16)
                    m_workerBuffer.clear(); // malformed; avoid unbounded growth
                return;
            }
            const QByteArray digits = m_workerBuffer.left(rsPos);
            m_workerBuffer.remove(0, rsPos + 1);
            m_workerPhase = WorkerPhase::Idle;
            bool ok = false;
            const int rc = digits.toInt(&ok);
            if (!ok) {
                emit outputReady(QStringLiteral("OFWB_ERROR: Malformed exit status from the command worker.\n"));
                finishCurrentRun(-1, true);
            } else {
                finishWorkerRun(rc);
            }
            continue;
        }

        if (m_workerPhase == WorkerPhase::Streaming) {
            const QByteArray endPrefix = rs + "OFWB_END_" + m_runId.toLatin1() + ":";
            const int i = m_workerBuffer.indexOf(endPrefix);
            if (i >= 0) {
                // Bytes before END are command output, forwarded verbatim
                // (no extra newline is inserted).
                emitWorkerOutput(m_workerBuffer.left(i));
                flushWorkerOutputCarry();
                m_workerBuffer.remove(0, i + endPrefix.size());
                m_workerPhase = WorkerPhase::Finishing;
                continue;
            }
            // Emit everything except a possible partial END sentinel at the
            // tail, which is kept until the next read.
            const int keep = partialMarkerSuffix(m_workerBuffer, endPrefix);
            const int emitCount = m_workerBuffer.size() - keep;
            if (emitCount > 0) {
                emitWorkerOutput(m_workerBuffer.left(emitCount));
                m_workerBuffer.remove(0, emitCount);
            }
            return;
        }

        // Ready and idle: nothing should arrive; drop stray bytes.
        if (!m_workerBuffer.isEmpty())
            m_workerBuffer.clear();
        return;
    }
}

void WbRuntime::finishWorkerRun(int exitCode)
{
    // A worker command ended normally (wait() returned rc).  A command killed
    // by a signal reports 128+sig (143 for SIGTERM) and crashed=false; the
    // workbench distinguishes user stops through its own m_stopRequested.
    finishCurrentRun(exitCode, false);
}

void WbRuntime::finishCurrentRun(int exitCode, bool crashed)
{
    const QString label = m_label;
    const bool wasRunning = m_running;
    m_running = false;
    m_stopRequested = false;
    m_runOnWorker = false;
    m_workerPhase = WorkerPhase::Idle;
    m_workerBuffer.clear();
    m_utf8Carry.clear();
    cleanupAfterRun();
    if (wasRunning)
        emit runningChanged(false);
    emit finished(exitCode, crashed, label);
    if (m_workerRestartPending && !m_running) {
        m_workerRestartPending = false;
        warmUp();
    }
}

void WbRuntime::onWorkerFinished(int exitCode, QProcess::ExitStatus status)
{
    auto *proc = qobject_cast<QProcess *>(sender());
    if (!proc || proc != m_worker)
        return;

    proc->readAllStandardError(); // drain; see onWorkerStderr()
    // Flush a final tail that arrived together with the exit notification;
    // it may contain READY, BOOT_FAIL, or a complete END + status.
    const QByteArray tail = proc->readAllStandardOutput();
    if (!tail.isEmpty()) {
        m_workerBuffer += tail;
        parseWorkerBuffer();
    }
    if (m_worker != proc)
        return; // a deferred restart already replaced the worker

    const bool activeRun = m_running && m_runOnWorker;
    const WorkerPhase phase = m_workerPhase;
    const QString key = m_workerKey;
    const bool wasReady = m_workerReady;
    const QString how = (status == QProcess::CrashExit)
                            ? QStringLiteral("crashed")
                            : QStringLiteral("exit code %1").arg(exitCode);

    m_worker = nullptr;
    m_workerPid = -1;
    m_workerReady = false;
    m_workerKey.clear();
    m_workerPhase = WorkerPhase::Idle;
    m_workerBuffer.clear();
    proc->deleteLater();

    if (activeRun) {
        if (phase == WorkerPhase::AwaitBegin && !m_stopRequested) {
            // The command had not started (no BEGIN seen): replay it through
            // the legacy path without duplicating commandStarted /
            // runningChanged(true).
            m_workerError = QStringLiteral("Command worker exited before starting the command (%1).").arg(how);
            m_runOnWorker = false;
            m_workerBuffer.clear();
            m_utf8Carry.clear();
            m_lastRunUsedWorker = false;
            startLegacyRun(true);
            return;
        }
        // Worker died while it owned a running command (or during a stop).
        // Try to clean up the command's process group, then fail the run.
        flushWorkerOutputCarry();
        if (!m_pidFile.isEmpty() && canSignalPidFile())
            killProcessGroupByPidFile(m_pidFile, false, 0);
        m_workerError = QStringLiteral("Command worker terminated unexpectedly (%1).").arg(how);
        emit outputReady(QStringLiteral("OFWB_ERROR: Command worker terminated unexpectedly (%1).\n").arg(how));
        finishCurrentRun(-1, true);
        return;
    }

    // No command was owned by the worker.
    if (!wasReady) {
        if (m_workerBlockedKey != key) {
            m_workerError = QStringLiteral("Command worker exited during start-up (%1).").arg(how);
            emitWorkerDiagnostic(QStringLiteral("worker unavailable: %1").arg(m_workerError));
        }
    } else {
        m_workerError = QStringLiteral("Command worker exited unexpectedly (%1).").arg(how);
        emitWorkerDiagnostic(QStringLiteral("worker unavailable: %1").arg(m_workerError));
    }
    if (m_workerRestartPending && !m_running) {
        m_workerRestartPending = false;
        warmUp();
    }
}

void WbRuntime::onWorkerError(QProcess::ProcessError error)
{
    auto *proc = qobject_cast<QProcess *>(sender());
    if (!proc || proc != m_worker)
        return;
    m_workerError = proc->errorString();
    if (error != QProcess::FailedToStart)
        return; // other errors are followed by finished()

    const bool activeRun = m_running && m_runOnWorker;
    const WorkerPhase phase = m_workerPhase;
    const QString key = m_workerKey;
    m_worker = nullptr;
    m_workerPid = -1;
    m_workerReady = false;
    m_workerKey.clear();
    m_workerPhase = WorkerPhase::Idle;
    m_workerBuffer.clear();
    proc->deleteLater();

    if (!activeRun) {
        if (m_workerBlockedKey != key) {
            m_workerError = QStringLiteral("Command worker failed to start: %1").arg(m_workerError);
            emitWorkerDiagnostic(QStringLiteral("worker unavailable: %1").arg(m_workerError));
        }
        if (m_workerRestartPending && !m_running) {
            m_workerRestartPending = false;
            warmUp();
        }
        return;
    }
    // Defensive: a ready worker should not fail to start, but if it does
    // before acknowledging the command, fall back to the legacy path.
    if (phase == WorkerPhase::AwaitBegin && !m_stopRequested) {
        m_runOnWorker = false;
        m_workerBuffer.clear();
        m_utf8Carry.clear();
        m_lastRunUsedWorker = false;
        startLegacyRun(true);
        return;
    }
    flushWorkerOutputCarry();
    emit outputReady(QStringLiteral("OFWB_ERROR: Command worker failed to start: %1\n").arg(m_workerError));
    finishCurrentRun(-1, true);
}

void WbRuntime::killProcessGroupByPidFile(const QString &pidFile, bool forceKill,
                                          int pidWaitMs)
{
    if (pidFile.isEmpty() || !canSignalPidFile())
        return;
    // wsl.exe on some builds expands `$variables` in `bash -c` arguments, so
    // every non-trivial script (this kill loop, and the command runner) is
    // passed as a temporary script file instead.  The helper optionally waits
    // for the pidfile so stop() can race command start-up safely.
    const int loops = qMax(0, pidWaitMs / 10);
    const QString script =
        QStringLiteral("f=%1\n"
                       "i=0\n"
                       "while [ \"$i\" -lt %3 ]; do\n"
                       "  [ -s \"$f\" ] && break\n"
                       "  i=$((i+1))\n"
                       "  sleep 0.01\n"
                       "done\n"
                       "p=\n"
                       "if [ -s \"$f\" ]; then\n"
                       "  read -r p < \"$f\" 2>/dev/null || true\n"
                       "fi\n"
                       "case \"$p\" in\n"
                       "  ''|*[!0-9]*) exit 0 ;;\n"
                       "esac\n"
                       "kill -%2 -\"$p\" 2>/dev/null || kill -%2 \"$p\" 2>/dev/null || true\n"
                       "exit 0\n")
            .arg(shellQuote(pidFile),
                 forceKill ? QStringLiteral("KILL") : QStringLiteral("TERM"),
                 QString::number(loops));

    runRuntimeScript(script, 3000);
}

void WbRuntime::runRuntimeScript(const QString &script, int timeoutMs)
{
    // Run a short helper script inside the runtime (WSL or local POSIX shell)
    // through a temporary file; see killProcessGroupByPidFile() for why
    // `bash -c` is avoided.
    const QString hostPath =
        QDir(QDir::tempPath())
            .filePath(QStringLiteral("ofwb-helper-") +
                      QUuid::createUuid().toString(QUuid::WithoutBraces).remove(QLatin1Char('-')) +
                      QStringLiteral(".sh"));
    {
        QFile file(hostPath);
        if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate))
            return;
        file.write(script.toUtf8());
        file.close();
    }
    const QString runtimePath = toRuntimePath(hostPath);
    if (m_config.backend == Backend::Wsl && isWindowsHost()) {
        QStringList args = wslBaseArgs(m_config.distro);
        args << QStringLiteral("bash") << QStringLiteral("--noprofile")
             << QStringLiteral("--norc") << runtimePath;
        runSync(QStringLiteral("wsl.exe"), args, timeoutMs);
    } else {
        QString shell = m_config.shell.trimmed();
        if (shell.isEmpty())
            shell = QStringLiteral("bash");
        runSync(shell, { QStringLiteral("--noprofile"), QStringLiteral("--norc"), runtimePath }, timeoutMs);
    }
    QFile::remove(hostPath);
}

void WbRuntime::killPidInRuntime(qint64 pid, bool forceKill)
{
    if (pid <= 1 || !canSignalPidFile())
        return;
    const QString script = QStringLiteral("kill -%1 %2 2>/dev/null || true\n")
                               .arg(forceKill ? QStringLiteral("KILL") : QStringLiteral("TERM"))
                               .arg(pid);
    runRuntimeScript(script, 3000);
}

void WbRuntime::warmUp()
{
    if (!workerSupported() || legacyModeForced()) {
        // Never tear down a worker while it is executing a command.
        if (m_worker && !(m_running && m_runOnWorker)) {
            if (m_running)
                m_workerRestartPending = true;
            else
                stopKeepAlive();
        }
        return;
    }

    const QString key = workerKey();
    if (m_worker && m_workerKey == key && m_worker->state() != QProcess::NotRunning)
        return; // already booting, ready or running a command
    if (m_worker) {
        if (m_running && m_runOnWorker) {
            // Configuration changed while the worker owns a command: keep the
            // current command alive and restart the worker once it finishes.
            m_workerRestartPending = true;
            if (diagnosticsEnabled())
                emitWorkerDiagnostic(QStringLiteral("configuration changed: worker restart deferred until the running command finishes"));
            return;
        }
        stopKeepAlive();
    }

    if (!m_workerBlockedKey.isEmpty() && m_workerBlockedKey == key) {
        const qint64 elapsed = QDateTime::currentMSecsSinceEpoch() - m_workerBlockedAtMs;
        if (elapsed < kWorkerBlockedCooldownMs)
            return; // recent boot failure: stay on the legacy path for now
        m_workerBlockedKey.clear();
    }
    startWorker(key);
}

// ---------------------------------------------------------------------------
// Path handling
// ---------------------------------------------------------------------------

QString WbRuntime::shellQuote(const QString &value)
{
    if (value.isEmpty())
        return QStringLiteral("''");
    QString escaped = value;
    escaped.replace(QLatin1Char('\''), QStringLiteral("'\\''"));
    return QLatin1Char('\'') + escaped + QLatin1Char('\'');
}

QString WbRuntime::toRuntimePath(const QString &localPath) const
{
    return toRuntimePathForConfig(m_config, localPath);
}

QString WbRuntime::toRuntimePathForConfig(const Config &config,
                                          const QString &localPath)
{
    if (localPath.trimmed().isEmpty())
        return QString();

    const QString clean = QDir::cleanPath(localPath);

    if (config.backend == Backend::Wsl) {
        if (isWindowsHost()) {
            // Fast path: absolute drive paths map directly to /mnt/<drive>/...
            // (same result as `wslpath -a -u`, without paying for an extra
            // wsl.exe invocation before every console command).
            QString slashPath = clean;
            slashPath.replace(QLatin1Char('\\'), QLatin1Char('/'));
            if (slashPath.size() >= 2 && slashPath.at(0).isLetter()
                && slashPath.at(1) == QLatin1Char(':')
                && (slashPath.size() == 2 || slashPath.at(2) == QLatin1Char('/'))) {
                const QChar drive = slashPath.at(0).toLower();
                QString rest = slashPath.mid(2);
                if (rest.isEmpty())
                    rest = QStringLiteral("/");
                return QStringLiteral("/mnt/") + drive + rest;
            }
            QStringList args = wslBaseArgs(config.distro);
            args << QStringLiteral("wslpath") << QStringLiteral("-a") << QStringLiteral("-u")
                 << clean;
            const SyncResult result = runSync(QStringLiteral("wsl.exe"), args, 4000);
            if (result.started && result.finished && result.exitCode == 0) {
                const QString converted = decodeWslOutput(result.output).trimmed();
                if (!converted.isEmpty() && converted.startsWith(QLatin1Char('/')))
                    return converted;
            }
        }

        // Fallback: D:\dir\case -> /mnt/d/dir/case
        QString path = clean;
        path.replace(QLatin1Char('\\'), QLatin1Char('/'));
        if (path.size() >= 2 && path.at(1) == QLatin1Char(':')) {
            const QChar drive = path.at(0).toLower();
            QString rest = path.mid(2);
            if (!rest.startsWith(QLatin1Char('/')))
                rest.prepend(QLatin1Char('/'));
            return QStringLiteral("/mnt/") + drive + rest;
        }
        if (path.startsWith(QStringLiteral("//"))) {
            // UNC path: let WSL see the share under /mnt/unc if wslpath failed.
            return path;
        }
        return path;
    }

    return QDir::fromNativeSeparators(clean);
}

// ---------------------------------------------------------------------------
// Script construction
// ---------------------------------------------------------------------------

QString WbRuntime::buildOuterScript(const QString &innerScript) const
{
    // Run the command in a new session/process group.  The leader writes its
    // PID to a pidfile before exec'ing bash for the actual work, so stop() can
    // signal the whole group (`kill -TERM -PGID`).
    //
    // `setsid bash -c 'echo $$ > "$1"; shift; exec "$@"' -- <pidfile> bash -c <inner>`
    // gives: $0 = "--", $1 = pidfile, then after shift $1 = "bash", $2 = "-c",
    // $3 = inner script.
    QString script;
    script += QStringLiteral("if command -v setsid >/dev/null 2>&1; then\n");
    script += QStringLiteral("  setsid bash -c 'echo $$ > \"$1\"; shift; exec \"$@\"' -- ")
              + shellQuote(m_pidFile) + QStringLiteral(" bash -c ")
              + shellQuote(innerScript) + QStringLiteral(" </dev/null\n");
    script += QStringLiteral("else\n");
    script += QStringLiteral("  bash -c ") + shellQuote(innerScript) + QStringLiteral(" </dev/null\n");
    script += QStringLiteral("fi\n");
    return script;
}

bool WbRuntime::writeRunScript(const QString &content,
                               QString *runtimeScriptPath,
                               QString *error)
{
    if (runtimeScriptPath)
        runtimeScriptPath->clear();
    if (error)
        error->clear();

    // Writing the runner to a temporary file avoids fragile multi-line
    // argument forwarding through wsl.exe.  The file is executed as
    // `bash <file>` and removed once the process finishes.
    const QString fileName =
        QStringLiteral("ofwb-run-") + m_runId + QStringLiteral(".sh");
    const QString hostPath = QDir(QDir::tempPath()).filePath(fileName);
    QFile file(hostPath);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        if (error)
            *error = QStringLiteral("Could not create temporary runner script: %1")
                         .arg(file.errorString());
        return false;
    }
    QByteArray bytes = content.toUtf8();
    if (!bytes.endsWith('\n'))
        bytes.append('\n');
    const qint64 written = file.write(bytes);
    file.close();
    if (written != bytes.size()) {
        if (error)
            *error = QStringLiteral("Could not write temporary runner script.");
        QFile::remove(hostPath);
        return false;
    }

    m_scriptFile = hostPath;
    const QString runtimeScriptPathForHost = toRuntimePath(hostPath);
    if (runtimeScriptPath)
        *runtimeScriptPath = runtimeScriptPathForHost;
    return true;
}

QString WbRuntime::buildInnerScript(const QString &caseRuntimePath,
                                    const QString &command) const
{
    QString script;

    // Clean up the pidfile when this shell exits normally.
    if (!m_pidFile.isEmpty()) {
        script += QStringLiteral("trap 'rm -f ") + shellQuote(m_pidFile) +
                  QStringLiteral("' EXIT\n");
    }

    if (!m_config.bashrc.trimmed().isEmpty()) {
        const QString q = shellQuote(m_config.bashrc.trimmed());
        script += QStringLiteral("source ") + q + QStringLiteral(" >/dev/null 2>&1") +
                  QStringLiteral(" || { printf 'OFWB_ERROR: Failed to source OpenFOAM environment: %s\\n' ") +
                  q + QStringLiteral(" >&2; exit 127; }\n");
    }

    const QString caseQ = shellQuote(caseRuntimePath);
    script += QStringLiteral("cd -- ") + caseQ +
              QStringLiteral(" || { printf 'OFWB_ERROR: Case directory not found: %s\\n' ") +
              caseQ + QStringLiteral(" >&2; exit 1; }\n");
    script += command;
    if (!command.endsWith(QLatin1Char('\n')))
        script += QLatin1Char('\n');
    return script;
}

// ---------------------------------------------------------------------------
// Execution
// ---------------------------------------------------------------------------

bool WbRuntime::startWorkerRun()
{
    m_runOnWorker = true;
    m_workerPhase = WorkerPhase::AwaitBegin;
    m_workerBuffer.clear();
    m_utf8Carry.clear();

    const QString script = buildWorkerScript(m_caseRuntimeDir, m_pendingCommand);
    const QByteArray payload = script.toUtf8().toBase64();
    QByteArray line;
    line.reserve(payload.size() + 96);
    line += "OFWB_EXEC ";
    line += m_runId.toLatin1();
    line += ' ';
    line += m_pidFile.toLatin1();
    line += ' ';
    line += payload;
    line += '\n';

    const qint64 written = m_worker->write(line);
    if (written != line.size()) {
        m_workerError = QStringLiteral("Could not send the command to the persistent command worker.");
        m_runOnWorker = false;
        m_workerPhase = WorkerPhase::Idle;
        m_workerBuffer.clear();
        m_lastRunUsedWorker = false;
        discardWorker(m_workerError, 0);
        return false;
    }
    m_lastRunUsedWorker = true;

    // If a worker that was ready does not acknowledge the command (for example
    // it wedged on an additional rc file), replay the command through the
    // legacy path instead of losing it.  The timeout only starts once the
    // worker has been handed the payload; normal acknowledgements take ~1 ms.
    const QString runId = m_runId;
    QPointer<QProcess> guard(m_worker);
    QTimer::singleShot(kWorkerBeginTimeoutMs, this, [this, runId, guard]() {
        if (!m_running || !m_runOnWorker || m_runId != runId
            || m_workerPhase != WorkerPhase::AwaitBegin)
            return;
        if (!guard || guard.data() != m_worker)
            return;
        onWorkerStdout(); // parse anything already buffered before timing out
        if (!m_running || !m_runOnWorker || m_runId != runId
            || m_workerPhase != WorkerPhase::AwaitBegin)
            return;
        m_workerError = QStringLiteral("The command worker did not acknowledge the command within %1 ms.")
                            .arg(kWorkerBeginTimeoutMs);
        discardWorker(m_workerError, kWorkerBlockedCooldownMs);
        if (m_stopRequested) {
            emit outputReady(QStringLiteral("OFWB_ERROR: Command worker stopped responding before the command started.\n"));
            finishCurrentRun(-1, true);
            return;
        }
        // No BEGIN was emitted, so the command never started in the worker:
        // run it through the legacy path.  commandStarted and
        // runningChanged(true) have already been emitted once.
        m_runOnWorker = false;
        m_workerPhase = WorkerPhase::Idle;
        m_workerBuffer.clear();
        m_utf8Carry.clear();
        m_lastRunUsedWorker = false;
        startLegacyRun(true);
    });
    return true;
}

void WbRuntime::startLegacyRun(bool alreadyRunning)
{
    if (alreadyRunning && diagnosticsEnabled()) {
        emitWorkerDiagnostic(QStringLiteral("dispatch via=legacy run=%1 (protocol fallback; worker ready=%2, mode=%3, error=%4)")
                                 .arg(m_runId)
                                 .arg(m_workerReady ? 1 : 0)
                                 .arg(workerMode())
                                 .arg(m_workerError.isEmpty() ? QStringLiteral("-") : m_workerError));
    }
    m_runOnWorker = false;
    m_workerPhase = WorkerPhase::Idle;
    m_lastRunUsedWorker = false;

    const QString innerScript = buildInnerScript(m_caseRuntimeDir, m_pendingCommand);
    const QString outerScript = buildOuterScript(innerScript);

    QString runtimeScriptPath;
    QString scriptError;
    if (!writeRunScript(outerScript, &runtimeScriptPath, &scriptError)) {
        emit outputReady(QStringLiteral("OFWB_ERROR: %1\n").arg(scriptError));
        finishCurrentRun(-1, true);
        return;
    }

    auto *proc = new QProcess(this);
    m_process = proc;
    proc->setProcessChannelMode(QProcess::MergedChannels);

    connect(proc, &QProcess::readyReadStandardOutput, this, [this, proc]() {
        if (m_process != proc)
            return;
        const QByteArray data = proc->readAllStandardOutput();
        if (!data.isEmpty())
            emit outputReady(QString::fromUtf8(data));
    });
    connect(proc, &QProcess::readyReadStandardError, this, [this, proc]() {
        if (m_process != proc)
            return;
        const QByteArray data = proc->readAllStandardError();
        if (!data.isEmpty())
            emit outputReady(QString::fromUtf8(data));
    });
    connect(proc,
            QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished),
            this,
            &WbRuntime::handleProcessFinished);
    connect(proc, &QProcess::errorOccurred, this, &WbRuntime::handleProcessError);

    if (!alreadyRunning) {
        m_running = true;
        emit runningChanged(true);
    }

    if (m_config.backend == Backend::Wsl && isWindowsHost()) {
        QStringList args = wslBaseArgs(m_config.distro);
        args << QStringLiteral("bash") << runtimeScriptPath;
        proc->start(QStringLiteral("wsl.exe"), args);
    } else {
        QString shell = m_config.shell.trimmed();
        if (shell.isEmpty())
            shell = QStringLiteral("bash");
        proc->start(shell, {runtimeScriptPath});
    }
}

void WbRuntime::run(const QString &caseDir, const QString &command, const QString &label)
{
    const QString cmd = command.trimmed();
    const QString displayLabel = label.trimmed().isEmpty() ? cmd : label.trimmed();
    m_lastRunUsedWorker = false;

    if (m_running || m_process) {
        emit outputReady(QStringLiteral("OFWB: A command is already running. "
                                        "Stop it before starting another one.\n"));
        return;
    }

    if (cmd.isEmpty()) {
        emit commandStarted(displayLabel, cmd);
        emit outputReady(QStringLiteral("OFWB_ERROR: No command was provided.\n"));
        emit finished(-1, true, displayLabel);
        return;
    }

    // Make sure the persistent worker is warm; this is a cheap no-op once it
    // is ready and restarts it when the runtime configuration changed.
    if (m_config.configured)
        warmUp();

    const QString cleanCase = QDir::cleanPath(caseDir);
    if (cleanCase.isEmpty() || !QFileInfo(cleanCase).isDir()) {
        emit commandStarted(displayLabel, cmd);
        emit outputReady(QStringLiteral("OFWB_ERROR: Case directory not found: %1\n").arg(cleanCase));
        emit finished(-1, true, displayLabel);
        return;
    }

    m_runId = QUuid::createUuid().toString(QUuid::WithoutBraces);
    m_runId.remove(QLatin1Char('-'));
    m_pidFile = QStringLiteral("/tmp/ofwb-") + m_runId + QStringLiteral(".pid");
    m_caseDir = cleanCase;
    m_caseRuntimeDir = toRuntimePath(cleanCase);
    m_pendingCommand = cmd;
    m_label = displayLabel;
    m_stopRequested = false;
    m_runOnWorker = false;
    m_workerPhase = WorkerPhase::Idle;
    m_workerBuffer.clear();
    m_utf8Carry.clear();
    m_lastRunUsedWorker = false;

    emit commandStarted(displayLabel, cmd);

    if (workerUsable() && startWorkerRun()) {
        m_running = true;
        emit runningChanged(true);
        // Building the diagnostic string + workerMode() is only worth it when
        // the opt-in diagnostics are enabled; this is the per-command hot path.
        if (diagnosticsEnabled()) {
            emitWorkerDiagnostic(QStringLiteral("dispatch via=worker run=%1 pid=%2 (mode=%3, warmup_age_ms=%4)")
                                     .arg(m_runId)
                                     .arg(m_workerPid)
                                     .arg(workerMode())
                                     .arg(QDateTime::currentMSecsSinceEpoch() - m_workerStartedAtMs));
        }
        return;
    }

    // Worker not ready (cold start, still booting, boot failed, forced legacy)
    // or the payload could not be delivered: use the legacy path.
    if (diagnosticsEnabled()) {
        emitWorkerDiagnostic(QStringLiteral("dispatch via=legacy run=%1 (worker ready=%2, mode=%3, warmup_age_ms=%4, error=%5)")
                                 .arg(m_runId)
                                 .arg(m_workerReady ? 1 : 0)
                                 .arg(workerMode())
                                 .arg(m_workerStartedAtMs > 0
                                          ? (QDateTime::currentMSecsSinceEpoch() - m_workerStartedAtMs)
                                          : -1)
                                 .arg(m_workerError.isEmpty() ? QStringLiteral("-") : m_workerError));
    }
    startLegacyRun(false);
}

void WbRuntime::stop()
{
    if (!m_running)
        return;

    m_stopRequested = true;

    if (m_runOnWorker) {
        // The worker must survive the stop.  Signal the command's process
        // group over the worker's existing stdin pipe (the worker loop listens
        // for control lines while the command runs).  This is a short write
        // that returns immediately: no extra wsl.exe, no temp helper script,
        // no blocking waitForFinished() on the UI thread.  The worker's `wait`
        // then returns 128+SIGTERM (143) and reports END, which emits
        // finished().  The pidfile helper is only used if the pipe write
        // fails (for example a worker that is already shutting down).
        const bool stopSent = sendWorkerStop(false);
        if (!stopSent && !m_pidFile.isEmpty())
            killProcessGroupByPidFile(m_pidFile, false, kPidPollMs);

        // A solver may trap/ignore SIGTERM.  Escalate to SIGKILL over the same
        // pipe; if the worker itself is wedged and cannot consume stdin, the
        // pidfile helper still kills the command's process group.  If the
        // worker never reports back, abandon it so the UI is never left
        // waiting forever.
        const QString runId = m_runId;
        QPointer<QProcess> guard(m_worker);
        QTimer::singleShot(kStopEscalateMs, this, [this, runId, guard]() {
            if (!m_running || !m_runOnWorker || m_runId != runId || !m_stopRequested)
                return;
            const bool killSent = sendWorkerStop(true);
            QTimer::singleShot(killSent ? kStopKillFallbackMs : 0, this, [this, runId]() {
                if (!m_running || !m_runOnWorker || m_runId != runId || !m_stopRequested)
                    return;
                if (!m_pidFile.isEmpty())
                    killProcessGroupByPidFile(m_pidFile, true, 0);
            });
        });
        QTimer::singleShot(kStopEscalateMs * 2, this, [this, runId, guard]() {
            if (!m_running || !m_runOnWorker || m_runId != runId || !m_stopRequested)
                return;
            m_workerError = QStringLiteral("The command did not stop in time; the command worker was abandoned.");
            emit outputReady(QStringLiteral("OFWB_ERROR: Command did not stop in time; the command worker was restarted.\n"));
            if (m_worker && guard && guard.data() == m_worker)
                discardWorker(m_workerError, kWorkerBlockedCooldownMs);
            finishCurrentRun(-1, true);
        });
        return;
    }

    // Legacy path: signal the process group first (a new wsl.exe termination
    // alone would leave the Linux solver running), then terminate the
    // per-command process as before.  The kill helper uses a temporary script
    // file because wsl.exe mangles `$variables` in `bash -c` arguments.
    QPointer<QProcess> proc = m_process;
    if (!m_pidFile.isEmpty())
        killProcessGroupByPidFile(m_pidFile, false, kPidPollMs);
    if (!proc)
        return;

    if (proc->state() != QProcess::NotRunning) {
        proc->terminate();
        if (!proc->waitForFinished(1500)) {
            proc->kill();
            proc->waitForFinished(500);
        }
    }
}

bool WbRuntime::sendWorkerStop(bool forceKill)
{
    // Control lines travel over the same stdin pipe as OFWB_EXEC, so they are
    // ordered with respect to command dispatch and cost no extra process.
    if (!m_worker || m_worker->state() != QProcess::Running || m_runId.isEmpty())
        return false;
    QByteArray line = forceKill ? "OFWB_KILL " : "OFWB_STOP ";
    line += m_runId.toLatin1();
    line += '\n';
    return m_worker->write(line) == line.size();
}

// ---------------------------------------------------------------------------
// QProcess callbacks
// ---------------------------------------------------------------------------

void WbRuntime::handleProcessFinished(int exitCode, QProcess::ExitStatus status)
{
    auto *proc = qobject_cast<QProcess *>(sender());
    if (!proc || proc != m_process)
        return;

    // Flush any tail that arrived together with the exit notification.
    const QByteArray tail = proc->readAll();
    if (!tail.isEmpty())
        emit outputReady(QString::fromUtf8(tail));

    const bool crashed = (status == QProcess::CrashExit);

    m_process = nullptr;
    proc->deleteLater();
    finishCurrentRun(exitCode, crashed);
}

void WbRuntime::handleProcessError(QProcess::ProcessError error)
{
    auto *proc = qobject_cast<QProcess *>(sender());
    if (!proc || proc != m_process)
        return;

    if (error != QProcess::FailedToStart)
        return; // Other errors are reflected through finished().

    const QString program = proc->program();
    const QString reason = proc->errorString();

    emit outputReady(QStringLiteral("OFWB_ERROR: Failed to start %1: %2\n")
                         .arg(program, reason));

    m_process = nullptr;
    proc->deleteLater();
    finishCurrentRun(-1, true);
}

void WbRuntime::cleanupAfterRun()
{
    // For local execution the pidfile lives on this machine and can be removed
    // directly.  For WSL the inner shell removes it on exit.
    if (m_config.backend == Backend::LocalShell && !isWindowsHost() && !m_pidFile.isEmpty())
        QFile::remove(m_pidFile);
    if (!m_scriptFile.isEmpty()) {
        QFile::remove(m_scriptFile);
        m_scriptFile.clear();
    }
}
