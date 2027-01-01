#include "wbruntimepanel.h"
#include "wbtheme.h"

#include <QComboBox>
#include <QElapsedTimer>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMetaObject>
#include <QPointer>
#include <QPushButton>
#include <QRegularExpression>
#include <QSignalBlocker>
#include <QStyle>
#include <QThread>
#include <QVBoxLayout>

#include <functional>
#include <memory>

namespace
{
struct ParsedProbe
{
    QString version;
    QString blockMesh;
};

ParsedProbe parseProbe(const QString &details)
{
    ParsedProbe parsed;
    const QStringList lines = details.split(QRegularExpression(QStringLiteral("[\\r\\n]+")),
                                            Qt::SkipEmptyParts);
    for (const QString &raw : lines) {
        const QString line = raw.trimmed();
        if (line.startsWith(QStringLiteral("WM_PROJECT_VERSION=")))
            parsed.version = line.mid(19).trimmed();
        else if (line.startsWith(QStringLiteral("FOUND blockMesh=")))
            parsed.blockMesh = line.mid(16).trimmed();
    }
    return parsed;
}

QString displayNameFor(const QString &details, const QString &bashrc)
{
    const ParsedProbe parsed = parseProbe(details);
    if (parsed.version.contains(QStringLiteral("2606")))
        return QStringLiteral("OpenFOAM v2606");
    if (!parsed.version.isEmpty() && parsed.version.compare(QStringLiteral("unknown"), Qt::CaseInsensitive) != 0) {
        QString version = parsed.version;
        if (!version.startsWith(QLatin1Char('v'), Qt::CaseInsensitive))
            version.prepend(QLatin1Char('v'));
        return QStringLiteral("OpenFOAM ") + version;
    }
    if (bashrc.contains(QStringLiteral("2606")))
        return QStringLiteral("OpenFOAM v2606");
    return QStringLiteral("OpenFOAM runtime");
}

QString environmentLine(const WbRuntime::Config &cfg)
{
    if (cfg.backend == WbRuntime::Backend::Wsl) {
        return QStringLiteral("WSL · ") +
               (cfg.distro.trimmed().isEmpty() ? QStringLiteral("default distribution")
                                               : cfg.distro.trimmed());
    }
    QString shell = cfg.shell.trimmed();
    if (shell.isEmpty())
        shell = QStringLiteral("bash");
    return QStringLiteral("Local shell · ") + shell;
}

QString appendSentence(const QString &base, const QString &tail)
{
    if (tail.trimmed().isEmpty())
        return base;
    return base + QLatin1Char(' ') + tail.trimmed();
}

// One-shot verification of the values typed into the form.
void probeSelected(const WbRuntime::Config &cfg, bool &ok, WbRuntime::Config &accepted,
                   QString &details, QString &error)
{
    ok = WbRuntime::probeConfig(cfg, &details, &error);
    if (ok) {
        accepted = cfg;
        accepted.configured = true;
        if (accepted.displayName.trimmed().isEmpty())
            accepted.displayName = displayNameFor(details, cfg.bashrc);
    }
}

#ifdef Q_OS_WIN
// Search every installed WSL distribution for an OpenFOAM v2606 environment.
void detectEnvironment(const WbRuntime::Config &saved, bool &ok, WbRuntime::Config &accepted,
                       QString &details, QString &error, QStringList &distros,
                       const std::function<void(const QString &)> &progress)
{
    progress(QStringLiteral("Checking WSL distributions…"));
    distros = WbRuntime::listDistros();

    const QString savedDistro = saved.distro.trimmed();
    QStringList candidates;
    if (!savedDistro.isEmpty())
        candidates << savedDistro;
    if (!distros.isEmpty()) {
        // Ubuntu is by far the most common OpenFOAM host; try it before other
        // distributions while still honouring an explicitly saved distro.
        if (distros.contains(QStringLiteral("Ubuntu")))
            candidates << QStringLiteral("Ubuntu");
        for (const QString &d : distros) {
            if (!candidates.contains(d))
                candidates << d;
        }
    } else {
        // `wsl -l` can fail while the service is still waking up.  A direct
        // probe of the default distribution is cheap and often succeeds.
        candidates << QString();
    }

    QElapsedTimer timer;
    timer.start();
    QString lastError;
    QString foundBashrc;
    QString foundDetails;
    QStringList triedLabels;

    for (const QString &distro : candidates) {
        if (timer.elapsed() > 75000)
            break;
        const bool defaultDistro = distro.trimmed().isEmpty();
        const QString label = defaultDistro ? QStringLiteral("the default WSL distribution") : distro.trimmed();
        if (!triedLabels.contains(label))
            triedLabels << label;

        QStringList bashrcs;
        if (savedDistro == distro && !saved.bashrc.trimmed().isEmpty())
            bashrcs << saved.bashrc.trimmed();
        progress(QStringLiteral("Searching %1 for OpenFOAM…").arg(label));
        const QString autoPath = WbRuntime::autoDetectBashrc(distro);
        if (!autoPath.isEmpty() && !bashrcs.contains(autoPath))
            bashrcs << autoPath;
        if (bashrcs.isEmpty())
            bashrcs << QString();

        for (const QString &bashrc : bashrcs) {
            WbRuntime::Config cfg;
            cfg.backend = WbRuntime::Backend::Wsl;
            cfg.distro = distro.trimmed();
            cfg.bashrc = bashrc;
            cfg.shell = QStringLiteral("bash");

            progress(QStringLiteral("Verifying OpenFOAM in %1…").arg(label));
            QString candidateDetails;
            QString candidateError;
            const bool candidateOk = WbRuntime::probeConfig(cfg, &candidateDetails, &candidateError);
            if (!candidateDetails.trimmed().isEmpty())
                foundDetails = candidateDetails;
            if (candidateOk) {
                cfg.configured = true;
                if (distro == savedDistro && !saved.displayName.trimmed().isEmpty())
                    cfg.displayName = saved.displayName.trimmed();
                else
                    cfg.displayName = displayNameFor(candidateDetails, bashrc);
                ok = true;
                accepted = cfg;
                details = candidateDetails;
                error.clear();
                return;
            }
            if (!bashrc.isEmpty())
                foundBashrc = bashrc;
            if (!candidateError.isEmpty())
                lastError = candidateError;
        }
    }

    ok = false;
    details = foundDetails;
    if (!foundBashrc.isEmpty()) {
        error = appendSentence(QStringLiteral("OpenFOAM was found at %1, but blockMesh could not be verified.").arg(foundBashrc),
                               lastError);
    } else if (distros.isEmpty()) {
        error = appendSentence(QStringLiteral("WSL was not found, or no distribution is installed. Install OpenFOAM inside WSL, then choose Auto-detect."),
                               lastError);
    } else {
        error = appendSentence(QStringLiteral("No OpenFOAM bashrc was found in %1. Install OpenFOAM in WSL, or enter its bashrc below.").arg(triedLabels.join(QStringLiteral(", "))),
                               lastError);
    }
}
#else
// Local Linux/macOS shell: reuse a saved environment, find a standard bashrc,
// or rely on the login shell PATH.
void detectEnvironment(const WbRuntime::Config &saved, bool &ok, WbRuntime::Config &accepted,
                       QString &details, QString &error, QStringList &distros,
                       const std::function<void(const QString &)> &progress)
{
    Q_UNUSED(distros);
    QString shell = saved.shell.trimmed();
    if (shell.isEmpty())
        shell = qEnvironmentVariable("SHELL").trimmed();
    if (shell.isEmpty())
        shell = QStringLiteral("bash");

    QStringList bashrcs;
    if (!saved.bashrc.trimmed().isEmpty())
        bashrcs << saved.bashrc.trimmed();
    progress(QStringLiteral("Searching for OpenFOAM…"));
    const QString autoPath = WbRuntime::autoDetectBashrc(QString());
    if (!autoPath.isEmpty() && !bashrcs.contains(autoPath))
        bashrcs << autoPath;
    if (bashrcs.isEmpty())
        bashrcs << QString();
    else if (!bashrcs.contains(QString()))
        bashrcs << QString();

    QString lastError;
    QString foundDetails;
    QString foundBashrc;
    for (const QString &bashrc : bashrcs) {
        WbRuntime::Config cfg;
        cfg.backend = WbRuntime::Backend::LocalShell;
        cfg.shell = shell;
        cfg.bashrc = bashrc;

        progress(QStringLiteral("Verifying OpenFOAM in the local shell…"));
        QString candidateDetails;
        QString candidateError;
        const bool candidateOk = WbRuntime::probeConfig(cfg, &candidateDetails, &candidateError);
        if (!candidateDetails.trimmed().isEmpty())
            foundDetails = candidateDetails;
        if (candidateOk) {
            cfg.configured = true;
            if (!saved.displayName.trimmed().isEmpty())
                cfg.displayName = saved.displayName.trimmed();
            else
                cfg.displayName = displayNameFor(candidateDetails, bashrc);
            ok = true;
            accepted = cfg;
            details = candidateDetails;
            error.clear();
            return;
        }
        if (!bashrc.isEmpty())
            foundBashrc = bashrc;
        if (!candidateError.isEmpty())
            lastError = candidateError;
    }

    ok = false;
    details = foundDetails;
    if (!foundBashrc.isEmpty())
        error = appendSentence(QStringLiteral("OpenFOAM was found at %1, but blockMesh could not be verified.").arg(foundBashrc), lastError);
    else
        error = appendSentence(QStringLiteral("No OpenFOAM environment was found. Install OpenFOAM, or enter its bashrc below."), lastError);
}
#endif
}

WbRuntimePanel::WbRuntimePanel(WbRuntime *runtime, QWidget *parent)
    : QWidget(parent), m_runtime(runtime)
{
    setObjectName(QStringLiteral("WbRuntimePanel"));
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(12, 8, 12, 12);
    root->setSpacing(10);

    // ── Status card ──────────────────────────────────────────────────
    m_statusCard = new QFrame(this);
    m_statusCard->setObjectName(QStringLiteral("WbRuntimeStatusCard"));
    m_statusCard->setProperty("state", QStringLiteral("idle"));
    auto *cardLayout = new QVBoxLayout(m_statusCard);
    cardLayout->setContentsMargins(12, 10, 12, 10);
    cardLayout->setSpacing(5);

    auto *head = new QHBoxLayout();
    head->setContentsMargins(0, 0, 0, 0);
    head->setSpacing(8);
    m_statusDot = new QLabel(QStringLiteral("●"), m_statusCard);
    m_statusDot->setObjectName(QStringLiteral("WbRuntimeStatusDot"));
    m_statusDot->setFixedWidth(12);
    m_statusDot->setAlignment(Qt::AlignLeft | Qt::AlignTop);
    head->addWidget(m_statusDot, 0, Qt::AlignTop);

    auto *titles = new QVBoxLayout();
    titles->setContentsMargins(0, 0, 0, 0);
    titles->setSpacing(2);
    m_statusTitleLabel = new QLabel(QStringLiteral("Not connected"), m_statusCard);
    m_statusTitleLabel->setObjectName(QStringLiteral("WbRuntimeStatusTitle"));
    m_statusTitleLabel->setWordWrap(true);
    m_statusTextLabel = new QLabel(m_statusCard);
    m_statusTextLabel->setObjectName(QStringLiteral("WbRuntimeStatusText"));
    m_statusTextLabel->setWordWrap(true);
    m_statusTextLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    titles->addWidget(m_statusTitleLabel);
    titles->addWidget(m_statusTextLabel);
    head->addLayout(titles, 1);
    cardLayout->addLayout(head);

    root->addWidget(m_statusCard);

    m_dirtyLabel = new QLabel(this);
    m_dirtyLabel->setObjectName(QStringLiteral("WbRuntimeDirty"));
    m_dirtyLabel->setWordWrap(true);
    m_dirtyLabel->hide();
    root->addWidget(m_dirtyLabel);

    auto sectionLabel = [this](const QString &text) {
        auto *label = new QLabel(text, this);
        label->setObjectName(QStringLiteral("WbRuntimeSectionLabel"));
        return label;
    };

    // ── WSL distribution (Windows) ───────────────────────────────────
    m_distroRow = new QWidget(this);
    auto *distroLayout = new QVBoxLayout(m_distroRow);
    distroLayout->setContentsMargins(0, 0, 0, 0);
    distroLayout->setSpacing(5);
    distroLayout->addWidget(sectionLabel(QStringLiteral("WSL DISTRIBUTION")));
    m_distroCombo = new QComboBox(m_distroRow);
    m_distroCombo->setEditable(true);
    m_distroCombo->setInsertPolicy(QComboBox::NoInsert);
    m_distroCombo->addItem(QStringLiteral("Ubuntu"));
    m_distroCombo->setAccessibleName(QStringLiteral("WSL distribution"));
    m_distroCombo->setToolTip(QStringLiteral("WSL distribution that contains your OpenFOAM installation (for example Ubuntu)"));
    if (m_distroCombo->lineEdit())
        m_distroCombo->lineEdit()->setPlaceholderText(QStringLiteral("Ubuntu"));
    distroLayout->addWidget(m_distroCombo);
    root->addWidget(m_distroRow);

    // ── Local shell (non-Windows) ────────────────────────────────────
    m_shellRow = new QWidget(this);
    auto *shellLayout = new QVBoxLayout(m_shellRow);
    shellLayout->setContentsMargins(0, 0, 0, 0);
    shellLayout->setSpacing(5);
    shellLayout->addWidget(sectionLabel(QStringLiteral("SHELL EXECUTABLE")));
    m_shellEdit = new QLineEdit(m_shellRow);
    m_shellEdit->setPlaceholderText(QStringLiteral("bash"));
    m_shellEdit->setAccessibleName(QStringLiteral("Shell executable"));
    m_shellEdit->setToolTip(QStringLiteral("Shell used for local runs, for example bash or /usr/bin/bash"));
    shellLayout->addWidget(m_shellEdit);
    root->addWidget(m_shellRow);

    // ── OpenFOAM bashrc ──────────────────────────────────────────────
    auto *bashrcBox = new QWidget(this);
    auto *bashrcLayout = new QVBoxLayout(bashrcBox);
    bashrcLayout->setContentsMargins(0, 0, 0, 0);
    bashrcLayout->setSpacing(5);
    bashrcLayout->addWidget(sectionLabel(QStringLiteral("OPENFOAM BASHRC")));
    m_bashrcEdit = new QLineEdit(bashrcBox);
    m_bashrcEdit->setPlaceholderText(QStringLiteral("/opt/openfoam2606/etc/bashrc"));
    m_bashrcEdit->setAccessibleName(QStringLiteral("OpenFOAM bashrc path"));
    m_bashrcEdit->setToolTip(QStringLiteral("Sourced before every command. Leave empty when OpenFOAM is already on PATH."));
    bashrcLayout->addWidget(m_bashrcEdit);
    root->addWidget(bashrcBox);

    // ── Display name ─────────────────────────────────────────────────
    auto *nameBox = new QWidget(this);
    auto *nameLayout = new QVBoxLayout(nameBox);
    nameLayout->setContentsMargins(0, 0, 0, 0);
    nameLayout->setSpacing(5);
    nameLayout->addWidget(sectionLabel(QStringLiteral("DISPLAY NAME")));
    m_nameEdit = new QLineEdit(nameBox);
    m_nameEdit->setPlaceholderText(QStringLiteral("OpenFOAM v2606"));
    m_nameEdit->setAccessibleName(QStringLiteral("Runtime display name"));
    m_nameEdit->setToolTip(QStringLiteral("Label shown in the header, run panel and status bar"));
    nameLayout->addWidget(m_nameEdit);
    root->addWidget(nameBox);

    // ── Actions ──────────────────────────────────────────────────────
    auto *actions = new QHBoxLayout();
    actions->setContentsMargins(0, 2, 0, 0);
    actions->setSpacing(8);
    m_detectBtn = new QPushButton(QStringLiteral("Auto-detect"), this);
    m_detectBtn->setProperty("variant", QStringLiteral("primary"));
    m_detectBtn->setIcon(WbTheme::icon(QStringLiteral("search"), Qt::white, 15));
    m_detectBtn->setIconSize(QSize(15, 15));
    m_detectBtn->setCursor(Qt::PointingHandCursor);
    m_detectBtn->setFixedHeight(34);
    m_detectBtn->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    m_detectBtn->setAccessibleName(QStringLiteral("Auto-detect OpenFOAM in WSL"));
    m_detectBtn->setToolTip(QStringLiteral("Search your WSL distributions for OpenFOAM and verify blockMesh"));
    m_applyBtn = new QPushButton(QStringLiteral("Test & apply"), this);
    m_applyBtn->setIcon(WbTheme::icon(QStringLiteral("check-circle"), QColor(0x3C, 0x5A, 0x7E), 15));
    m_applyBtn->setIconSize(QSize(15, 15));
    m_applyBtn->setCursor(Qt::PointingHandCursor);
    m_applyBtn->setFixedHeight(34);
    m_applyBtn->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    m_applyBtn->setAccessibleName(QStringLiteral("Test and apply runtime settings"));
    m_applyBtn->setToolTip(QStringLiteral("Verify these values and save them as the active runtime"));
    actions->addWidget(m_detectBtn);
    actions->addWidget(m_applyBtn);
    root->addLayout(actions);

    m_noteLabel = new QLabel(this);
    m_noteLabel->setObjectName(QStringLiteral("WbRuntimeNote"));
    m_noteLabel->setWordWrap(true);
    m_noteLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    root->addWidget(m_noteLabel);
    root->addStretch(1);

    updatePlatformRows();
    syncFieldsFromRuntime();
    refreshStatusFromRuntime();

    connect(m_detectBtn, &QPushButton::clicked, this, [this]() { startDetection(true); });
    connect(m_applyBtn, &QPushButton::clicked, this, [this]() { applyFromFields(); });
    connect(m_distroCombo, &QComboBox::currentTextChanged, this, [this](const QString &) { markDirty(); });
    connect(m_shellEdit, &QLineEdit::textEdited, this, [this](const QString &) { markDirty(); });
    connect(m_bashrcEdit, &QLineEdit::textEdited, this, [this](const QString &) { markDirty(); });
    connect(m_nameEdit, &QLineEdit::textEdited, this, [this](const QString &) { markDirty(); });
    connect(m_bashrcEdit, &QLineEdit::returnPressed, this, [this]() { applyFromFields(); });
    connect(m_nameEdit, &QLineEdit::returnPressed, this, [this]() { applyFromFields(); });
    connect(m_shellEdit, &QLineEdit::returnPressed, this, [this]() { applyFromFields(); });
}

WbRuntimePanel::~WbRuntimePanel()
{
    if (m_worker) {
        // Let a healthy probe finish so QThread is never deleted while still
        // running.  If a broken WSL call outlives the wait, detach it and let
        // the exiting process clean it up rather than destroying a live
        // QThread (which would abort).
        if (m_worker->wait(32000)) {
            delete m_worker;
        } else {
            m_worker->disconnect(this);
        }
        m_worker = nullptr;
    }
}

void WbRuntimePanel::updatePlatformRows()
{
#ifdef Q_OS_WIN
    if (m_distroRow) m_distroRow->show();
    if (m_shellRow) m_shellRow->hide();
    if (m_noteLabel) {
        m_noteLabel->setText(QStringLiteral("Runs directly in WSL. OpenFOAM must already be installed; no solver is bundled."));
    }
#else
    if (m_distroRow) m_distroRow->hide();
    if (m_shellRow) m_shellRow->show();
    if (m_noteLabel) {
        m_noteLabel->setText(QStringLiteral("Runs in your local shell. OpenFOAM must already be installed; no solver is bundled."));
    }
#endif
}

WbRuntime::Config WbRuntimePanel::configFromFields() const
{
    WbRuntime::Config cfg;
#ifdef Q_OS_WIN
    cfg.backend = WbRuntime::Backend::Wsl;
    cfg.distro = m_distroCombo ? m_distroCombo->currentText().trimmed() : QString();
    cfg.shell = QStringLiteral("bash");
#else
    cfg.backend = WbRuntime::Backend::LocalShell;
    cfg.shell = m_shellEdit ? m_shellEdit->text().trimmed() : QString();
    if (cfg.shell.isEmpty())
        cfg.shell = QStringLiteral("bash");
#endif
    cfg.bashrc = m_bashrcEdit ? m_bashrcEdit->text().trimmed() : QString();
    cfg.displayName = m_nameEdit ? m_nameEdit->text().trimmed() : QString();
    cfg.configured = false;
    return cfg;
}

void WbRuntimePanel::syncFieldsFromRuntime()
{
    if (!m_runtime)
        return;
    m_syncing = true;
    const WbRuntime::Config cfg = m_runtime->config();

    if (m_distroCombo) {
        QSignalBlocker blocker(m_distroCombo);
        const QString distro = cfg.distro.trimmed();
        if (!distro.isEmpty() && m_distroCombo->findText(distro) < 0)
            m_distroCombo->addItem(distro);
        if (!distro.isEmpty())
            m_distroCombo->setCurrentText(distro);
        else if (m_distroCombo->currentText().trimmed().isEmpty())
            m_distroCombo->setCurrentText(QStringLiteral("Ubuntu"));
    }
    if (m_shellEdit)
        m_shellEdit->setText(cfg.shell.trimmed().isEmpty() ? QStringLiteral("bash") : cfg.shell.trimmed());
    if (m_bashrcEdit) {
        const QString path = cfg.bashrc.trimmed();
        m_bashrcEdit->setText(path);
        m_bashrcEdit->setToolTip(path.isEmpty()
            ? QStringLiteral("Sourced before every command. Leave empty when OpenFOAM is already on PATH.")
            : QStringLiteral("Sourced before every command:\n") + path);
    }
    if (m_nameEdit)
        m_nameEdit->setText(cfg.displayName.trimmed());
    // Long runtime paths should be read from the beginning, not scrolled to
    // the trailing directory name by QLineEdit's cursor.
    if (m_bashrcEdit)
        m_bashrcEdit->setCursorPosition(0);
    if (m_distroCombo && m_distroCombo->lineEdit())
        m_distroCombo->lineEdit()->setCursorPosition(0);
    m_syncing = false;
}

void WbRuntimePanel::refreshStatusFromRuntime()
{
    if (!m_runtime || m_busy)
        return;
    if (m_runtime->isConfigured()) {
        m_statusTitle = m_runtime->statusText();
        m_statusDetail = m_runtime->backendDescription() + QStringLiteral(" · connected");
        applyStatusStyle(QStringLiteral("ok"), QStringLiteral("#1E9B6A"));
    } else {
        m_statusTitle = m_attempted ? QStringLiteral("OpenFOAM not detected") : QStringLiteral("Not connected");
        m_statusDetail = m_attempted
            ? m_lastError
            : QStringLiteral("Detect OpenFOAM in WSL, or enter the bashrc below.");
        applyStatusStyle(m_attempted ? QStringLiteral("warn") : QStringLiteral("idle"),
                         m_attempted ? QStringLiteral("#D98A00") : QStringLiteral("#9AA7B7"));
    }
    m_statusTitleLabel->setText(m_statusTitle);
    m_statusTextLabel->setText(m_statusDetail);
}

void WbRuntimePanel::applyStatusStyle(const QString &state, const QString &dotColor)
{
    if (m_statusCard) {
        m_statusCard->setProperty("state", state);
        m_statusCard->style()->unpolish(m_statusCard);
        m_statusCard->style()->polish(m_statusCard);
    }
    if (m_statusDot)
        m_statusDot->setStyleSheet(QStringLiteral("color:") + dotColor + QStringLiteral("; font-size:13px;"));
}

void WbRuntimePanel::setFieldsEnabled(bool enabled)
{
    if (m_distroCombo) m_distroCombo->setEnabled(enabled);
    if (m_shellEdit) m_shellEdit->setEnabled(enabled);
    if (m_bashrcEdit) m_bashrcEdit->setEnabled(enabled);
    if (m_nameEdit) m_nameEdit->setEnabled(enabled);
    if (m_detectBtn) m_detectBtn->setEnabled(enabled);
    if (m_applyBtn) m_applyBtn->setEnabled(enabled);
}

void WbRuntimePanel::markDirty()
{
    if (m_syncing || m_busy)
        return;
    m_dirty = true;
    m_dirtyLabel->setText(QStringLiteral("Edited — choose Test & apply to save."));
    m_dirtyLabel->show();
}

void WbRuntimePanel::clearDirty()
{
    m_dirty = false;
    m_dirtyLabel->hide();
}

QString WbRuntimePanel::chipStatus() const
{
    if (m_busy)
        return m_chipBusyText.isEmpty() ? QStringLiteral("Checking runtime…") : m_chipBusyText;
    if (m_runtime && m_runtime->isConfigured())
        return m_runtime->statusText();
    return m_attempted ? QStringLiteral("OpenFOAM not detected") : QStringLiteral("Runtime not configured");
}

QString WbRuntimePanel::chipDetail() const
{
    if (m_busy)
        return QStringLiteral("Searching for an OpenFOAM environment…");
    if (m_runtime && m_runtime->isConfigured())
        return m_runtime->configHint();
    if (m_attempted)
        return QStringLiteral("No OpenFOAM environment detected. Open Runtime settings on the left to configure it.");
    return QStringLiteral("Open Runtime settings on the left to connect OpenFOAM.");
}

void WbRuntimePanel::beginWork(const WbRuntime::Config &cfg, bool autoMode,
                               const QString &title, const QString &detail,
                               const QString &chipText)
{
    if (m_busy || m_worker)
        return;

    m_busy = true;
    m_statusTitle = title;
    m_statusDetail = detail;
    m_chipBusyText = chipText;
    m_statusTitleLabel->setText(title);
    m_statusTextLabel->setText(detail);
    m_dirtyLabel->hide();
    applyStatusStyle(QStringLiteral("busy"), QStringLiteral("#2B8CFF"));
    setFieldsEnabled(false);
    emit stateChanged();

    auto outcome = std::make_shared<DetectionOutcome>();
    outcome->autoMode = autoMode;
    QPointer<WbRuntimePanel> self(this);

    m_worker = QThread::create([self, outcome, cfg, autoMode]() {
        auto progress = [self](const QString &text) {
            if (!self)
                return;
            QMetaObject::invokeMethod(self.data(), [self, text]() {
                if (self)
                    self->onProgress(text);
            }, Qt::QueuedConnection);
        };

        if (autoMode) {
            detectEnvironment(cfg, outcome->ok, outcome->config, outcome->details,
                              outcome->error, outcome->distros, progress);
        } else {
            probeSelected(cfg, outcome->ok, outcome->config, outcome->details, outcome->error);
        }
    });
    QThread *worker = m_worker;
    connect(worker, &QThread::finished, this, [this, outcome]() {
        QThread *thread = m_worker;
        m_worker = nullptr;
        m_busy = false;
        if (thread)
            thread->deleteLater();
        handleOutcome(*outcome);
    });
    worker->start();
}

void WbRuntimePanel::startDetection(bool force)
{
    if (!m_runtime || m_busy || m_worker)
        return;
    if (!force && m_runtime->isConfigured()) {
        syncFieldsFromRuntime();
        refreshStatusFromRuntime();
        clearDirty();
        return;
    }

#ifdef Q_OS_WIN
    beginWork(m_runtime->config(), true,
              QStringLiteral("Checking WSL for OpenFOAM…"),
              QStringLiteral("Searching your WSL distributions for an installed OpenFOAM environment."),
              QStringLiteral("Checking WSL…"));
#else
    beginWork(m_runtime->config(), true,
              QStringLiteral("Checking for OpenFOAM…"),
              QStringLiteral("Searching for an OpenFOAM environment in your shell."),
              QStringLiteral("Checking OpenFOAM…"));
#endif
}

void WbRuntimePanel::applyFromFields()
{
    if (!m_runtime || m_busy || m_worker)
        return;
    const WbRuntime::Config cfg = configFromFields();
    beginWork(cfg, false,
              QStringLiteral("Testing runtime…"),
              QStringLiteral("Verifying %1 and checking for blockMesh.").arg(environmentLine(cfg)),
              QStringLiteral("Testing runtime…"));
}

void WbRuntimePanel::onProgress(const QString &text)
{
    if (!m_busy)
        return;
    m_statusTitle = text;
    m_statusTitleLabel->setText(text);
}

void WbRuntimePanel::handleOutcome(const DetectionOutcome &outcome)
{
    m_attempted = true;
    m_busy = false;

    if (!outcome.distros.isEmpty() && m_distroCombo) {
        QSignalBlocker blocker(m_distroCombo);
        const QString keep = m_distroCombo->currentText().trimmed();
        m_distroCombo->clear();
        m_distroCombo->addItems(outcome.distros);
        if (!outcome.config.distro.trimmed().isEmpty() && m_distroCombo->findText(outcome.config.distro.trimmed()) < 0)
            m_distroCombo->addItem(outcome.config.distro.trimmed());
        if (!keep.isEmpty()) {
            if (m_distroCombo->findText(keep) < 0)
                m_distroCombo->addItem(keep);
            m_distroCombo->setCurrentText(keep);
        }
    }

    setFieldsEnabled(true);

    if (outcome.ok) {
        WbRuntime::Config cfg = outcome.config;
        cfg.configured = true;
        if (cfg.displayName.trimmed().isEmpty())
            cfg.displayName = displayNameFor(outcome.details, cfg.bashrc);
        m_runtime->setConfig(cfg);
        m_runtime->saveSettings();

        m_lastError.clear();
        m_statusTitle = cfg.displayName;
        m_statusDetail = environmentLine(cfg) + QStringLiteral(" · blockMesh ready");
        m_statusTitleLabel->setText(m_statusTitle);
        m_statusTextLabel->setText(m_statusDetail);
        applyStatusStyle(QStringLiteral("ok"), QStringLiteral("#1E9B6A"));
        syncFieldsFromRuntime();
        clearDirty();

        emit stateChanged();
        emit detectionFinished(true, cfg.displayName + QStringLiteral("  ·  ") + m_statusDetail);
        return;
    }

    m_lastError = outcome.error.trimmed();
    if (m_lastError.isEmpty())
        m_lastError = QStringLiteral("No OpenFOAM environment was detected.");

    const bool stillReady = m_runtime && m_runtime->isConfigured();
    if (stillReady) {
        m_statusTitle = m_runtime->statusText();
        m_statusDetail = QStringLiteral("Test failed — the previous connection was kept.\n") + m_lastError;
        applyStatusStyle(QStringLiteral("warn"), QStringLiteral("#D98A00"));
    } else {
        m_statusTitle = QStringLiteral("OpenFOAM not detected");
        m_statusDetail = m_lastError;
        applyStatusStyle(QStringLiteral("warn"), QStringLiteral("#D98A00"));
    }
    m_statusTitleLabel->setText(m_statusTitle);
    m_statusTextLabel->setText(m_statusDetail);

    if (!outcome.autoMode) {
        m_dirty = true;
        m_dirtyLabel->setText(stillReady
            ? QStringLiteral("Not applied — the previous connection was kept. Edit and test again.")
            : QStringLiteral("Not applied — check the values above, then test again."));
        m_dirtyLabel->show();
    } else {
        clearDirty();
    }

    emit stateChanged();
    emit detectionFinished(false, m_lastError);
}
