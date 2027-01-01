#include "wbruntime.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QPointer>
#include <QRegularExpression>
#include <QSettings>
#include <QThread>
#include <QUuid>
#include <algorithm>

// ---------------------------------------------------------------------------
// Small process helpers
// ---------------------------------------------------------------------------

namespace
{

bool isWindowsHost()
{
#ifdef Q_OS_WIN
    return true;
#else
    return false;
#endif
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

void WbRuntime::stopKeepAlive()
{
    if (!m_keepAlive) {
        m_keepAliveKey.clear();
        return;
    }
    QProcess *proc = m_keepAlive;
    m_keepAlive = nullptr;
    m_keepAliveKey.clear();
    proc->disconnect(this);
    // Closing stdin lets the non-interactive bash exit cleanly; terminate/kill
    // is only a fallback and avoids leaving a WSL process behind.
    proc->closeWriteChannel();
    if (proc->state() != QProcess::NotRunning) {
        proc->terminate();
        if (!proc->waitForFinished(500)) {
            proc->kill();
            proc->waitForFinished(300);
        }
    }
    proc->deleteLater();
}

void WbRuntime::warmUp()
{
    const bool wsl = (m_config.backend == Backend::Wsl && isWindowsHost());
    QString shell = m_config.shell.trimmed();
    if (shell.isEmpty())
        shell = QStringLiteral("bash");
    const QString key = wsl ? QStringLiteral("wsl:") + m_config.distro.trimmed()
                            : QStringLiteral("local:") + shell;
    if (m_keepAlive) {
        if (m_keepAliveKey == key && m_keepAlive->state() != QProcess::NotRunning)
            return;
        stopKeepAlive();
    }

    auto *proc = new QProcess(this);
    proc->setProcessChannelMode(QProcess::MergedChannels);
    m_keepAlive = proc;
    m_keepAliveKey = key;
    connect(proc, &QProcess::readyReadStandardOutput, this, [proc]() { proc->readAll(); });
    connect(proc, &QProcess::readyReadStandardError, this, [proc]() { proc->readAll(); });
    connect(proc, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this,
            [this, proc](int, QProcess::ExitStatus) {
                if (m_keepAlive == proc) {
                    m_keepAlive = nullptr;
                    m_keepAliveKey.clear();
                }
                proc->deleteLater();
            });
    connect(proc, &QProcess::errorOccurred, this, [this, proc](QProcess::ProcessError) {
        if (m_keepAlive == proc && proc->state() == QProcess::NotRunning) {
            m_keepAlive = nullptr;
            m_keepAliveKey.clear();
            proc->deleteLater();
        }
    });

    if (wsl) {
        QStringList args = wslBaseArgs(m_config.distro);
        args << QStringLiteral("bash") << QStringLiteral("--noprofile") << QStringLiteral("--norc");
        proc->start(QStringLiteral("wsl.exe"), args);
    } else {
        proc->start(shell, { QStringLiteral("--noprofile"), QStringLiteral("--norc") });
    }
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
              + shellQuote(innerScript) + QStringLiteral("\n");
    script += QStringLiteral("else\n");
    script += QStringLiteral("  bash -c ") + shellQuote(innerScript) + QStringLiteral("\n");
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
    m_scriptRuntimePath = toRuntimePath(hostPath);
    if (runtimeScriptPath)
        *runtimeScriptPath = m_scriptRuntimePath;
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

void WbRuntime::run(const QString &caseDir, const QString &command, const QString &label)
{
    const QString cmd = command.trimmed();
    const QString displayLabel = label.trimmed().isEmpty() ? cmd : label.trimmed();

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

    // Make sure the distro is awake; this is a no-op when the keep-alive bash
    // is already running.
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
    m_lastCommand = cmd;
    m_stopRequested = false;

    emit commandStarted(displayLabel, cmd);

    const QString innerScript = buildInnerScript(m_caseRuntimeDir, cmd);
    const QString outerScript = buildOuterScript(innerScript);

    QString runtimeScriptPath;
    QString scriptError;
    if (!writeRunScript(outerScript, &runtimeScriptPath, &scriptError)) {
        emit outputReady(QStringLiteral("OFWB_ERROR: %1\n").arg(scriptError));
        emit finished(-1, true, displayLabel);
        return;
    }

    m_process = new QProcess(this);
    m_process->setProcessChannelMode(QProcess::MergedChannels);

    connect(m_process, &QProcess::readyReadStandardOutput, this, [this]() {
        if (!m_process)
            return;
        const QByteArray data = m_process->readAllStandardOutput();
        if (!data.isEmpty())
            emit outputReady(QString::fromUtf8(data));
    });
    connect(m_process, &QProcess::readyReadStandardError, this, [this]() {
        if (!m_process)
            return;
        const QByteArray data = m_process->readAllStandardError();
        if (!data.isEmpty())
            emit outputReady(QString::fromUtf8(data));
    });
    connect(m_process,
            QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished),
            this,
            &WbRuntime::handleProcessFinished);
    connect(m_process, &QProcess::errorOccurred, this, &WbRuntime::handleProcessError);

    m_running = true;
    emit runningChanged(true);

    if (m_config.backend == Backend::Wsl && isWindowsHost()) {
        QStringList args = wslBaseArgs(m_config.distro);
        args << QStringLiteral("bash") << runtimeScriptPath;
        m_process->start(QStringLiteral("wsl.exe"), args);
    } else {
        QString shell = m_config.shell.trimmed();
        if (shell.isEmpty())
            shell = QStringLiteral("bash");
        m_process->start(shell, {runtimeScriptPath});
    }
}

void WbRuntime::stop()
{
    if (!m_process || !m_running)
        return;

    m_stopRequested = true;
    QPointer<QProcess> proc = m_process;

    // Ask the runtime to signal the whole process group first.  This matters
    // for WSL, where terminating wsl.exe alone would otherwise leave the Linux
    // solver running.
    if (!m_pidFile.isEmpty()) {
        const QString pidQ = shellQuote(m_pidFile);
        const QString killScript =
            QStringLiteral("if [ -f %1 ]; then\n"
                           "  p=$(cat %1 2>/dev/null || true)\n"
                           "  if [ -n \"$p\" ]; then\n"
                           "    kill -TERM -\"$p\" 2>/dev/null || kill -TERM \"$p\" 2>/dev/null || true\n"
                           "  fi\n"
                           "fi\n")
                .arg(pidQ);

        if (m_config.backend == Backend::Wsl && isWindowsHost()) {
            QStringList args = wslBaseArgs(m_config.distro);
            args << QStringLiteral("bash") << QStringLiteral("-lc") << killScript;
            runSync(QStringLiteral("wsl.exe"), args, 3000);
        } else if (!isWindowsHost()) {
            runSync(QStringLiteral("bash"), {QStringLiteral("-lc"), killScript}, 2000);
        }
        // Windows local shell (e.g. Git Bash) has no reliable POSIX kill; the
        // host QProcess termination below is the fallback.
    }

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
    const QString label = m_label;

    m_process = nullptr;
    m_running = false;
    m_stopRequested = false;
    proc->deleteLater();
    cleanupAfterRun();

    emit runningChanged(false);
    emit finished(exitCode, crashed, label);
}

void WbRuntime::handleProcessError(QProcess::ProcessError error)
{
    auto *proc = qobject_cast<QProcess *>(sender());
    if (!proc || proc != m_process)
        return;

    if (error != QProcess::FailedToStart)
        return; // Other errors are reflected through finished().

    const QString label = m_label;
    const QString program = proc->program();
    const QString reason = proc->errorString();

    emit outputReady(QStringLiteral("OFWB_ERROR: Failed to start %1: %2\n")
                         .arg(program, reason));

    m_process = nullptr;
    m_running = false;
    m_stopRequested = false;
    proc->deleteLater();
    cleanupAfterRun();

    emit runningChanged(false);
    emit finished(-1, true, label);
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
        m_scriptRuntimePath.clear();
    }
}
