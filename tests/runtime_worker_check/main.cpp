// ---------------------------------------------------------------------------
// runtime_worker_check — self-contained checks for the WbRuntime persistent
// command worker (and the legacy fallback path).
//
// Build variants
//   runtime_worker_check  : compiled against src/wbruntime.cpp (new runtime)
//   runtime_legacy_check  : compiled against legacy/wbruntime.cpp, a frozen
//                           copy of the pre-worker implementation, used only
//                           as the old-implementation benchmark baseline.
//
// Modes (runtime_worker_check):
//   --mode=functional         worker path: readiness, streaming, exit codes,
//                             OpenFOAM commands, stop/cleanup, error paths
//   --mode=functional-legacy  the same core checks with OFWB_RUNTIME_LEGACY=1
//   --mode=bench              hot latency of echo/pwd/ls through the worker
//   --mode=bench-legacy       hot latency through the legacy path
//   --mode=all                everything above in one process
//
// Modes (runtime_legacy_check):
//   --mode=bench  --mode=stop  --mode=all
//
// Exit code is 0 only when every check passed.  All log lines are ASCII
// (non-ASCII command output is escaped) so the Windows console code page does
// not corrupt the report.
// ---------------------------------------------------------------------------

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QList>
#include <QProcess>
#include <QRegularExpression>
#include <QSet>
#include <QStringList>
#include <QTextStream>
#include <QThread>
#include <QTimer>
#include <QUuid>
#include <algorithm>
#include <functional>

#include "wbruntime.h"

#ifdef RUNTIME_LEGACY_BUILD
static constexpr bool kNewRuntime = false;
#else
static constexpr bool kNewRuntime = true;
#endif

// ---------------------------------------------------------------------------
// Output / assertions
// ---------------------------------------------------------------------------

struct TestCtx
{
    QTextStream &out;
    int passed = 0;
    int failed = 0;
    QStringList failures;

    bool check(bool condition, const QString &name, const QString &detail = QString())
    {
        if (condition) {
            ++passed;
            out << "[PASS] " << name;
        } else {
            ++failed;
            failures << name;
            out << "[FAIL] " << name;
        }
        if (!detail.isEmpty())
            out << "  {" << detail << "}";
        out << "\n";
        out.flush();
        return condition;
    }
};

// ASCII-only escaping for logs (keeps the console code page out of the way).
static QString esc(const QString &text, int maxLen = 300)
{
    QString result;
    const int limit = qMin(text.size(), maxLen);
    for (int i = 0; i < limit; ++i) {
        const QChar c = text.at(i);
        const ushort u = c.unicode();
        if (c == QLatin1Char('\n'))
            result += QStringLiteral("\\n");
        else if (c == QLatin1Char('\r'))
            result += QStringLiteral("\\r");
        else if (c == QLatin1Char('\t'))
            result += QStringLiteral("\\t");
        else if (u >= 0x20 && u < 0x7f)
            result += c;
        else if (u == 0x1e)
            result += QStringLiteral("<RS>");
        else if (u < 0x100)
            result += QStringLiteral("\\x%1").arg(int(u), 2, 16, QLatin1Char('0'));
        else
            result += QStringLiteral("\\u%1").arg(int(u), 4, 16, QLatin1Char('0'));
    }
    if (text.size() > limit)
        result += QStringLiteral("...(+%1 chars)").arg(text.size() - limit);
    return result;
}

static QString uuidShort()
{
    return QUuid::createUuid().toString(QUuid::WithoutBraces).remove(QLatin1Char('-')).left(12);
}

static WbRuntime::Config makeConfig()
{
    WbRuntime::Config cfg;
    cfg.backend = WbRuntime::Backend::Wsl;
    cfg.distro = QStringLiteral("Ubuntu");
    cfg.bashrc = QStringLiteral("/home/chen/OpenFOAM/OpenFOAM-v2206/etc/bashrc");
    cfg.shell = QStringLiteral("bash");
    cfg.configured = true;
    cfg.displayName = QStringLiteral("OpenFOAM v2206");
    return cfg;
}

// ---------------------------------------------------------------------------
// Event-loop helpers
// ---------------------------------------------------------------------------

static bool waitUntil(const std::function<bool()> &predicate, int timeoutMs)
{
    QElapsedTimer timer;
    timer.start();
    while (!predicate()) {
        if (timer.elapsed() >= timeoutMs)
            return false;
        QEventLoop loop;
        QTimer tick;
        tick.setSingleShot(true);
        QObject::connect(&tick, &QTimer::timeout, &loop, &QEventLoop::quit);
        tick.start(10);
        loop.exec();
    }
    return true;
}

static void sleepEvents(int ms)
{
    QEventLoop loop;
    QTimer timer;
    timer.setSingleShot(true);
    QObject::connect(&timer, &QTimer::timeout, &loop, &QEventLoop::quit);
    timer.start(qMax(0, ms));
    loop.exec();
}

// ---------------------------------------------------------------------------
// Command collection
// ---------------------------------------------------------------------------

struct RunResult
{
    bool started = false;
    bool finished = false;
    bool timedOut = false;
    bool crashed = false;
    int exitCode = -1;
    int startedCount = 0;
    qint64 elapsedMs = -1;
    qint64 firstOutputMs = -1;
    QString output;
    QString startedLabel;
    QString startedCommand;
    QString finishedLabel;
    QList<bool> runningEvents;
};

struct Collector
{
    explicit Collector(WbRuntime &runtime) : m_runtime(runtime)
    {
        QObject::connect(&m_runtime, &WbRuntime::commandStarted, &m_ctx,
                         [this](const QString &label, const QString &command) {
                             ++r.startedCount;
                             r.started = true;
                             r.startedLabel = label;
                             r.startedCommand = command;
                         });
        QObject::connect(&m_runtime, &WbRuntime::outputReady, &m_ctx,
                         [this](const QString &chunk) {
                             if (r.firstOutputMs < 0)
                                 r.firstOutputMs = m_timer.elapsed();
                             r.output += chunk;
                         });
        QObject::connect(&m_runtime, &WbRuntime::runningChanged, &m_ctx,
                         [this](bool running) { r.runningEvents.append(running); });
        QObject::connect(&m_runtime, &WbRuntime::finished, &m_ctx,
                         [this](int exitCode, bool crashed, const QString &label) {
                             r.finished = true;
                             r.exitCode = exitCode;
                             r.crashed = crashed;
                             r.finishedLabel = label;
                             r.elapsedMs = m_timer.elapsed();
                         });
    }

    void start() { m_timer.start(); }

    WbRuntime &m_runtime;
    QObject m_ctx;
    QElapsedTimer m_timer;
    RunResult r;
};

static RunResult runCommand(WbRuntime &runtime, const QString &caseDir, const QString &command,
                            int timeoutMs = 60000, const QString &label = QString())
{
    Collector collector(runtime);
    collector.start();
    runtime.run(caseDir, command, label);
    if (!collector.r.finished && !waitUntil([&] { return collector.r.finished; }, timeoutMs)) {
        collector.r.timedOut = true;
        // Best effort recovery so a hung command does not poison later checks.
        runtime.stop();
        waitUntil([&] { return collector.r.finished; }, 5000);
    }
    if (!collector.r.finished)
        collector.r.elapsedMs = collector.m_timer.elapsed();
    return collector.r;
}

struct StopResult
{
    RunResult run;
    qint64 stopToFinishMs = -1;
};

static StopResult runThenStop(WbRuntime &runtime, const QString &caseDir, const QString &command,
                              int stopAfterMs, int timeoutMs = 9000,
                              const QString &label = QString())
{
    StopResult result;
    Collector collector(runtime);
    collector.start();
    runtime.run(caseDir, command, label);
    sleepEvents(stopAfterMs);
    QElapsedTimer stopTimer;
    stopTimer.start();
    runtime.stop();
    if (!collector.r.finished)
        waitUntil([&] { return collector.r.finished; }, timeoutMs);
    result.stopToFinishMs = collector.r.finished ? stopTimer.elapsed() : -1;
    result.run = collector.r;
    if (!result.run.finished)
        result.run.elapsedMs = collector.m_timer.elapsed();
    return result;
}

// ---------------------------------------------------------------------------
// WSL helper scripts (always run from temp files: wsl.exe mangles `$var` in
// `bash -c` arguments on this host, the same reason the runtime does it).
// ---------------------------------------------------------------------------

struct WslResult
{
    bool started = false;
    bool finished = false;
    int exitCode = -1;
    QString output;
};

static QString toWslPath(const QString &hostPath)
{
    QString path = QDir::cleanPath(hostPath);
    path.replace(QLatin1Char('\\'), QLatin1Char('/'));
    if (path.size() >= 2 && path.at(1) == QLatin1Char(':'))
        return QStringLiteral("/mnt/") + path.left(1).toLower() + path.mid(2);
    return path;
}

static WslResult wslScript(const QString &script, int timeoutMs = 15000)
{
    WslResult result;
    const QString hostPath = QDir(QDir::tempPath())
                                 .filePath(QStringLiteral("ofwb-test-") + uuidShort() + QStringLiteral(".sh"));
    {
        QFile file(hostPath);
        if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate))
            return result;
        file.write(script.toUtf8());
        file.close();
    }
    QProcess proc;
    proc.setProcessChannelMode(QProcess::MergedChannels);
    proc.start(QStringLiteral("wsl.exe"),
               { QStringLiteral("-d"), QStringLiteral("Ubuntu"), QStringLiteral("--"),
                 QStringLiteral("bash"), QStringLiteral("--noprofile"), QStringLiteral("--norc"),
                 toWslPath(hostPath) });
    if (proc.waitForStarted(5000)) {
        result.started = true;
        if (proc.waitForFinished(timeoutMs)) {
            result.finished = true;
            result.exitCode = proc.exitCode();
        } else {
            proc.kill();
            proc.waitForFinished(1000);
        }
    }
    result.output = QString::fromUtf8(proc.readAll());
    QFile::remove(hostPath);
    return result;
}

static QStringList nonEmptyLines(const QString &text)
{
    QStringList lines;
    const QStringList raw = text.split(QLatin1Char('\n'));
    for (const QString &line : raw) {
        const QString trimmed = line.trimmed();
        if (!trimmed.isEmpty())
            lines << trimmed;
    }
    return lines;
}

// Processes whose argv[0]/cmdline starts with the unique marker.
static QStringList pgrepMarker(const QString &marker)
{
    const WslResult r = wslScript(QStringLiteral("pgrep -af '^%1' || true\n").arg(marker));
    return nonEmptyLines(r.output);
}

static QStringList wslPidFiles()
{
    const WslResult r = wslScript(QStringLiteral("ls /tmp/ofwb-*.pid 2>/dev/null || true\n"));
    return nonEmptyLines(r.output);
}

// ---------------------------------------------------------------------------
// Host filesystem helpers
// ---------------------------------------------------------------------------

static bool removeTree(const QString &path)
{
    QDir dir(path);
    if (!dir.exists())
        return true;
    return dir.removeRecursively();
}

static bool copyDirRecursive(const QString &source, const QString &target, const QString &skipRel)
{
    const QDir src(source);
    if (!src.exists())
        return false;
    QDir().mkpath(target);
    QDirIterator it(source, QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden,
                    QDirIterator::Subdirectories);
    while (it.hasNext()) {
        it.next();
        const QFileInfo info = it.fileInfo();
        const QString rel = src.relativeFilePath(info.filePath());
        if (!skipRel.isEmpty() && (rel == skipRel || rel.startsWith(skipRel + QLatin1Char('/'))))
            continue;
        const QString dst = QDir(target).filePath(rel);
        if (info.isDir()) {
            QDir().mkpath(dst);
        } else {
            QDir().mkpath(QFileInfo(dst).absolutePath());
            QFile::remove(dst);
            if (!QFile::copy(info.filePath(), dst))
                return false;
        }
    }
    return true;
}

static QSet<QString> hostTempSnapshot()
{
    // Only names produced by WbRuntime / this harness matter; other tools
    // (including a concurrently running OpenFOAM Workbench instance) may use
    // the same ofwb-* prefix for unrelated settings files.
    const auto isRuntimeTempName = [](const QString &name) {
        return name.startsWith(QStringLiteral("ofwb-run-"))
               || name.startsWith(QStringLiteral("ofwb-kill-"))
               || name.startsWith(QStringLiteral("ofwb-helper-"))
               || name.startsWith(QStringLiteral("ofwb-test-"))
               || name.startsWith(QStringLiteral("ofwb-runtime-case-"));
    };
    QSet<QString> names;
    const QDir temp(QDir::tempPath());
    const QStringList entries = temp.entryList({ QStringLiteral("ofwb-*") },
                                               QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden);
    for (const QString &name : entries) {
        if (isRuntimeTempName(name))
            names.insert(name);
    }
    return names;
}

static QStringList setDifference(const QSet<QString> &after, const QSet<QString> &before)
{
    QStringList result;
    for (const QString &name : after) {
        if (!before.contains(name))
            result << name;
    }
    std::sort(result.begin(), result.end());
    return result;
}

static QString projectRoot()
{
    const QString appDir = QCoreApplication::applicationDirPath();
    const QStringList candidates = {
        QDir::cleanPath(appDir + QStringLiteral("/../../../..")),
        QDir::currentPath(),
        QStringLiteral("D:/7.Harness/OpenFOAMGUI/OpenFOAMGUI")
    };
    for (const QString &candidate : candidates) {
        if (QFileInfo::exists(candidate + QStringLiteral("/examples/lidDrivenCavity/system/blockMeshDict")))
            return candidate;
    }
    return QDir::currentPath();
}

static QStringList tokens(const QString &text)
{
    return text.split(QRegularExpression(QStringLiteral("\\s+")), Qt::SkipEmptyParts);
}

// ---------------------------------------------------------------------------
// Checks: basic command semantics (shared by worker and legacy runs)
// ---------------------------------------------------------------------------

#ifndef RUNTIME_LEGACY_BUILD
static void checkDispatch(TestCtx &tc, WbRuntime &runtime, const RunResult &r, bool expectWorker,
                          const QString &name)
{
    Q_UNUSED(tc);
    Q_UNUSED(runtime);
    Q_UNUSED(r);
    Q_UNUSED(expectWorker);
    Q_UNUSED(name);
#ifndef RUNTIME_LEGACY_BUILD
    const bool actual = runtime.lastRunUsedWorker();
    tc.check(actual == expectWorker, name + QStringLiteral(": dispatch path"),
             QStringLiteral("expected=%1 actual=%2")
                 .arg(expectWorker ? QStringLiteral("worker") : QStringLiteral("legacy"),
                      actual ? QStringLiteral("worker") : QStringLiteral("legacy")));
#endif
}

static void testBasics(TestCtx &tc, WbRuntime &runtime, const QString &caseDir, bool expectWorker)
{
    tc.out << "\n--- basics (expect " << (expectWorker ? "worker" : "legacy") << ") ---\n";
    const QString runtimeCase = runtime.toRuntimePath(caseDir);

    // echo
    {
        const RunResult r = runCommand(runtime, caseDir, QStringLiteral("echo hello"), 15000, QStringLiteral("echo"));
        tc.check(r.finished && !r.timedOut && !r.crashed && r.exitCode == 0,
                 QStringLiteral("echo: finished successfully"),
                 QStringLiteral("exit=%1 crashed=%2 timeout=%3 ms=%4").arg(r.exitCode).arg(r.crashed).arg(r.timedOut).arg(r.elapsedMs));
        tc.check(r.output == QStringLiteral("hello\n"), QStringLiteral("echo: output exact"), QStringLiteral("got=") + esc(r.output));
        tc.check(r.startedCount == 1 && r.started && r.startedCommand == QStringLiteral("echo hello")
                     && r.startedLabel == QStringLiteral("echo"),
                 QStringLiteral("echo: commandStarted once with label/command"),
                 QStringLiteral("count=%1 label=%2").arg(r.startedCount).arg(esc(r.startedLabel)));
        tc.check(r.runningEvents == QList<bool>({ true, false }),
                 QStringLiteral("echo: runningChanged true then false"),
                 QStringLiteral("events=%1").arg(r.runningEvents.size()));
        tc.check(r.finishedLabel == QStringLiteral("echo"), QStringLiteral("echo: finished label"));
        tc.check(r.firstOutputMs >= 0, QStringLiteral("echo: outputReady emitted"), QStringLiteral("first_ms=%1").arg(r.firstOutputMs));
        checkDispatch(tc, runtime, r, expectWorker, QStringLiteral("echo"));
    }

    // pwd
    {
        const RunResult r = runCommand(runtime, caseDir, QStringLiteral("pwd"), 15000, QStringLiteral("pwd"));
        tc.check(r.exitCode == 0 && r.output == runtimeCase + QStringLiteral("\n"),
                 QStringLiteral("pwd: equals runtime case dir"),
                 QStringLiteral("expected=%1 got=%2").arg(runtimeCase, esc(r.output)));
        checkDispatch(tc, runtime, r, expectWorker, QStringLiteral("pwd"));
    }

    // ls | head
    {
        const RunResult r = runCommand(runtime, caseDir, QStringLiteral("ls system | head -3"), 15000, QStringLiteral("ls"));
        const QStringList lines = nonEmptyLines(r.output);
        tc.check(r.exitCode == 0 && lines.size() == 3 && lines.contains(QStringLiteral("blockMeshDict"))
                     && lines.contains(QStringLiteral("controlDict")),
                 QStringLiteral("ls system | head -3: three expected entries"),
                 QStringLiteral("got=") + esc(r.output));
        checkDispatch(tc, runtime, r, expectWorker, QStringLiteral("ls"));
    }

    // OpenFOAM environment loaded by the bashrc (worker: sourced once at boot;
    // legacy: sourced per command).
    {
        const QString cmd = QStringLiteral("printf '%s|%s|%s|%s\\n' \"$WM_PROJECT_VERSION\" \"$WM_PROJECT_DIR\" "
                                           "\"$(type -t blockMesh)\" \"$(command -v checkMesh)\"");
        const RunResult r = runCommand(runtime, caseDir, cmd, 15000, QStringLiteral("env"));
        const QStringList parts = r.output.trimmed().split(QLatin1Char('|'));
        tc.check(r.exitCode == 0 && parts.size() == 4 && parts.at(0) == QStringLiteral("v2206")
                     && parts.at(1) == QStringLiteral("/home/chen/OpenFOAM/OpenFOAM-v2206")
                     && parts.at(2) == QStringLiteral("file") && parts.at(3).endsWith(QStringLiteral("/checkMesh")),
                 QStringLiteral("env: WM_PROJECT_* and blockMesh/checkMesh available"),
                 QStringLiteral("got=") + esc(r.output));
        checkDispatch(tc, runtime, r, expectWorker, QStringLiteral("env"));
    }

    // output without trailing newline must be forwarded verbatim
    {
        const RunResult r = runCommand(runtime, caseDir, QStringLiteral("printf 'no-newline'"), 15000, QStringLiteral("no-newline"));
        tc.check(r.exitCode == 0 && r.output == QStringLiteral("no-newline"),
                 QStringLiteral("no trailing newline: output verbatim"), QStringLiteral("got=") + esc(r.output));
        checkDispatch(tc, runtime, r, expectWorker, QStringLiteral("no-newline"));
    }

    // quotes, escapes, UTF-8 and shell expansions in the command
    {
        const QString cmd = QString::fromUtf8(
            R"CMD(echo "single 'quotes' and \"doubles\""; printf '中文 αβγ ✓\n'; printf 'tab\tseparated\n'; echo $((6*7)); echo 'back\slash')CMD");
        const QString expected = QString::fromUtf8(
            "single 'quotes' and \"doubles\"\n中文 αβγ ✓\ntab\tseparated\n42\nback\\slash\n");
        const RunResult r = runCommand(runtime, caseDir, cmd, 15000, QStringLiteral("special"));
        tc.check(r.exitCode == 0 && r.output == expected,
                 QStringLiteral("special chars: quotes, tab, UTF-8, expansions"),
                 QStringLiteral("got=") + esc(r.output));
        checkDispatch(tc, runtime, r, expectWorker, QStringLiteral("special"));
    }

    // embedded newline in the command itself
    {
        const RunResult r = runCommand(runtime, caseDir, QStringLiteral("echo line1\necho line2"), 15000, QStringLiteral("multiline"));
        tc.check(r.exitCode == 0 && r.output == QStringLiteral("line1\nline2\n"),
                 QStringLiteral("multi-line command: both lines executed"), QStringLiteral("got=") + esc(r.output));
    }

    // A command whose output contains raw RS bytes and something that looks
    // like a protocol sentinel must pass through untouched.
    {
        const QString rs(1, QChar(0x1e));
        const RunResult r1 = runCommand(runtime, caseDir,
                                        QStringLiteral("printf 'a\\036OFWB_BEGIN_fake\\036b\\n'"), 15000, QStringLiteral("fake-begin"));
        const QString exp1 = QStringLiteral("a") + rs + QStringLiteral("OFWB_BEGIN_fake") + rs + QStringLiteral("b\n");
        tc.check(r1.exitCode == 0 && r1.output == exp1,
                 QStringLiteral("protocol look-alike: fake BEGIN is forwarded as output"), QStringLiteral("got=") + esc(r1.output));

        // Output that ends with a proper prefix of the END sentinel: the parser
        // must hold it back and still forward it before END.
        const RunResult r2 = runCommand(runtime, caseDir, QStringLiteral("printf 'tail\\036OFWB_END_'"), 15000, QStringLiteral("end-prefix"));
        const QString exp2 = QStringLiteral("tail") + rs + QStringLiteral("OFWB_END_");
        tc.check(r2.exitCode == 0 && r2.output == exp2,
                 QStringLiteral("protocol look-alike: END prefix at output tail preserved"), QStringLiteral("got=") + esc(r2.output));

        const RunResult r3 = runCommand(runtime, caseDir, QStringLiteral("printf 'a\\036b\\rc\\n'"), 15000, QStringLiteral("rs-cr"));
        const QString exp3 = QStringLiteral("a") + rs + QStringLiteral("b\rc\n");
        tc.check(r3.exitCode == 0 && r3.output == exp3,
                 QStringLiteral("raw RS and CR bytes preserved"), QStringLiteral("got=") + esc(r3.output));
    }

    // exit codes
    {
        const RunResult r = runCommand(runtime, caseDir, QStringLiteral("exit 7"), 15000, QStringLiteral("exit7"));
        tc.check(r.finished && !r.crashed && r.exitCode == 7 && r.output.isEmpty(),
                 QStringLiteral("exit 7: exitCode=7 crashed=false empty output"),
                 QStringLiteral("exit=%1 crashed=%2 out=%3").arg(r.exitCode).arg(r.crashed).arg(esc(r.output)));
        checkDispatch(tc, runtime, r, expectWorker, QStringLiteral("exit7"));
    }
    {
        const RunResult r = runCommand(runtime, caseDir, QStringLiteral("sh -c 'exit 42'"), 15000, QStringLiteral("exit42"));
        tc.check(r.finished && !r.crashed && r.exitCode == 42,
                 QStringLiteral("child exit 42: exitCode=42"), QStringLiteral("exit=%1 crashed=%2").arg(r.exitCode).arg(r.crashed));
    }
    {
        const RunResult r = runCommand(runtime, caseDir, QStringLiteral("ls /definitely/not/here-ofwb"), 15000, QStringLiteral("fail"));
        tc.check(r.finished && !r.crashed && r.exitCode != 0 && r.output.contains(QStringLiteral("No such file")),
                 QStringLiteral("failing command: non-zero exit and diagnostic output"),
                 QStringLiteral("exit=%1 out=%2").arg(r.exitCode).arg(esc(r.output)));
        checkDispatch(tc, runtime, r, expectWorker, QStringLiteral("fail"));
    }

    // stdin of commands must not consume worker protocol traffic
    {
        const RunResult r = runCommand(runtime, caseDir, QStringLiteral("read x; echo readrc=$?"), 15000, QStringLiteral("stdin"));
        tc.check(r.finished && !r.timedOut && r.exitCode == 0 && r.output == QStringLiteral("readrc=1\n") && r.elapsedMs < 4000,
                 QStringLiteral("command stdin is isolated (read gets EOF, no hang)"),
                 QStringLiteral("exit=%1 ms=%2 out=%3").arg(r.exitCode).arg(r.elapsedMs).arg(esc(r.output)));
    }

    // real-time streaming: first line must arrive before the command finishes
    {
        const RunResult r = runCommand(runtime, caseDir, QStringLiteral("echo first; sleep 0.8; echo second"), 15000, QStringLiteral("stream"));
        tc.check(r.exitCode == 0 && r.output == QStringLiteral("first\nsecond\n"),
                 QStringLiteral("streaming: both lines in order"), QStringLiteral("out=") + esc(r.output));
        if (expectWorker) {
            tc.check(r.firstOutputMs >= 0 && r.firstOutputMs < 500 && r.elapsedMs >= 700,
                     QStringLiteral("streaming: first line arrives long before completion"),
                     QStringLiteral("first_ms=%1 total_ms=%2").arg(r.firstOutputMs).arg(r.elapsedMs));
        } else {
            tc.check(r.firstOutputMs >= 0 && r.firstOutputMs + 200 < r.elapsedMs,
                     QStringLiteral("streaming: output arrives before command completion"),
                     QStringLiteral("first_ms=%1 total_ms=%2").arg(r.firstOutputMs).arg(r.elapsedMs));
        }
    }

    // background child inside a command does not disturb the session
    {
        const RunResult r = runCommand(runtime, caseDir, QStringLiteral("sleep 0.3 & echo bg-started"), 15000, QStringLiteral("background"));
        tc.check(r.exitCode == 0 && r.output == QStringLiteral("bg-started\n"),
                 QStringLiteral("background child: command output clean"),
                 QStringLiteral("exit=%1 out=%2").arg(r.exitCode).arg(esc(r.output)));
        sleepEvents(500);
        const RunResult r2 = runCommand(runtime, caseDir, QStringLiteral("echo still-alive"), 15000, QStringLiteral("after-bg"));
        tc.check(r2.exitCode == 0 && r2.output == QStringLiteral("still-alive\n"),
                 QStringLiteral("background child: next command unaffected"), QStringLiteral("out=") + esc(r2.output));
        checkDispatch(tc, runtime, r2, expectWorker, QStringLiteral("after-bg"));
    }

    // large output (multiple reads / chunks, sentinel split risk)
    {
        const RunResult r = runCommand(runtime, caseDir, QStringLiteral("seq 1 60000"), 30000, QStringLiteral("large"));
        tc.check(r.finished && !r.timedOut && r.exitCode == 0 && r.output.count(QLatin1Char('\n')) == 60000
                     && r.output.startsWith(QStringLiteral("1\n")) && r.output.endsWith(QStringLiteral("60000\n"))
                     && r.output.size() > 300000,
                 QStringLiteral("large output: 60000 lines intact"),
                 QStringLiteral("exit=%1 bytes=%2 lines=%3 ms=%4 out_head=%5 out_tail=%6")
                     .arg(r.exitCode).arg(r.output.size()).arg(r.output.count(QLatin1Char('\n'))).arg(r.elapsedMs)
                     .arg(esc(r.output.left(24)), esc(r.output.right(24))));
        checkDispatch(tc, runtime, r, expectWorker, QStringLiteral("large"));
    }

    // long command text: the base64 payload spans many KB over worker stdin
    {
        const QString payload(20000, QLatin1Char('x'));
        const QString cmd = QStringLiteral("printf '%s' '") + payload + QStringLiteral("'");
        const RunResult r = runCommand(runtime, caseDir, cmd, 20000, QStringLiteral("long-command"));
        tc.check(r.finished && r.exitCode == 0 && r.output == payload,
                 QStringLiteral("long command (20 KB): payload delivered intact"),
                 QStringLiteral("exit=%1 out_len=%2 ms=%3").arg(r.exitCode).arg(r.output.size()).arg(r.elapsedMs));
        checkDispatch(tc, runtime, r, expectWorker, QStringLiteral("long-command"));
    }
}

// ---------------------------------------------------------------------------
// Checks: real OpenFOAM commands on a throw-away copy of examples/lidDrivenCavity
// ---------------------------------------------------------------------------

static void testOpenFoamCommands(TestCtx &tc, WbRuntime &runtime, const QString &caseDir, bool expectWorker)
{
    tc.out << "\n--- OpenFOAM commands ---\n";
    const QString polyPoints = caseDir + QStringLiteral("/constant/polyMesh/points");
    tc.check(!QFileInfo::exists(polyPoints), QStringLiteral("openfoam: temp case has no polyMesh yet"));

    {
        const RunResult r = runCommand(runtime, caseDir, QStringLiteral("blockMesh"), 120000, QStringLiteral("blockMesh"));
        tc.check(r.finished && !r.crashed && !r.timedOut && r.exitCode == 0 && r.output.contains(QStringLiteral("End")),
                 QStringLiteral("blockMesh: exit 0 with mesh output"),
                 QStringLiteral("exit=%1 ms=%2 tail=%3").arg(r.exitCode).arg(r.elapsedMs).arg(esc(r.output.right(160))));
        tc.check(QFileInfo::exists(polyPoints), QStringLiteral("blockMesh: produced constant/polyMesh/points"), polyPoints);
        checkDispatch(tc, runtime, r, expectWorker, QStringLiteral("blockMesh"));
    }
    {
        const RunResult r = runCommand(runtime, caseDir, QStringLiteral("checkMesh"), 120000, QStringLiteral("checkMesh"));
        tc.check(r.finished && !r.crashed && r.exitCode == 0 && r.output.contains(QStringLiteral("Mesh OK"))
                     && r.output.contains(QStringLiteral("cells:")),
                 QStringLiteral("checkMesh: exit 0, Mesh OK"),
                 QStringLiteral("exit=%1 ms=%2 tail=%3").arg(r.exitCode).arg(r.elapsedMs).arg(esc(r.output.right(160))));
        checkDispatch(tc, runtime, r, expectWorker, QStringLiteral("checkMesh"));
    }
    {
        // v2206 does not define runApplication/foamCleanCase in etc/bashrc;
        // they live in bin/tools/RunFunctions, so source it inside the command.
        const RunResult r = runCommand(
            runtime, caseDir,
            QStringLiteral("source \"$WM_PROJECT_DIR/bin/tools/RunFunctions\" && runApplication checkMesh"),
            120000, QStringLiteral("runApplication"));
        tc.check(r.finished && !r.crashed && r.exitCode == 0 && r.output.contains(QStringLiteral("Running checkMesh")),
                 QStringLiteral("runApplication (sourced shell function): runs checkMesh"),
                 QStringLiteral("exit=%1 ms=%2 out=%3").arg(r.exitCode).arg(r.elapsedMs).arg(esc(r.output)));
        tc.check(QFileInfo::exists(caseDir + QStringLiteral("/log.checkMesh")),
                 QStringLiteral("runApplication: wrote log.checkMesh"));
        checkDispatch(tc, runtime, r, expectWorker, QStringLiteral("runApplication"));
    }
    {
        const RunResult r = runCommand(runtime, caseDir, QStringLiteral("icoFoam"), 120000, QStringLiteral("icoFoam"));
        tc.check(r.finished && !r.crashed && r.exitCode == 0 && r.output.contains(QStringLiteral("End"))
                     && r.output.contains(QStringLiteral("Time =")),
                 QStringLiteral("icoFoam: solver runs to End"),
                 QStringLiteral("exit=%1 ms=%2 tail=%3").arg(r.exitCode).arg(r.elapsedMs).arg(esc(r.output.right(200))));
        checkDispatch(tc, runtime, r, expectWorker, QStringLiteral("icoFoam"));
    }
    {
        const RunResult r = runCommand(runtime, caseDir, QStringLiteral("ls -d [0-9]*"), 15000, QStringLiteral("ls-times"));
        const QStringList names = tokens(r.output);
        tc.check(r.exitCode == 0 && names.contains(QStringLiteral("0")) && names.contains(QStringLiteral("0.1"))
                     && names.contains(QStringLiteral("0.5")),
                 QStringLiteral("ls: new time directories visible"),
                 QStringLiteral("got=") + esc(r.output));
        checkDispatch(tc, runtime, r, expectWorker, QStringLiteral("ls-times"));
    }
}

// ---------------------------------------------------------------------------
// Checks: stop / process-group termination
// ---------------------------------------------------------------------------

static void testStop(TestCtx &tc, WbRuntime &runtime, const QString &caseDir, bool expectWorker)
{
    tc.out << "\n--- stop / process group ---\n";

    // (a) shell with a child process (exec'd unique argv[0] so it can be found)
    const QString marker = QStringLiteral("ofwb-stop-") + uuidShort();
    {
        const StopResult s = runThenStop(runtime, caseDir,
                                         QStringLiteral("bash -c 'exec -a %1 sleep 30'").arg(marker),
                                         1000, 9000, QStringLiteral("stop-child"));
        tc.check(s.run.finished && !s.run.timedOut, QStringLiteral("stop(child): finished signal received"),
                 QStringLiteral("timeout=%1 ms=%2").arg(s.run.timedOut).arg(s.run.elapsedMs));
        tc.check(s.run.finished && s.stopToFinishMs >= 0 && s.stopToFinishMs <= 4000,
                 QStringLiteral("stop(child): finished within 4 s of stop()"),
                 QStringLiteral("stop_to_finish_ms=%1").arg(s.stopToFinishMs));
        tc.check(s.run.finished && s.run.exitCode != 0,
                 QStringLiteral("stop(child): non-zero exit code"),
                 QStringLiteral("exit=%1 crashed=%2").arg(s.run.exitCode).arg(s.run.crashed));
        if (expectWorker) {
#ifndef RUNTIME_LEGACY_BUILD
            tc.check(s.run.finished && s.run.exitCode == 143 && !s.run.crashed,
                     QStringLiteral("stop(child): exit code 143, crashed=false"),
                     QStringLiteral("exit=%1 crashed=%2").arg(s.run.exitCode).arg(s.run.crashed));
            tc.check(runtime.isWorkerReady() && runtime.workerMode() == QStringLiteral("ready"),
                     QStringLiteral("stop(child): worker survives and is ready"), runtime.workerMode());
#endif
        }
        sleepEvents(200);
        const QStringList residual = pgrepMarker(marker);
        tc.check(residual.isEmpty(), QStringLiteral("stop(child): no residual sleep in WSL"),
                 QStringLiteral("residual=") + esc(residual.join(QStringLiteral(" | "))));
        if (!residual.isEmpty())
            wslScript(QStringLiteral("pkill -KILL -f '^%1' 2>/dev/null || true\n").arg(marker));
        const RunResult after = runCommand(runtime, caseDir, QStringLiteral("echo after-stop"), 15000, QStringLiteral("after-stop"));
        tc.check(after.finished && after.exitCode == 0 && after.output == QStringLiteral("after-stop\n"),
                 QStringLiteral("stop(child): next command works after stop"),
                 QStringLiteral("exit=%1 out=%2").arg(after.exitCode).arg(esc(after.output)));
        checkDispatch(tc, runtime, after, expectWorker, QStringLiteral("after-stop"));
    }

    // (b) plain sleep
    {
        const StopResult s = runThenStop(runtime, caseDir, QStringLiteral("sleep 37"), 900, 9000, QStringLiteral("stop-sleep"));
        tc.check(s.run.finished && s.run.exitCode != 0 && s.stopToFinishMs >= 0 && s.stopToFinishMs <= 4000,
                 QStringLiteral("stop(sleep 37): non-zero exit within 4 s"),
                 QStringLiteral("exit=%1 crashed=%2 stop_ms=%3").arg(s.run.exitCode).arg(s.run.crashed).arg(s.stopToFinishMs));
        sleepEvents(200);
        const WslResult check = wslScript(QStringLiteral("pgrep -af '^sleep 37$' || true\n"));
        tc.check(nonEmptyLines(check.output).isEmpty(), QStringLiteral("stop(sleep 37): no residual sleep process"),
                 QStringLiteral("residual=") + esc(check.output));
        if (!nonEmptyLines(check.output).isEmpty())
            wslScript(QStringLiteral("pkill -KILL -f '^sleep 37$' 2>/dev/null || true\n"));
        const RunResult after = runCommand(runtime, caseDir, QStringLiteral("echo after-sleep-stop"), 15000, QStringLiteral("after-sleep-stop"));
        tc.check(after.exitCode == 0 && after.output == QStringLiteral("after-sleep-stop\n"),
                 QStringLiteral("stop(sleep 37): next command works"), QStringLiteral("out=") + esc(after.output));
    }

    // (c) command that ignores SIGTERM: stop() must escalate and recover
    {
        const QString ignoreMarker = QStringLiteral("ofwb-term-ignore-") + uuidShort();
        const StopResult s = runThenStop(runtime, caseDir,
                                         QStringLiteral("trap '' TERM; while true; do sleep 0.1; done # %1").arg(ignoreMarker),
                                         400, 12000, QStringLiteral("stop-ignore-term"));
        tc.check(s.run.finished, QStringLiteral("stop(SIGTERM-ignoring): finished eventually"),
                 QStringLiteral("timeout=%1").arg(s.run.timedOut));
        tc.check(s.run.finished && s.stopToFinishMs >= 0 && s.stopToFinishMs <= 6000,
                 QStringLiteral("stop(SIGTERM-ignoring): escalated and finished within 6 s"),
                 QStringLiteral("stop_ms=%1 exit=%2 crashed=%3").arg(s.stopToFinishMs).arg(s.run.exitCode).arg(s.run.crashed));
        tc.check(s.run.finished && (s.run.exitCode != 0 || s.run.crashed),
                 QStringLiteral("stop(SIGTERM-ignoring): reported as failure/stop"),
                 QStringLiteral("exit=%1 crashed=%2").arg(s.run.exitCode).arg(s.run.crashed));
        sleepEvents(300);
        const WslResult resid = wslScript(QStringLiteral("pgrep -af '%1' || true\n").arg(ignoreMarker));
        tc.check(nonEmptyLines(resid.output).isEmpty(),
                 QStringLiteral("stop(SIGTERM-ignoring): no residual command process"),
                 QStringLiteral("residual=") + esc(resid.output));
        if (!nonEmptyLines(resid.output).isEmpty())
            wslScript(QStringLiteral("pkill -KILL -f '%1' 2>/dev/null || true\n").arg(ignoreMarker));
        const RunResult after = runCommand(runtime, caseDir, QStringLiteral("echo after-hard-stop"), 20000, QStringLiteral("after-hard-stop"));
        tc.check(after.finished && after.exitCode == 0 && after.output == QStringLiteral("after-hard-stop\n"),
                 QStringLiteral("stop(SIGTERM-ignoring): next command works"),
                 QStringLiteral("exit=%1 out=%2").arg(after.exitCode).arg(esc(after.output)));
        checkDispatch(tc, runtime, after, expectWorker, QStringLiteral("after-hard-stop"));
    }

    // (d) worker mode only: stop() immediately after run() (races command
    // start-up; the pidfile wait in the kill helper must still catch it)
    if (expectWorker) {
#ifndef RUNTIME_LEGACY_BUILD
        const QString raceMarker = QStringLiteral("ofwb-stop-race-") + uuidShort();
        const StopResult s = runThenStop(runtime, caseDir,
                                         QStringLiteral("bash -c 'exec -a %1 sleep 30'").arg(raceMarker),
                                         0, 9000, QStringLiteral("stop-race"));
        tc.check(s.run.finished && !s.run.timedOut && s.run.exitCode == 143 && !s.run.crashed,
                 QStringLiteral("stop(immediate): command still killed (exit 143, crashed=false)"),
                 QStringLiteral("finished=%1 timeout=%2 exit=%3 crashed=%4 stop_ms=%5")
                     .arg(s.run.finished).arg(s.run.timedOut).arg(s.run.exitCode).arg(s.run.crashed).arg(s.stopToFinishMs));
        tc.check(s.run.finished && s.stopToFinishMs >= 0 && s.stopToFinishMs <= 4000,
                 QStringLiteral("stop(immediate): finished within 4 s"), QStringLiteral("stop_ms=%1").arg(s.stopToFinishMs));
        sleepEvents(200);
        const QStringList residual = pgrepMarker(raceMarker);
        tc.check(residual.isEmpty(), QStringLiteral("stop(immediate): no residual sleep"),
                 QStringLiteral("residual=") + esc(residual.join(QStringLiteral(" | "))));
        if (!residual.isEmpty())
            wslScript(QStringLiteral("pkill -KILL -f '^%1' 2>/dev/null || true\n").arg(raceMarker));
        const RunResult after = runCommand(runtime, caseDir, QStringLiteral("echo after-race-stop"), 15000, QStringLiteral("after-race-stop"));
        tc.check(after.finished && after.exitCode == 0 && after.output == QStringLiteral("after-race-stop\n")
                     && runtime.isWorkerReady(),
                 QStringLiteral("stop(immediate): worker still usable"),
                 QStringLiteral("exit=%1 out=%2 mode=%3").arg(after.exitCode).arg(esc(after.output), runtime.workerMode()));
#endif
    }
}

// ---------------------------------------------------------------------------
// Checks: error / edge paths of run()
// ---------------------------------------------------------------------------

static void testErrors(TestCtx &tc, WbRuntime &runtime, const QString &caseDir, bool expectWorker)
{
    tc.out << "\n--- error paths ---\n";

    // empty command
    {
        const RunResult r = runCommand(runtime, caseDir, QStringLiteral("   "), 5000, QStringLiteral("empty"));
        tc.check(r.finished && r.crashed && r.exitCode == -1 && r.startedCount == 1
                     && r.output == QStringLiteral("OFWB_ERROR: No command was provided.\n"),
                 QStringLiteral("empty command: OFWB_ERROR and finished(-1, true)"),
                 QStringLiteral("exit=%1 crashed=%2 out=%3").arg(r.exitCode).arg(r.crashed).arg(esc(r.output)));
        tc.check(r.runningEvents.isEmpty(), QStringLiteral("empty command: no runningChanged events"));
        checkDispatch(tc, runtime, r, false, QStringLiteral("empty"));
    }

    // missing case directory (rejected on the host before dispatch)
    {
        const QString missing = caseDir + QStringLiteral("-does-not-exist");
        const RunResult r = runCommand(runtime, missing, QStringLiteral("echo nope"), 5000, QStringLiteral("missing-case"));
        tc.check(r.finished && r.crashed && r.exitCode == -1 && r.startedCount == 1
                     && r.output == QStringLiteral("OFWB_ERROR: Case directory not found: %1\n").arg(QDir::cleanPath(missing)),
                 QStringLiteral("missing case: OFWB_ERROR and finished(-1, true)"),
                 QStringLiteral("exit=%1 crashed=%2 out=%3").arg(r.exitCode).arg(r.crashed).arg(esc(r.output)));
        tc.check(r.runningEvents.isEmpty(), QStringLiteral("missing case: no runningChanged events"));
        checkDispatch(tc, runtime, r, false, QStringLiteral("missing-case"));
#ifndef RUNTIME_LEGACY_BUILD
        if (expectWorker)
            tc.check(runtime.isWorkerReady(), QStringLiteral("missing case: worker untouched"), runtime.workerMode());
#endif
    }

    // second run() while a command is running is rejected, first one completes
    {
        Collector c(runtime);
        QObject ctx;
        QString allOutput;
        QObject::connect(&runtime, &WbRuntime::outputReady, &ctx, [&allOutput](const QString &chunk) { allOutput += chunk; });
        c.start();
        runtime.run(caseDir, QStringLiteral("sleep 0.6; echo first-done"), QStringLiteral("first"));
        runtime.run(caseDir, QStringLiteral("echo second-must-not-run"), QStringLiteral("second"));
        const bool done = waitUntil([&] { return c.r.finished; }, 10000);
        tc.check(done && c.r.finished && c.r.exitCode == 0 && c.r.startedCount == 1
                     && c.r.startedLabel == QStringLiteral("first") && c.r.finishedLabel == QStringLiteral("first"),
                 QStringLiteral("concurrent run(): rejected without disturbing the active command"),
                 QStringLiteral("finished=%1 exit=%2 started=%3 labels=%4/%5")
                     .arg(done).arg(c.r.exitCode).arg(c.r.startedCount).arg(esc(c.r.startedLabel), esc(c.r.finishedLabel)));
        tc.check(allOutput.contains(QStringLiteral("OFWB: A command is already running."))
                     && allOutput.contains(QStringLiteral("first-done"))
                     && !allOutput.contains(QStringLiteral("second-must-not-run")),
                 QStringLiteral("concurrent run(): warning emitted, second command not executed"),
                 QStringLiteral("out=") + esc(allOutput));
    }
}

// ---------------------------------------------------------------------------
// Checks: bad bashrc -> worker boot failure -> legacy fallback -> recovery
// ---------------------------------------------------------------------------

static void testBadBashrc(TestCtx &tc, const QString &caseDir, bool expectWorker)
{
    tc.out << "\n--- bad bashrc ---\n";
    WbRuntime bad;
    WbRuntime::Config cfg = makeConfig();
    cfg.bashrc = QStringLiteral("/nonexistent/ofwb-no-such-bashrc");
    bad.setConfig(cfg);
    bad.warmUp();

#ifndef RUNTIME_LEGACY_BUILD
    if (expectWorker) {
        const bool failed = waitUntil([&] { return bad.workerMode() == QStringLiteral("boot-failed"); }, 35000);
        tc.check(failed, QStringLiteral("bad bashrc: worker boot reported as boot-failed"),
                 QStringLiteral("mode=%1 err=%2").arg(bad.workerMode(), esc(bad.workerError())));
        tc.check(!bad.isWorkerReady(), QStringLiteral("bad bashrc: worker not ready"));
        tc.check(bad.workerError().contains(QStringLiteral("Failed to source")),
                 QStringLiteral("bad bashrc: workerError explains the failure"), esc(bad.workerError()));
    } else {
        tc.check(bad.workerMode() == QStringLiteral("disabled"), QStringLiteral("legacy-forced: worker disabled"), bad.workerMode());
    }
#endif

    {
        const RunResult r = runCommand(bad, caseDir, QStringLiteral("echo should-not-run"), 30000, QStringLiteral("bad-bashrc"));
        tc.check(r.finished && r.exitCode == 127 && !r.crashed,
                 QStringLiteral("bad bashrc: legacy fallback exits 127"),
                 QStringLiteral("exit=%1 crashed=%2 ms=%3").arg(r.exitCode).arg(r.crashed).arg(r.elapsedMs));
        tc.check(r.output.contains(QStringLiteral("OFWB_ERROR: Failed to source OpenFOAM environment"))
                     && !r.output.contains(QStringLiteral("should-not-run")),
                 QStringLiteral("bad bashrc: OFWB_ERROR on stderr merged into output"),
                 QStringLiteral("out=") + esc(r.output));
        tc.check(!bad.lastRunUsedWorker(), QStringLiteral("bad bashrc: command used the legacy path"));
    }
    {
        const RunResult r = runCommand(bad, caseDir, QStringLiteral("echo again"), 30000, QStringLiteral("bad-bashrc-2"));
        tc.check(r.finished && r.exitCode == 127
                     && r.output.contains(QStringLiteral("OFWB_ERROR: Failed to source OpenFOAM environment")),
                 QStringLiteral("bad bashrc: second command also handled by fallback"),
                 QStringLiteral("exit=%1 out=%2").arg(r.exitCode).arg(esc(r.output)));
    }

    // Fix the configuration: the worker must restart for the new key and work.
    bad.setConfig(makeConfig());
    bad.warmUp();
    bool ready = false;
#ifndef RUNTIME_LEGACY_BUILD
    if (expectWorker) {
        ready = waitUntil([&] { return bad.isWorkerReady(); }, 35000);
        tc.check(ready, QStringLiteral("bad bashrc: worker recovers after configuration fix"),
                 QStringLiteral("mode=%1 err=%2").arg(bad.workerMode(), esc(bad.workerError())));
    } else {
        ready = true;
    }
#else
    ready = true;
#endif
    Q_UNUSED(ready);
    {
        const RunResult r = runCommand(bad, caseDir, QStringLiteral("echo recovered"), 30000, QStringLiteral("recovered"));
        tc.check(r.finished && r.exitCode == 0 && r.output == QStringLiteral("recovered\n"),
                 QStringLiteral("bad bashrc: command succeeds after fix"),
                 QStringLiteral("exit=%1 out=%2").arg(r.exitCode).arg(esc(r.output)));
        checkDispatch(tc, bad, r, expectWorker, QStringLiteral("recovered"));
    }
}
#endif // !RUNTIME_LEGACY_BUILD

// ---------------------------------------------------------------------------
// Checks: worker crash mid-command -> run fails cleanly -> fallback -> restart
// ---------------------------------------------------------------------------

#ifndef RUNTIME_LEGACY_BUILD
static void testCrashAndRecovery(TestCtx &tc, WbRuntime &runtime, const QString &caseDir)
{
    tc.out << "\n--- worker crash / recovery ---\n";
    const RunResult pidRun = runCommand(runtime, caseDir, QStringLiteral("echo $$"), 15000, QStringLiteral("worker-pid"));
    bool ok = false;
    const qint64 workerPid = pidRun.output.trimmed().toLongLong(&ok);
    tc.check(ok && workerPid > 1, QStringLiteral("crash: worker PID reported by `echo $$`"),
             QStringLiteral("pid=%1 out=%2").arg(workerPid).arg(esc(pidRun.output)));

    const RunResult crash = runCommand(runtime, caseDir, QStringLiteral("kill -9 %1").arg(workerPid), 15000, QStringLiteral("crash"));
    tc.check(crash.finished && !crash.timedOut && crash.crashed && crash.exitCode == -1,
             QStringLiteral("crash: run fails cleanly with finished(-1, true)"),
             QStringLiteral("finished=%1 timeout=%2 exit=%3 crashed=%4 ms=%5")
                 .arg(crash.finished).arg(crash.timedOut).arg(crash.exitCode).arg(crash.crashed).arg(crash.elapsedMs));
    tc.check(crash.output.contains(QStringLiteral("OFWB_ERROR: Command worker terminated unexpectedly")),
             QStringLiteral("crash: diagnostic emitted to output"), QStringLiteral("out=") + esc(crash.output));

    const RunResult after = runCommand(runtime, caseDir, QStringLiteral("echo after-crash"), 30000, QStringLiteral("after-crash"));
    tc.check(after.finished && after.exitCode == 0 && after.output == QStringLiteral("after-crash\n"),
             QStringLiteral("crash: next command succeeds via legacy fallback"),
             QStringLiteral("exit=%1 out=%2 ms=%3").arg(after.exitCode).arg(esc(after.output)).arg(after.elapsedMs));
    tc.check(!runtime.lastRunUsedWorker(), QStringLiteral("crash: fallback command really used the legacy path"));

    const bool ready = waitUntil([&] { return runtime.isWorkerReady(); }, 35000);
    tc.check(ready, QStringLiteral("crash: a fresh worker becomes ready"),
             QStringLiteral("mode=%1 err=%2").arg(runtime.workerMode(), esc(runtime.workerError())));
    const RunResult back = runCommand(runtime, caseDir, QStringLiteral("echo worker-back"), 20000, QStringLiteral("worker-back"));
    tc.check(back.finished && back.exitCode == 0 && back.output == QStringLiteral("worker-back\n")
                 && runtime.lastRunUsedWorker(),
             QStringLiteral("crash: worker serves commands again"),
             QStringLiteral("exit=%1 out=%2 usedWorker=%3").arg(back.exitCode).arg(esc(back.output)).arg(runtime.lastRunUsedWorker()));
}

// ---------------------------------------------------------------------------
// Checks: configuration change restarts the worker, deferred while a command
// is running on the old worker.
// ---------------------------------------------------------------------------

static void testConfigRestart(TestCtx &tc, WbRuntime &runtime, const QString &caseDir)
{
    tc.out << "\n--- configuration change / deferred worker restart ---\n";
    const RunResult pidRun = runCommand(runtime, caseDir, QStringLiteral("echo $$"), 15000, QStringLiteral("worker-pid"));
    bool ok = false;
    const qint64 oldPid = pidRun.output.trimmed().toLongLong(&ok);
    tc.check(ok && oldPid > 1, QStringLiteral("config: old worker PID known"), QStringLiteral("pid=%1").arg(oldPid));

    WbRuntime::Config alt = makeConfig();
    // Same environment, different key string: warmUp() must restart the worker.
    alt.bashrc = QStringLiteral("/home/chen/OpenFOAM/OpenFOAM-v2206/etc/../etc/bashrc");

    Collector c(runtime);
    c.start();
    runtime.run(caseDir, QStringLiteral("sleep 0.8; echo first"), QStringLiteral("config-change-run"));
    sleepEvents(250);
    runtime.setConfig(alt);
    runtime.warmUp();
    tc.check(runtime.isRunning() && !c.r.finished,
             QStringLiteral("config: running command survives warmUp() with a changed key"),
             QStringLiteral("running=%1 finished=%2 mode=%3").arg(runtime.isRunning()).arg(c.r.finished).arg(runtime.workerMode()));
    const bool finished = waitUntil([&] { return c.r.finished; }, 10000);
    tc.check(finished && c.r.exitCode == 0 && c.r.output == QStringLiteral("first\n"),
             QStringLiteral("config: command completed on the old worker"),
             QStringLiteral("finished=%1 exit=%2 out=%3").arg(finished).arg(c.r.exitCode).arg(esc(c.r.output)));

    const bool ready = waitUntil([&] { return runtime.isWorkerReady(); }, 35000);
    tc.check(ready, QStringLiteral("config: worker restarted for the new key after the command finished"),
             QStringLiteral("mode=%1 err=%2").arg(runtime.workerMode(), esc(runtime.workerError())));
    const WslResult alive = wslScript(QStringLiteral("if kill -0 %1 2>/dev/null; then echo ALIVE; else echo DEAD; fi\n").arg(oldPid));
    tc.check(alive.output.contains(QStringLiteral("DEAD")), QStringLiteral("config: old worker bash was stopped"),
             QStringLiteral("out=") + esc(alive.output));
    if (!alive.output.contains(QStringLiteral("DEAD")))
        wslScript(QStringLiteral("kill -KILL %1 2>/dev/null || true\n").arg(oldPid));

    const RunResult after = runCommand(runtime, caseDir, QStringLiteral("echo after-restart"), 15000, QStringLiteral("after-restart"));
    tc.check(after.finished && after.exitCode == 0 && after.output == QStringLiteral("after-restart\n")
                 && runtime.lastRunUsedWorker(),
             QStringLiteral("config: new worker serves commands"),
             QStringLiteral("exit=%1 out=%2 usedWorker=%3").arg(after.exitCode).arg(esc(after.output)).arg(runtime.lastRunUsedWorker()));
}

// ---------------------------------------------------------------------------
// Checks: a ready-but-wedged worker falls back to the legacy path after the
// begin timeout (simulated by SIGSTOP on the worker bash).
// ---------------------------------------------------------------------------

static void testBeginTimeoutFallback(TestCtx &tc, WbRuntime &runtime, const QString &caseDir)
{
    tc.out << "\n--- protocol timeout fallback ---\n";
    const RunResult pidRun = runCommand(runtime, caseDir, QStringLiteral("echo $$"), 15000, QStringLiteral("worker-pid"));
    bool ok = false;
    const qint64 workerPid = pidRun.output.trimmed().toLongLong(&ok);
    tc.check(ok && workerPid > 1, QStringLiteral("timeout: worker PID known"), QStringLiteral("pid=%1").arg(workerPid));

    const WslResult frozen = wslScript(QStringLiteral("kill -STOP %1\n").arg(workerPid));
    tc.check(frozen.exitCode == 0, QStringLiteral("timeout: worker suspended with SIGSTOP"), QStringLiteral("rc=%1").arg(frozen.exitCode));

    const RunResult r = runCommand(runtime, caseDir, QStringLiteral("echo after-timeout"), 25000, QStringLiteral("timeout"));
    tc.check(r.finished && !r.timedOut && r.exitCode == 0 && r.output == QStringLiteral("after-timeout\n"),
             QStringLiteral("timeout: command replayed through legacy fallback"),
             QStringLiteral("finished=%1 timeout=%2 exit=%3 out=%4 ms=%5")
                 .arg(r.finished).arg(r.timedOut).arg(r.exitCode).arg(esc(r.output)).arg(r.elapsedMs));
    tc.check(!runtime.lastRunUsedWorker(), QStringLiteral("timeout: fallback flagged as legacy"));
    tc.check(r.elapsedMs >= 5500 && r.elapsedMs < 20000,
             QStringLiteral("timeout: fallback started after the ~6 s acknowledgement timeout"),
             QStringLiteral("ms=%1").arg(r.elapsedMs));
    tc.check(!runtime.isWorkerReady(), QStringLiteral("timeout: wedged worker discarded"), runtime.workerMode());

    const WslResult alive = wslScript(QStringLiteral("if kill -0 %1 2>/dev/null; then echo ALIVE; else echo DEAD; fi\n").arg(workerPid));
    tc.check(alive.output.contains(QStringLiteral("DEAD")), QStringLiteral("timeout: suspended worker process was killed"),
             QStringLiteral("out=") + esc(alive.output));
    if (!alive.output.contains(QStringLiteral("DEAD")))
        wslScript(QStringLiteral("kill -KILL %1 2>/dev/null || true\n").arg(workerPid));
}

// ---------------------------------------------------------------------------
// Checks: destruction while a command runs cleans up worker + child processes
// ---------------------------------------------------------------------------

static void testExitCleanup(TestCtx &tc, const QString &caseDir, bool expectWorker)
{
    tc.out << "\n--- destructor cleanup ---\n";
    auto *runtime = new WbRuntime;
    runtime->setConfig(makeConfig());
    runtime->warmUp();

    qint64 workerPid = -1;
    if (expectWorker) {
#ifndef RUNTIME_LEGACY_BUILD
        const bool ready = waitUntil([&] { return runtime->isWorkerReady(); }, 35000);
        tc.check(ready, QStringLiteral("cleanup: worker ready"), QStringLiteral("mode=%1 err=%2").arg(runtime->workerMode(), esc(runtime->workerError())));
        const RunResult pidRun = runCommand(*runtime, caseDir, QStringLiteral("echo $$"), 15000, QStringLiteral("worker-pid"));
        bool ok = false;
        workerPid = pidRun.output.trimmed().toLongLong(&ok);
        tc.check(ok && workerPid > 1, QStringLiteral("cleanup: worker PID known"), QStringLiteral("pid=%1").arg(workerPid));
        if (ok && workerPid > 1) {
            const WslResult ps = wslScript(QStringLiteral("ps -o args= -p %1 2>/dev/null || true\n").arg(workerPid));
            tc.check(ps.output.contains(QStringLiteral("--noprofile")), QStringLiteral("cleanup: PID belongs to the persistent bash worker"),
                     QStringLiteral("ps=") + esc(ps.output));
        }
#else
        tc.check(false, QStringLiteral("cleanup: worker test on frozen legacy build"));
#endif
    } else {
        // Warm the distro so the stop/cleanup timings are not cold-start noise.
        runCommand(*runtime, caseDir, QStringLiteral("echo warm"), 60000, QStringLiteral("warm"));
    }

    const QString marker = QStringLiteral("ofwb-exit-") + uuidShort();
    Collector collector(*runtime);
    collector.start();
    runtime->run(caseDir, QStringLiteral("bash -c 'exec -a %1 sleep 30'").arg(marker), QStringLiteral("exit-cleanup"));
    const bool started = waitUntil([&] {
        const WslResult r = wslScript(QStringLiteral("pgrep -af '^%1' || true\n").arg(marker));
        return r.output.contains(marker);
    }, 10000);
    tc.check(started, QStringLiteral("cleanup: long command process is running before destruction"),
             QStringLiteral("marker=%1").arg(marker));

    delete runtime; // destructor must clean up the child group and the worker
    const bool gone = waitUntil([&] {
        QString script = QStringLiteral("pgrep -af '^%1' || true\n").arg(marker);
        if (workerPid > 1) {
            script += QStringLiteral("if kill -0 %1 2>/dev/null; then echo WORKER_ALIVE; else echo WORKER_DEAD; fi\n").arg(workerPid);
        } else {
            script += QStringLiteral("echo WORKER_DEAD\n");
        }
        const WslResult r = wslScript(script);
        return !r.output.contains(marker) && r.output.contains(QStringLiteral("WORKER_DEAD"));
    }, 6000);
    tc.check(gone, QStringLiteral("cleanup: destructor removed the child sleep and the worker bash"),
             QStringLiteral("workerPid=%1").arg(workerPid));
    if (!gone) {
        QString cleanup = QStringLiteral("pkill -KILL -f '^%1' 2>/dev/null || true\n").arg(marker);
        if (workerPid > 1)
            cleanup += QStringLiteral("kill -KILL %1 2>/dev/null || true\n").arg(workerPid);
        wslScript(cleanup);
    }
    Q_UNUSED(expectWorker);
}
#endif // !RUNTIME_LEGACY_BUILD

// ---------------------------------------------------------------------------
// Functional suite driver
// ---------------------------------------------------------------------------

#ifndef RUNTIME_LEGACY_BUILD
static void runFunctional(TestCtx &tc, bool expectWorker)
{
    tc.out << "\n===== FUNCTIONAL mode=" << (expectWorker ? "worker" : "legacy-forced") << " =====\n";
    const QSet<QString> hostBefore = hostTempSnapshot();
    const QStringList pidBefore = wslPidFiles();

    const QString sourceCase = projectRoot() + QStringLiteral("/examples/lidDrivenCavity");
    tc.check(QFileInfo::exists(sourceCase + QStringLiteral("/system/blockMeshDict")),
             QStringLiteral("setup: example case found"), sourceCase);
    const QString caseDir = QDir(QDir::tempPath()).filePath(QStringLiteral("ofwb-runtime-case-") + uuidShort());
    tc.check(copyDirRecursive(sourceCase, caseDir, QStringLiteral("constant/polyMesh")),
             QStringLiteral("setup: example copied to temp case"), caseDir);
    tc.check(!QFileInfo::exists(caseDir + QStringLiteral("/constant/polyMesh")),
             QStringLiteral("setup: temp case has no pre-built polyMesh"));

    {
        WbRuntime runtime;
        runtime.setConfig(makeConfig());
        QElapsedTimer readyTimer;
        readyTimer.start();
        runtime.warmUp();
        if (expectWorker) {
            const bool ready = waitUntil([&] { return runtime.isWorkerReady(); }, 35000);
            tc.check(ready, QStringLiteral("worker: warmUp reaches ready"),
                     QStringLiteral("ready_ms=%1 mode=%2 err=%3").arg(readyTimer.elapsed()).arg(runtime.workerMode(), esc(runtime.workerError())));
            tc.out << "META ready_ms=" << readyTimer.elapsed() << "\n";
            tc.check(runtime.workerMode() == QStringLiteral("ready"), QStringLiteral("worker: mode is ready"), runtime.workerMode());
            tc.check(!runtime.lastRunUsedWorker(), QStringLiteral("worker: no command dispatched yet"));
        } else {
            tc.check(runtime.workerMode() == QStringLiteral("disabled"), QStringLiteral("legacy-forced: workerMode disabled"), runtime.workerMode());
            tc.check(!runtime.isWorkerReady(), QStringLiteral("legacy-forced: worker not ready"));
        }

        testBasics(tc, runtime, caseDir, expectWorker);
        testOpenFoamCommands(tc, runtime, caseDir, expectWorker);
        testStop(tc, runtime, caseDir, expectWorker);
        testErrors(tc, runtime, caseDir, expectWorker);
        if (expectWorker) {
            testCrashAndRecovery(tc, runtime, caseDir);
            testConfigRestart(tc, runtime, caseDir);
            testBeginTimeoutFallback(tc, runtime, caseDir);
        }
        testBadBashrc(tc, caseDir, expectWorker);
        testExitCleanup(tc, caseDir, expectWorker);
    }

    removeTree(caseDir);
    const QSet<QString> hostAfter = hostTempSnapshot();
    const QStringList newHost = setDifference(hostAfter, hostBefore);
    const QStringList pidAfter = wslPidFiles();
    QStringList newPids;
    for (const QString &pid : pidAfter) {
        if (!pidBefore.contains(pid))
            newPids << pid;
    }
    tc.out << "\n--- residue ---\n";
    tc.check(newHost.isEmpty(), QStringLiteral("residue: no new ofwb-* files left in host temp"),
             QStringLiteral("new=") + esc(newHost.join(QStringLiteral(", "))));
    tc.check(newPids.isEmpty(), QStringLiteral("residue: no new /tmp/ofwb-*.pid left in WSL"),
             QStringLiteral("new=") + esc(newPids.join(QStringLiteral(", "))));
}
#endif // !RUNTIME_LEGACY_BUILD

// ---------------------------------------------------------------------------
// Benchmarks
// ---------------------------------------------------------------------------

#ifndef RUNTIME_LEGACY_BUILD
// Reproduces the "first command about 10 s after warmUp" situation, typically
// while WSL is still cold-booting.  Run it right after `wsl.exe --shutdown` to
// see the legacy fallback (the worker is not ready yet), then the same command
// again once the worker is ready.  Use OFWB_RUNTIME_DIAGNOSTICS=1 to also get
// the runtime's own "[worker] ..." notes in the output.
static void runColdScenario(TestCtx &tc)
{
    tc.out << "\n===== COLD-START SCENARIO (10 s after warmUp) =====\n";
    const QString caseDir = projectRoot() + QStringLiteral("/examples/lidDrivenCavity");
    WbRuntime runtime;
    runtime.setConfig(makeConfig());
    QString diagLog;
    QObject ctx;
    QObject::connect(&runtime, &WbRuntime::outputReady, &ctx,
                     [&diagLog](const QString &chunk) { diagLog += chunk; });
    QElapsedTimer timer;
    timer.start();
    runtime.warmUp();
    tc.out << "META cold warmUp_called mode=" << runtime.workerMode()
           << " diagnostics=" << (qEnvironmentVariableIsSet("OFWB_RUNTIME_DIAGNOSTICS") ? 1 : 0) << "\n";
    while (timer.elapsed() < 10000)
        sleepEvents(50);
    tc.out << "META cold at_ms=" << timer.elapsed() << " mode=" << runtime.workerMode()
           << " ready=" << runtime.isWorkerReady() << "\n";
    tc.out.flush();

    const RunResult first = runCommand(runtime, caseDir, QStringLiteral("echo v37-smoke"), 40000, QStringLiteral("cold-10s"));
    tc.out << "COLD at10s usedWorker=" << runtime.lastRunUsedWorker()
           << " mode=" << runtime.workerMode() << " ready=" << runtime.isWorkerReady()
           << " exit=" << first.exitCode << " elapsed_ms=" << first.elapsedMs
           << " out=" << esc(first.output) << "\n";
    tc.out.flush();

    const bool ready = waitUntil([&] { return runtime.isWorkerReady(); }, 40000);
    tc.out << "META cold worker_ready=" << ready << " at_ms=" << timer.elapsed()
           << " mode=" << runtime.workerMode() << " err=" << esc(runtime.workerError()) << "\n";
    tc.out.flush();

    const RunResult second = runCommand(runtime, caseDir, QStringLiteral("echo v37-smoke"), 30000, QStringLiteral("cold-ready"));
    tc.out << "COLD after-ready usedWorker=" << runtime.lastRunUsedWorker()
           << " mode=" << runtime.workerMode() << " exit=" << second.exitCode
           << " elapsed_ms=" << second.elapsedMs << " out=" << esc(second.output) << "\n";
    tc.out << "COLD diagnostics=" << esc(diagLog, 1200) << "\n";
    tc.out.flush();
}
#endif // !RUNTIME_LEGACY_BUILD

static double medianOf(QList<qint64> values)
{
    std::sort(values.begin(), values.end());
    const int n = values.size();
    if (n == 0)
        return -1.0;
    return (n % 2) ? double(values.at(n / 2)) : (double(values.at(n / 2 - 1)) + double(values.at(n / 2))) / 2.0;
}

static void runBench(TestCtx &tc, bool expectWorker)
{
    tc.out << "\n===== BENCH mode=" << (expectWorker ? "worker" : "legacy") << " =====\n";
    const QString caseDir = projectRoot() + QStringLiteral("/examples/lidDrivenCavity");
    tc.check(QFileInfo::exists(caseDir + QStringLiteral("/system/blockMeshDict")),
             QStringLiteral("bench: example case present"), caseDir);

    WbRuntime runtime;
    runtime.setConfig(makeConfig());
    QElapsedTimer readyTimer;
    readyTimer.start();
    runtime.warmUp();
#ifndef RUNTIME_LEGACY_BUILD
    if (expectWorker) {
        const bool ready = waitUntil([&] { return runtime.isWorkerReady(); }, 40000);
        const qint64 readyMs = readyTimer.elapsed();
        tc.check(ready, QStringLiteral("bench: worker ready"),
                 QStringLiteral("ready_ms=%1 mode=%2 err=%3").arg(readyMs).arg(runtime.workerMode(), esc(runtime.workerError())));
        tc.out << "META ready_ms=" << readyMs << "\n";
    } else {
        tc.check(runtime.workerMode() == QStringLiteral("disabled"),
                 QStringLiteral("bench-legacy: worker disabled"), runtime.workerMode());
    }
#else
    Q_UNUSED(expectWorker);
    tc.out << "META implementation=legacy-frozen (pre-worker wbruntime.cpp)\n";
#endif

    // The first command is reported separately and excluded from the medians;
    // it also ensures the distro is hot for the legacy baseline.
    const RunResult warm = runCommand(runtime, caseDir, QStringLiteral("echo warm"), 60000, QStringLiteral("bench-warm"));
    tc.check(warm.finished && warm.exitCode == 0 && warm.output == QStringLiteral("warm\n"),
             QStringLiteral("bench: untimed warm-up command"),
             QStringLiteral("exit=%1 ms=%2 out=%3").arg(warm.exitCode).arg(warm.elapsedMs).arg(esc(warm.output)));
    tc.out << "META warm_ms=" << warm.elapsedMs << "\n";
#ifndef RUNTIME_LEGACY_BUILD
    tc.check(runtime.lastRunUsedWorker() == expectWorker, QStringLiteral("bench: warm-up dispatch path"),
             QStringLiteral("usedWorker=%1").arg(runtime.lastRunUsedWorker()));
#endif

    const QList<QString> commands = {
        QStringLiteral("echo hello"),
        QStringLiteral("pwd"),
        QStringLiteral("ls system | head -3")
    };
    const int iterations = 7;
    const QString expectedPwd = runtime.toRuntimePath(caseDir) + QStringLiteral("\n");
    double echoMedian = -1.0;
    double pwdMedian = -1.0;
    double lsMedian = -1.0;

    for (const QString &command : commands) {
        QList<qint64> times;
        bool allOk = true;
        bool allDispatchedAsExpected = true;
        for (int i = 0; i < iterations; ++i) {
            const RunResult r = runCommand(runtime, caseDir, command, 60000,
                                           QStringLiteral("bench-%1").arg(i));
            times.append(r.elapsedMs);
            bool ok = r.finished && !r.timedOut && !r.crashed && r.exitCode == 0;
            if (command == QStringLiteral("echo hello"))
                ok = ok && r.output == QStringLiteral("hello\n");
            else if (command == QStringLiteral("pwd"))
                ok = ok && r.output == expectedPwd;
            else
                ok = ok && !r.output.trimmed().isEmpty() && r.output.count(QLatin1Char('\n')) <= 3
                     && r.output.contains(QStringLiteral("blockMeshDict"));
            if (!ok) {
                allOk = false;
                tc.out << "  iteration " << i << " FAILED: exit=" << r.exitCode << " crashed=" << r.crashed
                       << " timeout=" << r.timedOut << " ms=" << r.elapsedMs
                       << " out=" << esc(r.output) << "\n";
            }
#ifndef RUNTIME_LEGACY_BUILD
            if (runtime.lastRunUsedWorker() != expectWorker)
                allDispatchedAsExpected = false;
#endif
        }
        QList<qint64> sorted = times;
        std::sort(sorted.begin(), sorted.end());
        qint64 sum = 0;
        for (qint64 t : times)
            sum += t;
        const double median = medianOf(times);
        const double mean = double(sum) / double(times.size());
        if (command == QStringLiteral("echo hello"))
            echoMedian = median;
        else if (command == QStringLiteral("pwd"))
            pwdMedian = median;
        else
            lsMedian = median;

        tc.out << "BENCH cmd=\"" << command << "\" n=" << iterations
               << " median_ms=" << QString::number(median, 'f', 1)
               << " min_ms=" << sorted.first() << " max_ms=" << sorted.last()
               << " mean_ms=" << QString::number(mean, 'f', 1)
               << " runs_ms=[";
        for (int i = 0; i < times.size(); ++i) {
            if (i)
                tc.out << ",";
            tc.out << times.at(i);
        }
        tc.out << "]\n";
        tc.out.flush();

        tc.check(allOk, QStringLiteral("bench: %1 - all %2 iterations succeeded").arg(command).arg(iterations));
#ifndef RUNTIME_LEGACY_BUILD
        tc.check(allDispatchedAsExpected, QStringLiteral("bench: %1 - stable dispatch path").arg(command));
#endif
        if (expectWorker) {
            tc.check(median >= 0.0 && median <= 250.0,
                     QStringLiteral("bench: %1 - median <= 250 ms").arg(command),
                     QStringLiteral("median_ms=") + QString::number(median, 'f', 1));
        }
    }

    tc.out << "BENCH-SUMMARY mode=" << (expectWorker ? "worker" : "legacy")
           << " echo_median_ms=" << QString::number(echoMedian, 'f', 1)
           << " pwd_median_ms=" << QString::number(pwdMedian, 'f', 1)
           << " ls_median_ms=" << QString::number(lsMedian, 'f', 1) << "\n";
    tc.out.flush();
}

// ---------------------------------------------------------------------------
// Frozen legacy implementation: stop() probe (shows whether the old
// `wsl.exe ... bash -lc kill` path actually killed the Linux process group).
// ---------------------------------------------------------------------------

#ifdef RUNTIME_LEGACY_BUILD
static void runLegacyStop(TestCtx &tc)
{
    tc.out << "\n===== LEGACY-FROZEN STOP PROBE =====\n";
    WbRuntime runtime;
    runtime.setConfig(makeConfig());
    runtime.warmUp();
    const QString caseDir = projectRoot() + QStringLiteral("/examples/lidDrivenCavity");
    const RunResult warm = runCommand(runtime, caseDir, QStringLiteral("echo warm"), 60000, QStringLiteral("warm"));
    tc.check(warm.finished && warm.exitCode == 0, QStringLiteral("legacy-frozen: warm command"),
             QStringLiteral("exit=%1 ms=%2").arg(warm.exitCode).arg(warm.elapsedMs));

    const QString marker = QStringLiteral("ofwb-oldstop-") + uuidShort();
    const StopResult s = runThenStop(runtime, caseDir,
                                     QStringLiteral("bash -c 'exec -a %1 sleep 30'").arg(marker),
                                     1000, 12000, QStringLiteral("old-stop"));
    tc.out << "META legacy_stop finished=" << s.run.finished << " timeout=" << s.run.timedOut
           << " exit=" << s.run.exitCode << " crashed=" << s.run.crashed
           << " stop_to_finish_ms=" << s.stopToFinishMs << "\n";
    sleepEvents(600);
    const QStringList residual = pgrepMarker(marker);
    tc.out << "META legacy_stop residual=" << esc(residual.join(QStringLiteral(" | ")), 240) << "\n";
    if (!residual.isEmpty())
        wslScript(QStringLiteral("pkill -KILL -f '^%1' 2>/dev/null || true\n").arg(marker));
    tc.check(s.run.finished, QStringLiteral("legacy-frozen: stop produced finished"));
    const RunResult after = runCommand(runtime, caseDir, QStringLiteral("echo after-stop"), 30000, QStringLiteral("after-stop"));
    tc.check(after.finished && after.exitCode == 0 && after.output == QStringLiteral("after-stop\n"),
             QStringLiteral("legacy-frozen: next command works"), QStringLiteral("out=") + esc(after.output));
    Q_UNUSED(tc);
}
#endif

// ---------------------------------------------------------------------------
// main
// ---------------------------------------------------------------------------

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    QTextStream out(stdout);

    QString mode = QStringLiteral("all");
    for (int i = 1; i < argc; ++i) {
        const QString arg = QString::fromLocal8Bit(argv[i]);
        if (arg.startsWith(QStringLiteral("--mode=")))
            mode = arg.mid(7).trimmed().toLower();
    }

    TestCtx tc{ out, 0, 0, QStringList() };
    out << "META mode=" << mode
        << " build=" << (kNewRuntime ? "new-runtime" : "legacy-frozen")
        << " date=" << QDateTime::currentDateTime().toString(Qt::ISODate) << "\n";
    out.flush();

#ifdef RUNTIME_LEGACY_BUILD
    if (mode == QStringLiteral("bench") || mode == QStringLiteral("all")) {
        qunsetenv("OFWB_RUNTIME_LEGACY");
        runBench(tc, false);
    }
    if (mode == QStringLiteral("stop") || mode == QStringLiteral("all"))
        runLegacyStop(tc);
#else
    if (mode == QStringLiteral("cold")) {
        qunsetenv("OFWB_RUNTIME_LEGACY");
        runColdScenario(tc);
    }
    if (mode == QStringLiteral("functional") || mode == QStringLiteral("all")) {
        qunsetenv("OFWB_RUNTIME_LEGACY");
        runFunctional(tc, true);
    }
    if (mode == QStringLiteral("bench") || mode == QStringLiteral("all")) {
        qunsetenv("OFWB_RUNTIME_LEGACY");
        runBench(tc, true);
    }
    if (mode == QStringLiteral("functional-legacy") || mode == QStringLiteral("all")) {
        qputenv("OFWB_RUNTIME_LEGACY", "1");
        runFunctional(tc, false);
    }
    if (mode == QStringLiteral("bench-legacy") || mode == QStringLiteral("all")) {
        qputenv("OFWB_RUNTIME_LEGACY", "1");
        runBench(tc, false);
    }
    qunsetenv("OFWB_RUNTIME_LEGACY");
#endif

    out << "\nRESULT passed=" << tc.passed << " failed=" << tc.failed << "\n";
    if (!tc.failures.isEmpty()) {
        out << "FAILED CHECKS:\n";
        for (const QString &name : tc.failures)
            out << "  - " << name << "\n";
    }
    out.flush();
    return tc.failed == 0 ? 0 : 1;
}
