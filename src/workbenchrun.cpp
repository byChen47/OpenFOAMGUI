#include "workbenchwindow.h"

#include "wbcase.h"
#include "wbcatalog.h"
#include "wbconsole.h"
#include "wbinspector.h"
#include "wbmeshscene.h"
#include "wbribbon.h"
#include "wbrunpanel.h"
#include "wbruntime.h"
#include "wbsimulationtree.h"
#include "wbtheme.h"

#include <QApplication>
#include <QDir>
#include <QFileInfo>
#include <QLineEdit>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRegularExpression>
#include <QSet>
#include <QSettings>
#include <QTextEdit>
#include <QTimer>

namespace
{
bool containsWord(const QString &text, const QString &word)
{
    if (word.isEmpty()) return false;
    if (text.trimmed() == word) return true;
    const QRegularExpression re(QStringLiteral("(^|\\s)%1(\\s|$)").arg(QRegularExpression::escape(word)));
    return re.match(text).hasMatch();
}

QString shortCommand(const QString &cmd)
{
    const QString one = cmd.simplified();
    return one.size() > 36 ? one.left(35) + QStringLiteral("…") : one;
}

// Solver progress lines ("Time = 0.25").  Compiled once instead of rebuilding
// a QRegularExpression for every output line.
const QRegularExpression kTimeLineRe(QStringLiteral("^Time\\s*=\\s*([-+0-9.eE]+)"));

// Commands typed into the Console that only read the case.  When one of these
// finishes, finishRun() skips the full case/tree/scene reload: nothing on disk
// changed, and reloading reset transient view state (camera, active field) for
// no reason.  Anything not clearly read-only (writers, redirects, command
// substitution, unknown programs, …) keeps the previous full refresh so run
// results and newly written files still show up immediately.
bool isReadOnlyConsoleCommand(const QString &command)
{
    static const QSet<QString> readOnlyPrograms = {
        QStringLiteral("echo"), QStringLiteral("printf"), QStringLiteral("pwd"),
        QStringLiteral("ls"), QStringLiteral("dir"), QStringLiteral("cat"),
        QStringLiteral("head"), QStringLiteral("tail"), QStringLiteral("grep"),
        QStringLiteral("egrep"), QStringLiteral("fgrep"), QStringLiteral("wc"),
        QStringLiteral("env"), QStringLiteral("printenv"), QStringLiteral("which"),
        QStringLiteral("type"), QStringLiteral("date"), QStringLiteral("cal"),
        QStringLiteral("uptime"), QStringLiteral("whoami"), QStringLiteral("id"),
        QStringLiteral("uname"), QStringLiteral("hostname"), QStringLiteral("ps"),
        QStringLiteral("df"), QStringLiteral("du"), QStringLiteral("stat"),
        QStringLiteral("file"), QStringLiteral("realpath"), QStringLiteral("readlink"),
        QStringLiteral("dirname"), QStringLiteral("basename"), QStringLiteral("true"),
        QStringLiteral("false"), QStringLiteral("test"), QStringLiteral("sleep"),
        QStringLiteral("foamListTimes")
    };

    // Redirection, here-docs, command substitution and newlines can write to
    // files or run arbitrary code behind a read-only program name.
    if (command.contains(QLatin1Char('>')) || command.contains(QLatin1Char('<'))
        || command.contains(QLatin1Char('`')) || command.contains(QLatin1Char('\n'))
        || command.contains(QLatin1Char('\r')) || command.contains(QStringLiteral("$("))
        || command.contains(QStringLiteral("${")))
        return false;

    static const QRegularExpression separatorRe(QStringLiteral("[;|&]"));
    const QStringList segments = command.split(separatorRe, Qt::SkipEmptyParts);
    if (segments.isEmpty())
        return false;

    for (const QString &rawSegment : segments) {
        const QStringList tokens = rawSegment.trimmed().split(QRegularExpression(QStringLiteral("\\s+")),
                                                             Qt::SkipEmptyParts);
        if (tokens.isEmpty())
            return false;
        const QString &program = tokens.first();
        if (!readOnlyPrograms.contains(program))
            return false;

        if (program == QLatin1String("env")) {
            // `env` runs an arbitrary program when given a command word; allow
            // only bare `env` / `env NAME=VALUE` listings.
            for (int i = 1; i < tokens.size(); ++i) {
                if (!tokens.at(i).contains(QLatin1Char('=')))
                    return false;
            }
        } else if (program == QLatin1String("foamListTimes")) {
            // `foamListTimes -rm` deletes time directories — not read-only.
            for (int i = 1; i < tokens.size(); ++i) {
                if (tokens.at(i).startsWith(QStringLiteral("-rm")))
                    return false;
            }
        } else if (program == QLatin1String("date") || program == QLatin1String("hostname")) {
            // `date -s` / `hostname NAME` change system state; only plain reads.
            for (int i = 1; i < tokens.size(); ++i) {
                if (tokens.at(i).startsWith(QStringLiteral("-s")) || tokens.at(i).startsWith(QStringLiteral("--set"))
                    || (program == QLatin1String("hostname") && !tokens.at(i).startsWith(QLatin1Char('-'))))
                    return false;
            }
        } else if (program == QLatin1String("file")) {
            // `file -C` compiles a magic file.
            for (int i = 1; i < tokens.size(); ++i) {
                if (tokens.at(i) == QLatin1String("-C") || tokens.at(i) == QLatin1String("-c"))
                    return false;
            }
        }
    }
    return true;
}

// True when two scans describe the same UI-visible case state.  Used between
// workflow steps so a read-only step (checkMesh) or a step that only writes
// processor directories (decomposePar) does not trigger another full mesh/field
// reload of every scene.  `files` (the command-palette inventory) is excluded:
// it is refreshed at the end of the run anyway.
bool sameCaseInfo(const WbCase::CaseInfo &a, const WbCase::CaseInfo &b)
{
    if (a.casePath != b.casePath || a.name != b.name || a.valid != b.valid
        || a.hasControlDict != b.hasControlDict || a.hasBlockMeshDict != b.hasBlockMeshDict
        || a.hasSnappyDict != b.hasSnappyDict || a.hasPolyMesh != b.hasPolyMesh
        || a.hasDecomposeDict != b.hasDecomposeDict || a.hasTurbulence != b.hasTurbulence
        || a.hasTransport != b.hasTransport || a.meshError != b.meshError
        || a.application != b.application || a.startFrom != b.startFrom
        || a.startTime != b.startTime || a.endTime != b.endTime
        || a.deltaT != b.deltaT || a.writeInterval != b.writeInterval
        || a.cells != b.cells || a.faces != b.faces || a.points != b.points
        || a.processors != b.processors || a.turbulence != b.turbulence
        || a.turbulenceModel != b.turbulenceModel || a.transportModel != b.transportModel
        || a.nu != b.nu || a.timeDirs != b.timeDirs || a.latestTime != b.latestTime
        || a.logFiles != b.logFiles || a.patches.size() != b.patches.size()
        || a.fields.size() != b.fields.size())
        return false;
    for (int i = 0; i < a.patches.size(); ++i) {
        const WbCase::PatchInfo &pa = a.patches.at(i);
        const WbCase::PatchInfo &pb = b.patches.at(i);
        if (pa.name != pb.name || pa.type != pb.type || pa.nFaces != pb.nFaces
            || pa.startFace != pb.startFace)
            return false;
    }
    for (int i = 0; i < a.fields.size(); ++i) {
        const WbCase::FieldInfo &fa = a.fields.at(i);
        const WbCase::FieldInfo &fb = b.fields.at(i);
        if (fa.name != fb.name || fa.classType != fb.classType || fa.filePath != fb.filePath)
            return false;
    }
    return true;
}

// Commands that can rebuild or reorder constant/polyMesh.  Scene refreshes
// after any other command (solvers, post-processing, reconstructPar, …) use the
// quiet path that keeps camera, locks, representation and Slice/Clip state.
bool commandTouchesMesh(const QString &command)
{
    return containsWord(command, QStringLiteral("blockMesh"))
        || containsWord(command, QStringLiteral("snappyHexMesh"))
        || containsWord(command, QStringLiteral("renumberMesh"));
}
}

// ─────────────────────────────────────────────────────────────────────────
// Run settings
// ─────────────────────────────────────────────────────────────────────────

void WorkbenchWindow::applyRunSettings()
{
    applyRunSettingsInternal(true);
}

bool WorkbenchWindow::applyRunSettingsInternal(bool showDialogs)
{
    if (!m_hasCase || m_running) return false;
    const QString app = m_runPanel->application().trimmed();
    const QString startFrom = m_runPanel->startFrom();
    const double endTime = m_runPanel->endTime();
    const double deltaT = m_runPanel->deltaT();
    const int writeInterval = m_runPanel->writeInterval();
    const int cores = m_runPanel->isParallel() ? m_runPanel->cores() : 1;

    QString error;
    if (!WbCase::writeControlSettings(m_case.casePath, app, startFrom, endTime, deltaT, writeInterval, &error)) {
        m_console->appendLog(WbLogLevel::Error, QStringLiteral("Apply failed: ") + error, true);
        if (showDialogs) QMessageBox::warning(this, QStringLiteral("Could not apply settings"), error);
        return false;
    }
    if (!WbCase::writeDecomposeSettings(m_case.casePath, cores, &error)) {
        m_console->appendLog(WbLogLevel::Error, QStringLiteral("Apply failed: ") + error, true);
        if (showDialogs) QMessageBox::warning(this, QStringLiteral("Could not apply settings"), error);
        return false;
    }
    m_runPanel->markApplied();
    m_console->appendLog(WbLogLevel::Success,
        QStringLiteral("Applied run settings to system/controlDict and system/decomposeParDict  ·  %1, %2 core(s).")
            .arg(app).arg(cores), true);
    // Apply just wrote these values; keep the panel's workflow steps and
    // parallel choice (the latter cannot be inferred from disk before the
    // first decomposePar creates processor0).
    refreshCase(false, true, false);
    m_runPanel->setStatusLine(QStringLiteral("Settings applied. Review the command preview, then start."));
    showRunSetupPage();
    return true;
}

bool WorkbenchWindow::resolveRunSettingsBeforeRun()
{
    if (!m_runPanel->isDirty()) return true;
    QMessageBox box(this);
    box.setIcon(QMessageBox::Question);
    box.setWindowTitle(QStringLiteral("Unapplied run settings"));
    box.setText(QStringLiteral("Run Setup contains changes that have not been written to the case."));
    box.setInformativeText(QStringLiteral(
        "Choose “Apply and run” to write controlDict and decomposeParDict first. "
        "Choose “Run with case files” to ignore the panel edits for this run."));
    QPushButton *applyBtn = box.addButton(QStringLiteral("Apply and run"), QMessageBox::AcceptRole);
    QPushButton *runBtn = box.addButton(QStringLiteral("Run with case files"), QMessageBox::DestructiveRole);
    QPushButton *cancelBtn = box.addButton(QMessageBox::Cancel);
    box.setDefaultButton(applyBtn);
    box.exec();
    if (!box.clickedButton() || box.clickedButton() == cancelBtn) return false;
    if (box.clickedButton() == runBtn) return true;
    return applyRunSettingsInternal(true);
}

// ─────────────────────────────────────────────────────────────────────────
// Run entry points
// ─────────────────────────────────────────────────────────────────────────

void WorkbenchWindow::runSolver()
{
    if (!m_hasCase) {
        m_console->appendLog(WbLogLevel::Warning, QStringLiteral("Open a case before running a solver."), true);
        return;
    }
    if (m_running) return;

    const QString app = m_runPanel->application().trimmed();
    const bool parallel = m_runPanel->isParallel();
    const QString solverCmd = m_runPanel->solverCommand();
    if (app.isEmpty() || solverCmd.isEmpty()) {
        m_console->appendLog(WbLogLevel::Error, QStringLiteral("No solver application is selected."), true);
        return;
    }
    if (!m_case.hasPolyMesh) {
        m_console->appendLog(WbLogLevel::Warning,
            QStringLiteral("Cannot run %1: the case has no generated mesh.").arg(app), true);
        QMessageBox::information(this, QStringLiteral("Mesh required"),
            QStringLiteral("This case has no constant/polyMesh yet.\n\n"
                           "Run Generate Mesh (blockMesh) first, or start the full Run Workflow which includes meshing."));
        return;
    }
    if (!ensureRuntime()) return;
    if (!resolveRunSettingsBeforeRun()) return;
    if (parallel && !QFileInfo::exists(QDir(m_case.casePath).filePath(QStringLiteral("processor0")))) {
        m_console->appendLog(WbLogLevel::Warning,
            QStringLiteral("Parallel run needs a decomposed mesh. Run Decompose or the full workflow first."), true);
        QMessageBox::information(this, QStringLiteral("Decompose first"),
            QStringLiteral("A parallel run needs processor0/, processor1/, … directories.\n\n"
                           "Run Decompose from the Mesh ribbon, tick Decompose in Run Setup, or use Run Workflow."));
        showRunSetupPage();
        return;
    }
    startQueue({ solverCmd }, QStringLiteral("Solver"), app,
               m_case.endTime > 0 ? m_case.endTime : m_runPanel->endTime(), true);
}

void WorkbenchWindow::runWorkflow()
{
    if (!m_hasCase) {
        m_console->appendLog(WbLogLevel::Warning, QStringLiteral("Open a case before running a workflow."), true);
        return;
    }
    if (m_running) return;

    const QStringList commands = m_runPanel->pipelineCommands();
    const QString app = m_runPanel->application().trimmed();
    const bool meshStep = m_runPanel->stepBlockMesh();
    if (commands.isEmpty()) {
        m_console->appendLog(WbLogLevel::Warning, QStringLiteral("No workflow steps are selected in Run Setup."), true);
        showRunSetupPage();
        return;
    }
    if (!m_case.hasPolyMesh && !meshStep) {
        m_console->appendLog(WbLogLevel::Warning,
            QStringLiteral("No mesh exists and Generate mesh is not selected in the workflow."), true);
        QMessageBox::information(this, QStringLiteral("Mesh step required"),
            QStringLiteral("This case has no constant/polyMesh. Tick “Generate mesh” in Run Setup, "
                           "or run blockMesh from the Mesh ribbon first."));
        showRunSetupPage();
        return;
    }
    if (meshStep && !m_case.hasBlockMeshDict) {
        m_console->appendLog(WbLogLevel::Error, QStringLiteral("Generate mesh is checked but system/blockMeshDict is missing."), true);
        return;
    }
    if (m_runPanel->stepSolve() && app.isEmpty()) {
        m_console->appendLog(WbLogLevel::Error, QStringLiteral("Solve is checked but no solver application is selected."), true);
        return;
    }
    if (!ensureRuntime()) return;
    if (!resolveRunSettingsBeforeRun()) return;
    const double endTime = m_case.endTime > 0 ? m_case.endTime : m_runPanel->endTime();
    startQueue(commands, QStringLiteral("Workflow"), app, endTime, false);
}

void WorkbenchWindow::runSingleCommand(const QString &catalogId)
{
    if (!m_hasCase) {
        m_console->appendLog(WbLogLevel::Warning, QStringLiteral("Open a case before running commands."), true);
        return;
    }
    if (m_running) return;
    const WbCommandDef *def = WbCatalog::command(catalogId);
    if (!def) {
        m_console->appendLog(WbLogLevel::Error, QStringLiteral("Unknown OpenFOAM command: ") + catalogId, true);
        return;
    }
    const QDir dir(m_case.casePath);
    const auto requireFile = [&](const QString &rel) -> bool {
        if (QFileInfo::exists(dir.filePath(rel))) return true;
        m_console->appendLog(WbLogLevel::Warning,
            QStringLiteral("%1 needs %2, which is not present in this case.").arg(def->title, rel), true);
        QMessageBox::information(this, QStringLiteral("Required file missing"),
            QStringLiteral("%1 requires %2.\n\nAdd the dictionary or choose a different case/template.").arg(def->title, rel));
        return false;
    };
    if (!def->requiresFile.isEmpty() && !requireFile(def->requiresFile)) return;

    static const QSet<QString> meshCommands = {
        QStringLiteral("checkMesh"), QStringLiteral("renumberMesh"), QStringLiteral("decomposePar"),
        QStringLiteral("reconstructPar"), QStringLiteral("foamToVTK"), QStringLiteral("postProcess")
    };
    if (meshCommands.contains(catalogId) && !m_case.hasPolyMesh) {
        m_console->appendLog(WbLogLevel::Warning,
            QStringLiteral("%1 needs a generated mesh. Run blockMesh first.").arg(def->title), true);
        QMessageBox::information(this, QStringLiteral("Mesh required"),
            QStringLiteral("%1 needs constant/polyMesh.\n\nRun Generate Mesh first.").arg(def->title));
        return;
    }
    if (catalogId == QStringLiteral("reconstructPar")
        && !QFileInfo::exists(dir.filePath(QStringLiteral("processor0")))) {
        m_console->appendLog(WbLogLevel::Warning,
            QStringLiteral("No processor directories were found — nothing to reconstruct."), true);
        return;
    }
    if (catalogId == QStringLiteral("snappyHexMesh")
        && !QFileInfo::exists(dir.filePath(QStringLiteral("constant/triSurface")))) {
        m_console->appendLog(WbLogLevel::Warning,
            QStringLiteral("snappyHexMesh usually needs surface files under constant/triSurface; none were found. Continuing anyway."), true);
    }
    if (!ensureRuntime()) return;
    startQueue({ def->commandLine() }, def->title, QString(), 0.0, false, catalogId);
}

void WorkbenchWindow::runArbitraryCommand(const QString &command)
{
    const QString cmd = command.trimmed();
    if (cmd.isEmpty()) return;
    if (m_running) {
        m_console->appendLog(WbLogLevel::Warning, QStringLiteral("A command is already running — stop it first."), true);
        return;
    }
    if (!m_hasCase) {
        m_console->appendLog(WbLogLevel::Warning, QStringLiteral("Open a case before running commands."), true);
        return;
    }
    if (!ensureRuntime()) return;
    m_consoleRun = true;
    startQueue({ cmd }, shortCommand(cmd), QString(), 0.0, false);
}

// ─────────────────────────────────────────────────────────────────────────
// Queue / process handling
// ─────────────────────────────────────────────────────────────────────────

void WorkbenchWindow::startQueue(const QStringList &queue, const QString &label,
                                 const QString &solver, double endTime, bool solverMode,
                                 const QString &singleId)
{
    if (queue.isEmpty()) return;
    m_pipeline = queue;
    m_pipelinePos = 0;
    m_solverMode = solverMode;
    m_activeSolver = solver;
    m_singleCommandId = singleId;
    m_runEndTime = endTime > 0.0 ? endTime : (m_case.endTime > 0.0 ? m_case.endTime : 0.0);
    m_runStartTime = m_case.startTime > 0.0 ? m_case.startTime : 0.0;
    m_solverStep = false;
    m_stopRequested = false;
    m_parseBuffer.clear();
    m_running = true;
    m_lastRunLabel = label;

    // Bring the active scene (most recently active when an editor is in
    // front) to the front; never jump to a hard-coded tab index.
    if (WbMeshScene *scene = currentScene()) {
        if (m_tabs->currentWidget() != scene) m_tabs->setCurrentWidget(scene);
    }
    m_console->appendSeparator(QStringLiteral("Run  ·  ") + label);
    m_console->setRunning(true, label);
    m_console->setProgress(0);
    m_console->setSessionState(QStringLiteral("Running  ·  ") + label, WbLogLevel::Command);
    m_console->setInputEnabled(false);
    m_runPanel->setRunning(true);
    m_runPanel->setStatusLine(QStringLiteral("Starting ") + label + QStringLiteral("…"));
    showConsolePanel(true);
    updateStatusBar();
    updateCommandStates();
    startNextStep();
}

QString WorkbenchWindow::stepLabel(const QString &command, int index, int total) const
{
    Q_UNUSED(index);
    Q_UNUSED(total);
    const QString c = command.trimmed();
    if (commandIsSolver(c)) return m_activeSolver.isEmpty() ? QStringLiteral("Solver") : m_activeSolver;
    if (c.contains(QStringLiteral("snappyHexMesh"))) return QStringLiteral("snappyHexMesh");
    if (c.contains(QStringLiteral("blockMesh"))) return QStringLiteral("blockMesh");
    if (c.contains(QStringLiteral("checkMesh"))) return QStringLiteral("checkMesh");
    if (c.contains(QStringLiteral("renumberMesh"))) return QStringLiteral("renumberMesh");
    if (c.contains(QStringLiteral("decomposePar"))) return QStringLiteral("decomposePar");
    if (c.contains(QStringLiteral("reconstructPar"))) return QStringLiteral("reconstructPar");
    if (c.contains(QStringLiteral("postProcess"))) return QStringLiteral("postProcess");
    if (c.contains(QStringLiteral("foamToVTK"))) return QStringLiteral("foamToVTK");
    return shortCommand(c);
}

bool WorkbenchWindow::commandIsSolver(const QString &command) const
{
    if (m_solverMode) return true;
    if (!m_activeSolver.isEmpty() && containsWord(command, m_activeSolver)) return true;
    for (const WbSolverDef &s : WbCatalog::solvers()) {
        if (containsWord(command, s.name)) return true;
    }
    return false;
}

void WorkbenchWindow::startNextStep()
{
    if (!m_running) return;
    if (m_stopRequested) { finishRun(false, QStringLiteral("Stopped")); return; }
    if (m_pipelinePos >= m_pipeline.size()) { finishRun(true, QStringLiteral("Completed")); return; }

    const QString cmd = m_pipeline.at(m_pipelinePos);
    m_solverStep = commandIsSolver(cmd);
    m_parseBuffer.clear();
    const QString label = stepLabel(cmd, m_pipelinePos, m_pipeline.size());
    m_lastRunLabel = label;
    m_console->setRunningLabel(label);
    m_console->setSessionState(QStringLiteral("Running  ·  %1").arg(label), WbLogLevel::Command);
    const int base = int(1000.0 * m_pipelinePos / qMax(1, m_pipeline.size()));
    m_console->setProgress(base);
    m_runPanel->setStatusLine(QStringLiteral("Step %1 of %2  ·  %3").arg(m_pipelinePos + 1).arg(m_pipeline.size()).arg(label));
    updateStatusBar();
    m_runtime->run(m_case.casePath, cmd, label);
}

void WorkbenchWindow::onRuntimeOutput(const QString &chunk)
{
    m_console->appendRaw(chunk);
    if (!m_running || !m_solverStep || m_runEndTime <= 0.0) return;
    m_parseBuffer += chunk;
    m_parseBuffer.replace(QStringLiteral("\r\n"), QStringLiteral("\n"));
    m_parseBuffer.replace(QLatin1Char('\r'), QLatin1Char('\n'));
    int nl = -1;
    int from = 0;
    while ((nl = m_parseBuffer.indexOf(QLatin1Char('\n'), from)) >= 0) {
        const QString line = m_parseBuffer.mid(from, nl - from).trimmed();
        from = nl + 1;
        const auto m = kTimeLineRe.match(line);
        if (m.hasMatch()) {
            bool ok = false;
            const double t = m.captured(1).toDouble(&ok);
            if (!ok) continue;
            const double span = qMax(1e-12, m_runEndTime - m_runStartTime);
            const double frac = qBound(0.0, (t - m_runStartTime) / span, 1.0);
            const double overall = (double(m_pipelinePos) + frac) / double(qMax(1, m_pipeline.size()));
            m_console->setProgress(qBound(0, int(overall * 1000.0 + 0.5), 1000));
        }
    }
    // Drop the consumed prefix once instead of erase-shifting the buffer for
    // every line (chunks can contain dozens of solver lines).
    if (from > 0)
        m_parseBuffer.remove(0, from);
    if (m_parseBuffer.size() > 65536) m_parseBuffer = m_parseBuffer.right(4096);
}

void WorkbenchWindow::onRuntimeFinished(int exitCode, bool crashed, const QString &label)
{
    if (!m_running) return;
    m_console->flushRaw();
    m_parseBuffer.clear();

    if (m_stopRequested) {
        m_console->appendLog(WbLogLevel::Warning, QStringLiteral("Stopped by user: ") + label, true);
        finishRun(false, QStringLiteral("Stopped"));
        return;
    }
    if (crashed || exitCode != 0) {
        m_console->appendLog(WbLogLevel::Error,
            QStringLiteral("Command failed (exit code %1): %2").arg(exitCode).arg(label), true);
        finishRun(false, QStringLiteral("Failed"));
        return;
    }

    m_console->appendLog(WbLogLevel::Success, QStringLiteral("Completed: ") + label, true);
    const QString finishedCommand = m_pipeline.value(m_pipelinePos);
    const bool meshMayChange = commandTouchesMesh(finishedCommand);
    ++m_pipelinePos;

    if (m_pipelinePos < m_pipeline.size()) {
        // Refresh mesh/case data between steps so the scene reflects blockMesh
        // and new time directories even while a longer pipeline is still
        // running.  The last step intentionally skips this: finishRun()
        // reloads the case, tree and every scene once 90 ms later, so doing
        // both rescans/rebuilds everything twice in a row.
        WbCase::CaseInfo info;
        QString error;
        if (WbCase::scanCase(m_case.casePath, info, &error)) {
            if (!sameCaseInfo(m_case, info)) {
                m_case = info;
                m_tree->setCase(m_case);
                m_tree->selectNode(m_selectedNode, false);
                // Every open scene follows the refreshed case.  Mesh-building
                // steps reload the mesh; solver/post steps update fields and
                // times in place so the camera and display state survive.
                for (WbMeshScene *scene : m_scenes) {
                    if (meshMayChange)
                        scene->setCase(m_case.casePath);
                    else
                        scene->refreshCaseData();
                }
                updateCaseHeader();
                updateStatusBar();
                updateInspector(m_selectedNode);
            }
        }
        QTimer::singleShot(90, this, [this]() {
            if (!m_running) return;
            if (m_stopRequested) { finishRun(false, QStringLiteral("Stopped")); return; }
            startNextStep();
        });
    } else {
        QTimer::singleShot(90, this, [this]() {
            if (!m_running) return;
            finishRun(!m_stopRequested, m_stopRequested ? QStringLiteral("Stopped") : QStringLiteral("Completed"));
        });
    }
}

void WorkbenchWindow::stopRun()
{
    if (!m_running || m_stopRequested) return;
    m_stopRequested = true;
    m_console->appendLog(WbLogLevel::Warning, QStringLiteral("Stop requested — terminating the running process group…"), true);
    m_console->setSessionState(QStringLiteral("Stopping…"), WbLogLevel::Warning);
    m_runPanel->setStatusLine(QStringLiteral("Stopping…"));
    m_runtime->stop();
}

void WorkbenchWindow::finishRun(bool success, const QString &status)
{
    if (!m_running) return;
    m_console->flushRaw();
    m_console->setRunning(false);
    m_console->resetProgress();
    m_running = false;
    m_stopRequested = false;
    m_parseBuffer.clear();

    const QString singleId = m_singleCommandId;
    const bool fromConsole = m_consoleRun;
    const QStringList runCommands = m_pipeline;
    const QString consoleCommand = runCommands.join(QStringLiteral(" ; "));
    // Read-only Console commands leave the case untouched; skip the full
    // rescan/tree rebuild/scene reload below (the background file and field
    // pollers still catch changes made by other programs).
    const bool readOnlyConsole = fromConsole && isReadOnlyConsoleCommand(consoleCommand);
    // Successful solver runs and workflows whose LAST step cannot rebuild the
    // mesh use the quiet scene refresh (fields/times reload; camera, locks,
    // representation, Slice/Clip and hidden patches stay).  An earlier
    // blockMesh/snappyHexMesh/renumberMesh step was already loaded by the
    // between-steps refresh; a mesh-building LAST step, other catalogue
    // commands, non-read-only Console input, and any failure/stop keep the
    // full mesh/scene reload.
    bool quietSceneReload = false;
    if (success && !fromConsole) {
        const bool lastStepTouchesMesh =
            !runCommands.isEmpty() && commandTouchesMesh(runCommands.constLast());
        quietSceneReload = (singleId.isEmpty() && !lastStepTouchesMesh)
                           || singleId == QLatin1String("checkMesh");
    }
    m_consoleRun = false;
    m_pipeline.clear();
    m_pipelinePos = 0;
    m_singleCommandId.clear();
    const QString solver = m_activeSolver;
    m_activeSolver.clear();
    m_solverStep = false;

    m_console->appendSeparator(success ? QStringLiteral("Run finished") : (status == QStringLiteral("Stopped") ? QStringLiteral("Run stopped") : QStringLiteral("Run failed")));
    if (success) {
        m_console->appendLog(WbLogLevel::Success, QStringLiteral("Run completed successfully."), true);
        m_console->setSessionState(QStringLiteral("Completed"), WbLogLevel::Success);
    } else if (status == QStringLiteral("Stopped")) {
        m_console->appendLog(WbLogLevel::Warning, QStringLiteral("Run stopped by user."), true);
        m_console->setSessionState(QStringLiteral("Stopped"), WbLogLevel::Warning);
    } else {
        m_console->appendLog(WbLogLevel::Error, QStringLiteral("Run failed. Inspect the output above, fix the case and try again."), true);
        m_console->setSessionState(QStringLiteral("Failed"), WbLogLevel::Error);
    }

    m_runPanel->setRunning(false);
    m_runPanel->setStatusLine(success ? QStringLiteral("Completed. Review the mesh, console or Results.")
        : (status == QStringLiteral("Stopped") ? QStringLiteral("Stopped by user.") : QStringLiteral("Failed. Check the console for details.")));

    if (!readOnlyConsole)
        refreshCase(true, true, true, quietSceneReload);
    m_console->setInputEnabled(m_hasCase);
    // Commands typed into the console should leave the cursor ready for the
    // next command.  Don't steal focus if the user moved to another editor
    // (or another application) while the command was running.
    if (fromConsole && m_hasCase && m_console->isVisible() && isActiveWindow()) {
        QWidget *focus = QApplication::focusWidget();
        const bool editingElsewhere = qobject_cast<QLineEdit *>(focus) || qobject_cast<QPlainTextEdit *>(focus)
                                      || qobject_cast<QTextEdit *>(focus);
        if (!editingElsewhere)
            m_console->focusCommandInput();
    }

    if (success) {
        if (singleId == QStringLiteral("blockMesh") || singleId == QStringLiteral("snappyHexMesh")) {
            if (WbMeshScene *scene = currentScene()) {
                if (m_tabs->currentWidget() != scene) m_tabs->setCurrentWidget(scene);
                if (scene->hasMesh()) scene->fitView();
            }
            m_console->appendLog(WbLogLevel::Dim,
                QStringLiteral("Mesh scene reloaded — rotate with drag, zoom with the wheel, double-click to fit."), true);
        } else if (singleId.isEmpty() && !solver.isEmpty()) {
            if (WbMeshScene *scene = currentScene()) {
                if (m_tabs->currentWidget() != scene) m_tabs->setCurrentWidget(scene);
            }
            m_console->appendLog(WbLogLevel::Dim,
                QStringLiteral("Latest time is %1. Open Results for ParaView, VTK export or post-processing.")
                    .arg(m_case.latestTime.isEmpty() ? QStringLiteral("0") : m_case.latestTime), true);
        }
    } else {
        showConsolePanel(true);
    }
    updateStatusBar();
    updateCommandStates();
    updateRuntimeUi();
}
