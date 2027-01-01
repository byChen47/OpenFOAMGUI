#ifndef WORKBENCHWINDOW_H
#define WORKBENCHWINDOW_H

#include <QMainWindow>
#include <QList>
#include <QStringList>

#include "wbcase.h"
#include "wbconsole.h"

class QCloseEvent;
class QDockWidget;
class QFrame;
class QLabel;
class QPushButton;
class QShowEvent;
class QStackedWidget;
class QTabWidget;
class QToolButton;

class CodeEditor;
class WbCommandPalette;
class WbInspector;
class WbMeshScene;
class WbNewCaseDialog;
class WbRibbon;
class WbRunPanel;
class WbRuntime;
class WbRuntimePanel;
class WbSimulationTree;

// Default shell of the application: an OpenFOAM v2606 workbench arranged like
// STAR-CCM+ — a full-width collapsible command ribbon at the top (it is the
// QMainWindow menu widget, so it sits above every dock), a left "Workspace"
// dock that hosts the simulation tree and all settings pages (Runtime, Setup,
// Properties), the tabbed scene/editor area in the centre and an optional
// output console dock at the bottom.  The bottom-left corner belongs to the
// Workspace dock, so a bottom (or top) docked console only spans the central
// area — it never runs underneath the Workspace panel.
//
// v3.8: the central tab widget hosts N 3D mesh scenes (WbMeshScene) followed
// by M code editors (CodeEditor).  Every scene can be renamed or closed (the
// last scene stays open); scene order is independent of editor order and code
// must never assume "tab 0 is the scene".  m_scene tracks the most recently
// active scene for commands that do not have a scene tab in front.
class WorkbenchWindow : public QMainWindow
{
    Q_OBJECT

public:
    explicit WorkbenchWindow(const QString &startupCase = QString(), QWidget *parent = nullptr);
    ~WorkbenchWindow() override;

    void openCase(const QString &path, bool addRecent = true);

protected:
    void closeEvent(QCloseEvent *event) override;
    void showEvent(QShowEvent *event) override;

private:
    // ── Construction ─────────────────────────────────────────────────
    void buildUi();
    void buildTopStripExtras();
    void buildBody();
    void createConsoleDock();
    void buildRibbon();
    void buildStatusBar();
    void setupShortcuts();
    void connectUi();
    void connectScene(WbMeshScene *scene);

    // ── State / layout ───────────────────────────────────────────────
    void loadSettingsState();
    void saveSettingsState();
    void restoreWindowState();
    void applyDefaultSplitterSizes();
    int preferredWorkspaceDockWidth() const;
    void applyWorkspaceDockWidth(int width);
    void showLeftPanel(bool show);
    void showConsolePanel(bool show);
    void resetLayout();
    void updateCaseHeader();
    void updateRuntimeUi();
    void onRuntimeStateChanged();
    void updateStatusBar();
    void updateCommandStates();
    void addRecentCase(const QString &path);

    // ── Case lifecycle ───────────────────────────────────────────────
    void openCaseDialog();
    bool closeCaseInternal();
    void refreshCase(bool reloadScene = true, bool resetRunPanel = true, bool syncRunSettings = true,
                     bool quietScenes = false);
    void launchSampleCase();
    QString findSampleCase() const;

    // ── Mesh scenes (N scene tabs + M editor tabs) ───────────────────
    WbMeshScene *currentScene() const;
    WbMeshScene *addMeshScene(const QString &name = QString());
    void closeSceneTab(int index);
    void renameScene(WbMeshScene *scene = nullptr);
    void showMeshScene();
    void refreshSceneTabs();
    QString sceneName(const WbMeshScene *scene) const;
    void setSceneName(WbMeshScene *scene, const QString &name);
    QString nextSceneName() const;
    QString sceneTabToolTip(const WbMeshScene *scene) const;

    // ── Simulation tree / inspector ──────────────────────────────────
    void onNodeSelected(const QString &nodeId);
    void onNodeActivated(const QString &nodeId);
    void setSelectedNode(const QString &nodeId, bool fromTree = false);
    void updateInspector(const QString &nodeId);
    void handleInspectorAction(const QString &id);

    // ── Files / editor tabs ──────────────────────────────────────────
    bool openFileByRelative(const QString &relPath);
    bool openFileAbsolute(const QString &path);
    CodeEditor *openEditorForFile(const QString &path);
    CodeEditor *currentEditor() const;
    CodeEditor *editorForFile(const QString &absPath) const;
    bool saveEditor(CodeEditor *editor);
    bool saveCurrentFile();
    void saveAllFiles();
    bool promptSaveEditor(CodeEditor *editor);
    bool closeEditorTab(int index, bool prompt = true);
    void closeAllEditors();
    void updateEditorTabTitle(CodeEditor *editor);
    void updateStatusForEditor(CodeEditor *editor);
    void onTabChanged(int index);
    void showEditorContextMenu(const QPoint &pos);

    // ── Commands / dialogs ───────────────────────────────────────────
    void handleCommand(const QString &id);
    void openNewCaseDialog();
    void showRuntimeSetup();
    void showRunSetupPage();
    void showPropertiesPage();
    bool ensureRuntime();
    void openCommandPalette();
    void showCommandReference();
    void handlePaletteEntry(const QString &id);
    void showAbout();
    void syncBoundaries();
    void cleanTimeDirs();
    void saveConsoleLog();
    void openFolder();
    void launchParaView();

    // ── Run pipeline ─────────────────────────────────────────────────
    void runSolver();
    void runWorkflow();
    void runSingleCommand(const QString &catalogId);
    void runArbitraryCommand(const QString &command);
    void startQueue(const QStringList &queue, const QString &label,
                    const QString &solver, double endTime, bool solverMode,
                    const QString &singleId = QString());
    void startNextStep();
    void onRuntimeOutput(const QString &chunk);
    void onRuntimeFinished(int exitCode, bool crashed, const QString &label);
    void stopRun();
    void finishRun(bool success, const QString &status);
    void applyRunSettings();
    bool applyRunSettingsInternal(bool showDialogs);
    bool resolveRunSettingsBeforeRun();
    QString stepLabel(const QString &command, int index, int total) const;
    bool commandIsSolver(const QString &command) const;

    // ── Widgets ──────────────────────────────────────────────────────
    WbRuntime *m_runtime = nullptr;
    WbRibbon *m_ribbon = nullptr;
    WbSimulationTree *m_tree = nullptr;
    WbMeshScene *m_scene = nullptr;
    QList<WbMeshScene*> m_scenes;
    QTabWidget *m_tabs = nullptr;
    WbConsole *m_console = nullptr;
    WbInspector *m_inspector = nullptr;
    WbRunPanel *m_runPanel = nullptr;
    WbRuntimePanel *m_runtimePanel = nullptr;
    QDockWidget *m_treeDock = nullptr;
    QDockWidget *m_consoleDock = nullptr;
    QToolButton *m_addSceneBtn = nullptr;
    QLabel *m_caseTitle = nullptr;
    QPushButton *m_runtimeChip = nullptr;
    QPushButton *m_searchBtn = nullptr;
    QPushButton *m_consoleBtn = nullptr;
    QLabel *m_statusDot = nullptr;
    QLabel *m_statusText = nullptr;
    QLabel *m_statusDetail = nullptr;
    QLabel *m_statusRuntime = nullptr;
    QLabel *m_statusVersion = nullptr;

    // ── State ────────────────────────────────────────────────────────
    WbCase::CaseInfo m_case;
    bool m_hasCase = false;
    bool m_running = false;
    bool m_stopRequested = false;
    bool m_closeAccepted = false;
    bool m_consoleRun = false;
    QString m_selectedNode = QStringLiteral("case");
    QString m_startupCase;
    QStringList m_recentCases;
    QString m_lastRunLabel;
    QString m_activeSolver;
    QString m_singleCommandId;
    QStringList m_pipeline;
    int m_pipelinePos = 0;
    double m_runEndTime = 1.0;
    double m_runStartTime = 0.0;
    bool m_solverMode = false;
    bool m_solverStep = false;
    QString m_parseBuffer;
    QList<int> m_savedOuterSizes;
    int m_pendingWorkspaceDockWidth = 0;
};

#endif // WORKBENCHWINDOW_H
