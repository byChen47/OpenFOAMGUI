#include "wbrunpanel.h"
#include "wbcatalog.h"
#include "wbtheme.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QDir>
#include <QFrame>
#include <QFileInfo>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QVBoxLayout>

WbRunPanel::WbRunPanel(QWidget *parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("WbRunPanel"));
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    auto *scroll = new QScrollArea(this);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_content = new QWidget(scroll);
    m_content->setObjectName(QStringLiteral("WbRunContent"));
    auto *contentLayout = new QVBoxLayout(m_content);
    contentLayout->setContentsMargins(12, 12, 12, 12);
    contentLayout->setSpacing(9);
    scroll->setWidget(m_content);
    root->addWidget(scroll, 1);

    // ── Solver & resources ───────────────────────────────────────────
    QWidget *solverCard = makeCard(QStringLiteral("Solver & resources"), QStringLiteral("zap"), WbTheme::Purple);
    auto *solverLayout = static_cast<QVBoxLayout*>(solverCard->layout());
    auto *appRow = new QHBoxLayout();
    appRow->setSpacing(9);
    auto *appLabel = new QLabel(QStringLiteral("Application"), solverCard);
    appLabel->setObjectName(QStringLiteral("WbFieldLabel"));
    appLabel->setMinimumWidth(94);
    m_appCombo = new QComboBox(solverCard);
    m_appCombo->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    m_appCombo->setCursor(Qt::PointingHandCursor);
    m_appCombo->setToolTip(QStringLiteral("OpenFOAM v2606 solver application to run"));
    appRow->addWidget(appLabel);
    appRow->addWidget(m_appCombo, 1);
    solverLayout->addLayout(appRow);

    m_solverDesc = new QLabel(solverCard);
    m_solverDesc->setObjectName(QStringLiteral("WbRunHint"));
    m_solverDesc->setWordWrap(true);
    solverLayout->addWidget(m_solverDesc);

    auto *parRow = new QHBoxLayout();
    parRow->setSpacing(7);
    m_parallelCheck = new QCheckBox(QStringLiteral("Parallel run"), solverCard);
    m_parallelCheck->setToolTip(QStringLiteral("Decompose the mesh and run with mpirun -np <cores> <solver> -parallel"));
    parRow->addWidget(m_parallelCheck);
    parRow->addStretch(1);
    auto *coresLabel = new QLabel(QStringLiteral("Cores"), solverCard);
    coresLabel->setObjectName(QStringLiteral("WbFieldLabel"));
    parRow->addWidget(coresLabel);
    m_coresSpin = new QSpinBox(solverCard);
    m_coresSpin->setRange(1, 128);
    m_coresSpin->setValue(4);
    m_coresSpin->setFixedWidth(66);
    parRow->addWidget(m_coresSpin);
    solverLayout->addLayout(parRow);

    auto *parHint = new QLabel(QStringLiteral("Decompose, solve with MPI, then reconstruct the latest result."), solverCard);
    parHint->setObjectName(QStringLiteral("WbRunHint"));
    parHint->setWordWrap(true);
    solverLayout->addWidget(parHint);
    contentLayout->addWidget(solverCard);

    // ── Simulation control ───────────────────────────────────────────
    QWidget *controlCard = makeCard(QStringLiteral("Simulation control"), QStringLiteral("clock"), QColor(0x2E, 0x83, 0xB8));
    auto *controlLayout = static_cast<QVBoxLayout*>(controlCard->layout());
    auto *form = new QGridLayout();
    form->setContentsMargins(0, 0, 0, 0);
    form->setHorizontalSpacing(9);
    form->setVerticalSpacing(6);
    form->setColumnMinimumWidth(0, 94);
    form->setColumnStretch(1, 1);

    auto addFormLabel = [&](const QString &text, int row) {
        auto *l = new QLabel(text, controlCard);
        l->setObjectName(QStringLiteral("WbFieldLabel"));
        form->addWidget(l, row, 0);
    };

    addFormLabel(QStringLiteral("Start from"), 0);
    m_startCombo = new QComboBox(controlCard);
    m_startCombo->addItem(QStringLiteral("startTime"), QStringLiteral("startTime"));
    m_startCombo->addItem(QStringLiteral("latestTime"), QStringLiteral("latestTime"));
    form->addWidget(m_startCombo, 0, 1);

    addFormLabel(QStringLiteral("End time"), 1);
    m_endSpin = new QDoubleSpinBox(controlCard);
    m_endSpin->setDecimals(6);
    m_endSpin->setRange(1e-6, 1e9);
    m_endSpin->setSingleStep(0.1);
    m_endSpin->setValue(0.5);
    m_endSpin->setToolTip(QStringLiteral("stopAt endTime — endTime in controlDict"));
    form->addWidget(m_endSpin, 1, 1);

    addFormLabel(QStringLiteral("Time step"), 2);
    m_deltaSpin = new QDoubleSpinBox(controlCard);
    m_deltaSpin->setDecimals(6);
    m_deltaSpin->setRange(1e-9, 1e6);
    m_deltaSpin->setSingleStep(0.001);
    m_deltaSpin->setValue(0.005);
    form->addWidget(m_deltaSpin, 2, 1);

    addFormLabel(QStringLiteral("Write interval"), 3);
    m_writeSpin = new QSpinBox(controlCard);
    m_writeSpin->setRange(1, 100000000);
    m_writeSpin->setValue(20);
    form->addWidget(m_writeSpin, 3, 1);
    controlLayout->addLayout(form);

    auto *applyRow = new QHBoxLayout();
    applyRow->setSpacing(7);
    m_applyBtn = new QPushButton(QStringLiteral("Apply to dictionaries"), controlCard);
    m_applyBtn->setIcon(WbTheme::icon(QStringLiteral("save"), QColor(0x35, 0x55, 0x7C), 15));
    m_applyBtn->setIconSize(QSize(15, 15));
    m_applyBtn->setCursor(Qt::PointingHandCursor);
    m_applyBtn->setToolTip(QStringLiteral("Write these values to system/controlDict and numberOfSubdomains to system/decomposeParDict"));
    applyRow->addWidget(m_applyBtn, 1);
    controlLayout->addLayout(applyRow);

    auto *applyHint = new QLabel(QStringLiteral("Changes stay in the panel until applied. Applying edits controlDict and decomposeParDict only."), controlCard);
    applyHint->setObjectName(QStringLiteral("WbRunHint"));
    applyHint->setWordWrap(true);
    controlLayout->addWidget(applyHint);
    controlLayout->addStretch(1);
    contentLayout->addWidget(controlCard);

    // ── Workflow ─────────────────────────────────────────────────────
    QWidget *flowCard = makeCard(QStringLiteral("Run workflow"), QStringLiteral("layers"), WbTheme::Green);
    auto *flowLayout = static_cast<QVBoxLayout*>(flowCard->layout());
    auto *steps = new QGridLayout();
    steps->setContentsMargins(0, 0, 0, 0);
    steps->setHorizontalSpacing(12);
    steps->setVerticalSpacing(5);
    m_meshCheck = new QCheckBox(QStringLiteral("Generate mesh"), flowCard);
    m_meshCheck->setToolTip(QStringLiteral("blockMesh"));
    m_checkCheck = new QCheckBox(QStringLiteral("Check mesh"), flowCard);
    m_checkCheck->setToolTip(QStringLiteral("checkMesh"));
    m_decomposeCheck = new QCheckBox(QStringLiteral("Decompose"), flowCard);
    m_decomposeCheck->setToolTip(QStringLiteral("decomposePar"));
    m_solveCheck = new QCheckBox(QStringLiteral("Solve"), flowCard);
    m_solveCheck->setToolTip(QStringLiteral("Run the selected solver"));
    m_reconstructCheck = new QCheckBox(QStringLiteral("Reconstruct"), flowCard);
    m_reconstructCheck->setToolTip(QStringLiteral("reconstructPar"));
    m_postCheck = new QCheckBox(QStringLiteral("Post-process"), flowCard);
    m_postCheck->setToolTip(QStringLiteral("postProcess -latestTime"));
    steps->addWidget(m_meshCheck, 0, 0);
    steps->addWidget(m_checkCheck, 0, 1);
    steps->addWidget(m_decomposeCheck, 1, 0);
    steps->addWidget(m_solveCheck, 1, 1);
    steps->addWidget(m_reconstructCheck, 2, 0);
    steps->addWidget(m_postCheck, 2, 1);
    steps->setColumnStretch(0, 1);
    steps->setColumnStretch(1, 1);
    flowLayout->addLayout(steps);
    auto *flowHint = new QLabel(QStringLiteral("The workflow runs the checked steps in order inside the case directory, stopping on the first failure."), flowCard);
    flowHint->setObjectName(QStringLiteral("WbRunHint"));
    flowHint->setWordWrap(true);
    flowLayout->addWidget(flowHint);
    contentLayout->addWidget(flowCard);

    // ── Command preview ──────────────────────────────────────────────
    QWidget *previewCard = makeCard(QStringLiteral("Command preview"), QStringLiteral("command"), QColor(0x52, 0x6D, 0x8D));
    auto *previewLayout = static_cast<QVBoxLayout*>(previewCard->layout());
    m_preview = new QPlainTextEdit(previewCard);
    m_preview->setObjectName(QStringLiteral("WbCommandPreview"));
    m_preview->setReadOnly(true);
    m_preview->setLineWrapMode(QPlainTextEdit::NoWrap);
    m_preview->setFixedHeight(146);
    m_preview->setFrameShape(QFrame::NoFrame);
    previewLayout->addWidget(m_preview);
    contentLayout->addWidget(previewCard);

    // ── Runtime strip ────────────────────────────────────────────────
    auto *runtimeRow = new QHBoxLayout();
    runtimeRow->setContentsMargins(2, 0, 2, 0);
    runtimeRow->setSpacing(4);
    m_runtimeLabel = new QLabel(QStringLiteral("Runtime not configured"), m_content);
    m_runtimeLabel->setObjectName(QStringLiteral("WbRuntimeCard"));
    m_runtimeLabel->setWordWrap(true);
    m_runtimeLabel->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    runtimeRow->addWidget(m_runtimeLabel, 1);
    m_configureBtn = new QPushButton(QStringLiteral("Configure"), m_content);
    m_configureBtn->setProperty("variant", QStringLiteral("link"));
    m_configureBtn->setCursor(Qt::PointingHandCursor);
    m_configureBtn->setFixedWidth(80);
    m_configureBtn->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    runtimeRow->addWidget(m_configureBtn, 0, Qt::AlignTop);
    contentLayout->addLayout(runtimeRow);
    contentLayout->addStretch(1);

    // ── Sticky action bar ────────────────────────────────────────────
    auto *bar = new QFrame(this);
    bar->setObjectName(QStringLiteral("WbRunBar"));
    bar->setStyleSheet(QStringLiteral("QFrame#WbRunBar { background: #FFFFFF; border: none; border-top: 1px solid #E2E8F0; }"));
    auto *barLayout = new QVBoxLayout(bar);
    barLayout->setContentsMargins(12, 9, 12, 10);
    barLayout->setSpacing(6);
    auto *runRow = new QHBoxLayout();
    runRow->setSpacing(6);
    m_runWorkflowBtn = new QPushButton(QStringLiteral("Run workflow"), bar);
    m_runWorkflowBtn->setProperty("variant", QStringLiteral("orange"));
    m_runWorkflowBtn->setIcon(WbTheme::icon(QStringLiteral("play"), QColor(Qt::white), 15));
    m_runWorkflowBtn->setIconSize(QSize(15, 15));
    m_runWorkflowBtn->setMinimumHeight(34);
    m_runWorkflowBtn->setCursor(Qt::PointingHandCursor);
    m_runWorkflowBtn->setToolTip(QStringLiteral("Run all checked workflow steps (F6)"));
    m_runSolverBtn = new QPushButton(QStringLiteral("Run solver"), bar);
    m_runSolverBtn->setIcon(WbTheme::icon(QStringLiteral("zap"), QColor(0x2A, 0x66, 0xC8), 15));
    m_runSolverBtn->setIconSize(QSize(15, 15));
    m_runSolverBtn->setMinimumHeight(34);
    m_runSolverBtn->setCursor(Qt::PointingHandCursor);
    m_runSolverBtn->setToolTip(QStringLiteral("Run only the selected solver application"));
    runRow->addWidget(m_runWorkflowBtn, 1);
    runRow->addWidget(m_runSolverBtn, 1);
    barLayout->addLayout(runRow);

    auto *stopRow = new QHBoxLayout();
    stopRow->setSpacing(8);
    m_statusLabel = new QLabel(QStringLiteral("No case open"), bar);
    m_statusLabel->setObjectName(QStringLiteral("WbRunHint"));
    m_statusLabel->setWordWrap(true);
    stopRow->addWidget(m_statusLabel, 1);
    m_stopBtn = new QPushButton(QStringLiteral("Stop"), bar);
    m_stopBtn->setProperty("variant", QStringLiteral("danger"));
    m_stopBtn->setIcon(WbTheme::icon(QStringLiteral("stop"), WbTheme::Red, 13));
    m_stopBtn->setIconSize(QSize(13, 13));
    m_stopBtn->setCursor(Qt::PointingHandCursor);
    m_stopBtn->setEnabled(false);
    stopRow->addWidget(m_stopBtn, 0);
    barLayout->addLayout(stopRow);
    root->addWidget(bar);

    // Connections
    connect(m_appCombo, &QComboBox::currentIndexChanged, this, &WbRunPanel::onSettingsChanged);
    connect(m_parallelCheck, &QCheckBox::toggled, this, &WbRunPanel::onSettingsChanged);
    connect(m_coresSpin, &QSpinBox::valueChanged, this, &WbRunPanel::onSettingsChanged);
    connect(m_startCombo, &QComboBox::currentIndexChanged, this, &WbRunPanel::onSettingsChanged);
    connect(m_endSpin, &QDoubleSpinBox::valueChanged, this, &WbRunPanel::onSettingsChanged);
    connect(m_deltaSpin, &QDoubleSpinBox::valueChanged, this, &WbRunPanel::onSettingsChanged);
    connect(m_writeSpin, &QSpinBox::valueChanged, this, &WbRunPanel::onSettingsChanged);
    connect(m_meshCheck, &QCheckBox::toggled, this, &WbRunPanel::onSettingsChanged);
    connect(m_checkCheck, &QCheckBox::toggled, this, &WbRunPanel::onSettingsChanged);
    connect(m_decomposeCheck, &QCheckBox::toggled, this, &WbRunPanel::onSettingsChanged);
    connect(m_solveCheck, &QCheckBox::toggled, this, &WbRunPanel::onSettingsChanged);
    connect(m_reconstructCheck, &QCheckBox::toggled, this, &WbRunPanel::onSettingsChanged);
    connect(m_postCheck, &QCheckBox::toggled, this, &WbRunPanel::onSettingsChanged);
    connect(m_applyBtn, &QPushButton::clicked, this, &WbRunPanel::applySettingsRequested);
    connect(m_configureBtn, &QPushButton::clicked, this, &WbRunPanel::configureRuntimeRequested);
    connect(m_runWorkflowBtn, &QPushButton::clicked, this, &WbRunPanel::runWorkflowRequested);
    connect(m_runSolverBtn, &QPushButton::clicked, this, &WbRunPanel::runSolverRequested);
    connect(m_stopBtn, &QPushButton::clicked, this, &WbRunPanel::stopRequested);

    m_editWidgets = { m_appCombo, m_parallelCheck, m_coresSpin, m_startCombo, m_endSpin,
                      m_deltaSpin, m_writeSpin, m_applyBtn, m_meshCheck, m_checkCheck,
                      m_decomposeCheck, m_solveCheck, m_reconstructCheck, m_postCheck };
    clearCase();
}

QWidget *WbRunPanel::makeCard(const QString &title, const QString &icon, const QColor &color)
{
    auto *card = new QFrame(m_content);
    card->setObjectName(QStringLiteral("WbRunCard"));
    auto *v = new QVBoxLayout(card);
    v->setContentsMargins(12, 10, 12, 11);
    v->setSpacing(7);

    auto *heading = new QHBoxLayout();
    heading->setContentsMargins(0, 0, 0, 1);
    heading->setSpacing(6);
    auto *ico = new QLabel(card);
    ico->setPixmap(WbTheme::pixmap(icon, color, 13, devicePixelRatioF()));
    heading->addWidget(ico);
    auto *label = new QLabel(title.toUpper(), card);
    label->setObjectName(QStringLiteral("WbRunCardTitle"));
    heading->addWidget(label, 1);
    v->addLayout(heading);
    return card;
}

void WbRunPanel::clearCase()
{
    m_hasCase = false;
    m_info = WbCase::CaseInfo();
    m_dirty = false;
    m_loading = true;
    m_appCombo->clear();
    for (QWidget *w : m_editWidgets) w->setEnabled(false);
    m_parallelCheck->setChecked(false);
    m_coresSpin->setValue(4);
    m_meshCheck->setChecked(false);
    m_checkCheck->setChecked(false);
    m_decomposeCheck->setChecked(false);
    m_solveCheck->setChecked(false);
    m_reconstructCheck->setChecked(false);
    m_postCheck->setChecked(false);
    m_preview->setPlainText(QStringLiteral("# Open a case to configure a run."));
    m_runWorkflowBtn->setEnabled(false);
    m_runSolverBtn->setEnabled(false);
    m_stopBtn->setEnabled(false);
    m_statusLabel->setText(QStringLiteral("No case open"));
    m_solverDesc->setText(QStringLiteral("Open a case to choose a solver."));
    m_loading = false;
}

void WbRunPanel::setCase(const WbCase::CaseInfo &info)
{
    m_info = info;
    m_hasCase = info.valid;
    m_dirty = false;
    m_loading = true;
    for (QWidget *w : m_editWidgets) w->setEnabled(info.valid);
    loadFromInfo(info);
    refreshSolverDescription();
    m_loading = false;
    refreshStates();
    updatePreview();
    m_statusLabel->setText(info.valid ? QStringLiteral("Ready. Review the command preview, then start.") : QStringLiteral("No case open"));
    m_runWorkflowBtn->setEnabled(info.valid && !m_running);
    m_runSolverBtn->setEnabled(info.valid && !m_running);
    m_applyBtn->setEnabled(info.valid && !m_running);
}

void WbRunPanel::refreshCaseInfo(const WbCase::CaseInfo &info, bool syncDisk)
{
    if (!m_hasCase || !m_info.valid || !info.valid
        || QDir::cleanPath(m_info.casePath) != QDir::cleanPath(info.casePath)) {
        setCase(info);
        return;
    }
    const bool wasMeshMissing = !m_info.hasPolyMesh;
    m_info = info;
    m_hasCase = true;
    if (syncDisk && !m_dirty) {
        // Nothing is pending, so re-sync the disk-backed controls (application,
        // parallel/cores, startFrom, times) — F5 or a console command may have
        // changed controlDict/decomposeParDict.  Workflow step choices are
        // session state, not derived from disk, and are never reset here.
        m_loading = true;
        loadDiskSettings(info);
        m_loading = false;
    }
    // A case that had no mesh auto-ticked "Generate mesh" and disabled the box
    // in refreshStates().  Once a mesh exists, untick that automatic choice so
    // the next workflow run does not re-run blockMesh behind the user's back.
    if (wasMeshMissing && info.hasPolyMesh && m_meshCheck && !m_meshCheck->isEnabled()) {
        QSignalBlocker blocker(m_meshCheck);
        m_meshCheck->setChecked(false);
    }
    // User edits and the dirty flag are deliberately left untouched: a
    // finished run or Apply must not silently replace a custom workflow with
    // defaults.  Only disk-derived descriptions, enabled states and the
    // preview are refreshed.
    refreshSolverDescription();
    refreshStates();
    updatePreview();
}

void WbRunPanel::loadDiskSettings(const WbCase::CaseInfo &info)
{
    m_appCombo->clear();
    m_appCombo->addItems(WbCatalog::solverNames());
    if (!info.application.isEmpty() && m_appCombo->findText(info.application) < 0)
        m_appCombo->addItem(info.application);
    if (!info.application.isEmpty()) {
        m_appCombo->setCurrentText(info.application);
    } else if (m_appCombo->count() > 0) {
        const int idx = m_appCombo->findText(QStringLiteral("simpleFoam"));
        m_appCombo->setCurrentIndex(idx >= 0 ? idx : 0);
    }
    const bool alreadyDecomposed = QFileInfo::exists(QDir(info.casePath).filePath(QStringLiteral("processor0")));
    const bool parallelDefault = info.processors > 1 && alreadyDecomposed;
    m_parallelCheck->setChecked(parallelDefault);
    m_coresSpin->setValue(qMax(1, info.processors > 1 ? info.processors : 4));
    const int startIdx = m_startCombo->findData(info.startFrom);
    m_startCombo->setCurrentIndex(startIdx >= 0 ? startIdx : 0);
    m_endSpin->setValue(info.endTime > 0 ? info.endTime : 0.5);
    m_deltaSpin->setValue(info.deltaT > 0 ? info.deltaT : 0.005);
    m_writeSpin->setValue(qMax(1, info.writeInterval));
}

void WbRunPanel::loadFromInfo(const WbCase::CaseInfo &info)
{
    loadDiskSettings(info);
    const bool parallelDefault = m_parallelCheck->isChecked();
    m_meshCheck->setChecked(info.hasBlockMeshDict && !info.hasPolyMesh);
    m_checkCheck->setChecked(true);
    m_decomposeCheck->setChecked(parallelDefault);
    m_solveCheck->setChecked(true);
    m_reconstructCheck->setChecked(parallelDefault);
    m_postCheck->setChecked(false);
}

void WbRunPanel::onSettingsChanged()
{
    if (m_loading) return;
    m_dirty = true;
    if (sender() == m_parallelCheck && m_parallelCheck->isChecked() && m_solveCheck->isChecked()) {
        QSignalBlocker b1(m_decomposeCheck);
        QSignalBlocker b2(m_reconstructCheck);
        m_decomposeCheck->setChecked(true);
        m_reconstructCheck->setChecked(true);
    }
    refreshSolverDescription();
    refreshStates();
    updatePreview();
}

void WbRunPanel::refreshSolverDescription()
{
    if (!m_hasCase) return;
    const QString app = application();
    const QString desc = WbCatalog::solverDescription(app);
    m_solverDesc->setText(desc.isEmpty() ? QStringLiteral("OpenFOAM v2606 solver application.") : desc);
}

void WbRunPanel::refreshStates()
{
    if (m_loading) return;
    const bool hasCase = m_hasCase;
    const bool parallel = m_parallelCheck->isChecked();
    const bool running = m_running;
    m_coresSpin->setEnabled(hasCase && parallel && !running);
    m_decomposeCheck->setEnabled(hasCase && parallel && m_solveCheck->isChecked() && !running);
    m_reconstructCheck->setEnabled(hasCase && parallel && m_solveCheck->isChecked() && !running);
    if (!parallel) {
        QSignalBlocker b1(m_decomposeCheck);
        QSignalBlocker b2(m_reconstructCheck);
        m_decomposeCheck->setChecked(false);
        m_reconstructCheck->setChecked(false);
    }
    if (!m_solveCheck->isChecked()) {
        QSignalBlocker b1(m_decomposeCheck);
        QSignalBlocker b2(m_reconstructCheck);
        m_decomposeCheck->setChecked(false);
        m_reconstructCheck->setChecked(false);
    }
    if (m_info.hasBlockMeshDict && !m_info.hasPolyMesh) {
        // A case without a mesh must be meshed before checkMesh/solve can work.
        if (!m_meshCheck->isChecked()) {
            QSignalBlocker b(m_meshCheck);
            m_meshCheck->setChecked(true);
        }
        m_meshCheck->setEnabled(false);
    } else {
        m_meshCheck->setEnabled(hasCase && !running);
    }
    if (!hasCase) return;
    // Post-processing and reconstruction require a solve in this workflow.
    m_reconstructCheck->setEnabled(hasCase && parallel && m_solveCheck->isChecked() && !running);
}

void WbRunPanel::updatePreview()
{
    if (m_loading) return;
    if (!m_hasCase) {
        m_preview->setPlainText(QStringLiteral("# Open a case to configure a run."));
        return;
    }
    QStringList flow = pipelineCommands();
    QStringList solverOnly = { WbCatalog::commandForSolver(application(), isParallel() ? cores() : 1) };
    QString text = QStringLiteral("# Run workflow\n");
    if (flow.isEmpty())
        text += QStringLiteral("# (no steps selected)\n");
    else
        text += flow.join(QLatin1Char('\n')) + QLatin1Char('\n');
    text += QStringLiteral("\n# Run solver only\n") + solverOnly.join(QLatin1Char('\n'));
    m_preview->setPlainText(text);
    m_preview->verticalScrollBar()->setValue(0);
}

void WbRunPanel::setRuntimeInfo(const QString &status, bool configured, const QString &hint, bool busy)
{
    const QString dot = configured ? QStringLiteral("● ") : QStringLiteral("● ");
    QString text = dot + (status.isEmpty() ? (configured ? QStringLiteral("OpenFOAM runtime ready") : QStringLiteral("Runtime not configured")) : status);
    if (!hint.isEmpty()) text += QStringLiteral("\n") + hint;
    m_runtimeLabel->setText(text);
    if (busy) {
        m_runtimeLabel->setStyleSheet(QStringLiteral("QLabel { color: #1C5EB8; background: #F2F7FF; border: 1px solid #D3E2F8; border-radius: 7px; padding: 8px 10px; font-size: 11px; }"));
    } else {
        m_runtimeLabel->setStyleSheet(configured
            ? QStringLiteral("QLabel { color: #24664D; background: #EEF9F3; border: 1px solid #CDEBDD; border-radius: 7px; padding: 8px 10px; font-size: 11px; }")
            : QStringLiteral("QLabel { color: #8A5A18; background: #FFF8EC; border: 1px solid #F2E1C3; border-radius: 7px; padding: 8px 10px; font-size: 11px; }"));
    }
}

void WbRunPanel::setRunning(bool running)
{
    m_running = running;
    for (QWidget *w : m_editWidgets) w->setEnabled(m_hasCase && !running);
    if (running) {
        m_applyBtn->setEnabled(false);
        m_runWorkflowBtn->setEnabled(false);
        m_runSolverBtn->setEnabled(false);
        m_parallelCheck->setEnabled(false);
        m_meshCheck->setEnabled(false);
        m_checkCheck->setEnabled(false);
        m_decomposeCheck->setEnabled(false);
        m_solveCheck->setEnabled(false);
        m_reconstructCheck->setEnabled(false);
        m_postCheck->setEnabled(false);
    } else {
        m_parallelCheck->setEnabled(m_hasCase);
        m_checkCheck->setEnabled(m_hasCase);
        m_solveCheck->setEnabled(m_hasCase);
        m_postCheck->setEnabled(m_hasCase);
        refreshStates();
    }
    m_stopBtn->setEnabled(running);
    if (!running && m_hasCase) {
        m_runWorkflowBtn->setEnabled(true);
        m_runSolverBtn->setEnabled(true);
        m_applyBtn->setEnabled(true);
    }
}

void WbRunPanel::setStatusLine(const QString &text)
{
    m_statusLabel->setText(text);
}

void WbRunPanel::markApplied()
{
    m_dirty = false;
}

QString WbRunPanel::application() const
{
    return m_appCombo ? m_appCombo->currentText() : QString();
}

int WbRunPanel::cores() const
{
    return m_coresSpin ? m_coresSpin->value() : 1;
}

bool WbRunPanel::isParallel() const
{
    return m_parallelCheck && m_parallelCheck->isChecked() && cores() > 1;
}

QString WbRunPanel::startFrom() const
{
    return m_startCombo ? m_startCombo->currentData().toString() : QStringLiteral("startTime");
}

double WbRunPanel::endTime() const
{
    return m_endSpin ? m_endSpin->value() : 0.0;
}

double WbRunPanel::deltaT() const
{
    return m_deltaSpin ? m_deltaSpin->value() : 0.0;
}

int WbRunPanel::writeInterval() const
{
    return m_writeSpin ? m_writeSpin->value() : 1;
}

bool WbRunPanel::stepBlockMesh() const { return m_meshCheck && m_meshCheck->isChecked(); }
bool WbRunPanel::stepCheckMesh() const { return m_checkCheck && m_checkCheck->isChecked(); }
bool WbRunPanel::stepDecompose() const { return m_decomposeCheck && m_decomposeCheck->isChecked() && isParallel(); }
bool WbRunPanel::stepSolve() const { return m_solveCheck && m_solveCheck->isChecked(); }
bool WbRunPanel::stepReconstruct() const { return m_reconstructCheck && m_reconstructCheck->isChecked() && isParallel(); }
bool WbRunPanel::stepPostProcess() const { return m_postCheck && m_postCheck->isChecked(); }

QStringList WbRunPanel::pipelineCommands() const
{
    if (!m_hasCase) return {};
    return WbCatalog::pipelineCommands(stepBlockMesh(), stepCheckMesh(), stepDecompose(),
                                       stepSolve(), stepReconstruct(), stepPostProcess(),
                                       application(), isParallel() ? cores() : 1);
}

QString WbRunPanel::solverCommand() const
{
    return WbCatalog::commandForSolver(application(), isParallel() ? cores() : 1);
}
