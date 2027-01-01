#include "workbenchwindow.h"

#include "codeeditor.h"
#include "syncboundaries.h"
#include "wbcase.h"
#include "wbcommandpalette.h"
#include "wbcommandreferencedialog.h"
#include "wbconsole.h"
#include "wbcatalog.h"
#include "wbinspector.h"
#include "wbmeshscene.h"
#include "wbnewcasedialog.h"
#include "wbribbon.h"
#include "wbrunpanel.h"
#include "wbruntime.h"
#include "wbruntimepanel.h"
#include "wbsimulationtree.h"
#include "wbtheme.h"

#include <QApplication>
#include <QDesktopServices>
#include <QDialog>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFrame>
#include <QHash>
#include <QInputDialog>
#include <QLabel>
#include <QMessageBox>
#include <QMenuBar>
#include <QPlainTextEdit>
#include <QProcess>
#include <QPushButton>
#include <QSaveFile>
#include <QSettings>
#include <QStandardPaths>
#include <QStatusBar>
#include <QTextStream>
#include <QUrl>
#include <QVBoxLayout>

namespace
{
QString nativePath(const QString &p)
{
    return QDir::toNativeSeparators(p);
}

QColor commandPaletteColor(const QString &category)
{
    const QString c = category.toLower();
    if (c.contains(QStringLiteral("mesh"))) return WbTheme::Accent;
    if (c.contains(QStringLiteral("parallel"))) return WbTheme::Purple;
    if (c.contains(QStringLiteral("post"))) return WbTheme::Cyan;
    if (c.contains(QStringLiteral("prepare"))) return WbTheme::Orange;
    return WbTheme::Green;
}

QString paletteIconFor(const QString &catalogIcon)
{
    static const QHash<QString, QString> map = {
        { QStringLiteral("mesh"), QStringLiteral("mesh") },
        { QStringLiteral("snappy"), QStringLiteral("layers") },
        { QStringLiteral("surface"), QStringLiteral("layers") },
        { QStringLiteral("check"), QStringLiteral("check-circle") },
        { QStringLiteral("renumber"), QStringLiteral("grid") },
        { QStringLiteral("select"), QStringLiteral("filter") },
        { QStringLiteral("field"), QStringLiteral("file-code") },
        { QStringLiteral("patch"), QStringLiteral("layers") },
        { QStringLiteral("parallel"), QStringLiteral("decompose") },
        { QStringLiteral("merge"), QStringLiteral("reconstruct") },
        { QStringLiteral("chart"), QStringLiteral("monitor") },
        { QStringLiteral("export"), QStringLiteral("download") },
        { QStringLiteral("view"), QStringLiteral("eye") }
    };
    return map.value(catalogIcon, QStringLiteral("command"));
}
}

// ─────────────────────────────────────────────────────────────────────────
// Ribbon command dispatch
// ─────────────────────────────────────────────────────────────────────────

void WorkbenchWindow::handleCommand(const QString &id)
{
    if (id == QStringLiteral("newCase")) { openNewCaseDialog(); return; }
    if (id == QStringLiteral("openCase")) { openCaseDialog(); return; }
    if (id == QStringLiteral("sampleCase")) { launchSampleCase(); return; }

    if (id == QStringLiteral("save")) { saveCurrentFile(); return; }
    if (id == QStringLiteral("saveAll")) { saveAllFiles(); return; }
    if (id == QStringLiteral("refresh")) {
        if (!m_hasCase || m_running) return;
        refreshCase(true, true);
        m_console->appendLog(WbLogLevel::Info,
            QStringLiteral("Case refreshed — mesh and case data reloaded."), true);
        return;
    }
    if (id == QStringLiteral("closeCase")) {
        if (closeCaseInternal()) {
            m_console->appendSeparator(QStringLiteral("Case closed"));
            m_console->appendLog(WbLogLevel::Dim, QStringLiteral("No case is open."), true);
        }
        return;
    }
    if (id == QStringLiteral("exit")) { close(); return; }
    if (id == QStringLiteral("runtimeSettings")) { showRuntimeSetup(); return; }
    if (id == QStringLiteral("about")) { showAbout(); return; }
    if (id == QStringLiteral("openPalette") || id == QStringLiteral("openPalette2")) { openCommandPalette(); return; }
    if (id == QStringLiteral("commandReference") || id == QStringLiteral("commandReferenceRun")) {
        showCommandReference();
        return;
    }

    // File shortcuts
    static const QHash<QString, QString> fileMap = {
        { QStringLiteral("openBlockMeshDict"), QStringLiteral("system/blockMeshDict") },
        { QStringLiteral("openControlDict"), QStringLiteral("system/controlDict") },
        { QStringLiteral("openControlDictRun"), QStringLiteral("system/controlDict") },
        { QStringLiteral("openTurbulencePhysics"), QStringLiteral("constant/turbulenceProperties") },
        { QStringLiteral("openTransportPhysics"), QStringLiteral("constant/transportProperties") },
        { QStringLiteral("openSchemesPhysics"), QStringLiteral("system/fvSchemes") },
        { QStringLiteral("openSolutionPhysics"), QStringLiteral("system/fvSolution") },
        { QStringLiteral("openU"), QStringLiteral("0/U") },
        { QStringLiteral("openP"), QStringLiteral("0/p") }
    };
    if (fileMap.contains(id)) { openFileByRelative(fileMap.value(id)); return; }

    // Panels / scene
    if (id == QStringLiteral("showFiles") || id == QStringLiteral("showFilesView")) {
        showLeftPanel(true);
        m_tree->setMode(WbSimulationTree::Files);
        return;
    }
    if (id == QStringLiteral("showSimulation")) {
        showLeftPanel(true);
        m_tree->setMode(WbSimulationTree::Simulation);
        return;
    }
    if (id == QStringLiteral("toggleExplorer")) { showLeftPanel(!m_tree->isVisible()); return; }
    if (id == QStringLiteral("toggleOutput")) { showConsolePanel(!m_console->isVisible()); return; }
    if (id == QStringLiteral("showConsole")) {
        showConsolePanel(true);
        m_console->focusCommandInput();
        return;
    }
    if (id == QStringLiteral("showProperties")) { showPropertiesPage(); return; }
    if (id == QStringLiteral("showRunSetup") || id == QStringLiteral("showRunSetupView")) {
        showRunSetupPage();
        return;
    }
    if (id == QStringLiteral("newScene")) { addMeshScene(); return; }
    if (id == QStringLiteral("renameScene")) {
        // Rename the active scene; when an editor is in front, bring the most
        // recently active scene forward so the user sees what is renamed.
        if (WbMeshScene *scene = currentScene()) {
            if (m_tabs->currentWidget() != scene) m_tabs->setCurrentWidget(scene);
            renameScene(scene);
        }
        return;
    }
    if (id == QStringLiteral("showMeshScene")) { showMeshScene(); return; }
    if (id == QStringLiteral("fitScene")) {
        if (WbMeshScene *scene = currentScene()) {
            if (m_tabs->currentWidget() != scene) m_tabs->setCurrentWidget(scene);
            scene->fitView();
        }
        return;
    }
    if (id == QStringLiteral("inspectMesh")) { setSelectedNode(QStringLiteral("mesh")); return; }
    if (id == QStringLiteral("inspectRegions")) { setSelectedNode(QStringLiteral("regions")); return; }
    if (id == QStringLiteral("inspectFields")) { setSelectedNode(QStringLiteral("fields")); return; }
    if (id == QStringLiteral("inspectResults")) { setSelectedNode(QStringLiteral("results:latest")); return; }
    if (id == QStringLiteral("resetLayout")) { resetLayout(); return; }

    // Run controls
    if (id == QStringLiteral("runSolver")) { runSolver(); return; }
    if (id == QStringLiteral("runWorkflow")) { runWorkflow(); return; }
    if (id == QStringLiteral("stopRun")) { stopRun(); return; }
    if (id == QStringLiteral("cleanTimeDirs")) { cleanTimeDirs(); return; }
    if (id == QStringLiteral("saveLog")) { saveConsoleLog(); return; }
    if (id == QStringLiteral("openCaseFolder")) { openFolder(); return; }
    if (id == QStringLiteral("openParaView")) { launchParaView(); return; }

    static const QHash<QString, QString> runMap = {
        { QStringLiteral("runBlockMesh"), QStringLiteral("blockMesh") },
        { QStringLiteral("runSnappy"), QStringLiteral("snappyHexMesh") },
        { QStringLiteral("runCheckMesh"), QStringLiteral("checkMesh") },
        { QStringLiteral("runRenumber"), QStringLiteral("renumberMesh") },
        { QStringLiteral("runDecompose"), QStringLiteral("decomposePar") },
        { QStringLiteral("runDecomposeRun"), QStringLiteral("decomposePar") },
        { QStringLiteral("runReconstruct"), QStringLiteral("reconstructPar") },
        { QStringLiteral("runReconstructRun"), QStringLiteral("reconstructPar") },
        { QStringLiteral("runFoamToVTK"), QStringLiteral("foamToVTK") },
        { QStringLiteral("runPostProcess"), QStringLiteral("postProcess") }
    };
    if (runMap.contains(id)) { runSingleCommand(runMap.value(id)); return; }

    if (id == QStringLiteral("syncBoundaries2")) { syncBoundaries(); return; }

    m_console->appendLog(WbLogLevel::Warning, QStringLiteral("Command not implemented: ") + id, true);
}

void WorkbenchWindow::openNewCaseDialog()
{
    if (m_running) return;
    WbNewCaseDialog dialog(this);
    if (dialog.exec() != QDialog::Accepted) return;
    const QString path = dialog.createdCasePath();
    if (path.isEmpty()) return;
    const QString tpl = dialog.selectedTemplate();
    openCase(path);
    if (m_hasCase && QDir::cleanPath(m_case.casePath) == QDir::cleanPath(path)) {
        m_console->appendLog(WbLogLevel::Success,
            QStringLiteral("Created a new case from the '%1' template: %2").arg(tpl, nativePath(path)), true);
    } else {
        addRecentCase(path);
        m_console->appendLog(WbLogLevel::Warning,
            QStringLiteral("Case created at %1, but it is not open because the previous case was kept.").arg(nativePath(path)), true);
    }
}

void WorkbenchWindow::showRuntimeSetup()
{
    showLeftPanel(true);
    if (m_tree) m_tree->setMode(WbSimulationTree::Runtime);
    if (m_runtimePanel && m_runtime && !m_runtime->isConfigured()
        && !m_runtimePanel->isBusy() && !m_runtimePanel->hasAttempted()) {
        m_runtimePanel->startDetection(false);
    }
}

void WorkbenchWindow::showRunSetupPage()
{
    showLeftPanel(true);
    if (m_tree) m_tree->setMode(WbSimulationTree::RunSetup);
}

void WorkbenchWindow::showPropertiesPage()
{
    showLeftPanel(true);
    if (m_tree) m_tree->setMode(WbSimulationTree::Properties);
}

void WorkbenchWindow::showCommandReference()
{
    WbCommandReferenceDialog dialog(this);
    if (dialog.exec() != QDialog::Accepted)
        return;
    const QString name = dialog.chosenCommand().trimmed();
    if (name.isEmpty())
        return;
    showConsolePanel(true);
    m_console->setCommandText(name + QLatin1Char(' '));
    m_console->focusCommandInput();
    m_console->setSessionState(QStringLiteral("Command inserted: %1").arg(name), WbLogLevel::Info);
}

bool WorkbenchWindow::ensureRuntime()
{
    if (m_runtime->isConfigured()) return true;
    showRuntimeSetup();
    m_console->appendLog(WbLogLevel::Warning,
        QStringLiteral("OpenFOAM runtime is not connected. Use the Runtime panel on the left to detect OpenFOAM in WSL, or enter the bashrc and choose Test & apply."), true);
    m_console->setSessionState(QStringLiteral("Runtime not configured"), WbLogLevel::Warning);
    return false;
}

void WorkbenchWindow::showAbout()
{
    QMessageBox::about(this, QStringLiteral("About OpenFOAM Workbench"),
        QStringLiteral(
            "<h3>OpenFOAM Workbench 3.0</h3>"
            "<p style='color:#5A6B80;'>A STAR-CCM+ inspired engineering workspace for OpenFOAM v2606 (ESI).</p>"
            "<table cellspacing='6'>"
            "<tr><td><b>Pre-process</b></td><td>v2606 case templates, blockMeshDict, fields and boundary conditions</td></tr>"
            "<tr><td><b>Mesh</b></td><td>blockMesh / snappyHexMesh / checkMesh with an interactive 3D scene</td></tr>"
            "<tr><td><b>Solve</b></td><td>serial or parallel solver runs, full pipeline and live console output</td></tr>"
            "<tr><td><b>Review</b></td><td>ParaView, foamToVTK, postProcess and saved run logs</td></tr>"
            "</table>"
            "<p>On Windows, commands run directly in WSL; the workbench detects an installed OpenFOAM environment automatically. "
            "Dictionaries and fields are edited in the built-in code editor with OpenFOAM syntax highlighting and completion.</p>"
            "<p style='color:#8A97A9;'>OpenFOAM is a registered trademark of its respective owners. "
            "This workbench is an independent front end and bundles no solver.</p>"));
}

void WorkbenchWindow::syncBoundaries()
{
    if (!m_hasCase || m_running) return;
    QStringList updated;
    QString error;
    const int count = SyncBoundaries::sync(m_case.casePath, &updated, &error);
    if (!error.isEmpty()) {
        m_console->appendLog(WbLogLevel::Error, QStringLiteral("Sync failed: ") + error, true);
        QMessageBox::warning(this, QStringLiteral("Sync boundaries failed"), error);
        return;
    }
    if (count == 0) {
        m_console->appendLog(WbLogLevel::Info, QStringLiteral("Sync complete — field files already match blockMeshDict patches."), true);
    } else {
        QStringList names;
        for (const QString &f : updated) names << QFileInfo(f).fileName();
        m_console->appendLog(WbLogLevel::Success,
            QStringLiteral("Synced blockMeshDict patches into %1 field file(s): %2").arg(count).arg(names.join(QStringLiteral(", "))), true);
    }
    statusBar()->showMessage(QStringLiteral("Boundary patch names synchronised"), 3000);
    refreshCase(false, false);
}

void WorkbenchWindow::cleanTimeDirs()
{
    if (!m_hasCase || m_running) return;
    WbCase::CaseInfo info;
    QString error;
    if (!WbCase::scanCase(m_case.casePath, info, &error)) return;
    QStringList removable;
    for (const QString &t : info.timeDirs) {
        bool numeric = false;
        t.toDouble(&numeric);
        if (numeric && t != QStringLiteral("0")) removable << t;
    }
    if (removable.isEmpty()) {
        m_console->appendLog(WbLogLevel::Info, QStringLiteral("No result time directories to clean (0/ is always kept)."), true);
        return;
    }
    const auto ret = QMessageBox::warning(this, QStringLiteral("Clean time directories"),
        QStringLiteral("Delete %1 result time director%2?\n\n%3\n\n0/ and all non-numeric folders are kept. This cannot be undone.")
            .arg(removable.size()).arg(removable.size() == 1 ? QStringLiteral("y") : QStringLiteral("ies"))
            .arg(removable.mid(0, 8).join(QStringLiteral(", ")) + (removable.size() > 8 ? QStringLiteral(", …") : QString())),
        QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
    if (ret != QMessageBox::Yes) return;
    const QStringList removed = WbCase::removeTimeDirs(m_case.casePath, &error);
    if (!error.isEmpty()) {
        m_console->appendLog(WbLogLevel::Error, QStringLiteral("Clean failed: ") + error, true);
        return;
    }
    m_console->appendLog(WbLogLevel::Success,
        QStringLiteral("Removed time directories: %1").arg(removed.join(QStringLiteral(", "))), true);
    refreshCase(true, true);
}

void WorkbenchWindow::saveConsoleLog()
{
    const QString content = m_console->plainText();
    QString startDir = m_hasCase ? m_case.casePath : QDir::homePath();
    const QString suggested = QDir(startDir).filePath(m_hasCase ? QStringLiteral("openfoam-workbench.log") : QStringLiteral("openfoam-workbench.log"));
    const QString path = QFileDialog::getSaveFileName(this, QStringLiteral("Save Output Log"), suggested,
                                                      QStringLiteral("Log files (*.log *.txt);;All files (*.*)"));
    if (path.isEmpty()) return;
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        QMessageBox::warning(this, QStringLiteral("Save log failed"), file.errorString());
        return;
    }
    file.write(content.toUtf8());
    if (!file.commit()) {
        QMessageBox::warning(this, QStringLiteral("Save log failed"), file.errorString());
        return;
    }
    m_console->appendLog(WbLogLevel::Success, QStringLiteral("Output log saved: ") + nativePath(path), true);
    statusBar()->showMessage(QStringLiteral("Output log saved"), 3000);
}

void WorkbenchWindow::openFolder()
{
    if (!m_hasCase) {
        m_console->appendLog(WbLogLevel::Warning, QStringLiteral("Open a case first."), true);
        return;
    }
    QDesktopServices::openUrl(QUrl::fromLocalFile(m_case.casePath));
}

void WorkbenchWindow::launchParaView()
{
    if (!m_hasCase) return;
    const QString marker = QDir(m_case.casePath).filePath(m_case.name + QStringLiteral(".foam"));
    if (!QFileInfo::exists(marker)) {
        QFile f(marker);
        if (f.open(QIODevice::WriteOnly)) f.close();
    }
    QSettings settings;
    QString pv = settings.value(QStringLiteral("tools/paraviewPath")).toString().trimmed();
    if (pv.isEmpty()) pv = QStandardPaths::findExecutable(QStringLiteral("paraview"));
    if (pv.isEmpty()) pv = QStandardPaths::findExecutable(QStringLiteral("paraview.exe"));
    if (!pv.isEmpty() && QFileInfo::exists(pv)) {
        if (QProcess::startDetached(pv, { nativePath(marker) })) {
            m_console->appendLog(WbLogLevel::Info,
                QStringLiteral("Launched ParaView on %1").arg(QFileInfo(marker).fileName()), true);
            return;
        }
    }
    if (m_runtime->isConfigured()) {
        m_console->appendLog(WbLogLevel::Info,
            QStringLiteral("No local ParaView found — launching paraFoam through the OpenFOAM runtime…"), true);
        runArbitraryCommand(QStringLiteral("paraFoam"));
        return;
    }
    m_console->appendLog(WbLogLevel::Warning,
        QStringLiteral("ParaView was not found. Install ParaView (or launch paraFoam from a configured runtime) or use Write VTK."), true);
    QMessageBox::information(this, QStringLiteral("ParaView not found"),
        QStringLiteral("No ParaView executable was found on PATH.\n\n"
                       "Install ParaView, add paraview.exe to PATH, or use Results › Write VTK to export the latest fields. "
                       "A %1.foam marker has been created in the case for manual opening.").arg(m_case.name));
}

// ─────────────────────────────────────────────────────────────────────────
// Tree selection
// ─────────────────────────────────────────────────────────────────────────

void WorkbenchWindow::onNodeSelected(const QString &nodeId)
{
    if (nodeId.isEmpty()) return;
    m_selectedNode = nodeId;
    updateInspector(nodeId);
}

void WorkbenchWindow::onNodeActivated(const QString &nodeId)
{
    if (!m_hasCase) return;
    if (nodeId == QStringLiteral("geometry") || nodeId == QStringLiteral("geometry:blockMeshDict")) {
        openFileByRelative(QStringLiteral("system/blockMeshDict"));
    } else if (nodeId == QStringLiteral("mesh") || nodeId == QStringLiteral("mesh:quality")) {
        showMeshScene();
    } else if (nodeId == QStringLiteral("physics:solver") || nodeId == QStringLiteral("run:control")
               || nodeId == QStringLiteral("run")) {
        openFileByRelative(QStringLiteral("system/controlDict"));
    } else if (nodeId == QStringLiteral("physics:turbulence")) {
        openFileByRelative(QStringLiteral("constant/turbulenceProperties"));
    } else if (nodeId == QStringLiteral("physics:transport")) {
        openFileByRelative(QStringLiteral("constant/transportProperties"));
    } else if (nodeId == QStringLiteral("physics:schemes")) {
        openFileByRelative(QStringLiteral("system/fvSchemes"));
    } else if (nodeId == QStringLiteral("physics:solution")) {
        openFileByRelative(QStringLiteral("system/fvSolution"));
    } else if (nodeId == QStringLiteral("run:decompose")) {
        openFileByRelative(QStringLiteral("system/decomposeParDict"));
    } else if (nodeId.startsWith(QStringLiteral("field:"))) {
        const QString name = nodeId.mid(6);
        for (const auto &f : m_case.fields) {
            if (f.name == name) { openFileAbsolute(f.filePath); return; }
        }
    } else if (nodeId.startsWith(QStringLiteral("patch:"))) {
        openFileByRelative(QStringLiteral("0/U"));
    } else if (nodeId == QStringLiteral("logs")) {
        openFolder();
    }
}

void WorkbenchWindow::setSelectedNode(const QString &nodeId, bool fromTree)
{
    Q_UNUSED(fromTree);
    if (!m_hasCase) return;
    m_selectedNode = nodeId;
    showLeftPanel(true);
    m_tree->setMode(WbSimulationTree::Simulation);
    m_tree->selectNode(nodeId, false);
    updateInspector(nodeId);
    showPropertiesPage();
}

// ─────────────────────────────────────────────────────────────────────────
// Command palette
// ─────────────────────────────────────────────────────────────────────────

void WorkbenchWindow::openCommandPalette()
{
    QVector<WbPaletteEntry> entries;

    // OpenFOAM commands from the v2606 catalogue
    for (const WbCommandDef &def : WbCatalog::commands()) {
        WbPaletteEntry e;
        e.id = QStringLiteral("cmd:") + def.id;
        e.title = def.title;
        e.description = def.description + QStringLiteral("  —  ") + def.commandLine();
        e.category = QStringLiteral("Command · ") + def.category;
        e.icon = paletteIconFor(def.icon);
        e.color = commandPaletteColor(def.category);
        entries.append(e);
    }

    auto addAction = [&](const QString &id, const QString &title, const QString &desc,
                         const QString &icon, const QColor &color) {
        WbPaletteEntry e;
        e.id = QStringLiteral("act:") + id;
        e.title = title;
        e.description = desc;
        e.category = QStringLiteral("Workspace");
        e.icon = icon;
        e.color = color;
        entries.append(e);
    };
    addAction(QStringLiteral("newCase"), QStringLiteral("New Case…"),
              QStringLiteral("Create a case from a verified OpenFOAM v2606 template."), QStringLiteral("new-case"), WbTheme::Accent);
    addAction(QStringLiteral("openCase"), QStringLiteral("Open Case…"),
              QStringLiteral("Choose an OpenFOAM case directory."), QStringLiteral("open-case"), WbTheme::Accent);
    addAction(QStringLiteral("newScene"), QStringLiteral("New Mesh Scene"),
              QStringLiteral("Open another 3D mesh scene tab for the current case."), QStringLiteral("plus"), WbTheme::Accent);
    addAction(QStringLiteral("renameScene"), QStringLiteral("Rename Mesh Scene…"),
              QStringLiteral("Give the active mesh scene a custom name."), QStringLiteral("file-text"), WbTheme::Accent);
    if (!findSampleCase().isEmpty())
        addAction(QStringLiteral("sampleCase"), QStringLiteral("Open sample — lid-driven cavity"),
                  QStringLiteral("Open the bundled 20 × 20 cavity with a pre-generated polyMesh."), QStringLiteral("cube"), WbTheme::Cyan);
    if (m_hasCase) {
        addAction(QStringLiteral("runSolver"), QStringLiteral("Run Solver"),
                  QStringLiteral("Run the solver selected in Run Setup."), QStringLiteral("play"), WbTheme::Orange);
        addAction(QStringLiteral("runWorkflow"), QStringLiteral("Run Workflow"),
                  QStringLiteral("Execute the checked workflow steps in order."), QStringLiteral("play-circle"), WbTheme::Green);
        addAction(QStringLiteral("showRunSetup"), QStringLiteral("Run Setup"),
                  QStringLiteral("Open the solver, parallel and workflow settings in the left sidebar."), QStringLiteral("sliders"), WbTheme::Purple);
        addAction(QStringLiteral("saveAll"), QStringLiteral("Save All"),
                  QStringLiteral("Save every modified editor tab."), QStringLiteral("save-all"), QColor(0x52, 0x6D, 0x8D));
        addAction(QStringLiteral("refresh"), QStringLiteral("Refresh Case"),
                  QStringLiteral("Re-read the case and reload the mesh and controls."), QStringLiteral("refresh"), QColor(0x52, 0x6D, 0x8D));
        addAction(QStringLiteral("closeCase"), QStringLiteral("Close Case"),
                  QStringLiteral("Close the current case."), QStringLiteral("close"), QColor(0x52, 0x6D, 0x8D));
        addAction(QStringLiteral("openFolder"), QStringLiteral("Open Case Folder"),
                  QStringLiteral("Open the case directory in the system file manager."), QStringLiteral("folder-open"), QColor(0x52, 0x6D, 0x8D));
    }
    addAction(QStringLiteral("runtimeSettings"), QStringLiteral("Runtime Settings…"),
              QStringLiteral("Detect OpenFOAM in WSL or edit the runtime environment in the left panel."), QStringLiteral("settings"), QColor(0x52, 0x6D, 0x8D));
    addAction(QStringLiteral("toggleOutput"), QStringLiteral("Toggle Output Console"),
              QStringLiteral("Show or hide the bottom output console."), QStringLiteral("terminal"), QColor(0x52, 0x6D, 0x8D));
    addAction(QStringLiteral("commandReference"), QStringLiteral("OpenFOAM Command Reference…"),
              QStringLiteral("Search common OpenFOAM utilities, solvers, options and shell commands."), QStringLiteral("book"), WbTheme::Cyan);

    // Recent cases
    for (const QString &recent : m_recentCases) {
        if (!WbCase::isCaseDir(recent)) continue;
        if (m_hasCase && QDir::cleanPath(recent) == QDir::cleanPath(m_case.casePath)) continue;
        WbPaletteEntry e;
        e.id = QStringLiteral("recent:") + recent;
        e.title = QFileInfo(recent).fileName();
        e.description = nativePath(recent);
        e.category = QStringLiteral("Recent case");
        e.icon = QStringLiteral("folder-open");
        e.color = WbTheme::Accent;
        entries.append(e);
    }

    // Case files
    if (m_hasCase) {
        int count = 0;
        for (const QString &rel : m_case.files) {
            if (count++ >= 180) break;
            WbPaletteEntry e;
            e.id = QStringLiteral("file:") + QDir(m_case.casePath).filePath(rel);
            e.title = QFileInfo(rel).fileName();
            e.description = rel;
            e.category = QStringLiteral("Case file");
            e.icon = WbTheme::iconNameForFile(rel);
            e.color = QColor(0x52, 0x6D, 0x8D);
            entries.append(e);
        }
    }

    WbCommandPalette palette(this);
    palette.setEntries(entries);
    if (palette.exec() == QDialog::Accepted) {
        const QString id = palette.selectedId();
        if (!id.isEmpty()) handlePaletteEntry(id);
    }
}

void WorkbenchWindow::handlePaletteEntry(const QString &id)
{
    if (id.startsWith(QStringLiteral("cmd:"))) {
        const QString cmd = id.mid(4);
        if (cmd == QStringLiteral("paraFoam")) { launchParaView(); return; }
        runSingleCommand(cmd);
        return;
    }
    if (id.startsWith(QStringLiteral("act:"))) {
        const QString act = id.mid(4);
        if (act == QStringLiteral("newCase")) { openNewCaseDialog(); return; }
        if (act == QStringLiteral("openCase")) { openCaseDialog(); return; }
        if (act == QStringLiteral("sampleCase")) { launchSampleCase(); return; }
        if (act == QStringLiteral("newScene")) { addMeshScene(); return; }
        if (act == QStringLiteral("renameScene")) { handleCommand(QStringLiteral("renameScene")); return; }
        if (act == QStringLiteral("runSolver")) { runSolver(); return; }
        if (act == QStringLiteral("runWorkflow")) { runWorkflow(); return; }
        if (act == QStringLiteral("showRunSetup")) { showRunSetupPage(); return; }
        if (act == QStringLiteral("saveAll")) { saveAllFiles(); return; }
        if (act == QStringLiteral("refresh")) { handleCommand(QStringLiteral("refresh")); return; }
        if (act == QStringLiteral("closeCase")) { handleCommand(QStringLiteral("closeCase")); return; }
        if (act == QStringLiteral("openFolder")) { openFolder(); return; }
        if (act == QStringLiteral("runtimeSettings")) { showRuntimeSetup(); return; }
        if (act == QStringLiteral("toggleOutput")) { showConsolePanel(!m_console->isVisible()); return; }
        if (act == QStringLiteral("commandReference")) { showCommandReference(); return; }
        return;
    }
    if (id.startsWith(QStringLiteral("recent:"))) {
        openCase(id.mid(7));
        return;
    }
    if (id.startsWith(QStringLiteral("file:"))) {
        openFileAbsolute(id.mid(5));
        return;
    }
}

// ─────────────────────────────────────────────────────────────────────────
// Inspector action dispatch
// ─────────────────────────────────────────────────────────────────────────

void WorkbenchWindow::handleInspectorAction(const QString &id)
{
    if (id == QStringLiteral("newCase")) { openNewCaseDialog(); return; }
    if (id == QStringLiteral("openCase")) { openCaseDialog(); return; }
    if (id == QStringLiteral("sampleCase")) { launchSampleCase(); return; }
    if (id == QStringLiteral("run:workflow")) { runWorkflow(); return; }
    if (id == QStringLiteral("run:solver")) { runSolver(); return; }
    if (id == QStringLiteral("run:blockMesh")) { runSingleCommand(QStringLiteral("blockMesh")); return; }
    if (id == QStringLiteral("run:snappy")) { runSingleCommand(QStringLiteral("snappyHexMesh")); return; }
    if (id == QStringLiteral("run:checkMesh")) { runSingleCommand(QStringLiteral("checkMesh")); return; }
    if (id == QStringLiteral("run:decompose")) { runSingleCommand(QStringLiteral("decomposePar")); return; }
    if (id == QStringLiteral("run:reconstruct")) { runSingleCommand(QStringLiteral("reconstructPar")); return; }
    if (id == QStringLiteral("run:foamToVTK")) { runSingleCommand(QStringLiteral("foamToVTK")); return; }
    if (id == QStringLiteral("run:postProcess")) { runSingleCommand(QStringLiteral("postProcess")); return; }
    if (id == QStringLiteral("run:paraView")) { launchParaView(); return; }
    if (id == QStringLiteral("show:runSetup")) { showRunSetupPage(); return; }
    if (id == QStringLiteral("show:meshScene")) { showMeshScene(); return; }
    if (id == QStringLiteral("show:files")) { handleCommand(QStringLiteral("showFiles")); return; }
    if (id == QStringLiteral("show:console")) { showConsolePanel(true); m_console->focusCommandInput(); return; }
    if (id == QStringLiteral("refreshCase")) { handleCommand(QStringLiteral("refresh")); return; }
    if (id == QStringLiteral("saveLog")) { saveConsoleLog(); return; }
    if (id == QStringLiteral("openFolder")) { openFolder(); return; }
    if (id == QStringLiteral("sync:patches")) { syncBoundaries(); return; }
    if (id.startsWith(QStringLiteral("open:"))) { openFileByRelative(id.mid(5)); return; }
}
