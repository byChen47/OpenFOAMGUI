#include "workbenchwindow.h"

#include "codeeditor.h"
#include "languagedetector.h"
#include "syncboundaries.h"
#include "wbcase.h"
#include "wbcommandpalette.h"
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

#include <QAction>
#include <QApplication>
#include <QCloseEvent>
#include <QClipboard>
#include <QCoreApplication>
#include <QDateTime>
#include <QDesktopServices>
#include <QDialog>
#include <QDir>
#include <QDockWidget>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFontMetrics>
#include <QFrame>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QHash>
#include <QInputDialog>
#include <QKeySequence>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QProcess>
#include <QPushButton>
#include <QRegularExpression>
#include <QSaveFile>
#include <QScreen>
#include <QScrollBar>
#include <QSet>
#include <QSettings>
#include <QSignalBlocker>
#include <QShowEvent>
#include <QStackedWidget>
#include <QStandardPaths>
#include <QStatusBar>
#include <QTabBar>
#include <QTabWidget>
#include <QTextStream>
#include <QTextCursor>
#include <QStringConverter>
#include <QTimer>
#include <QToolBar>
#include <QToolButton>
#include <QUrl>
#include <QVBoxLayout>
#include <QVariant>

#include <algorithm>
#include <functional>
#include <utility>

namespace
{
QString native(const QString &path)
{
    return QDir::toNativeSeparators(path);
}

QString relToCase(const QString &casePath, const QString &absPath)
{
    return QDir(casePath).relativeFilePath(absPath);
}

QStringList sizesToStringList(const QList<int> &sizes)
{
    QStringList out;
    for (int v : sizes) out << QString::number(v);
    return out;
}

QList<int> sizesFromSettings(const QVariant &value)
{
    QList<int> out;
    for (const QString &s : value.toStringList()) {
        bool ok = false;
        const int v = s.toInt(&ok);
        if (ok) out << v;
    }
    return out;
}
}

// ─────────────────────────────────────────────────────────────────────────
// Construction / destruction
// ─────────────────────────────────────────────────────────────────────────

WorkbenchWindow::WorkbenchWindow(const QString &startupCase, QWidget *parent)
    : QMainWindow(parent), m_startupCase(startupCase.trimmed())
{
    setObjectName(QStringLiteral("WbMainWindow"));
    // Fixed product title: the open case lives in the ribbon chip, never in
    // the OS title bar.
    setWindowTitle(QStringLiteral("OpenFOAM Workbench"));
    setWindowIcon(QIcon(QStringLiteral(":/bychen.ico")));
    setMinimumSize(1200, 700);
    setStyleSheet(WbTheme::styleSheet());

    m_runtime = new WbRuntime(this);
    loadSettingsState();
    buildUi();
    connectUi();
    setupShortcuts();
    restoreWindowState();
    updateRuntimeUi();
    if (m_runtime->isConfigured())
        m_runtime->warmUp();
    updateCaseHeader();
    updateStatusBar();
    updateCommandStates();

    m_console->appendLog(WbLogLevel::Info,
                         QStringLiteral("OpenFOAM Workbench 3.0  ·  targeting OpenFOAM v2606 (ESI)"), true);
    m_console->appendLog(WbLogLevel::Dim,
                         QStringLiteral("Pre-process, mesh, solve and review from one workspace. Press Ctrl+K to search commands."), false);

    if (m_startupCase.isEmpty()) {
        QSettings settings;
        m_startupCase = settings.value(QStringLiteral("workbench/startupCase")).toString().trimmed();
    }
    if (!m_startupCase.isEmpty()) {
        const QString pathToOpen = m_startupCase;
        QTimer::singleShot(0, this, [this, pathToOpen]() { openCase(pathToOpen); });
    }

    if (m_runtimePanel && !m_runtime->isConfigured()) {
        m_console->appendLog(WbLogLevel::Dim,
            QStringLiteral("Searching WSL for an installed OpenFOAM environment…"), true);
        m_runtimePanel->startDetection(false);
        updateRuntimeUi();
    }
}

WorkbenchWindow::~WorkbenchWindow()
{
}

void WorkbenchWindow::loadSettingsState()
{
    QSettings s;
    m_recentCases = s.value(QStringLiteral("workbench/recentCases")).toStringList();
    m_recentCases.removeDuplicates();
    while (m_recentCases.size() > 10) m_recentCases.removeLast();
}

void WorkbenchWindow::saveSettingsState()
{
    QSettings s;
    s.setValue(QStringLiteral("workbench/recentCases"), m_recentCases);
    s.setValue(QStringLiteral("workbench/geometry"), saveGeometry());
    if (m_treeDock) {
        // v3.8: the Workspace panel is a left dock; outerSizes keeps its
        // semantic as a list whose first entry is the panel width.  Older
        // versions stored two splitter sizes here, so restoreWindowState()
        // accepts both shapes.
        int dockWidth = m_treeDock->width();
        if (!m_treeDock->isVisible() || dockWidth < 300)
            dockWidth = preferredWorkspaceDockWidth();
        dockWidth = qBound(300, dockWidth, 900);
        s.setValue(QStringLiteral("workbench/outerSizes"), sizesToStringList(QList<int>{ dockWidth }));
    }
    if (m_consoleDock) {
        const bool floating = m_consoleDock->isFloating();
        s.setValue(QStringLiteral("workbench/consoleFloating"), floating);
        s.setValue(QStringLiteral("workbench/consoleDockArea"), int(dockWidgetArea(m_consoleDock)));
        s.setValue(QStringLiteral("workbench/consoleFloatingGeometry"),
                   floating ? m_consoleDock->saveGeometry() : QByteArray());
    }
    s.sync();
}

void WorkbenchWindow::restoreWindowState()
{
    QSettings s;
    const QByteArray geo = s.value(QStringLiteral("workbench/geometry")).toByteArray();
    bool restored = false;
    if (!geo.isEmpty()) restored = restoreGeometry(geo);
    if (!restored) {
        if (QScreen *scr = screen()) {
            const QRect avail = scr->availableGeometry();
            resize(qMin(1580, avail.width() - 40), qMin(980, avail.height() - 60));
            const int x = avail.x() + (avail.width() - width()) / 2;
            const int y = avail.y() + qMax(30, (avail.height() - height()) / 2 + 6);
            move(x, y);
        } else {
            resize(1580, 980);
        }
    }
    m_savedOuterSizes = sizesFromSettings(s.value(QStringLiteral("workbench/outerSizes")));
    const int consoleAreaValue = s.value(QStringLiteral("workbench/consoleDockArea"), int(Qt::BottomDockWidgetArea)).toInt();
    const bool consoleFloating = s.value(QStringLiteral("workbench/consoleFloating"), false).toBool();
    const QByteArray consoleGeometry = s.value(QStringLiteral("workbench/consoleFloatingGeometry")).toByteArray();
    QTimer::singleShot(0, this, [this, consoleAreaValue, consoleFloating, consoleGeometry]() {
        if (m_consoleDock) {
            Qt::DockWidgetArea area = static_cast<Qt::DockWidgetArea>(consoleAreaValue);
            if (area != Qt::LeftDockWidgetArea && area != Qt::RightDockWidgetArea
                && area != Qt::TopDockWidgetArea && area != Qt::BottomDockWidgetArea) {
                area = Qt::BottomDockWidgetArea;
            }
            addDockWidget(area, m_consoleDock);
            if (consoleFloating) {
                m_consoleDock->setFloating(true);
                if (!consoleGeometry.isEmpty())
                    m_consoleDock->restoreGeometry(consoleGeometry);
            }
            m_consoleDock->hide();
        }
        // Workspace dock: visible by default, width restored from the first
        // outerSizes entry (old INI: "340, 1195"; new INI: "380").
        if (m_treeDock && !m_treeDock->isVisible())
            m_treeDock->setVisible(true);
        applyWorkspaceDockWidth(preferredWorkspaceDockWidth());
    });
}

void WorkbenchWindow::applyDefaultSplitterSizes()
{
    applyWorkspaceDockWidth(preferredWorkspaceDockWidth());
}

int WorkbenchWindow::preferredWorkspaceDockWidth() const
{
    // Default 380 px.  The first outerSizes entry wins when it looks like a
    // real panel width (v3.7 saved "340, 1195"; v3.8 saves a single value).
    if (!m_savedOuterSizes.isEmpty()) {
        const int saved = m_savedOuterSizes.constFirst();
        if (saved >= 300 && saved <= 900)
            return saved;
    }
    return 380;
}

void WorkbenchWindow::applyWorkspaceDockWidth(int width)
{
    if (!m_treeDock) return;
    const int w = qBound(300, width, 900);
    m_pendingWorkspaceDockWidth = w;
    if (!isVisible() || !m_treeDock->isVisible())
        return; // applied from showEvent()/showLeftPanel() once laid out
    resizeDocks({ m_treeDock }, { w }, Qt::Horizontal);
    m_pendingWorkspaceDockWidth = 0;
    // The first pass can run before the dock area has its final geometry;
    // re-apply once the layout has settled.
    QTimer::singleShot(0, this, [this, w]() {
        if (m_treeDock && m_treeDock->isVisible() && isVisible())
            resizeDocks({ m_treeDock }, { w }, Qt::Horizontal);
    });
}

void WorkbenchWindow::showEvent(QShowEvent *event)
{
    QMainWindow::showEvent(event);
    if (m_pendingWorkspaceDockWidth > 0) {
        const int w = m_pendingWorkspaceDockWidth;
        m_pendingWorkspaceDockWidth = 0;
        QTimer::singleShot(0, this, [this, w]() {
            if (m_treeDock && m_treeDock->isVisible())
                resizeDocks({ m_treeDock }, { w }, Qt::Horizontal);
        });
    }
}

// ─────────────────────────────────────────────────────────────────────────
// UI construction
// ─────────────────────────────────────────────────────────────────────────

void WorkbenchWindow::buildUi()
{
    // STAR-CCM+ shell: the ribbon is the QMainWindow menu widget.  It spans
    // the full window width and sits above every dock area, so the Workspace
    // dock starts directly below it while the console stays under the central
    // tabs only (see the corner assignment below).
    m_ribbon = new WbRibbon(this);
    buildRibbon();
    buildTopStripExtras();
    setMenuWidget(m_ribbon);

    buildBody();
    createConsoleDock();

    // The left edge belongs to the Workspace dock from top to bottom.  A
    // console docked at the bottom (or top) therefore spans only the central
    // area — it never extends underneath the Workspace panel.
    setCorner(Qt::TopLeftCorner, Qt::LeftDockWidgetArea);
    setCorner(Qt::BottomLeftCorner, Qt::LeftDockWidgetArea);

    buildStatusBar();
}

void WorkbenchWindow::buildTopStripExtras()
{
    // The old dark brand header is gone.  Case name, runtime status and search
    // now live compactly on the right side of the ribbon tab strip, leaving a
    // single 36 px row at the top of the workspace.
    auto *extras = new QWidget(m_ribbon);
    extras->setObjectName(QStringLiteral("WbStripExtras"));
    auto *h = new QHBoxLayout(extras);
    h->setContentsMargins(0, 0, 8, 0);
    h->setSpacing(8);

    auto *caseIcon = new QLabel(extras);
    caseIcon->setObjectName(QStringLiteral("WbStripCaseIcon"));
    caseIcon->setPixmap(WbTheme::icon(QStringLiteral("folder-open"), QColor(0x6F, 0x84, 0x9D), 15).pixmap(15, 15));
    caseIcon->setFixedSize(15, 15);
    h->addWidget(caseIcon, 0, Qt::AlignVCenter);
    m_caseTitle = new QLabel(QStringLiteral("No case open"), extras);
    m_caseTitle->setObjectName(QStringLiteral("WbStripCase"));
    m_caseTitle->setMaximumWidth(180);
    m_caseTitle->setMinimumWidth(70);
    h->addWidget(m_caseTitle, 0, Qt::AlignVCenter);

    auto *sep = new QLabel(extras);
    sep->setObjectName(QStringLiteral("WbStripSep"));
    sep->setFixedSize(1, 18);
    h->addWidget(sep, 0, Qt::AlignVCenter);

    m_runtimeChip = new QPushButton(QStringLiteral("●  Runtime not configured"), extras);
    m_runtimeChip->setObjectName(QStringLiteral("WbRuntimeChip"));
    m_runtimeChip->setCursor(Qt::PointingHandCursor);
    m_runtimeChip->setToolTip(QStringLiteral("Open WSL / OpenFOAM runtime settings in the left panel"));
    m_runtimeChip->setFocusPolicy(Qt::NoFocus);
    m_runtimeChip->setFixedHeight(26);
    h->addWidget(m_runtimeChip, 0, Qt::AlignVCenter);

    m_searchBtn = new QPushButton(QStringLiteral(" Search…   Ctrl K"), extras);
    m_searchBtn->setObjectName(QStringLiteral("WbStripSearch"));
    m_searchBtn->setIcon(WbTheme::icon(QStringLiteral("search"), QColor(0x6B, 0x7E, 0x96), 14));
    m_searchBtn->setIconSize(QSize(14, 14));
    m_searchBtn->setFixedWidth(176);
    m_searchBtn->setFixedHeight(26);
    m_searchBtn->setCursor(Qt::PointingHandCursor);
    m_searchBtn->setFocusPolicy(Qt::NoFocus);
    m_searchBtn->setToolTip(QStringLiteral("Search all commands, workspace actions and case files (Ctrl+K)"));
    h->addWidget(m_searchBtn, 0, Qt::AlignVCenter);

    m_ribbon->addTabStripWidget(extras);
}

void WorkbenchWindow::buildBody()
{
    m_tree = new WbSimulationTree();
    // WbSimulationTree caps itself at 560 px as a splitter pane; inside the
    // dock it should fill whatever width the user gives the Workspace dock.
    m_tree->setMaximumWidth(QWIDGETSIZE_MAX);
    // Let the stylesheet paint the panel surface (WbSimulationTree is a plain
    // QWidget subclass, which needs WA_StyledBackground for QSS backgrounds).
    m_tree->setAttribute(Qt::WA_StyledBackground, true);
    m_runtimePanel = new WbRuntimePanel(m_runtime, m_tree);
    m_tree->setRuntimePage(m_runtimePanel);
    m_inspector = new WbInspector();
    m_inspector->setEmpty(QStringLiteral("No case open"),
                          QStringLiteral("Open an OpenFOAM case to inspect its setup and results."));
    m_runPanel = new WbRunPanel();
    m_runPanel->clearCase();
    m_tree->setRunSetupPage(m_runPanel);
    m_tree->setPropertiesPage(m_inspector);

    // Workspace: a fixed left dock with no title bar (the panel carries its
    // own "WORKSPACE" header).  It owns the top-left and bottom-left corners,
    // so the console docked at the bottom only spans the central area.
    m_treeDock = new QDockWidget(QStringLiteral("Workspace"), this);
    m_treeDock->setObjectName(QStringLiteral("WbWorkspaceDock"));
    m_treeDock->setAllowedAreas(Qt::LeftDockWidgetArea);
    m_treeDock->setFeatures(QDockWidget::NoDockWidgetFeatures);
    m_treeDock->setMinimumWidth(340);
    auto *titleStub = new QWidget(m_treeDock);
    titleStub->setObjectName(QStringLiteral("WbWorkspaceDockTitle"));
    titleStub->setFixedHeight(0);
    titleStub->setAttribute(Qt::WA_TransparentForMouseEvents, true);
    m_treeDock->setTitleBarWidget(titleStub);
    m_treeDock->setWidget(m_tree);
    addDockWidget(Qt::LeftDockWidgetArea, m_treeDock);

    m_tabs = new QTabWidget(this);
    m_tabs->setObjectName(QStringLiteral("CentralTabs"));
    m_tabs->setDocumentMode(true);
    m_tabs->setTabsClosable(true);
    m_tabs->setMovable(false);
    m_tabs->setIconSize(QSize(15, 15));
    m_tabs->setElideMode(Qt::ElideRight);
    m_tabs->setUsesScrollButtons(true);
    m_tabs->tabBar()->setExpanding(false);
    m_tabs->tabBar()->setContextMenuPolicy(Qt::CustomContextMenu);

    // "+" pinned to the right end of the tab bar: opens another mesh scene.
    // The wrapper keeps the button compact and vertically centred in the tab
    // row without stretching the tabs themselves.
    auto *corner = new QWidget(m_tabs);
    corner->setObjectName(QStringLiteral("WbAddSceneCorner"));
    auto *cornerLayout = new QHBoxLayout(corner);
    // The corner widget is bottom-aligned with the tab bar by QTabWidget, so a
    // 34 px tall wrapper (5 + 24 + 5) keeps the "+" centred in the ~34 px tab
    // row (same height as the QSS tab padding + text).
    cornerLayout->setContentsMargins(0, 5, 8, 5);
    cornerLayout->setSpacing(0);
    m_addSceneBtn = new QToolButton(corner);
    m_addSceneBtn->setObjectName(QStringLiteral("WbAddSceneButton"));
    m_addSceneBtn->setText(QStringLiteral("+"));
    m_addSceneBtn->setToolTip(QStringLiteral("New Mesh Scene (Ctrl+Shift+N)"));
    m_addSceneBtn->setAccessibleName(QStringLiteral("New Mesh Scene"));
    m_addSceneBtn->setCursor(Qt::PointingHandCursor);
    m_addSceneBtn->setFocusPolicy(Qt::NoFocus);
    m_addSceneBtn->setFixedSize(26, 24);
    cornerLayout->addWidget(m_addSceneBtn);
    m_tabs->setCornerWidget(corner, Qt::TopRightCorner);

    setCentralWidget(m_tabs);

    // The first scene is always "Mesh Scene"; scenes are inserted before any
    // editor tabs, so the scene tabs always occupy 0 .. m_scenes.size() - 1.
    addMeshScene();
}

// The console lives in a QDockWidget so it can be dragged to any dock area
// (left/right/top/bottom), torn off and moved anywhere on the desktop, or
// closed; the default is a hidden bottom dock.  Its visibility, floating
// state, dock area and floating geometry are remembered between sessions.
void WorkbenchWindow::createConsoleDock()
{
    m_console = new WbConsole(this);
    m_consoleDock = new QDockWidget(QStringLiteral("Console"), this);
    m_consoleDock->setObjectName(QStringLiteral("WbConsoleDock"));
    m_consoleDock->setAllowedAreas(Qt::AllDockWidgetAreas);
    m_consoleDock->setFeatures(QDockWidget::DockWidgetClosable
                               | QDockWidget::DockWidgetMovable
                               | QDockWidget::DockWidgetFloatable);
    m_consoleDock->setWidget(m_console);
    m_consoleDock->setToolTip(QStringLiteral("Drag the title bar to dock anywhere or tear off the console; double-click to float/dock"));
    addDockWidget(Qt::BottomDockWidgetArea, m_consoleDock);
    m_consoleDock->hide();
}

void WorkbenchWindow::buildRibbon()
{
    auto addGroup = [this](const QString &page, const QString &group, const QString &title) {
        m_ribbon->addGroup(page, group, title);
    };
    auto add = [this](const QString &page, const QString &group, const QString &id, const QString &text,
                      const QString &icon, const QString &tip, bool large = true,
                      const QString &shortcut = QString(), const QString &accent = QString()) {
        WbRibbonCommand c;
        c.id = id;
        c.text = text;
        c.icon = icon;
        c.tooltip = tip;
        c.shortcut = shortcut;
        c.accent = accent;
        c.enabled = true;
        m_ribbon->addCommand(page, group, c, large);
    };

    // ── FILE ─────────────────────────────────────────────────────────
    m_ribbon->addPage(QStringLiteral("file"), QStringLiteral("File"));
    addGroup(QStringLiteral("file"), QStringLiteral("case"), QStringLiteral("Case"));
    add(QStringLiteral("file"), QStringLiteral("case"), QStringLiteral("openCase"), QStringLiteral("Open Case"),
        QStringLiteral("open-case"), QStringLiteral("Open an existing OpenFOAM case folder"), true, QStringLiteral("Ctrl+O"));
    add(QStringLiteral("file"), QStringLiteral("case"), QStringLiteral("newCase"), QStringLiteral("New Case"),
        QStringLiteral("new-case"), QStringLiteral("Create a new case from a v2606 template"), true, QStringLiteral("Ctrl+N"));
    add(QStringLiteral("file"), QStringLiteral("case"), QStringLiteral("sampleCase"), QStringLiteral("Sample Case"),
        QStringLiteral("cube"), QStringLiteral("Open the lid-driven cavity example with a pre-generated mesh"));
    addGroup(QStringLiteral("file"), QStringLiteral("document"), QStringLiteral("Document"));
    add(QStringLiteral("file"), QStringLiteral("document"), QStringLiteral("save"), QStringLiteral("Save"),
        QStringLiteral("save"), QStringLiteral("Save the active editor tab"), true, QStringLiteral("Ctrl+S"));
    add(QStringLiteral("file"), QStringLiteral("document"), QStringLiteral("saveAll"), QStringLiteral("Save All"),
        QStringLiteral("save-all"), QStringLiteral("Save every modified file"), false, QStringLiteral("Ctrl+Shift+S"));
    add(QStringLiteral("file"), QStringLiteral("document"), QStringLiteral("refresh"), QStringLiteral("Refresh"),
        QStringLiteral("refresh"), QStringLiteral("Re-read the case and reload the mesh"), false, QStringLiteral("F5"));
    add(QStringLiteral("file"), QStringLiteral("document"), QStringLiteral("closeCase"), QStringLiteral("Close Case"),
        QStringLiteral("close"), QStringLiteral("Close the current case"), false, QStringLiteral("Ctrl+Shift+W"));
    addGroup(QStringLiteral("file"), QStringLiteral("workspace"), QStringLiteral("Workspace"));
    add(QStringLiteral("file"), QStringLiteral("workspace"), QStringLiteral("runtimeSettings"), QStringLiteral("Runtime"),
        QStringLiteral("settings"), QStringLiteral("Open WSL / OpenFOAM runtime settings in the left panel"));
    add(QStringLiteral("file"), QStringLiteral("workspace"), QStringLiteral("exit"), QStringLiteral("Exit"),
        QStringLiteral("exit"), QStringLiteral("Exit OpenFOAM Workbench"), false);

    // ── GEOMETRY ─────────────────────────────────────────────────────
    m_ribbon->addPage(QStringLiteral("geometry"), QStringLiteral("Geometry"));
    addGroup(QStringLiteral("geometry"), QStringLiteral("setup"), QStringLiteral("Case setup"));
    add(QStringLiteral("geometry"), QStringLiteral("setup"), QStringLiteral("openBlockMeshDict"), QStringLiteral("Mesh Dict"),
        QStringLiteral("mesh"), QStringLiteral("Open system/blockMeshDict — the blockMesh geometry definition"));
    add(QStringLiteral("geometry"), QStringLiteral("setup"), QStringLiteral("openControlDict"), QStringLiteral("Control Dict"),
        QStringLiteral("sliders"), QStringLiteral("Open system/controlDict — time control and function objects"));
    add(QStringLiteral("geometry"), QStringLiteral("setup"), QStringLiteral("showFiles"), QStringLiteral("Case Files"),
        QStringLiteral("folder-open"), QStringLiteral("Browse and open every file in the case"));

    // ── MESH ─────────────────────────────────────────────────────────
    m_ribbon->addPage(QStringLiteral("mesh"), QStringLiteral("Mesh"));
    addGroup(QStringLiteral("mesh"), QStringLiteral("generate"), QStringLiteral("Generate"));
    add(QStringLiteral("mesh"), QStringLiteral("generate"), QStringLiteral("runBlockMesh"), QStringLiteral("Generate Mesh"),
        QStringLiteral("mesh"), QStringLiteral("Run blockMesh in the case directory"), true, QString(), QStringLiteral("blue"));
    add(QStringLiteral("mesh"), QStringLiteral("generate"), QStringLiteral("runSnappy"), QStringLiteral("Snappy Mesh"),
        QStringLiteral("layers"), QStringLiteral("Run snappyHexMesh -overwrite (requires snappyHexMeshDict)"));
    add(QStringLiteral("mesh"), QStringLiteral("generate"), QStringLiteral("runCheckMesh"), QStringLiteral("Check Mesh"),
        QStringLiteral("check-circle"), QStringLiteral("Run checkMesh to verify topology and quality"));
    addGroup(QStringLiteral("mesh"), QStringLiteral("parallel"), QStringLiteral("Parallel & quality"));
    add(QStringLiteral("mesh"), QStringLiteral("parallel"), QStringLiteral("runRenumber"), QStringLiteral("Renumber mesh"),
        QStringLiteral("grid"), QStringLiteral("Run renumberMesh -overwrite to reduce matrix bandwidth"), false);
    add(QStringLiteral("mesh"), QStringLiteral("parallel"), QStringLiteral("runDecompose"), QStringLiteral("Decompose"),
        QStringLiteral("decompose"), QStringLiteral("Run decomposePar to prepare processor directories"), false);
    add(QStringLiteral("mesh"), QStringLiteral("parallel"), QStringLiteral("runReconstruct"), QStringLiteral("Reconstruct"),
        QStringLiteral("reconstruct"), QStringLiteral("Run reconstructPar to collect parallel results"), false);
    addGroup(QStringLiteral("mesh"), QStringLiteral("scene"), QStringLiteral("Scene"));
    add(QStringLiteral("mesh"), QStringLiteral("scene"), QStringLiteral("showMeshScene"), QStringLiteral("Mesh Scene"),
        QStringLiteral("cube"), QStringLiteral("Bring the interactive 3D mesh scene to the front"));
    add(QStringLiteral("mesh"), QStringLiteral("scene"), QStringLiteral("fitScene"), QStringLiteral("Fit View"),
        QStringLiteral("fit"), QStringLiteral("Fit the mesh into the 3D scene"));
    add(QStringLiteral("mesh"), QStringLiteral("scene"), QStringLiteral("inspectMesh"), QStringLiteral("Mesh Info"),
        QStringLiteral("monitor"), QStringLiteral("Show mesh statistics in the Properties panel"));

    // ── PHYSICS ──────────────────────────────────────────────────────
    m_ribbon->addPage(QStringLiteral("physics"), QStringLiteral("Physics"));
    addGroup(QStringLiteral("physics"), QStringLiteral("models"), QStringLiteral("Models & numerics"));
    add(QStringLiteral("physics"), QStringLiteral("models"), QStringLiteral("openTurbulencePhysics"), QStringLiteral("Turbulence"),
        QStringLiteral("wind"), QStringLiteral("Edit constant/turbulenceProperties in the code editor"));
    add(QStringLiteral("physics"), QStringLiteral("models"), QStringLiteral("openTransportPhysics"), QStringLiteral("Transport"),
        QStringLiteral("sliders"), QStringLiteral("Edit constant/transportProperties in the code editor"));
    add(QStringLiteral("physics"), QStringLiteral("models"), QStringLiteral("openSchemesPhysics"), QStringLiteral("fvSchemes"),
        QStringLiteral("grid"), QStringLiteral("Edit system/fvSchemes — discretisation schemes"));
    add(QStringLiteral("physics"), QStringLiteral("models"), QStringLiteral("openSolutionPhysics"), QStringLiteral("fvSolution"),
        QStringLiteral("calculator"), QStringLiteral("Edit system/fvSolution — linear solvers and controls"));
    addGroup(QStringLiteral("physics"), QStringLiteral("boundaries"), QStringLiteral("Boundaries & fields"));
    add(QStringLiteral("physics"), QStringLiteral("boundaries"), QStringLiteral("openU"), QStringLiteral("Velocity U"),
        QStringLiteral("wind"), QStringLiteral("Edit 0/U boundary conditions in the code editor"));
    add(QStringLiteral("physics"), QStringLiteral("boundaries"), QStringLiteral("openP"), QStringLiteral("Pressure p"),
        QStringLiteral("file-text"), QStringLiteral("Edit 0/p boundary conditions in the code editor"));
    add(QStringLiteral("physics"), QStringLiteral("boundaries"), QStringLiteral("inspectRegions"), QStringLiteral("Regions"),
        QStringLiteral("eye"), QStringLiteral("Show boundary patch details"));
    add(QStringLiteral("physics"), QStringLiteral("boundaries"), QStringLiteral("inspectFields"), QStringLiteral("Fields"),
        QStringLiteral("eye"), QStringLiteral("List all fields in 0/"));
    add(QStringLiteral("physics"), QStringLiteral("boundaries"), QStringLiteral("syncBoundaries2"), QStringLiteral("Sync Patches"),
        QStringLiteral("sync"), QStringLiteral("Sync blockMeshDict patch names into all 0/ field files"));

    // ── RUN ──────────────────────────────────────────────────────────
    m_ribbon->addPage(QStringLiteral("solve"), QStringLiteral("Run"));
    addGroup(QStringLiteral("solve"), QStringLiteral("run"), QStringLiteral("Run"));
    add(QStringLiteral("solve"), QStringLiteral("run"), QStringLiteral("runSolver"), QStringLiteral("Run Solver"),
        QStringLiteral("play"), QStringLiteral("Run the selected solver application"), true, QStringLiteral("F6"), QStringLiteral("orange"));
    add(QStringLiteral("solve"), QStringLiteral("run"), QStringLiteral("runWorkflow"), QStringLiteral("Run Workflow"),
        QStringLiteral("play-circle"), QStringLiteral("Run mesh, checks, solver and post-processing as configured in Run Setup"));
    add(QStringLiteral("solve"), QStringLiteral("run"), QStringLiteral("stopRun"), QStringLiteral("Stop"),
        QStringLiteral("stop"), QStringLiteral("Stop the running command"), true, QStringLiteral("Shift+F6"), QStringLiteral("red"));
    addGroup(QStringLiteral("solve"), QStringLiteral("setup"), QStringLiteral("Setup"));
    add(QStringLiteral("solve"), QStringLiteral("setup"), QStringLiteral("showRunSetup"), QStringLiteral("Run Setup"),
        QStringLiteral("sliders"), QStringLiteral("Open the solver, parallel and workflow settings"));
    add(QStringLiteral("solve"), QStringLiteral("setup"), QStringLiteral("openControlDictRun"), QStringLiteral("Control Dict"),
        QStringLiteral("file-code"), QStringLiteral("Open system/controlDict"));
    addGroup(QStringLiteral("solve"), QStringLiteral("parallel"), QStringLiteral("Parallel"));
    add(QStringLiteral("solve"), QStringLiteral("parallel"), QStringLiteral("runDecomposeRun"), QStringLiteral("Decompose"),
        QStringLiteral("decompose"), QStringLiteral("Run decomposePar"), false);
    add(QStringLiteral("solve"), QStringLiteral("parallel"), QStringLiteral("runReconstructRun"), QStringLiteral("Reconstruct"),
        QStringLiteral("reconstruct"), QStringLiteral("Run reconstructPar"), false);
    add(QStringLiteral("solve"), QStringLiteral("parallel"), QStringLiteral("cleanTimeDirs"), QStringLiteral("Clean time dirs"),
        QStringLiteral("trash"), QStringLiteral("Remove all numeric time directories except 0/"), false);
    addGroup(QStringLiteral("solve"), QStringLiteral("session"), QStringLiteral("Session"));
    add(QStringLiteral("solve"), QStringLiteral("session"), QStringLiteral("showConsole"), QStringLiteral("Output"),
        QStringLiteral("terminal"), QStringLiteral("Show and focus the command console"));
    add(QStringLiteral("solve"), QStringLiteral("session"), QStringLiteral("openPalette"), QStringLiteral("Commands"),
        QStringLiteral("command"), QStringLiteral("Search and run any OpenFOAM command"));
    add(QStringLiteral("solve"), QStringLiteral("session"), QStringLiteral("commandReferenceRun"), QStringLiteral("Reference"),
        QStringLiteral("book"), QStringLiteral("Search common OpenFOAM commands and insert one into the console"), false);

    // ── RESULTS ──────────────────────────────────────────────────────
    m_ribbon->addPage(QStringLiteral("results"), QStringLiteral("Results"));
    addGroup(QStringLiteral("results"), QStringLiteral("visualise"), QStringLiteral("Visualise"));
    add(QStringLiteral("results"), QStringLiteral("visualise"), QStringLiteral("openParaView"), QStringLiteral("ParaView"),
        QStringLiteral("eye"), QStringLiteral("Open the case in ParaView (.foam marker)"));
    add(QStringLiteral("results"), QStringLiteral("visualise"), QStringLiteral("runFoamToVTK"), QStringLiteral("Write VTK"),
        QStringLiteral("download"), QStringLiteral("Run foamToVTK -latestTime for external viewers"));
    add(QStringLiteral("results"), QStringLiteral("visualise"), QStringLiteral("runPostProcess"), QStringLiteral("Post-process"),
        QStringLiteral("monitor"), QStringLiteral("Run postProcess -latestTime using controlDict function objects"));
    addGroup(QStringLiteral("results"), QStringLiteral("inspect"), QStringLiteral("Inspect"));
    add(QStringLiteral("results"), QStringLiteral("inspect"), QStringLiteral("inspectResults"), QStringLiteral("Latest Results"),
        QStringLiteral("clock"), QStringLiteral("Inspect the latest time directory and available fields"));
    add(QStringLiteral("results"), QStringLiteral("inspect"), QStringLiteral("saveLog"), QStringLiteral("Save Log"),
        QStringLiteral("download"), QStringLiteral("Save the output console contents to a log file"));
    addGroup(QStringLiteral("results"), QStringLiteral("files"), QStringLiteral("Files"));
    add(QStringLiteral("results"), QStringLiteral("files"), QStringLiteral("openCaseFolder"), QStringLiteral("Case Folder"),
        QStringLiteral("folder-open"), QStringLiteral("Open the case directory in the system file manager"));

    // ── VIEW ─────────────────────────────────────────────────────────
    m_ribbon->addPage(QStringLiteral("view"), QStringLiteral("View"));
    addGroup(QStringLiteral("view"), QStringLiteral("scenes"), QStringLiteral("Scenes"));
    add(QStringLiteral("view"), QStringLiteral("scenes"), QStringLiteral("newScene"), QStringLiteral("New Mesh Scene"),
        QStringLiteral("plus"), QStringLiteral("Open another 3D mesh scene tab for the current case"), false,
        QStringLiteral("Ctrl+Shift+N"));
    add(QStringLiteral("view"), QStringLiteral("scenes"), QStringLiteral("renameScene"), QStringLiteral("Rename Scene…"),
        QStringLiteral("file-text"), QStringLiteral("Rename the active mesh scene (double-click its tab or press F2)"), false,
        QStringLiteral("F2"));
    addGroup(QStringLiteral("view"), QStringLiteral("panels"), QStringLiteral("Panels"));
    add(QStringLiteral("view"), QStringLiteral("panels"), QStringLiteral("toggleExplorer"), QStringLiteral("Explorer"),
        QStringLiteral("panel-left"), QStringLiteral("Show or hide the simulation explorer"));
    add(QStringLiteral("view"), QStringLiteral("panels"), QStringLiteral("showProperties"), QStringLiteral("Properties"),
        QStringLiteral("panel-right"), QStringLiteral("Show the Properties sheet for the selected tree node"));
    add(QStringLiteral("view"), QStringLiteral("panels"), QStringLiteral("showRunSetupView"), QStringLiteral("Run Setup"),
        QStringLiteral("sliders"), QStringLiteral("Show solver and workflow settings"));
    add(QStringLiteral("view"), QStringLiteral("panels"), QStringLiteral("toggleOutput"), QStringLiteral("Output"),
        QStringLiteral("panel-bottom"), QStringLiteral("Show or hide the output console (Ctrl+`)"));
    addGroup(QStringLiteral("view"), QStringLiteral("tools"), QStringLiteral("Tools"));
    add(QStringLiteral("view"), QStringLiteral("tools"), QStringLiteral("openPalette2"), QStringLiteral("Commands"),
        QStringLiteral("command"), QStringLiteral("Search commands, actions and case files"));
    add(QStringLiteral("view"), QStringLiteral("tools"), QStringLiteral("commandReference"), QStringLiteral("Reference"),
        QStringLiteral("book"), QStringLiteral("Browse and search common OpenFOAM commands, options and descriptions"));
    add(QStringLiteral("view"), QStringLiteral("tools"), QStringLiteral("about"), QStringLiteral("About"),
        QStringLiteral("info"), QStringLiteral("About OpenFOAM Workbench"));
    addGroup(QStringLiteral("view"), QStringLiteral("workspace"), QStringLiteral("Workspace"));
    add(QStringLiteral("view"), QStringLiteral("workspace"), QStringLiteral("showSimulation"), QStringLiteral("Simulation tree"),
        QStringLiteral("layers"), QStringLiteral("Switch the explorer to the simulation tree"), false);
    add(QStringLiteral("view"), QStringLiteral("workspace"), QStringLiteral("showFilesView"), QStringLiteral("Case files"),
        QStringLiteral("folder"), QStringLiteral("Switch the explorer to the case files"), false);
    add(QStringLiteral("view"), QStringLiteral("workspace"), QStringLiteral("resetLayout"), QStringLiteral("Reset layout"),
        QStringLiteral("grid"), QStringLiteral("Restore the default panel layout"), false);

    m_ribbon->setCurrentPage(QStringLiteral("file"));
}

void WorkbenchWindow::buildStatusBar()
{
    auto *bar = statusBar();
    bar->setObjectName(QStringLiteral("WbStatusBar"));
    bar->setSizeGripEnabled(false);

    m_statusDot = new QLabel(QStringLiteral("●"), this);
    m_statusDot->setObjectName(QStringLiteral("WbStatusDot"));
    m_statusText = new QLabel(QStringLiteral("No case open"), this);
    m_statusText->setObjectName(QStringLiteral("WbStatusStrong"));
    m_statusDetail = new QLabel(this);
    m_statusDetail->setObjectName(QStringLiteral("WbStatusText"));
    m_statusDetail->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    m_statusRuntime = new QLabel(this);
    m_statusRuntime->setObjectName(QStringLiteral("WbStatusText"));
    m_statusVersion = new QLabel(QStringLiteral("Workbench 3.0  ·  OpenFOAM 2606"), this);
    m_statusVersion->setObjectName(QStringLiteral("WbStatusText"));
    m_statusVersion->setStyleSheet(QStringLiteral("color:#6E7C8F; font-size:11px; padding-right:10px;"));
    auto *sep1 = new QFrame(this);
    sep1->setObjectName(QStringLiteral("WbStatusSep"));
    sep1->setFrameShape(QFrame::NoFrame);
    sep1->setFixedSize(1, 13);
    m_consoleBtn = new QPushButton(QStringLiteral("Console"), this);
    m_consoleBtn->setObjectName(QStringLiteral("WbStatusToggle"));
    m_consoleBtn->setCheckable(true);
    m_consoleBtn->setChecked(false);
    m_consoleBtn->setCursor(Qt::PointingHandCursor);
    m_consoleBtn->setFocusPolicy(Qt::NoFocus);
    m_consoleBtn->setIcon(WbTheme::icon(QStringLiteral("terminal"), QColor(0x52, 0x66, 0x80), 13));
    m_consoleBtn->setIconSize(QSize(13, 13));
    m_consoleBtn->setFixedHeight(22);
    m_consoleBtn->setToolTip(QStringLiteral("Show or hide the output console (Ctrl+`)"));
    bar->addWidget(m_statusDot);
    bar->addWidget(m_statusText);
    bar->addWidget(m_statusDetail, 1);
    bar->addPermanentWidget(m_consoleBtn);
    bar->addPermanentWidget(m_statusRuntime);
    bar->addPermanentWidget(sep1);
    bar->addPermanentWidget(m_statusVersion);
    bar->setFixedHeight(28);
}

void WorkbenchWindow::connectUi()
{
    connect(m_ribbon, &WbRibbon::commandTriggered, this, &WorkbenchWindow::handleCommand);
    connect(m_runtimeChip, &QPushButton::clicked, this, [this]() { showRuntimeSetup(); });
    connect(m_searchBtn, &QPushButton::clicked, this, [this]() { openCommandPalette(); });
    connect(m_consoleBtn, &QPushButton::clicked, this, [this]() { showConsolePanel(m_consoleBtn->isChecked()); });
    if (m_consoleDock) {
        // Closing the dock (title-bar X) or hiding it from a tab must keep the
        // status-bar Console toggle in sync.
        connect(m_consoleDock, &QDockWidget::visibilityChanged, this, [this](bool visible) {
            if (!m_consoleBtn)
                return;
            QSignalBlocker blocker(m_consoleBtn);
            m_consoleBtn->setChecked(visible);
        });
    }

    connect(m_tree, &WbSimulationTree::nodeSelected, this, &WorkbenchWindow::onNodeSelected);
    connect(m_tree, &WbSimulationTree::nodeActivated, this, &WorkbenchWindow::onNodeActivated);
    connect(m_tree, &WbSimulationTree::fileActivated, this, [this](const QString &path) { openFileAbsolute(path); });
    connect(m_tree, &WbSimulationTree::newCaseRequested, this, [this]() { handleCommand(QStringLiteral("newCase")); });
    connect(m_tree, &WbSimulationTree::refreshRequested, this, [this]() { handleCommand(QStringLiteral("refresh")); });

    // Every mesh scene (the initial one and all scenes created later) is wired
    // by connectScene(), so the same signals work no matter how many tabs the
    // user has opened.
    connect(m_addSceneBtn, &QToolButton::clicked, this, [this]() { addMeshScene(); });

    connect(m_runtime, &WbRuntime::commandStarted, this, [this](const QString &, const QString &command) {
        m_console->appendCommandLine(command);
    });
    connect(m_runtime, &WbRuntime::outputReady, this, &WorkbenchWindow::onRuntimeOutput);
    connect(m_runtime, &WbRuntime::finished, this, &WorkbenchWindow::onRuntimeFinished);

    connect(m_inspector, &WbInspector::actionTriggered, this, &WorkbenchWindow::handleInspectorAction);
    connect(m_runPanel, &WbRunPanel::runWorkflowRequested, this, &WorkbenchWindow::runWorkflow);
    connect(m_runPanel, &WbRunPanel::runSolverRequested, this, &WorkbenchWindow::runSolver);
    connect(m_runPanel, &WbRunPanel::stopRequested, this, &WorkbenchWindow::stopRun);
    connect(m_runPanel, &WbRunPanel::applySettingsRequested, this, &WorkbenchWindow::applyRunSettings);
    connect(m_runPanel, &WbRunPanel::configureRuntimeRequested, this, [this]() { showRuntimeSetup(); });

    if (m_runtimePanel) {
        connect(m_runtimePanel, &WbRuntimePanel::stateChanged, this, &WorkbenchWindow::onRuntimeStateChanged);
        connect(m_runtimePanel, &WbRuntimePanel::detectionFinished, this,
                [this](bool ok, const QString &message) {
                    if (ok) {
                        m_console->appendLog(WbLogLevel::Success,
                            QStringLiteral("Runtime connected — ") + message, true);
                        m_console->setSessionState(QStringLiteral("Runtime ready"), WbLogLevel::Success);
                    } else if (m_runtime->isConfigured()) {
                        m_console->appendLog(WbLogLevel::Warning,
                            QStringLiteral("Runtime test failed — previous connection kept: ") + message, true);
                        m_console->setSessionState(QStringLiteral("Runtime test failed — previous connection kept"),
                                                   WbLogLevel::Warning);
                    } else {
                        m_console->appendLog(WbLogLevel::Warning,
                            QStringLiteral("Runtime not detected — ") + message, true);
                        m_console->setSessionState(QStringLiteral("Runtime not detected"), WbLogLevel::Warning);
                    }
                });
    }

    connect(m_console, &WbConsole::commandSubmitted, this, [this](const QString &command) { runArbitraryCommand(command); });
    connect(m_console, &WbConsole::stopRequested, this, &WorkbenchWindow::stopRun);
    connect(m_console, &WbConsole::saveLogRequested, this, &WorkbenchWindow::saveConsoleLog);
    connect(m_console, &WbConsole::hideRequested, this, [this]() { showConsolePanel(false); });

    connect(m_tabs, &QTabWidget::currentChanged, this, &WorkbenchWindow::onTabChanged);
    connect(m_tabs, &QTabWidget::tabCloseRequested, this, [this](int index) {
        // Scene tabs and editor tabs live in the same tab bar; dispatch by
        // widget type instead of relying on a fixed index.
        if (qobject_cast<WbMeshScene*>(m_tabs->widget(index)))
            closeSceneTab(index);
        else
            closeEditorTab(index, true);
    });
    connect(m_tabs->tabBar(), &QTabBar::customContextMenuRequested, this, &WorkbenchWindow::showEditorContextMenu);
    connect(m_tabs->tabBar(), &QTabBar::tabBarDoubleClicked, this, [this](int index) {
        if (auto *scene = qobject_cast<WbMeshScene*>(m_tabs->widget(index)))
            renameScene(scene);
    });
}

void WorkbenchWindow::setupShortcuts()
{
    auto addShortcut = [this](const QString &sequence, const std::function<void()> &fn) {
        auto *action = new QAction(this);
        action->setShortcut(QKeySequence(sequence));
        action->setShortcutContext(Qt::WindowShortcut);
        addAction(action);
        connect(action, &QAction::triggered, this, fn);
    };
    addShortcut(QStringLiteral("Ctrl+N"), [this]() { handleCommand(QStringLiteral("newCase")); });
    addShortcut(QStringLiteral("Ctrl+O"), [this]() { openCaseDialog(); });
    addShortcut(QStringLiteral("Ctrl+S"), [this]() { saveCurrentFile(); });
    addShortcut(QStringLiteral("Ctrl+Shift+S"), [this]() { saveAllFiles(); });
    addShortcut(QStringLiteral("Ctrl+K"), [this]() { openCommandPalette(); });
    addShortcut(QStringLiteral("Ctrl+Shift+P"), [this]() { openCommandPalette(); });
    addShortcut(QStringLiteral("Ctrl+Shift+N"), [this]() { addMeshScene(); });
    addShortcut(QStringLiteral("Ctrl+W"), [this]() {
        if (!m_tabs) return;
        const int idx = m_tabs->currentIndex();
        if (idx < 0) return;
        if (qobject_cast<WbMeshScene*>(m_tabs->widget(idx)))
            closeSceneTab(idx);
        else
            closeEditorTab(idx, true);
    });
    addShortcut(QStringLiteral("F2"), [this]() {
        // F2 renames the scene only while a scene tab is active; in an editor
        // tab it stays out of the way.
        if (auto *scene = qobject_cast<WbMeshScene*>(m_tabs ? m_tabs->currentWidget() : nullptr))
            renameScene(scene);
    });
    addShortcut(QStringLiteral("Ctrl+Shift+W"), [this]() { handleCommand(QStringLiteral("closeCase")); });
    addShortcut(QStringLiteral("F5"), [this]() { handleCommand(QStringLiteral("refresh")); });
    addShortcut(QStringLiteral("F6"), [this]() { runSolver(); });
    addShortcut(QStringLiteral("Shift+F6"), [this]() { stopRun(); });
    addShortcut(QStringLiteral("Ctrl+`"), [this]() {
        showConsolePanel(!(m_console && m_console->isVisible()));
    });
}

// ─────────────────────────────────────────────────────────────────────────
// Header / status / runtime indicators
// ─────────────────────────────────────────────────────────────────────────

void WorkbenchWindow::updateCaseHeader()
{
    if (m_hasCase) {
        const QString path = native(m_case.casePath);
        m_caseTitle->setText(QFontMetrics(m_caseTitle->font()).elidedText(m_case.name, Qt::ElideMiddle, 168));
        m_caseTitle->setToolTip(path);
    } else {
        m_caseTitle->setText(QStringLiteral("No case open"));
        m_caseTitle->setToolTip(QStringLiteral("Open an OpenFOAM case to begin"));
    }
    // v3.8: the OS title bar only ever shows the product name.  The case name
    // stays available in the ribbon chip above.
    setWindowTitle(QStringLiteral("OpenFOAM Workbench"));
    // Scene tab tooltips embed the current case name ("Mesh Scene — damBreak").
    refreshSceneTabs();
}

void WorkbenchWindow::updateRuntimeUi()
{
    if (!m_runtime) return;
    const bool busy = m_runtimePanel && m_runtimePanel->isBusy();
    const bool ok = m_runtime->isConfigured();
    const bool attempted = m_runtimePanel && m_runtimePanel->hasAttempted();
    const QString status = m_runtimePanel ? m_runtimePanel->chipStatus() : m_runtime->statusText();
    const QString state = busy ? QStringLiteral("busy")
                               : (ok ? QStringLiteral("ok")
                                     : (attempted ? QStringLiteral("warn") : QStringLiteral("idle")));

    m_runtimeChip->setText(QStringLiteral("●  ") + status);
    m_runtimeChip->setProperty("state", state);
    m_runtimeChip->style()->unpolish(m_runtimeChip);
    m_runtimeChip->style()->polish(m_runtimeChip);
    QString chipTip;
    if (busy)
        chipTip = m_runtimePanel->chipDetail();
    else if (ok)
        chipTip = m_runtime->configHint();
    else
        chipTip = m_runtimePanel ? m_runtimePanel->statusDetail() : m_runtime->configHint();
    m_runtimeChip->setToolTip(chipTip + QStringLiteral("\nClick to open Runtime settings in the left panel."));

    if (m_runPanel) {
        const QString runHint = busy ? QStringLiteral("Searching WSL for an OpenFOAM installation…")
                                     : (ok ? m_runtime->configHint()
                                           : (m_runtimePanel ? m_runtimePanel->chipDetail() : m_runtime->configHint()));
        m_runPanel->setRuntimeInfo(status, ok, runHint, busy);
    }
    if (m_statusRuntime) {
        m_statusRuntime->setText(QStringLiteral("● ") + status);
        m_statusRuntime->setStyleSheet(busy
            ? QStringLiteral("color:#146EF5; font-size:11px; padding:0 4px;")
            : (ok ? QStringLiteral("color:#1E9B6A; font-size:11px; padding:0 4px;")
                  : QStringLiteral("color:#B87912; font-size:11px; padding:0 4px;")));
        m_statusRuntime->setToolTip(busy ? m_runtimePanel->statusDetail() : m_runtime->configHint());
    }
    if (m_console) {
        m_console->setInputEnabled(m_hasCase && !m_running);
        m_console->setCommandContext(m_hasCase ? m_case.name : QString());
    }
}

void WorkbenchWindow::onRuntimeStateChanged()
{
    updateRuntimeUi();
    updateCommandStates();
    if (m_runtime && m_runtime->isConfigured())
        m_runtime->warmUp();
}

void WorkbenchWindow::updateStatusBar()
{
    if (!m_statusDot) return;
    if (m_running) {
        m_statusDot->setStyleSheet(QStringLiteral("color:#146EF5; font-size:11px;"));
        m_statusText->setText(QStringLiteral("Running"));
    } else if (m_hasCase) {
        m_statusDot->setStyleSheet(QStringLiteral("color:#1E9B6A; font-size:11px;"));
        m_statusText->setText(QStringLiteral("Ready"));
    } else {
        m_statusDot->setStyleSheet(QStringLiteral("color:#9AA7B7; font-size:11px;"));
        m_statusText->setText(QStringLiteral("No case open"));
    }

    if (CodeEditor *editor = currentEditor()) {
        updateStatusForEditor(editor);
        return;
    }
    m_statusDetail->setToolTip(QString());
    if (m_running && !m_lastRunLabel.isEmpty()) {
        m_statusDetail->setText(QStringLiteral("  ") + m_lastRunLabel);
        return;
    }
    // When an editor tab is in front, currentScene() falls back to the most
    // recently active scene; while a scene is active it is that scene.
    WbMeshScene *scene = currentScene();
    if (!m_hasCase) {
        m_statusDetail->setText(QStringLiteral("  Open an OpenFOAM case to begin"));
    } else if (scene && scene->hasMesh()) {
        // Prefer the scene's mesh: for a decomposed case it is the merged
        // global mesh (cells of every processor, processor-boundary faces).
        QString stats = QStringLiteral("  Mesh: %1 cells · %2 faces · %3 patches")
                            .arg(scene->meshCellCount())
                            .arg(scene->meshFaceCount())
                            .arg(scene->meshPatchCount());
        if (scene->processorCount() > 1)
            stats += QStringLiteral(" · parallel ×%1").arg(scene->processorCount());
        m_statusDetail->setText(stats);
    } else if (m_case.hasPolyMesh) {
        m_statusDetail->setText(QStringLiteral("  Mesh: %1 cells · %2 faces · %3 patches").arg(m_case.cells).arg(m_case.faces).arg(m_case.patches.size()));
    } else {
        m_statusDetail->setText(QStringLiteral("  Mesh not generated — run blockMesh from the Mesh ribbon"));
    }
}

void WorkbenchWindow::updateCommandStates()
{
    if (!m_ribbon) return;
    const bool hasCase = m_hasCase;
    const bool busy = m_running;

    const QStringList always = {
        QStringLiteral("newCase"), QStringLiteral("openCase"), QStringLiteral("sampleCase"),
        QStringLiteral("runtimeSettings"),
        QStringLiteral("exit"),
        QStringLiteral("openPalette"), QStringLiteral("openPalette2"), QStringLiteral("about"),
        QStringLiteral("commandReference"), QStringLiteral("commandReferenceRun"),
        QStringLiteral("toggleExplorer"), QStringLiteral("showProperties"), QStringLiteral("showRunSetup"),
        QStringLiteral("showRunSetupView"), QStringLiteral("toggleOutput"), QStringLiteral("showSimulation"),
        QStringLiteral("showFiles"), QStringLiteral("showFilesView"), QStringLiteral("resetLayout"),
        QStringLiteral("showConsole"),
        // v3.8: scenes can be added/renamed at any time (even before a case is
        // opened — a fresh scene simply shows the welcome surface).
        QStringLiteral("newScene"), QStringLiteral("renameScene")
    };
    for (const QString &id : always) m_ribbon->setCommandEnabled(id, true);

    const QStringList caseRequired = {
        QStringLiteral("save"), QStringLiteral("saveAll"), QStringLiteral("refresh"), QStringLiteral("closeCase"),
        QStringLiteral("openBlockMeshDict"), QStringLiteral("openControlDict"), QStringLiteral("openTurbulencePhysics"),
        QStringLiteral("openTransportPhysics"), QStringLiteral("openSchemesPhysics"), QStringLiteral("openSolutionPhysics"),
        QStringLiteral("openControlDictRun"), QStringLiteral("openU"), QStringLiteral("openP"),
        QStringLiteral("inspectRegions"), QStringLiteral("inspectFields"),
        QStringLiteral("inspectMesh"), QStringLiteral("showMeshScene"), QStringLiteral("fitScene"),
        QStringLiteral("runBlockMesh"), QStringLiteral("runCheckMesh"), QStringLiteral("runRenumber"),
        QStringLiteral("runDecompose"), QStringLiteral("runReconstruct"), QStringLiteral("runDecomposeRun"),
        QStringLiteral("runReconstructRun"), QStringLiteral("cleanTimeDirs"), QStringLiteral("runSolver"),
        QStringLiteral("runWorkflow"), QStringLiteral("openParaView"), QStringLiteral("runFoamToVTK"),
        QStringLiteral("runPostProcess"), QStringLiteral("inspectResults"), QStringLiteral("saveLog"),
        QStringLiteral("openCaseFolder"), QStringLiteral("syncBoundaries2")
    };
    for (const QString &id : caseRequired) m_ribbon->setCommandEnabled(id, hasCase);

    // Buttons that must not start a second job or invalidate the running case.
    const QStringList noWhileRunning = {
        QStringLiteral("newCase"), QStringLiteral("openCase"), QStringLiteral("sampleCase"),
        QStringLiteral("refresh"),
        QStringLiteral("closeCase"), QStringLiteral("runBlockMesh"), QStringLiteral("runCheckMesh"),
        QStringLiteral("runRenumber"), QStringLiteral("runDecompose"), QStringLiteral("runReconstruct"),
        QStringLiteral("runDecomposeRun"), QStringLiteral("runReconstructRun"), QStringLiteral("cleanTimeDirs"),
        QStringLiteral("runSolver"), QStringLiteral("runWorkflow"), QStringLiteral("runFoamToVTK"),
        QStringLiteral("runPostProcess"), QStringLiteral("syncBoundaries2")
    };
    for (const QString &id : noWhileRunning) {
        if (busy) m_ribbon->setCommandEnabled(id, false);
    }

    // File-dependent commands.
    const bool hasBlock = hasCase && m_case.hasBlockMeshDict;
    const bool hasSnappy = hasCase && m_case.hasSnappyDict;
    const bool hasPoly = hasCase && m_case.hasPolyMesh;
    m_ribbon->setCommandEnabled(QStringLiteral("runBlockMesh"), hasBlock && !busy);
    m_ribbon->setCommandEnabled(QStringLiteral("runSnappy"), hasSnappy && !busy);
    m_ribbon->setCommandEnabled(QStringLiteral("runCheckMesh"), hasPoly && !busy);
    m_ribbon->setCommandEnabled(QStringLiteral("runRenumber"), hasPoly && !busy);
    m_ribbon->setCommandEnabled(QStringLiteral("runDecompose"), hasPoly && !busy);
    m_ribbon->setCommandEnabled(QStringLiteral("runDecomposeRun"), hasPoly && !busy);
    m_ribbon->setCommandEnabled(QStringLiteral("runReconstruct"), hasPoly && !busy);
    m_ribbon->setCommandEnabled(QStringLiteral("runReconstructRun"), hasPoly && !busy);
    m_ribbon->setCommandEnabled(QStringLiteral("runFoamToVTK"), hasPoly && !busy);
    m_ribbon->setCommandEnabled(QStringLiteral("runPostProcess"), hasPoly && !busy);
    m_ribbon->setCommandEnabled(QStringLiteral("runSolver"), hasCase && !busy);
    m_ribbon->setCommandEnabled(QStringLiteral("runWorkflow"), hasCase && !busy);
    m_ribbon->setCommandEnabled(QStringLiteral("stopRun"), busy);
    m_ribbon->setCommandEnabled(QStringLiteral("cleanTimeDirs"), hasCase && !busy);
    m_ribbon->setCommandEnabled(QStringLiteral("syncBoundaries2"), hasCase && !busy);
}

void WorkbenchWindow::showLeftPanel(bool show)
{
    if (!m_treeDock) return;
    if (m_treeDock->isVisible() == show) return;
    m_treeDock->setVisible(show);
    if (show)
        applyWorkspaceDockWidth(preferredWorkspaceDockWidth());
}

void WorkbenchWindow::showConsolePanel(bool show)
{
    if (!m_console || !m_consoleDock) return;
    if (m_consoleBtn) {
        QSignalBlocker blocker(m_consoleBtn);
        m_consoleBtn->setChecked(show);
    }
    if (show) {
        m_consoleDock->show();
        m_consoleDock->raise();
        if (m_consoleDock->isFloating()) {
            m_consoleDock->activateWindow();
        } else {
            const Qt::DockWidgetArea area = dockWidgetArea(m_consoleDock);
            if (area == Qt::LeftDockWidgetArea || area == Qt::RightDockWidgetArea)
                resizeDocks({ m_consoleDock }, { 420 }, Qt::Horizontal);
            else
                resizeDocks({ m_consoleDock }, { qBound(180, int(height() * 0.24), 320) },
                            Qt::Vertical);
        }
        QTimer::singleShot(0, this, [this]() { if (m_console) m_console->focusCommandInput(); });
    } else {
        m_consoleDock->hide();
    }
}

void WorkbenchWindow::resetLayout()
{
    // "Reset layout" returns to the v3.8 defaults: Workspace shown at 380 px,
    // console docked at the bottom and hidden, ribbon collapsed, simulation
    // tree in front and the active scene fitted.
    m_savedOuterSizes.clear();
    showLeftPanel(true);
    showConsolePanel(false);
    if (m_consoleDock) {
        m_consoleDock->setFloating(false);
        addDockWidget(Qt::BottomDockWidgetArea, m_consoleDock);
        m_consoleDock->hide();
    }
    if (m_ribbon) m_ribbon->setCollapsed(true);
    if (m_tree) m_tree->setMode(WbSimulationTree::Simulation);
    QTimer::singleShot(0, this, [this]() {
        applyDefaultSplitterSizes();
        if (WbMeshScene *scene = currentScene()) {
            if (scene->hasMesh()) scene->fitView();
        }
    });
}

void WorkbenchWindow::addRecentCase(const QString &path)
{
    const QString abs = QDir(path).absolutePath();
    m_recentCases.removeAll(abs);
    m_recentCases.prepend(abs);
    while (m_recentCases.size() > 10) m_recentCases.removeLast();
    QSettings().setValue(QStringLiteral("workbench/recentCases"), m_recentCases);
}

// ─────────────────────────────────────────────────────────────────────────
// Case lifecycle
// ─────────────────────────────────────────────────────────────────────────

void WorkbenchWindow::openCase(const QString &path, bool addRecent)
{
    if (path.trimmed().isEmpty()) return;
    if (m_running) {
        QMessageBox::information(this, QStringLiteral("Command running"),
                                 QStringLiteral("Stop the running command before opening another case."));
        return;
    }
    const QString clean = QDir(path).absolutePath();
    WbCase::CaseInfo info;
    QString error;
    if (!WbCase::scanCase(clean, info, &error) || !info.valid) {
        const QString msg = error.isEmpty() ? QStringLiteral("Not an OpenFOAM case directory.") : error;
        m_console->appendLog(WbLogLevel::Error, QStringLiteral("Cannot open case: ") + msg + QStringLiteral(" — ") + native(clean), true);
        if (isVisible()) {
            QMessageBox::warning(this, QStringLiteral("Cannot open case"),
                                 QStringLiteral("%1\n\n%2\n\nExpected at least system/, constant/ and a 0/ field directory.")
                                     .arg(msg, native(clean)));
        }
        return;
    }
    if (m_hasCase) {
        if (!closeCaseInternal()) return;
    }

    m_case = info;
    m_hasCase = true;
    m_selectedNode = QStringLiteral("case");
    // Bring the most recently active scene to the front — never a hard-coded
    // tab index (editors may sit in front of or beside the scene tabs).
    WbMeshScene *activeScene = m_scene ? m_scene : m_scenes.value(0);
    if (activeScene) {
        if (m_tabs->currentWidget() != activeScene)
            m_tabs->setCurrentWidget(activeScene);
        m_scene = activeScene;
    }
    m_tree->setCase(m_case);
    m_tree->selectNode(QStringLiteral("case"), false);
    // The single global case drives every open scene (each scene keeps its own
    // camera, field selection and visibility state).
    for (WbMeshScene *scene : std::as_const(m_scenes))
        scene->setCase(m_case.casePath);
    m_tree->setMode(WbSimulationTree::Simulation);
    m_runPanel->setCase(m_case);
    m_console->setCommandContext(m_case.name);
    m_console->setCaseDirectory(m_case.casePath);
    m_console->resetProgress();
    m_console->setSessionState(QStringLiteral("Ready"), WbLogLevel::Success);
    showLeftPanel(true);
    updateCaseHeader();
    updateInspector(m_selectedNode);
    updateStatusBar();
    updateCommandStates();
    updateRuntimeUi();
    m_ribbon->setCurrentPage(QStringLiteral("mesh"));
    if (addRecent) addRecentCase(m_case.casePath);
    QSettings().setValue(QStringLiteral("workbench/lastCase"), m_case.casePath);

    m_console->appendSeparator(QStringLiteral("Case opened"));
    QString summary = QStringLiteral("Opened %1  ·  %2")
        .arg(m_case.name, native(m_case.casePath));
    m_console->appendLog(WbLogLevel::Info, summary, true);
    QStringList facts;
    if (!m_case.application.isEmpty()) facts << QStringLiteral("application %1").arg(m_case.application);
    if (m_case.hasPolyMesh) facts << QStringLiteral("%1 cells · %2 faces · %3 patches").arg(m_case.cells).arg(m_case.faces).arg(m_case.patches.size());
    else facts << QStringLiteral("mesh not generated yet");
    if (!m_case.timeDirs.isEmpty()) facts << QStringLiteral("latest time %1").arg(m_case.latestTime);
    m_console->appendLog(WbLogLevel::Dim, facts.join(QStringLiteral("  ·  ")), false);
    if (!m_case.hasPolyMesh) {
        m_console->appendLog(WbLogLevel::Dim,
            QStringLiteral("Open the Mesh ribbon and run Generate Mesh (blockMesh) to build constant/polyMesh."), false);
    }
    if (!m_runtime->isConfigured()) {
        m_console->appendLog(WbLogLevel::Warning,
            QStringLiteral("OpenFOAM runtime is not connected yet — open Runtime in the left panel before running commands."), false);
    }
}

void WorkbenchWindow::openCaseDialog()
{
    if (m_running) return;
    QSettings settings;
    QString startDir = settings.value(QStringLiteral("workbench/lastCaseParent")).toString();
    if (m_hasCase) startDir = QFileInfo(m_case.casePath).absolutePath();
    if (startDir.isEmpty() || !QDir(startDir).exists()) startDir = QDir::homePath();
    QString dir = QFileDialog::getExistingDirectory(this, QStringLiteral("Open OpenFOAM Case"), startDir,
                                                    QFileDialog::ShowDirsOnly | QFileDialog::DontResolveSymlinks);
    if (dir.isEmpty()) return;
    if (!WbCase::isCaseDir(dir)) {
        // Tutorials are often nested one level below the folder the user picks.
        QStringList candidates;
        const QFileInfoList subs = QDir(dir).entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
        for (const QFileInfo &fi : subs) {
            if (WbCase::isCaseDir(fi.absoluteFilePath())) candidates.append(fi.absoluteFilePath());
        }
        if (candidates.isEmpty()) {
            QMessageBox::warning(this, QStringLiteral("Not an OpenFOAM case"),
                QStringLiteral("No case was found in:\n%1\n\nA case needs system/controlDict, constant/ and a 0/ time directory.").arg(native(dir)));
            return;
        }
        if (candidates.size() == 1) {
            dir = candidates.first();
        } else {
            QStringList names;
            for (const QString &c : candidates) names << QFileInfo(c).fileName();
            bool ok = false;
            const QString pick = QInputDialog::getItem(this, QStringLiteral("Choose a case"),
                QStringLiteral("This folder contains several OpenFOAM cases:"), names, 0, false, &ok);
            if (!ok) return;
            dir = candidates.at(names.indexOf(pick));
        }
    }
    settings.setValue(QStringLiteral("workbench/lastCaseParent"), QFileInfo(dir).absolutePath());
    openCase(dir);
}

bool WorkbenchWindow::closeCaseInternal()
{
    if (!m_hasCase) return true;
    if (m_running) {
        QMessageBox::information(this, QStringLiteral("Command running"),
                                 QStringLiteral("Stop the running command before closing or switching cases."));
        return false;
    }
    // Only code editors are prompted and closed here.  Scene tabs stay alive;
    // they simply return to their welcome state once the case is cleared.
    for (int i = m_tabs->count() - 1; i >= 0; --i) {
        if (qobject_cast<CodeEditor*>(m_tabs->widget(i))) {
            if (!closeEditorTab(i, true)) return false;
        }
    }
    m_case = WbCase::CaseInfo();
    m_hasCase = false;
    m_selectedNode = QStringLiteral("case");
    m_tree->clearCase();
    for (WbMeshScene *scene : std::as_const(m_scenes))
        scene->clearCase();
    m_runPanel->clearCase();
    m_inspector->setEmpty(QStringLiteral("No case open"),
                          QStringLiteral("Open an OpenFOAM case to inspect its setup and results."));
    m_console->setCommandContext(QString());
    m_console->setCaseDirectory(QString());
    m_console->resetProgress();
    m_console->setSessionState(QStringLiteral("Idle"), WbLogLevel::Dim);
    m_tree->setMode(WbSimulationTree::Simulation);
    if (!m_scenes.isEmpty()) {
        if (m_tabs->currentWidget() != m_scenes.first())
            m_tabs->setCurrentWidget(m_scenes.first());
        m_scene = m_scenes.first();
    }
    updateCaseHeader();
    updateStatusBar();
    updateCommandStates();
    updateRuntimeUi();
    return true;
}

void WorkbenchWindow::refreshCase(bool reloadScene, bool resetRunPanel, bool syncRunSettings,
                                  bool quietScenes)
{
    if (!m_hasCase || m_running) return;
    WbCase::CaseInfo info;
    QString error;
    if (!WbCase::scanCase(m_case.casePath, info, &error)) {
        m_console->appendLog(WbLogLevel::Error, QStringLiteral("Refresh failed: ") + error, true);
        return;
    }
    m_case = info;
    m_tree->setCase(m_case);
    m_selectedNode = m_tree->selectedNode();
    if (m_selectedNode.isEmpty()) m_selectedNode = QStringLiteral("case");
    if (reloadScene) {
        if (quietScenes) {
            // Solver / post-processing runs that cannot rebuild the mesh: keep
            // each scene's camera, locks, representation, Slice/Clip and hidden
            // patches, and only reload fields/time directories (plus the
            // selected field's values) in place.
            for (WbMeshScene *scene : std::as_const(m_scenes))
                scene->refreshCaseData();
        } else {
            // Full reload.  WbMeshScene::setCase keeps each scene's selected
            // field name across the reload; the view state is re-initialised.
            for (WbMeshScene *scene : std::as_const(m_scenes))
                scene->setCase(m_case.casePath);
        }
    }
    // Keep Run Setup edits/workflow steps across refreshes; only disk-derived
    // state is updated (setCase() is reserved for opening/clearing a case).
    if (resetRunPanel) m_runPanel->refreshCaseInfo(m_case, syncRunSettings);
    updateCaseHeader();
    updateInspector(m_selectedNode);
    updateStatusBar();
    updateCommandStates();
    updateRuntimeUi();
}

QString WorkbenchWindow::findSampleCase() const
{
    QStringList candidates;
    const QString appDir = QCoreApplication::applicationDirPath();
    candidates << QDir(appDir).filePath(QStringLiteral("examples/lidDrivenCavity"))
               << QDir(appDir).filePath(QStringLiteral("../examples/lidDrivenCavity"))
               << QDir(QDir::currentPath()).filePath(QStringLiteral("examples/lidDrivenCavity"))
               << QDir(QDir::currentPath()).filePath(QStringLiteral("OpenFOAMGUI/examples/lidDrivenCavity"));
#ifdef OFWB_SOURCE_DIR
    candidates << QDir(QStringLiteral(OFWB_SOURCE_DIR)).filePath(QStringLiteral("examples/lidDrivenCavity"));
#endif
    for (const QString &c : candidates) {
        if (WbCase::isCaseDir(c)) return QDir(c).absolutePath();
    }
    return QString();
}

void WorkbenchWindow::launchSampleCase()
{
    const QString sample = findSampleCase();
    if (sample.isEmpty()) {
        m_console->appendLog(WbLogLevel::Error,
            QStringLiteral("Sample case not found. Expected examples/lidDrivenCavity next to the application."), true);
        QMessageBox::warning(this, QStringLiteral("Sample case not found"),
            QStringLiteral("The lid-driven cavity example was not found.\n\n"
                           "Expected it at examples/lidDrivenCavity next to the OpenFOAMworkbench executable "
                           "(or in the project root)."));
        return;
    }
    openCase(sample);
}

// ─────────────────────────────────────────────────────────────────────────
// Mesh scenes — N scene tabs followed by M code-editor tabs
// ─────────────────────────────────────────────────────────────────────────
//
// Scenes are always inserted after the existing scenes and before every
// editor tab, so the scene tabs occupy indices 0 .. m_scenes.size() - 1.
// Nothing else may rely on "index 0 is the scene": always cast the tab widget
// with qobject_cast<WbMeshScene*> / qobject_cast<CodeEditor*>.
//
// m_scene is the most recently active scene.  currentScene() returns the scene
// tab in front, or m_scene when an editor tab is in front.

WbMeshScene *WorkbenchWindow::currentScene() const
{
    if (m_tabs) {
        if (auto *scene = qobject_cast<WbMeshScene*>(m_tabs->currentWidget()))
            return scene;
    }
    return m_scene; // most recently active scene; may be null before buildBody()
}

QString WorkbenchWindow::sceneName(const WbMeshScene *scene) const
{
    if (!scene) return QString();
    const QString stored = scene->property("wbSceneName").toString();
    return stored.isEmpty() ? QStringLiteral("Mesh Scene") : stored;
}

QString WorkbenchWindow::nextSceneName() const
{
    // First scene: "Mesh Scene".  Later scenes take the smallest free number
    // starting at 2: "Mesh Scene 2", "Mesh Scene 3", …
    if (m_scenes.isEmpty()) return QStringLiteral("Mesh Scene");
    QSet<QString> used;
    for (WbMeshScene *scene : m_scenes) used.insert(sceneName(scene));
    for (int n = 2; ; ++n) {
        const QString candidate = QStringLiteral("Mesh Scene %1").arg(n);
        if (!used.contains(candidate)) return candidate;
    }
}

QString WorkbenchWindow::sceneTabToolTip(const WbMeshScene *scene) const
{
    const QString context = m_hasCase ? m_case.name : QStringLiteral("no case open");
    return QStringLiteral("%1 — %2").arg(sceneName(scene), context);
}

void WorkbenchWindow::connectScene(WbMeshScene *scene)
{
    if (!scene) return;
    connect(scene, &WbMeshScene::newCaseRequested, this, [this]() { handleCommand(QStringLiteral("newCase")); });
    connect(scene, &WbMeshScene::openCaseRequested, this, [this]() { openCaseDialog(); });
    connect(scene, &WbMeshScene::sampleCaseRequested, this, [this]() { launchSampleCase(); });
    connect(scene, &WbMeshScene::openFileRequested, this, [this](const QString &rel) { openFileByRelative(rel); });
    connect(scene, &WbMeshScene::runBlockMeshRequested, this, [this]() { handleCommand(QStringLiteral("runBlockMesh")); });
    connect(scene, &WbMeshScene::meshLoadFailed, this, [this, scene](const QString &, const QString &reason) {
        // All scenes reload together (open / refresh / run), so only the scene
        // in front reports a load failure — otherwise the same reason would be
        // repeated once per scene tab.
        if (m_console && scene == currentScene())
            m_console->appendLog(WbLogLevel::Warning, QStringLiteral("Mesh preview: ") + reason, true);
    });
    connect(scene, &WbMeshScene::meshLoaded, this, [this](const QString &, int, int, int) { updateStatusBar(); });
    connect(scene, &WbMeshScene::snapshotSaved, this, [this](const QString &path) {
        if (m_console)
            m_console->appendLog(WbLogLevel::Success,
                                 QStringLiteral("Scene snapshot saved: ") + native(path), true);
        if (statusBar())
            statusBar()->showMessage(QStringLiteral("Snapshot saved"), 2500);
    });
}

// Refresh the scene tabs after any add / remove / rename / switch: icon,
// tooltip (name + case) and the close button.  QTabWidget creates a built-in
// close button for every new tab; scene tabs drop it and only get an explicit
// close button while more than one scene exists, so the last scene can never
// be closed.  Editor tabs keep their built-in close button untouched.
void WorkbenchWindow::refreshSceneTabs()
{
    if (!m_tabs || !m_tabs->tabBar()) return;
    QTabBar *bar = m_tabs->tabBar();
    const bool canCloseScenes = m_scenes.size() > 1;
    for (WbMeshScene *scene : std::as_const(m_scenes)) {
        const int index = m_tabs->indexOf(scene);
        if (index < 0) continue;
        m_tabs->setTabIcon(index, WbTheme::icon(QStringLiteral("cube"), WbTheme::Accent, 15));
        m_tabs->setTabToolTip(index, sceneTabToolTip(scene));

        QWidget *existing = bar->tabButton(index, QTabBar::RightSide);
        const bool hasSceneClose = existing
            && existing->objectName() == QLatin1String("WbSceneCloseButton");
        if (canCloseScenes) {
            if (hasSceneClose) continue; // already has our close button
        } else {
            if (!existing) continue; // already button-less
        }

        if (existing) {
            // Drops QTabWidget's auto-created close button (or a stale custom
            // one) without touching editor tabs.
            bar->setTabButton(index, QTabBar::RightSide, nullptr);
            existing->deleteLater();
        }
        if (!canCloseScenes) continue;

        auto *btn = new QToolButton(bar);
        btn->setObjectName(QStringLiteral("WbSceneCloseButton"));
        btn->setIcon(WbTheme::icon(QStringLiteral("close"), QColor(0x5F, 0x6F, 0x84), 12));
        btn->setIconSize(QSize(12, 12));
        btn->setFixedSize(18, 18);
        btn->setCursor(Qt::ArrowCursor);
        btn->setFocusPolicy(Qt::NoFocus);
        btn->setToolTip(QStringLiteral("Close Scene"));
        btn->setAccessibleName(QStringLiteral("Close Mesh Scene"));
        connect(btn, &QToolButton::clicked, this, [this, scene]() {
            if (!m_tabs || !m_scenes.contains(scene)) return;
            const int current = m_tabs->indexOf(scene);
            if (current >= 0) closeSceneTab(current);
        });
        bar->setTabButton(index, QTabBar::RightSide, btn);
    }
}

WbMeshScene *WorkbenchWindow::addMeshScene(const QString &name)
{
    if (!m_tabs) return nullptr;
    QString title = name.trimmed();
    if (title.isEmpty()) title = nextSceneName();
    if (title.size() > 60) title = title.left(60).trimmed();

    auto *scene = new WbMeshScene(m_tabs);
    scene->setProperty("wbSceneName", title);
    connectScene(scene);
    m_scenes.append(scene);

    // Insert after the last scene tab, i.e. before every editor tab.
    const int insertAt = m_scenes.size() - 1;
    const int tabIndex = m_tabs->insertTab(insertAt, scene,
                                           WbTheme::icon(QStringLiteral("cube"), WbTheme::Accent, 15), title);
    m_scene = scene;
    m_tabs->setCurrentIndex(tabIndex);
    refreshSceneTabs();

    // A new scene always starts from the current case (default patch colours);
    // fields, camera and visibility are deliberately not copied from m_scene.
    if (m_hasCase) scene->setCase(m_case.casePath);

    updateStatusBar();
    updateCommandStates();
    if (m_console)
        m_console->appendLog(WbLogLevel::Dim, QStringLiteral("Added Mesh Scene — ") + title, false);
    return scene;
}

void WorkbenchWindow::closeSceneTab(int index)
{
    if (!m_tabs) return;
    auto *scene = qobject_cast<WbMeshScene*>(m_tabs->widget(index));
    if (!scene) return;
    if (m_scenes.size() <= 1) return; // the last scene is never closable
    const int pos = m_scenes.indexOf(scene);
    if (pos < 0) return;

    // Prefer the scene to the left; fall back to the one on the right.
    WbMeshScene *fallback = pos > 0 ? m_scenes.at(pos - 1)
                                    : (pos + 1 < m_scenes.size() ? m_scenes.at(pos + 1) : nullptr);
    const bool wasCurrent = (m_tabs->currentWidget() == scene);
    const QString closedName = sceneName(scene);
    m_scenes.removeAt(pos);
    if (m_scene == scene) m_scene = fallback;

    {
        // Suppress intermediate currentChanged signals while the tab list is
        // half updated; explicitly select the neighbour afterwards.
        const QSignalBlocker blocker(m_tabs);
        m_tabs->removeTab(index);
    }
    scene->deleteLater();

    if (wasCurrent && fallback) {
        const int fallbackIndex = m_tabs->indexOf(fallback);
        if (fallbackIndex >= 0) m_tabs->setCurrentWidget(fallback);
    }
    if (m_scene && !m_scenes.contains(m_scene))
        m_scene = fallback;

    refreshSceneTabs();
    updateStatusBar();
    updateCommandStates();
    if (m_console)
        m_console->appendLog(WbLogLevel::Dim, QStringLiteral("Closed Mesh Scene — ") + closedName, false);
}

void WorkbenchWindow::setSceneName(WbMeshScene *scene, const QString &name)
{
    if (!scene || name.isEmpty()) return;
    scene->setProperty("wbSceneName", name);
    if (m_tabs) {
        const int index = m_tabs->indexOf(scene);
        if (index >= 0) m_tabs->setTabText(index, name);
    }
    refreshSceneTabs();
}

void WorkbenchWindow::renameScene(WbMeshScene *scene)
{
    if (!scene) scene = currentScene();
    if (!scene || !m_tabs || m_tabs->indexOf(scene) < 0) return;
    const QString oldName = sceneName(scene);
    QString newName;
    for (;;) {
        bool ok = false;
        const QString input = QInputDialog::getText(this, QStringLiteral("Rename Mesh Scene"),
                                                    QStringLiteral("Mesh Scene name:"), QLineEdit::Normal,
                                                    oldName, &ok);
        if (!ok) return; // cancelled: leave the name untouched
        newName = input.trimmed();
        if (newName.size() > 60) newName = newName.left(60).trimmed();
        if (!newName.isEmpty()) break;
        QMessageBox::information(this, QStringLiteral("Rename Mesh Scene"),
                                 QStringLiteral("Enter a name for the mesh scene."));
    }
    if (newName == oldName) return;
    setSceneName(scene, newName);
    if (m_console)
        m_console->appendLog(WbLogLevel::Dim,
                             QStringLiteral("Renamed Mesh Scene — %1 → %2").arg(oldName, newName), false);
    updateStatusBar();
    updateCommandStates();
}

void WorkbenchWindow::showMeshScene()
{
    if (!m_tabs) return;
    WbMeshScene *scene = currentScene();
    if (!scene) scene = m_scenes.value(0);
    if (scene) m_tabs->setCurrentWidget(scene);
}

// ─────────────────────────────────────────────────────────────────────────
// Editor tabs
// ─────────────────────────────────────────────────────────────────────────

CodeEditor *WorkbenchWindow::currentEditor() const
{
    if (!m_tabs) return nullptr;
    return qobject_cast<CodeEditor*>(m_tabs->currentWidget());
}

CodeEditor *WorkbenchWindow::editorForFile(const QString &absPath) const
{
    const QString clean = QDir::cleanPath(QFileInfo(absPath).absoluteFilePath());
    for (int i = 0; i < m_tabs->count(); ++i) {
        auto *editor = qobject_cast<CodeEditor*>(m_tabs->widget(i));
        if (!editor) continue;
        if (QDir::cleanPath(QFileInfo(editor->fileName()).absoluteFilePath()).compare(clean, Qt::CaseInsensitive) == 0)
            return editor;
    }
    return nullptr;
}

bool WorkbenchWindow::openFileByRelative(const QString &relPath)
{
    if (!m_hasCase) {
        m_console->appendLog(WbLogLevel::Warning, QStringLiteral("Open a case first."), true);
        return false;
    }
    const QString abs = QDir(m_case.casePath).filePath(relPath);
    if (!QFileInfo::exists(abs)) {
        m_console->appendLog(WbLogLevel::Warning, QStringLiteral("File not found: ") + relPath, true);
        QMessageBox::information(this, QStringLiteral("File not found"),
            QStringLiteral("%1 is not present in this case.\n\nThe file may not be needed for this template.").arg(relPath));
        return false;
    }
    return openFileAbsolute(abs);
}

bool WorkbenchWindow::openFileAbsolute(const QString &path)
{
    const QFileInfo fi(path);
    if (!fi.exists() || !fi.isFile()) {
        m_console->appendLog(WbLogLevel::Warning, QStringLiteral("File not found: ") + native(path), true);
        return false;
    }
    if (CodeEditor *existing = editorForFile(fi.absoluteFilePath())) {
        m_tabs->setCurrentWidget(existing);
        return true;
    }
    const QString suffix = fi.suffix().toLower();
    static const QSet<QString> external = {
        QStringLiteral("png"), QStringLiteral("jpg"), QStringLiteral("jpeg"), QStringLiteral("gif"),
        QStringLiteral("bmp"), QStringLiteral("webp"), QStringLiteral("ico"), QStringLiteral("pdf"),
        QStringLiteral("doc"), QStringLiteral("docx"), QStringLiteral("xls"), QStringLiteral("xlsx"),
        QStringLiteral("ppt"), QStringLiteral("pptx"), QStringLiteral("zip"), QStringLiteral("gz"),
        QStringLiteral("tar"), QStringLiteral("vtk"), QStringLiteral("vtu"), QStringLiteral("stl"),
        QStringLiteral("exe"), QStringLiteral("dll"), QStringLiteral("so"), QStringLiteral("a"),
        QStringLiteral("o"), QStringLiteral("bin")
    };
    if (external.contains(suffix)) {
        QDesktopServices::openUrl(QUrl::fromLocalFile(fi.absoluteFilePath()));
        statusBar()->showMessage(QStringLiteral("Opened externally: ") + fi.fileName(), 3000);
        return true;
    }
    if (fi.size() > 12LL * 1024 * 1024) {
        QMessageBox::warning(this, QStringLiteral("File too large"),
            QStringLiteral("%1 is larger than 12 MB. Open it in an external editor instead.").arg(fi.fileName()));
        return false;
    }
    QFile file(fi.absoluteFilePath());
    if (!file.open(QIODevice::ReadOnly)) {
        QMessageBox::warning(this, QStringLiteral("Cannot open file"),
            QStringLiteral("Failed to open:\n%1\n\n%2").arg(native(fi.absoluteFilePath()), file.errorString()));
        return false;
    }
    const QByteArray bytes = file.readAll();
    file.close();
    if (bytes.contains('\0')) {
        QDesktopServices::openUrl(QUrl::fromLocalFile(fi.absoluteFilePath()));
        statusBar()->showMessage(QStringLiteral("Binary file opened externally: ") + fi.fileName(), 3000);
        return true;
    }
    const QString content = QString::fromUtf8(bytes);
    auto *editor = new CodeEditor(m_tabs);
    editor->setObjectName(QStringLiteral("WbCodeEditor"));
    editor->setFont(WbTheme::monoFont(13));
    editor->setPlainText(content);
    editor->setFileName(fi.absoluteFilePath());
    editor->document()->setModified(false);
    const FileLanguage lang = LanguageDetector::detect(fi.absoluteFilePath(), content.left(8192));
    editor->setLanguage(lang);
    const QString iconName = WbTheme::iconNameForFile(fi.fileName());
    const int index = m_tabs->addTab(editor, WbTheme::icon(iconName, QColor(0x4D, 0x6A, 0x8C), 15), fi.fileName());
    m_tabs->setTabToolTip(index, native(fi.absoluteFilePath()));
    m_tabs->setCurrentIndex(index);
    editor->moveCursor(QTextCursor::Start);
    editor->setFocus();

    connect(editor->document(), &QTextDocument::modificationChanged, this, [this, editor](bool) {
        updateEditorTabTitle(editor);
    });
    connect(editor, &QPlainTextEdit::cursorPositionChanged, this, [this, editor]() {
        if (editor == currentEditor()) updateStatusForEditor(editor);
    });
    updateStatusForEditor(editor);
    statusBar()->showMessage(QStringLiteral("Opened ") + fi.fileName(), 2500);
    return true;
}

CodeEditor *WorkbenchWindow::openEditorForFile(const QString &path)
{
    if (CodeEditor *existing = editorForFile(path)) return existing;
    if (!openFileAbsolute(path)) return nullptr;
    return editorForFile(path);
}

bool WorkbenchWindow::saveEditor(CodeEditor *editor)
{
    if (!editor) return false;
    const QString path = editor->fileName();
    if (path.isEmpty()) return false;
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        QMessageBox::warning(this, QStringLiteral("Save failed"),
            QStringLiteral("Cannot write:\n%1\n\n%2").arg(native(path), file.errorString()));
        return false;
    }
    QTextStream out(&file);
    out.setEncoding(QStringConverter::Utf8);
    out << editor->toPlainText();
    out.flush();
    if (!file.commit()) {
        QMessageBox::warning(this, QStringLiteral("Save failed"),
            QStringLiteral("Cannot save:\n%1\n\n%2").arg(native(path), file.errorString()));
        return false;
    }
    editor->document()->setModified(false);
    updateEditorTabTitle(editor);
    m_console->appendLog(WbLogLevel::Dim,
        QStringLiteral("Saved ") + (m_hasCase ? relToCase(m_case.casePath, path) : QFileInfo(path).fileName()), true);
    statusBar()->showMessage(QStringLiteral("Saved ") + QFileInfo(path).fileName(), 2500);
    return true;
}

bool WorkbenchWindow::saveCurrentFile()
{
    if (CodeEditor *editor = currentEditor()) return saveEditor(editor);
    bool any = false;
    for (int i = 0; i < m_tabs->count(); ++i) {
        if (auto *editor = qobject_cast<CodeEditor*>(m_tabs->widget(i))) {
            if (editor->document()->isModified()) {
                if (!saveEditor(editor)) return false;
                any = true;
            }
        }
    }
    statusBar()->showMessage(any ? QStringLiteral("Saved all modified files") : QStringLiteral("No file is open to save"), 2500);
    return true;
}

void WorkbenchWindow::saveAllFiles()
{
    int saved = 0;
    for (int i = 0; i < m_tabs->count(); ++i) {
        auto *editor = qobject_cast<CodeEditor*>(m_tabs->widget(i));
        if (editor && editor->document()->isModified()) {
            if (!saveEditor(editor)) return;
            ++saved;
        }
    }
    statusBar()->showMessage(saved > 0 ? QStringLiteral("Saved %1 file(s)").arg(saved) : QStringLiteral("No modified files"), 2500);
}

bool WorkbenchWindow::promptSaveEditor(CodeEditor *editor)
{
    if (!editor || !editor->document()->isModified()) return true;
    QMessageBox box(this);
    box.setIcon(QMessageBox::Question);
    box.setWindowTitle(QStringLiteral("Unsaved changes"));
    box.setText(QStringLiteral("Save changes to \"%1\"?").arg(QFileInfo(editor->fileName()).fileName()));
    box.setInformativeText(QStringLiteral("Your edits will be lost if you close without saving."));
    box.setStandardButtons(QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel);
    box.setDefaultButton(QMessageBox::Save);
    const int ret = box.exec();
    if (ret == QMessageBox::Save) return saveEditor(editor);
    if (ret == QMessageBox::Discard) return true;
    return false;
}

bool WorkbenchWindow::closeEditorTab(int index, bool prompt)
{
    if (!m_tabs || index < 0 || index >= m_tabs->count()) return false;
    auto *editor = qobject_cast<CodeEditor*>(m_tabs->widget(index));
    if (!editor) return false; // never close a scene tab through the editor path
    if (prompt && !promptSaveEditor(editor)) return false;
    m_tabs->removeTab(index);
    editor->deleteLater();
    // Removing the current editor selects a neighbour; when that neighbour is
    // a scene tab, onTabChanged() has already refreshed the status bar.
    if (!currentEditor()) updateStatusBar();
    return true;
}

void WorkbenchWindow::closeAllEditors()
{
    // Only code editors: scene tabs are never closed by "Close all".
    for (int i = m_tabs->count() - 1; i >= 0; --i) {
        if (qobject_cast<CodeEditor*>(m_tabs->widget(i))) {
            if (!closeEditorTab(i, true)) return;
        }
    }
}

void WorkbenchWindow::updateEditorTabTitle(CodeEditor *editor)
{
    const int index = m_tabs->indexOf(editor);
    if (index < 0) return;
    QString name = QFileInfo(editor->fileName()).fileName();
    if (editor->document()->isModified()) name += QStringLiteral(" •");
    m_tabs->setTabText(index, name);
    m_tabs->setTabToolTip(index, native(editor->fileName()));
}

void WorkbenchWindow::updateStatusForEditor(CodeEditor *editor)
{
    if (!editor || !m_statusDetail) return;
    const QString path = editor->fileName();
    const QString rel = m_hasCase ? relToCase(m_case.casePath, path) : QFileInfo(path).fileName();
    const QTextCursor cursor = editor->textCursor();
    const int line = cursor.blockNumber() + 1;
    const int col = cursor.positionInBlock() + 1;
    m_statusDetail->setText(QStringLiteral("  %1   ·   Ln %2, Col %3   ·   %4")
        .arg(QDir::toNativeSeparators(rel)).arg(line).arg(col)
        .arg(LanguageDetector::languageName(editor->language())));
    m_statusDetail->setToolTip(native(path));
}

void WorkbenchWindow::onTabChanged(int index)
{
    if (index < 0 || !m_tabs) return;
    if (auto *scene = qobject_cast<WbMeshScene*>(m_tabs->widget(index))) {
        m_scene = scene; // remember the most recently active scene
        refreshSceneTabs();
        updateStatusBar();
        updateCommandStates();
        return;
    }
    if (auto *editor = qobject_cast<CodeEditor*>(m_tabs->widget(index))) {
        updateStatusForEditor(editor);
    }
}

void WorkbenchWindow::showEditorContextMenu(const QPoint &pos)
{
    const int index = m_tabs->tabBar()->tabAt(pos);
    if (index < 0) return;
    QWidget *page = m_tabs->widget(index);
    const QColor menuIcon(0x3C, 0x5A, 0x7E);
    QMenu menu(this);
    if (auto *scene = qobject_cast<WbMeshScene*>(page)) {
        // Scene menu: every action targets the scene under the cursor (not
        // necessarily m_scene, which is the most recently *active* scene).
        QAction *rename = menu.addAction(WbTheme::icon(QStringLiteral("file-text"), menuIcon, 16), QStringLiteral("Rename Scene…"));
        connect(rename, &QAction::triggered, this, [this, scene]() { renameScene(scene); });
        QAction *newScene = menu.addAction(WbTheme::icon(QStringLiteral("plus"), menuIcon, 16), QStringLiteral("New Mesh Scene"));
        connect(newScene, &QAction::triggered, this, [this]() { addMeshScene(); });
        menu.addSeparator();
        QAction *fit = menu.addAction(WbTheme::icon(QStringLiteral("fit"), menuIcon, 16), QStringLiteral("Fit view"));
        connect(fit, &QAction::triggered, this, [scene]() { scene->fitView(); });
        QAction *snap = menu.addAction(WbTheme::icon(QStringLiteral("camera"), menuIcon, 16), QStringLiteral("Save scene snapshot…"));
        connect(snap, &QAction::triggered, this, [scene]() { scene->saveSnapshot(); });
        if (m_scenes.size() > 1) {
            menu.addSeparator();
            QAction *close = menu.addAction(WbTheme::icon(QStringLiteral("close"), menuIcon, 16), QStringLiteral("Close Scene"));
            connect(close, &QAction::triggered, this, [this, scene]() {
                if (!m_tabs || !m_scenes.contains(scene)) return;
                const int idx = m_tabs->indexOf(scene);
                if (idx >= 0) closeSceneTab(idx);
            });
        }
    } else if (auto *editor = qobject_cast<CodeEditor*>(page)) {
        QAction *close = menu.addAction(WbTheme::icon(QStringLiteral("close"), menuIcon, 16), QStringLiteral("Close"));
        connect(close, &QAction::triggered, this, [this, editor]() {
            if (!m_tabs || !editor) return;
            const int idx = m_tabs->indexOf(editor);
            if (idx >= 0) closeEditorTab(idx, true);
        });
        QAction *closeOthers = menu.addAction(QStringLiteral("Close others"));
        connect(closeOthers, &QAction::triggered, this, [this, editor]() {
            if (!editor) return;
            // Only editors: scene tabs stay open.
            for (int i = m_tabs->count() - 1; i >= 0; --i) {
                auto *other = qobject_cast<CodeEditor*>(m_tabs->widget(i));
                if (other && other != editor) {
                    if (!closeEditorTab(i, true)) return;
                }
            }
        });
        QAction *closeAll = menu.addAction(QStringLiteral("Close all"));
        connect(closeAll, &QAction::triggered, this, [this]() { closeAllEditors(); });
        menu.addSeparator();
        QAction *copyPath = menu.addAction(WbTheme::icon(QStringLiteral("code"), menuIcon, 16), QStringLiteral("Copy path"));
        connect(copyPath, &QAction::triggered, this, [editor]() {
            QApplication::clipboard()->setText(native(editor->fileName()));
        });
        QAction *reveal = menu.addAction(WbTheme::icon(QStringLiteral("folder-open"), menuIcon, 16), QStringLiteral("Show in Explorer"));
        connect(reveal, &QAction::triggered, this, [editor]() {
            QDesktopServices::openUrl(QUrl::fromLocalFile(QFileInfo(editor->fileName()).absolutePath()));
        });
    }
    menu.exec(m_tabs->tabBar()->mapToGlobal(pos));
}

// ─────────────────────────────────────────────────────────────────────────
// Closing
// ─────────────────────────────────────────────────────────────────────────

void WorkbenchWindow::closeEvent(QCloseEvent *event)
{
    if (m_running && !m_closeAccepted) {
        const auto ret = QMessageBox::question(this, QStringLiteral("Command running"),
            QStringLiteral("A command is still running. Stop it and exit OpenFOAM Workbench?"),
            QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
        if (ret != QMessageBox::Yes) {
            event->ignore();
            return;
        }
        m_stopRequested = true;
        m_runtime->stop();
    }
    // Only code editors can hold unsaved changes; scene tabs are ignored.
    for (int i = m_tabs->count() - 1; i >= 0; --i) {
        auto *editor = qobject_cast<CodeEditor*>(m_tabs->widget(i));
        if (editor && editor->document()->isModified()) {
            if (!promptSaveEditor(editor)) {
                event->ignore();
                return;
            }
            m_tabs->removeTab(i);
            editor->deleteLater();
        }
    }
    saveSettingsState();
    m_closeAccepted = true;
    event->accept();
}
