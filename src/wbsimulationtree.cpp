#include "wbsimulationtree.h"
#include "wbtheme.h"

#include <QApplication>
#include <QButtonGroup>
#include <QClipboard>
#include <QDesktopServices>
#include <QDir>
#include <QDirIterator>
#include <QFileInfo>
#include <QHash>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QProcess>
#include <QPointer>
#include <QPushButton>
#include <QRegularExpression>
#include <QScrollBar>
#include <QSignalBlocker>
#include <QStackedWidget>
#include <QTimer>
#include <QTreeWidget>
#include <QUrl>
#include <QVBoxLayout>

#include <functional>

namespace
{
constexpr int NodeRole = Qt::UserRole;
constexpr int PathRole = Qt::UserRole + 1;
constexpr int DepthRole = Qt::UserRole + 2;   // directory depth (top-level dirs = 0)
constexpr int LoadedRole = Qt::UserRole + 3;  // directory children have been created

// Safety limits for the lazy file tree.  They are deliberately far above
// real OpenFOAM cases (the v2606 interFoam damBreak tutorial has ~1,800
// entries under postProcessing alone); the old 1,500-entry / depth-6 cutoff
// silently dropped system/, root logs and part of postProcessing.
constexpr int kMaxFileDepth = 32;
constexpr int kMaxFileEntries = 100000;
// Poll quickly for small cases, relax for big trees so walking thousands of
// entries every 500 ms does not steal UI time while a solver is writing.
constexpr int kFilePollFastMs = 500;
constexpr int kFilePollSlowMs = 1500;
constexpr int kLargeFileTreeEntries = 700;

QColor fileIconColor(const QString &icon)
{
    if (icon == QLatin1String("folder-open")) return QColor(0x4C, 0x8D, 0xD6);
    if (icon == QLatin1String("folder"))      return QColor(0x7A, 0x97, 0xB8);
    if (icon == QLatin1String("file-field"))  return QColor(0x2B, 0x8C, 0xFF);
    if (icon == QLatin1String("file-dict"))   return QColor(0x66, 0x7C, 0x9D);
    if (icon == QLatin1String("file-mesh"))   return QColor(0x89, 0x6F, 0xD6);
    if (icon == QLatin1String("file-script")) return QColor(0x2E, 0x99, 0x76);
    if (icon == QLatin1String("file-foam"))   return QColor(0xD8, 0x8A, 0x24);
    if (icon == QLatin1String("file-code"))   return QColor(0x3D, 0x86, 0xC4);
    return QColor(0x7B, 0x8E, 0xA8);
}

QString shortFieldClass(const QString &cls)
{
    if (cls.contains(QStringLiteral("Vector"))) return QStringLiteral("vector");
    if (cls.contains(QStringLiteral("Scalar"))) return QStringLiteral("scalar");
    if (cls.contains(QStringLiteral("Tensor"))) return QStringLiteral("tensor");
    if (cls.contains(QStringLiteral("Symm"))) return QStringLiteral("symm");
    return cls;
}

QColor patchColor(const WbCase::PatchInfo &p)
{
    const QString n = p.name.toLower();
    const QString t = p.type.toLower();
    if (n.contains(QStringLiteral("moving")) || n.contains(QStringLiteral("lid"))) return WbTheme::Orange;
    if (t.contains(QStringLiteral("inlet"))) return QColor(0x25, 0x8F, 0xD8);
    if (t.contains(QStringLiteral("outlet"))) return QColor(0xE5, 0x7B, 0x45);
    if (t == QStringLiteral("symmetry") || t == QStringLiteral("symmetryplane")) return WbTheme::Purple;
    if (t == QStringLiteral("empty")) return QColor(0x7D, 0x8E, 0xA6);
    if (t == QStringLiteral("wall")) return QColor(0x4C, 0x7B, 0xA8);
    return WbTheme::Cyan;
}
}

WbSimulationTree::WbSimulationTree(QWidget *parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("WbSidePanel"));
    setMinimumWidth(340);
    setMaximumWidth(560);

    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    // Header: eyebrow + tiny actions
    auto *top = new QHBoxLayout();
    top->setContentsMargins(14, 10, 8, 3);
    m_eyebrow = new QLabel(QStringLiteral("WORKSPACE"), this);
    m_eyebrow->setObjectName(QStringLiteral("WbPanelEyebrow"));
    top->addWidget(m_eyebrow);
    top->addStretch(1);

    m_newBtn = new QPushButton(this);
    m_newBtn->setObjectName(QStringLiteral("WbSmallIconButton"));
    m_newBtn->setIcon(WbTheme::icon(QStringLiteral("new-case"), QColor(0x4B, 0x64, 0x82), 16));
    m_newBtn->setIconSize(QSize(16, 16));
    m_newBtn->setFixedSize(26, 26);
    m_newBtn->setCursor(Qt::PointingHandCursor);
    m_newBtn->setToolTip(QStringLiteral("New case from a template (Ctrl+N)"));
    top->addWidget(m_newBtn);

    m_refreshBtn = new QPushButton(this);
    m_refreshBtn->setObjectName(QStringLiteral("WbSmallIconButton"));
    m_refreshBtn->setIcon(WbTheme::icon(QStringLiteral("refresh"), QColor(0x4B, 0x64, 0x82), 15));
    m_refreshBtn->setIconSize(QSize(15, 15));
    m_refreshBtn->setFixedSize(26, 26);
    m_refreshBtn->setCursor(Qt::PointingHandCursor);
    m_refreshBtn->setToolTip(QStringLiteral("Refresh case (F5)"));
    top->addWidget(m_refreshBtn);
    root->addLayout(top);

    // Mode switch
    auto *modeRow = new QHBoxLayout();
    modeRow->setContentsMargins(12, 0, 12, 6);
    modeRow->setSpacing(2);
    m_simButton = new QPushButton(QStringLiteral("Simulation"), this);
    m_simButton->setObjectName(QStringLiteral("WbModeTab"));
    m_simButton->setCheckable(true);
    m_simButton->setChecked(true);
    m_simButton->setCursor(Qt::PointingHandCursor);
    m_simButton->setToolTip(QStringLiteral("Simulation tree"));
    m_filesButton = new QPushButton(QStringLiteral("Files"), this);
    m_filesButton->setObjectName(QStringLiteral("WbModeTab"));
    m_filesButton->setCheckable(true);
    m_filesButton->setCursor(Qt::PointingHandCursor);
    m_filesButton->setToolTip(QStringLiteral("Case files"));
    m_runtimeButton = new QPushButton(QStringLiteral("Runtime"), this);
    m_runtimeButton->setObjectName(QStringLiteral("WbModeTab"));
    m_runtimeButton->setCheckable(true);
    m_runtimeButton->setCursor(Qt::PointingHandCursor);
    m_runtimeButton->setToolTip(QStringLiteral("WSL and OpenFOAM runtime settings"));
    m_runButton = new QPushButton(QStringLiteral("Setup"), this);
    m_runButton->setObjectName(QStringLiteral("WbModeTab"));
    m_runButton->setCheckable(true);
    m_runButton->setCursor(Qt::PointingHandCursor);
    m_runButton->setToolTip(QStringLiteral("Solver, time controls and workflow (Run Setup)"));
    m_propsButton = new QPushButton(QStringLiteral("Properties"), this);
    m_propsButton->setObjectName(QStringLiteral("WbModeTab"));
    m_propsButton->setCheckable(true);
    m_propsButton->setCursor(Qt::PointingHandCursor);
    m_propsButton->setToolTip(QStringLiteral("Context properties for the selected simulation node"));
    m_modeGroup = new QButtonGroup(this);
    m_modeGroup->setExclusive(true);
    m_modeGroup->addButton(m_simButton);
    m_modeGroup->addButton(m_filesButton);
    m_modeGroup->addButton(m_runtimeButton);
    m_modeGroup->addButton(m_runButton);
    m_modeGroup->addButton(m_propsButton);
    modeRow->addWidget(m_simButton);
    modeRow->addWidget(m_filesButton);
    modeRow->addWidget(m_runtimeButton);
    modeRow->addWidget(m_runButton);
    modeRow->addWidget(m_propsButton);
    modeRow->addStretch(1);
    root->addLayout(modeRow);

    // Filter
    m_filterBar = new QWidget(this);
    auto *filterRow = new QHBoxLayout(m_filterBar);
    filterRow->setContentsMargins(12, 0, 12, 6);
    m_filterEdit = new QLineEdit(m_filterBar);
    m_filterEdit->setObjectName(QStringLiteral("WbFilterEdit"));
    m_filterEdit->setPlaceholderText(QStringLiteral("Filter simulation…"));
    m_filterEdit->setClearButtonEnabled(true);
    m_filterEdit->addAction(WbTheme::icon(QStringLiteral("search"), WbTheme::Faint, 14), QLineEdit::LeadingPosition);
    filterRow->addWidget(m_filterEdit);
    root->addWidget(m_filterBar);

    // Trees
    m_stack = new QStackedWidget(this);

    m_simTree = new QTreeWidget(this);
    m_simTree->setColumnCount(2);
    m_simTree->setHeaderHidden(true);
    m_simTree->setRootIsDecorated(true);
    m_simTree->setIndentation(14);
    m_simTree->setAnimated(true);
    m_simTree->setUniformRowHeights(true);
    m_simTree->setSelectionMode(QAbstractItemView::SingleSelection);
    m_simTree->setIconSize(QSize(16, 16));
    m_simTree->setFocusPolicy(Qt::StrongFocus);
    m_simTree->header()->setStretchLastSection(false);
    m_simTree->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    m_simTree->header()->setSectionResizeMode(1, QHeaderView::Fixed);
    m_simTree->setColumnWidth(1, 84);
    m_simTree->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_stack->addWidget(m_simTree);

    m_fileTree = new QTreeWidget(this);
    m_fileTree->setObjectName(QStringLiteral("WbFileTree"));
    m_fileTree->setColumnCount(1);
    m_fileTree->setHeaderHidden(true);
    m_fileTree->setRootIsDecorated(true);
    m_fileTree->setIndentation(16);
    m_fileTree->setAnimated(false);
    m_fileTree->setUniformRowHeights(true);
    // onFileDoubleClicked() owns folder expand/collapse on double-click (and
    // Enter); disabling Qt's own double-click expansion avoids toggling twice.
    m_fileTree->setExpandsOnDoubleClick(false);
    m_fileTree->setSelectionMode(QAbstractItemView::SingleSelection);
    m_fileTree->setIconSize(QSize(15, 15));
    m_fileTree->setContextMenuPolicy(Qt::CustomContextMenu);
    m_fileTree->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    // Many files: scroll per pixel (smooth wheel/touchpad scrolling) with a
    // normal vertical scrollbar that appears whenever the tree overflows.
    m_fileTree->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    m_fileTree->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    m_fileTree->setAutoScroll(true);
    m_stack->addWidget(m_fileTree);
    root->addWidget(m_stack, 1);

    connect(m_newBtn, &QPushButton::clicked, this, &WbSimulationTree::newCaseRequested);
    connect(m_refreshBtn, &QPushButton::clicked, this, &WbSimulationTree::refreshRequested);
    connect(m_simButton, &QPushButton::clicked, this, [this]() { setMode(Simulation); });
    connect(m_filesButton, &QPushButton::clicked, this, [this]() { setMode(Files); });
    connect(m_runtimeButton, &QPushButton::clicked, this, [this]() { setMode(Runtime); });
    connect(m_runButton, &QPushButton::clicked, this, [this]() { setMode(RunSetup); });
    connect(m_propsButton, &QPushButton::clicked, this, [this]() { setMode(Properties); });
    connect(m_filterEdit, &QLineEdit::textChanged, this, &WbSimulationTree::onFilterChanged);
    connect(m_simTree, &QTreeWidget::currentItemChanged, this, &WbSimulationTree::onSimCurrentChanged);
    connect(m_simTree, &QTreeWidget::itemDoubleClicked, this, &WbSimulationTree::onSimDoubleClicked);
    // itemActivated fires on double-click (Windows) and on Enter, matching
    // VS Code's file explorer where Enter opens the selected file.
    connect(m_fileTree, &QTreeWidget::itemActivated, this, &WbSimulationTree::onFileDoubleClicked);
    connect(m_fileTree, &QTreeWidget::itemExpanded, this, [this](QTreeWidgetItem *item) {
        if (!item || item->data(0, NodeRole).toString() != QLatin1String("file-dir"))
            return;
        // Lazy loading: create the children the first time a folder is opened.
        // Children of a collapsed folder only appear as a placeholder, so the
        // tree opens instantly even for a case with thousands of files.
        ensureFileChildren(item, false);
        item->setIcon(0, WbTheme::icon(QStringLiteral("folder-open"), fileIconColor(QStringLiteral("folder-open")), 15));
    });
    connect(m_fileTree, &QTreeWidget::itemCollapsed, this, [](QTreeWidgetItem *item) {
        if (item && item->data(0, NodeRole).toString() == QLatin1String("file-dir"))
            item->setIcon(0, WbTheme::icon(QStringLiteral("folder"), fileIconColor(QStringLiteral("folder")), 15));
    });
    connect(m_fileTree, &QTreeWidget::customContextMenuRequested, this, &WbSimulationTree::onFileContextMenu);

    // Live Files tree: poll a cheap structural signature so new time
    // directories and field files written by a running solver appear within
    // half a second without disturbing expansion, selection or scrolling.
    m_filePollTimer = new QTimer(this);
    m_filePollTimer->setInterval(500);
    connect(m_filePollTimer, &QTimer::timeout, this, [this]() {
        // Only the Files page shows this tree.  While the user is on another
        // page (or the window is hidden/minimised) there is no reason to walk
        // the whole case every 0.5–1.5 s.  setMode(Files) catches up at once.
        if (m_mode != Files || !isVisible() || (window() && window()->isMinimized()) || !m_info.valid)
            return;
        refreshFilesIfChanged(false);
    });

    clearCase();
}

QTreeWidgetItem *WbSimulationTree::addNode(QTreeWidgetItem *parent, const QString &text,
                                           const QString &status, const QString &icon,
                                           const QColor &color, const QString &nodeId, bool bold)
{
    auto *item = new QTreeWidgetItem(parent);
    item->setText(0, text);
    item->setText(1, status);
    item->setIcon(0, WbTheme::icon(icon, color, 16));
    item->setData(0, NodeRole, nodeId);
    item->setTextAlignment(1, Qt::AlignRight | Qt::AlignVCenter);
    item->setForeground(1, QColor(0x8B, 0x98, 0xA9));
    QFont f1 = WbTheme::uiFont(11, QFont::Normal);
    item->setFont(1, f1);
    item->setFont(0, WbTheme::uiFont(12, bold ? QFont::DemiBold : QFont::Normal));
    item->setSizeHint(0, QSize(-1, 24));
    if (bold) item->setForeground(0, QColor(0x14, 0x26, 0x3E));
    return item;
}

void WbSimulationTree::setCase(const WbCase::CaseInfo &info)
{
    // A refresh of the same case (run finished, F5, a rescan after a command)
    // almost always leaves the directory structure unchanged.  In that case
    // keep the Files tree exactly as the user left it (expanded folders,
    // selection, scroll position) instead of tearing it down and rebuilding
    // every visible item.  The Simulation tree is cheap and always refreshed.
    const bool sameCase = m_info.valid && info.valid && m_fileTree
                          && m_fileTree->topLevelItemCount() > 0
                          && QDir::cleanPath(m_info.casePath) == QDir::cleanPath(info.casePath);
    m_info = info;
    if (!sameCase) {
        // A different (or freshly opened) case: an expansion snapshot saved
        // for the old case's filter no longer applies.
        m_fileExpansionBeforeFilter.clear();
        m_fileFilterActive = false;
        m_fileFilterLoaded = false;
    }
    rebuildSimulation();
    int entries = 0;
    const QString signature = fileTreeSignature(&entries);
    if (!sameCase || signature != m_fileSignature)
        rebuildFiles();
    if (!findNode(m_simTree->invisibleRootItem(), m_selectedNode))
        m_selectedNode = QStringLiteral("case");
    selectNode(m_selectedNode, false);
    applyFilter();
    m_fileSignature = signature;
    if (m_filePollTimer) {
        const bool large = entries > kLargeFileTreeEntries;
        m_filePollTimer->setInterval(large ? kFilePollSlowMs : kFilePollFastMs);
        m_filePollTimer->start();
    }
}

void WbSimulationTree::clearCase()
{
    m_info = WbCase::CaseInfo();
    m_selectedNode.clear();
    if (m_filePollTimer)
        m_filePollTimer->stop();
    m_fileSignature.clear();
    m_fileExpansionBeforeFilter.clear();
    m_fileFilterActive = false;
    m_fileFilterLoaded = false;
    showEmptyTree(m_simTree);
    showEmptyTree(m_fileTree);
}

void WbSimulationTree::setRuntimePage(QWidget *page)
{
    if (!page || m_runtimePage == page)
        return;
    m_runtimePage = page;
    m_stack->addWidget(page);
}

void WbSimulationTree::setRunSetupPage(QWidget *page)
{
    if (!page || m_runSetupPage == page)
        return;
    m_runSetupPage = page;
    m_stack->addWidget(page);
}

void WbSimulationTree::setPropertiesPage(QWidget *page)
{
    if (!page || m_propertiesPage == page)
        return;
    m_propertiesPage = page;
    m_stack->addWidget(page);
}

void WbSimulationTree::showEmptyTree(QTreeWidget *tree)
{
    if (!tree)
        return;
    tree->clear();
    auto *empty = new QTreeWidgetItem(tree);
    empty->setText(0, QStringLiteral("No case open"));
    empty->setForeground(0, WbTheme::Muted);
    empty->setFont(0, WbTheme::uiFont(12));
    empty->setFlags(Qt::NoItemFlags);
    auto *hint = new QTreeWidgetItem(tree);
    hint->setText(0, QStringLiteral("Open an OpenFOAM case to begin"));
    hint->setForeground(0, QColor(0x93, 0xA0, 0xB1));
    hint->setFont(0, WbTheme::uiFont(11));
    hint->setFlags(Qt::NoItemFlags);
}

void WbSimulationTree::rebuildSimulation()
{
    QSignalBlocker blocker(m_simTree);
    m_simTree->clear();
    if (!m_info.valid) {
        showEmptyTree(m_simTree);
        return;
    }

    auto *root = addNode(m_simTree->invisibleRootItem(), m_info.name, QStringLiteral("v2606"),
                         QStringLiteral("cube"), WbTheme::Accent, QStringLiteral("case"), true);
    root->setToolTip(0, QDir::toNativeSeparators(m_info.casePath));

    // Geometry
    auto *geometry = addNode(root, QStringLiteral("Geometry"), QStringLiteral("1 dict"),
                             QStringLiteral("cube"), QColor(0x2B, 0x7C, 0xB0), QStringLiteral("geometry"), true);
    addNode(geometry, QStringLiteral("blockMeshDict"), m_info.hasBlockMeshDict ? QStringLiteral("present") : QStringLiteral("missing"),
            QStringLiteral("file-code"), QColor(0x4D, 0x78, 0xA6), QStringLiteral("geometry:blockMeshDict"));

    // Mesh
    const QString meshStatus = m_info.hasPolyMesh
        ? (m_info.cells > 0 ? QStringLiteral("%1 cells").arg(m_info.cells) : QStringLiteral("generated"))
        : QStringLiteral("no mesh");
    addNode(root, QStringLiteral("Mesh"), meshStatus, QStringLiteral("mesh"),
            WbTheme::Accent, QStringLiteral("mesh"), true);

    // Physics
    auto *physics = addNode(root, QStringLiteral("Physics"), m_info.application.isEmpty() ? QStringLiteral("—") : m_info.application,
                            QStringLiteral("atom"), WbTheme::Purple, QStringLiteral("physics"), true);
    addNode(physics, QStringLiteral("Solver"), m_info.application.isEmpty() ? QStringLiteral("unset") : m_info.application,
            QStringLiteral("zap"), WbTheme::Purple, QStringLiteral("physics:solver"));
    addNode(physics, QStringLiteral("Turbulence"), m_info.turbulence.isEmpty() ? QStringLiteral("laminar") : m_info.turbulence,
            QStringLiteral("wind"), QColor(0x5D, 0x83, 0xB8), QStringLiteral("physics:turbulence"));
    addNode(physics, QStringLiteral("Transport"), m_info.transportModel.isEmpty() ? QStringLiteral("—") : m_info.transportModel,
            QStringLiteral("sliders"), QColor(0x4E, 0x74, 0xA4), QStringLiteral("physics:transport"));
    addNode(physics, QStringLiteral("Discretisation"), QStringLiteral("fvSchemes"),
            QStringLiteral("sliders"), QColor(0x69, 0x66, 0xB8), QStringLiteral("physics:schemes"));
    addNode(physics, QStringLiteral("Linear solvers"), QStringLiteral("fvSolution"),
            QStringLiteral("calculator"), QColor(0x69, 0x66, 0xB8), QStringLiteral("physics:solution"));

    // Regions / boundary patches
    auto *regions = addNode(root, QStringLiteral("Regions"), m_info.patches.isEmpty() ? QStringLiteral("—") : QStringLiteral("%1 patches").arg(m_info.patches.size()),
                            QStringLiteral("layers"), WbTheme::Orange, QStringLiteral("regions"), true);
    for (const WbCase::PatchInfo &p : m_info.patches) {
        addNode(regions, p.name, p.type, QStringLiteral("layers"), patchColor(p), QStringLiteral("patch:") + p.name);
    }

    // Fields
    auto *fields = addNode(root, QStringLiteral("Fields"), QString::number(m_info.fields.size()),
                           QStringLiteral("file-code"), WbTheme::Green, QStringLiteral("fields"), true);
    for (const WbCase::FieldInfo &f : m_info.fields) {
        addNode(fields, f.name, shortFieldClass(f.classType), QStringLiteral("file-code"),
                QColor(0x3A, 0x8C, 0x75), QStringLiteral("field:") + f.name);
    }

    // Run
    auto *run = addNode(root, QStringLiteral("Run"), m_info.endTime > 0 ? QStringLiteral("%1 s").arg(m_info.endTime) : QStringLiteral("—"),
                        QStringLiteral("play-circle"), WbTheme::Green, QStringLiteral("run"), true);
    addNode(run, QStringLiteral("controlDict"), m_info.application.isEmpty() ? QStringLiteral("—") : m_info.application,
            QStringLiteral("file-code"), QColor(0x3C, 0x8B, 0x72), QStringLiteral("run:control"));
    addNode(run, QStringLiteral("decomposeParDict"), QStringLiteral("%1 cores").arg(m_info.processors),
            QStringLiteral("decompose"), QColor(0x3C, 0x8B, 0x72), QStringLiteral("run:decompose"));

    // Results
    auto *results = addNode(root, QStringLiteral("Results"), QStringLiteral("t = %1").arg(m_info.latestTime.isEmpty() ? QStringLiteral("0") : m_info.latestTime),
                            QStringLiteral("monitor"), WbTheme::Cyan, QStringLiteral("results"), true);
    addNode(results, QStringLiteral("Latest time"), m_info.latestTime.isEmpty() ? QStringLiteral("0") : m_info.latestTime,
            QStringLiteral("clock"), QColor(0x2B, 0x88, 0xA8), QStringLiteral("results:latest"));
    addNode(results, QStringLiteral("Logs"), QString::number(m_info.logFiles.size()),
            QStringLiteral("file-text"), QColor(0x2B, 0x88, 0xA8), QStringLiteral("logs"));

    // Show every top-level workflow group at once. Detailed child lists that
    // would push Run/Results below the fold start collapsed and expand on click
    // or through the filter field.
    root->setExpanded(true);
    for (int i = 0; i < root->childCount(); ++i) {
        QTreeWidgetItem *group = root->child(i);
        const QString node = group->data(0, NodeRole).toString();
        group->setExpanded(node != QStringLiteral("regions") && node != QStringLiteral("fields"));
    }
}

void WbSimulationTree::rebuildFiles()
{
    // Remember which folders the user had open and which file was selected so
    // a live refresh (new time directory during a solver run) or an explicit
    // F5/rescan does not collapse the tree or jump the selection to the root.
    QHash<QString, bool> expansionState = fileExpansionState();
    QString selectedPath;
    int scrollPos = 0;
    if (m_fileTree && m_fileTree->topLevelItemCount() > 0) {
        scrollPos = m_fileTree->verticalScrollBar()->value();
        if (QTreeWidgetItem *current = m_fileTree->currentItem()) {
            const QString path = current->data(0, PathRole).toString();
            if (!path.isEmpty())
                selectedPath = path;
        }
    }

    m_fileTree->clear();
    m_fileFilterLoaded = false;
    if (!m_info.valid) {
        showEmptyTree(m_fileTree);
        return;
    }
    auto *root = new QTreeWidgetItem(m_fileTree);
    root->setText(0, m_info.name);
    root->setIcon(0, WbTheme::icon(QStringLiteral("folder-open"), QColor(0x3F, 0x84, 0xDE), 15));
    root->setFont(0, WbTheme::uiFont(12, QFont::DemiBold));
    root->setData(0, NodeRole, QStringLiteral("file-root"));
    root->setData(0, PathRole, m_info.casePath);
    root->setData(0, DepthRole, -1);
    root->setData(0, LoadedRole, true);
    root->setToolTip(0, QDir::toNativeSeparators(m_info.casePath));
    // Populate the top level and the automatically opened folders (0,
    // constant, system and their immediate subfolders).  Everything else
    // (time directories, postProcessing, ...) gets a placeholder and is
    // populated on first expansion -- the whole case remains reachable and
    // is never truncated by a small entry or depth cap.
    populateFileDir(root, m_info.casePath, 0, false);
    root->setExpanded(true);

    QTreeWidgetItem *selectedItem = nullptr;
    if (!expansionState.isEmpty() || !selectedPath.isEmpty()) {
        std::function<void(QTreeWidgetItem *)> restore = [&](QTreeWidgetItem *item) {
            if (!item)
                return;
            const QString path = item->data(0, PathRole).toString();
            const bool isDir = item->data(0, NodeRole).toString() == QLatin1String("file-dir");
            if (isDir && !path.isEmpty()) {
                const bool containsSelection = !selectedPath.isEmpty()
                    && (selectedPath == path || selectedPath.startsWith(path + QLatin1Char('/')));
                if (expansionState.contains(path)) {
                    const bool wasExpanded = expansionState.value(path);
                    if (wasExpanded || containsSelection)
                        ensureFileChildren(item, false);
                    item->setExpanded(wasExpanded);
                } else if (containsSelection) {
                    ensureFileChildren(item, false);
                }
            }
            if (!selectedPath.isEmpty() && path == selectedPath)
                selectedItem = item;
            for (int i = 0; i < item->childCount(); ++i)
                restore(item->child(i));
        };
        for (int i = 0; i < m_fileTree->topLevelItemCount(); ++i)
            restore(m_fileTree->topLevelItem(i));
    }
    if (selectedItem) {
        m_fileTree->setCurrentItem(selectedItem);
        m_fileTree->scrollToItem(selectedItem);
    } else {
        m_fileTree->setCurrentItem(root);
    }
    // Restoring the exact scroll offset has to wait until Qt has laid out the
    // newly populated rows (especially with lazily loaded subtrees).
    if (scrollPos > 0) {
        QPointer<QTreeWidget> tree = m_fileTree;
        QTimer::singleShot(0, m_fileTree, [tree, scrollPos]() {
            if (tree)
                tree->verticalScrollBar()->setValue(scrollPos);
        });
    }
}

bool WbSimulationTree::fileDirHasVisibleEntries(const QString &dirPath) const
{
    const QDir dir(dirPath);
    const QFileInfoList entries = dir.entryInfoList(QDir::Dirs | QDir::Files | QDir::NoDotAndDotDot,
                                                    QDir::Name | QDir::IgnoreCase);
    for (const QFileInfo &fi : entries) {
        if (fi.fileName().startsWith(QLatin1Char('.')))
            continue;
        if (fi.isDir() && fi.fileName() == QLatin1String("processor0"))
            continue;
        return true;
    }
    return false;
}

void WbSimulationTree::populateFileDir(QTreeWidgetItem *parent, const QString &dirPath, int childDepth,
                                       bool autoExpandDirs)
{
    if (!parent || childDepth > kMaxFileDepth)
        return;
    const QDir dir(dirPath);
    const QFileInfoList dirs = dir.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name | QDir::IgnoreCase);
    for (const QFileInfo &fi : dirs) {
        const QString name = fi.fileName();
        if (name.startsWith(QLatin1Char('.')) || name == QLatin1String("processor0"))
            continue;
        auto *item = new QTreeWidgetItem(parent);
        item->setText(0, name);
        const bool isLogs = name == QLatin1String("logs");
        // Auto-open the standard case folders and one level below them
        // (e.g. constant/polyMesh), matching the previous behaviour.  Time
        // directories, postProcessing and other big trees stay collapsed.
        const bool autoExpand = !isLogs
            && ((childDepth == 0
                 && (name == QLatin1String("0") || name == QLatin1String("constant")
                     || name == QLatin1String("system")))
                || (childDepth == 1 && autoExpandDirs));
        const QString icon = isLogs ? QStringLiteral("file-text")
                                    : (autoExpand ? QStringLiteral("folder-open") : QStringLiteral("folder"));
        item->setIcon(0, WbTheme::icon(icon, fileIconColor(icon), 15));
        item->setFont(0, WbTheme::uiFont(12));
        item->setData(0, NodeRole, QStringLiteral("file-dir"));
        item->setData(0, PathRole, fi.absoluteFilePath());
        item->setData(0, DepthRole, childDepth);
        item->setData(0, LoadedRole, false);
        item->setToolTip(0, QDir(dirPath).relativeFilePath(fi.absoluteFilePath()));
        if (autoExpand) {
            ensureFileChildren(item, childDepth == 0);
            item->setExpanded(true);
        } else if (fileDirHasVisibleEntries(fi.absoluteFilePath())) {
            // Placeholder child: shows the expand arrow and is replaced by
            // the real children on first expansion.
            new QTreeWidgetItem(item);
        }
    }
    const QFileInfoList files = dir.entryInfoList(QDir::Files | QDir::NoDotAndDotDot, QDir::Name | QDir::IgnoreCase);
    for (const QFileInfo &fi : files) {
        if (fi.fileName().startsWith(QLatin1Char('.')))
            continue;
        auto *item = new QTreeWidgetItem(parent);
        item->setText(0, fi.fileName());
        const QString icon = WbTheme::iconNameForFile(fi.fileName());
        item->setIcon(0, WbTheme::icon(icon, fileIconColor(icon), 15));
        item->setFont(0, WbTheme::uiFont(12));
        item->setData(0, NodeRole, QStringLiteral("file"));
        item->setData(0, PathRole, fi.absoluteFilePath());
        item->setData(0, DepthRole, childDepth);
        item->setToolTip(0, QDir(dirPath).relativeFilePath(fi.absoluteFilePath()));
    }
}

void WbSimulationTree::ensureFileChildren(QTreeWidgetItem *item, bool autoExpandDirs)
{
    if (!item || item->data(0, NodeRole).toString() != QLatin1String("file-dir"))
        return;
    if (item->data(0, LoadedRole).toBool())
        return;
    const int depth = item->data(0, DepthRole).toInt();
    item->setData(0, LoadedRole, true);
    while (item->childCount() > 0)
        delete item->takeChild(0);
    if (depth + 1 <= kMaxFileDepth)
        populateFileDir(item, item->data(0, PathRole).toString(), depth + 1, autoExpandDirs);
}

void WbSimulationTree::ensureAllFilesLoaded()
{
    // Used by the filter box so a search also finds files in folders that have
    // not been expanded yet.  Loads children without changing expansion state.
    int visited = 0;
    std::function<void(QTreeWidgetItem *)> load = [&](QTreeWidgetItem *item) {
        if (!item || visited > kMaxFileEntries)
            return;
        if (item->data(0, NodeRole).toString() == QLatin1String("file-dir")) {
            ensureFileChildren(item, false);
            ++visited;
        }
        for (int i = 0; i < item->childCount(); ++i)
            load(item->child(i));
    };
    for (int i = 0; i < m_fileTree->topLevelItemCount(); ++i)
        load(m_fileTree->topLevelItem(i));
}

QHash<QString, bool> WbSimulationTree::fileExpansionState() const
{
    QHash<QString, bool> state;
    if (!m_fileTree)
        return state;
    std::function<void(QTreeWidgetItem *)> collect = [&](QTreeWidgetItem *item) {
        if (!item)
            return;
        const QString path = item->data(0, PathRole).toString();
        if (!path.isEmpty() && item->data(0, NodeRole).toString() == QLatin1String("file-dir"))
            state.insert(path, item->isExpanded());
        for (int i = 0; i < item->childCount(); ++i)
            collect(item->child(i));
    };
    for (int i = 0; i < m_fileTree->topLevelItemCount(); ++i)
        collect(m_fileTree->topLevelItem(i));
    return state;
}

void WbSimulationTree::restoreFileExpansionState(const QHash<QString, bool> &state)
{
    if (!m_fileTree)
        return;
    std::function<void(QTreeWidgetItem *)> restore = [&](QTreeWidgetItem *item) {
        if (!item)
            return;
        if (item->data(0, NodeRole).toString() == QLatin1String("file-dir")) {
            const QString path = item->data(0, PathRole).toString();
            const bool expanded = state.value(path, false);
            if (expanded) {
                // Folders opened by a search may have been loaded already;
                // make sure ones that were open before the search have their
                // real children (not a placeholder) before expanding again.
                ensureFileChildren(item, false);
            }
            item->setExpanded(expanded);
        }
        for (int i = 0; i < item->childCount(); ++i)
            restore(item->child(i));
    };
    for (int i = 0; i < m_fileTree->topLevelItemCount(); ++i)
        restore(m_fileTree->topLevelItem(i));
}

QString WbSimulationTree::fileTreeSignature(int *entryCount) const
{
    if (entryCount)
        *entryCount = 0;
    if (!m_info.valid)
        return QString();
    // Walks the same entries as the lazy Files tree (no small cutoff, same
    // hidden/processor0 rules) and records only absolute paths: new time
    // directories or files change the signature, growing log files do not.
    // One AllEntries listing per folder is split into directories (recursed
    // first) and files, matching the tree order while halving the directory
    // enumerations on large cases (~66 ms vs ~100 ms for the 1,777-entry
    // v2606 damBreak tutorial).
    QStringList parts;
    int count = 0;
    std::function<void(const QString &, int)> walk = [&](const QString &dirPath, int depth) {
        if (depth > kMaxFileDepth || count > kMaxFileEntries)
            return;
        const QDir dir(dirPath);
        const QFileInfoList entries = dir.entryInfoList(QDir::AllEntries | QDir::NoDotAndDotDot,
                                                        QDir::Name | QDir::IgnoreCase);
        for (const QFileInfo &fi : entries) {
            if (!fi.isDir())
                continue;
            if (count > kMaxFileEntries)
                break;
            const QString name = fi.fileName();
            if (name.startsWith(QLatin1Char('.')) || name == QLatin1String("processor0"))
                continue;
            parts.append(fi.absoluteFilePath());
            ++count;
            walk(fi.absoluteFilePath(), depth + 1);
        }
        for (const QFileInfo &fi : entries) {
            if (fi.isDir())
                continue;
            if (count > kMaxFileEntries)
                break;
            if (fi.fileName().startsWith(QLatin1Char('.')))
                continue;
            parts.append(fi.absoluteFilePath());
            ++count;
        }
    };
    walk(m_info.casePath, 0);
    if (entryCount)
        *entryCount = count;
    return parts.join(QLatin1Char('\n'));
}

void WbSimulationTree::refreshFilesIfChanged(bool force)
{
    if (!m_info.valid || !m_fileTree)
        return;
    int entries = 0;
    const QString signature = fileTreeSignature(&entries);
    if (!force && signature == m_fileSignature)
        return;
    m_fileSignature = signature;
    if (m_filePollTimer) {
        const int interval = entries > kLargeFileTreeEntries ? kFilePollSlowMs : kFilePollFastMs;
        if (m_filePollTimer->interval() != interval)
            m_filePollTimer->setInterval(interval);
    }
    rebuildFiles();
    applyFilter();
}

void WbSimulationTree::setMode(Mode mode)
{
    QWidget *target = nullptr;
    switch (mode) {
    case Simulation: target = m_simTree; break;
    case Files:      target = m_fileTree; break;
    case Runtime:    target = m_runtimePage; break;
    case RunSetup:   target = m_runSetupPage; break;
    case Properties: target = m_propertiesPage; break;
    }
    if (!target) {
        mode = Simulation;
        target = m_simTree;
    }
    m_mode = mode;
    m_stack->setCurrentWidget(target);
    if (mode == Files)
        refreshFilesIfChanged(false);
    m_simButton->setChecked(mode == Simulation);
    m_filesButton->setChecked(mode == Files);
    m_runtimeButton->setChecked(mode == Runtime);
    m_runButton->setChecked(mode == RunSetup);
    m_propsButton->setChecked(mode == Properties);

    const bool workspace = mode == Simulation || mode == Files;
    m_filterBar->setVisible(workspace);
    m_newBtn->setVisible(workspace);
    m_refreshBtn->setVisible(workspace);
    QString eyebrow = QStringLiteral("WORKSPACE");
    if (mode == Runtime) eyebrow = QStringLiteral("RUNTIME SETTINGS");
    else if (mode == RunSetup) eyebrow = QStringLiteral("RUN SETUP");
    else if (mode == Properties) eyebrow = QStringLiteral("PROPERTIES");
    m_eyebrow->setText(eyebrow);
    m_filterEdit->setPlaceholderText(mode == Simulation ? QStringLiteral("Filter simulation…")
                                                        : QStringLiteral("Filter files…"));
    applyFilter();
}

void WbSimulationTree::selectNode(const QString &nodeId, bool emitSignal)
{
    if (!m_simTree) return;
    QTreeWidgetItem *item = findNode(m_simTree->invisibleRootItem(), nodeId);
    if (!item) return;
    m_selectedNode = nodeId;
    {
        QSignalBlocker blocker(m_simTree);
        QTreeWidgetItem *p = item->parent();
        while (p) { p->setExpanded(true); p = p->parent(); }
        m_simTree->setCurrentItem(item);
        m_simTree->scrollToItem(item);
    }
    if (emitSignal) emit nodeSelected(nodeId);
}

QTreeWidgetItem *WbSimulationTree::findNode(QTreeWidgetItem *parent, const QString &nodeId) const
{
    if (!parent) return nullptr;
    if (parent->data(0, NodeRole).toString() == nodeId) return parent;
    for (int i = 0; i < parent->childCount(); ++i) {
        if (auto *r = findNode(parent->child(i), nodeId)) return r;
    }
    return nullptr;
}

void WbSimulationTree::onFilterChanged(const QString &text)
{
    m_filterText = text.trimmed();
    applyFilter();
}

void WbSimulationTree::applyFilter()
{
    if (m_mode != Simulation && m_mode != Files)
        return;
    const QString needle = m_filterText.toLower();
    QTreeWidget *tree = m_mode == Simulation ? m_simTree : m_fileTree;
    if (!tree) return;
    if (m_mode == Files) {
        if (!needle.isEmpty()) {
            // The Files tree is lazy: load unopened folders before filtering
            // so a search also finds files deep in postProcessing or in time
            // directories.  Remember the pre-search expansion once, so
            // clearing the filter can collapse everything the search opened.
            if (!m_fileFilterActive) {
                m_fileExpansionBeforeFilter = fileExpansionState();
                m_fileFilterActive = true;
                m_fileFilterLoaded = false;
            }
            if (!m_fileFilterLoaded) {
                ensureAllFilesLoaded();
                m_fileFilterLoaded = true;
            }
        } else if (m_fileFilterActive) {
            // Filter cleared: restore the folders the user had open before
            // searching instead of leaving every match permanently expanded
            // (which would defeat lazy loading for the rest of the session).
            restoreFileExpansionState(m_fileExpansionBeforeFilter);
            m_fileExpansionBeforeFilter.clear();
            m_fileFilterActive = false;
            m_fileFilterLoaded = false;
        }
    }

    auto filterRec = [&](auto &&self, QTreeWidgetItem *item) -> bool {
        bool selfMatch = needle.isEmpty();
        if (!selfMatch) {
            for (int c = 0; c < tree->columnCount(); ++c)
                if (item->text(c).toLower().contains(needle)) { selfMatch = true; break; }
            if (!selfMatch && item->data(0, PathRole).toString().toLower().contains(needle)) selfMatch = true;
        }
        bool childMatch = false;
        for (int i = 0; i < item->childCount(); ++i)
            childMatch = self(self, item->child(i)) || childMatch;
        const bool visible = selfMatch || childMatch;
        item->setHidden(!visible);
        if (!needle.isEmpty() && visible && item->childCount() > 0) item->setExpanded(true);
        return visible;
    };
    for (int i = 0; i < tree->topLevelItemCount(); ++i)
        filterRec(filterRec, tree->topLevelItem(i));
    if (needle.isEmpty() && m_mode == Simulation && m_simTree->topLevelItemCount() > 0) {
        QTreeWidgetItem *root = m_simTree->topLevelItem(0);
        root->setExpanded(true);
        for (int i = 0; i < root->childCount(); ++i) {
            QTreeWidgetItem *group = root->child(i);
            const QString node = group->data(0, NodeRole).toString();
            group->setExpanded(node != QStringLiteral("regions") && node != QStringLiteral("fields"));
        }
        if (QTreeWidgetItem *sel = findNode(root, m_selectedNode)) {
            for (QTreeWidgetItem *p = sel->parent(); p; p = p->parent()) p->setExpanded(true);
        }
    }
}

void WbSimulationTree::onSimCurrentChanged(QTreeWidgetItem *current, QTreeWidgetItem *previous)
{
    Q_UNUSED(previous);
    if (!current) return;
    const QString node = current->data(0, NodeRole).toString();
    if (node.isEmpty()) return;
    m_selectedNode = node;
    emit nodeSelected(node);
}

void WbSimulationTree::onSimDoubleClicked(QTreeWidgetItem *item, int)
{
    if (!item) return;
    emit nodeActivated(item->data(0, NodeRole).toString());
}

void WbSimulationTree::onFileDoubleClicked(QTreeWidgetItem *item, int)
{
    if (!item) return;
    const QString path = item->data(0, PathRole).toString();
    if (QFileInfo(path).isFile()) emit fileActivated(path);
    // Double-click (and Enter) on a folder toggles it: Qt's default
    // expandsOnDoubleClick did not fire here because the activated signal is
    // handled by this slot.
    else if (QFileInfo(path).isDir()) item->setExpanded(!item->isExpanded());
}

void WbSimulationTree::onFileContextMenu(const QPoint &pos)
{
    QTreeWidgetItem *item = m_fileTree->itemAt(pos);
    if (!item) return;
    const QString path = item->data(0, PathRole).toString();
    if (path.isEmpty()) return;
    QMenu menu(this);
    if (QFileInfo(path).isFile()) {
        QAction *open = menu.addAction(WbTheme::icon(QStringLiteral("file-code"), QColor(0x3C, 0x5A, 0x7E), 16), QStringLiteral("Open in editor"));
        connect(open, &QAction::triggered, this, [this, path]() { emit fileActivated(path); });
        menu.addSeparator();
    }
    QAction *reveal = menu.addAction(WbTheme::icon(QStringLiteral("folder-open"), QColor(0x3C, 0x5A, 0x7E), 16),
                                     QFileInfo(path).isDir() ? QStringLiteral("Open folder") : QStringLiteral("Show in Explorer"));
    connect(reveal, &QAction::triggered, this, [path]() {
        const QFileInfo fi(path);
        const QString folder = fi.isDir() ? fi.absoluteFilePath() : fi.absolutePath();
        QDesktopServices::openUrl(QUrl::fromLocalFile(folder));
    });
    QAction *copy = menu.addAction(WbTheme::icon(QStringLiteral("code"), QColor(0x3C, 0x5A, 0x7E), 16), QStringLiteral("Copy path"));
    connect(copy, &QAction::triggered, this, [path]() {
        QApplication::clipboard()->setText(QDir::toNativeSeparators(path));
    });
    menu.addSeparator();
    QAction *refresh = menu.addAction(WbTheme::icon(QStringLiteral("refresh"), QColor(0x3C, 0x5A, 0x7E), 16), QStringLiteral("Refresh"));
    connect(refresh, &QAction::triggered, this, &WbSimulationTree::refreshRequested);
    menu.exec(m_fileTree->viewport()->mapToGlobal(pos));
}
