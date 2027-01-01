#include "wbnewcasedialog.h"
#include "wbtheme.h"

#include <QButtonGroup>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFrame>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMouseEvent>
#include <QPushButton>
#include <QRegularExpression>
#include <QSettings>
#include <QStandardPaths>
#include <QStyle>
#include <QVBoxLayout>

#include <functional>

namespace
{
struct TemplateInfo
{
    QString id;
    QString title;
    QString tag;
    QString description;
    QString meta;
    QString icon;
    QColor color;
    QString defaultName;
};

const QVector<TemplateInfo> &templates()
{
    static const QVector<TemplateInfo> list = {
        { QStringLiteral("cavity"), QStringLiteral("Lid-driven cavity"), QStringLiteral("TRANSIENT · LAMINAR"),
          QStringLiteral("A classic 20 × 20 lid-driven cavity with a moving top wall. Ideal for a first icoFoam run."),
          QStringLiteral("icoFoam  ·  ready to mesh"), QStringLiteral("cube"), WbTheme::Accent, QStringLiteral("lidDrivenCavity") },
        { QStringLiteral("channel"), QStringLiteral("Plane channel"), QStringLiteral("STEADY · LAMINAR"),
          QStringLiteral("Developing channel flow with inlet, outlet and no-slip walls, set up for simpleFoam."),
          QStringLiteral("simpleFoam  ·  ready to mesh"), QStringLiteral("wind"), QColor(0x7B, 0x61, 0xE8), QStringLiteral("planeChannel") },
        { QStringLiteral("blank"), QStringLiteral("Blank skeleton"), QStringLiteral("STARTER · EDITABLE"),
          QStringLiteral("A minimal case layout to shape yourself: dictionaries, fields and placeholder patch names."),
          QStringLiteral("skeleton  ·  edit before running"), QStringLiteral("file-code"), QColor(0x59, 0x6E, 0x88), QStringLiteral("newCase") }
    };
    return list;
}

}

class TemplateCard : public QFrame
{
public:
    TemplateCard(const TemplateInfo &info, QWidget *parent = nullptr)
        : QFrame(parent), m_id(info.id)
    {
        setObjectName(QStringLiteral("WbTemplateCard"));
        setAttribute(Qt::WA_Hover, true);
        setCursor(Qt::PointingHandCursor);
        setFixedSize(230, 188);
        setProperty("selected", false);
        setAccessibleName(info.title);
        setToolTip(info.description);

        auto *v = new QVBoxLayout(this);
        v->setContentsMargins(15, 13, 15, 13);
        v->setSpacing(4);

        auto *top = new QHBoxLayout();
        top->setSpacing(8);
        auto *iconLabel = new QLabel(this);
        iconLabel->setPixmap(WbTheme::pixmap(info.icon, info.color, 26, devicePixelRatioF()));
        top->addWidget(iconLabel);
        top->addStretch(1);
        m_check = new QLabel(this);
        m_check->setPixmap(WbTheme::pixmap(QStringLiteral("check-circle"), WbTheme::Accent, 19, devicePixelRatioF()));
        m_check->setVisible(false);
        top->addWidget(m_check, 0, Qt::AlignTop);
        v->addLayout(top);
        v->addSpacing(5);

        auto *title = new QLabel(info.title, this);
        title->setObjectName(QStringLiteral("WbTemplateTitle"));
        v->addWidget(title);
        auto *tag = new QLabel(info.tag, this);
        tag->setObjectName(QStringLiteral("WbTemplateTag"));
        v->addWidget(tag);
        v->addSpacing(3);
        auto *desc = new QLabel(info.description, this);
        desc->setObjectName(QStringLiteral("WbTemplateDesc"));
        desc->setWordWrap(true);
        desc->setAlignment(Qt::AlignLeft | Qt::AlignTop);
        v->addWidget(desc, 1);
        auto *meta = new QLabel(info.meta, this);
        meta->setObjectName(QStringLiteral("WbTemplateMeta"));
        v->addWidget(meta);
    }

    QString id() const { return m_id; }
    void setSelectedState(bool on)
    {
        setProperty("selected", on);
        m_check->setVisible(on);
        style()->unpolish(this);
        style()->polish(this);
        update();
    }
    std::function<void()> onClick;

protected:
    void mousePressEvent(QMouseEvent *e) override
    {
        if (e->button() == Qt::LeftButton && onClick) onClick();
        QFrame::mousePressEvent(e);
    }
    void keyPressEvent(QKeyEvent *e) override
    {
        if ((e->key() == Qt::Key_Return || e->key() == Qt::Key_Space) && onClick) {
            onClick();
            e->accept();
            return;
        }
        QFrame::keyPressEvent(e);
    }

private:
    QString m_id;
    QLabel *m_check = nullptr;
};

WbNewCaseDialog::WbNewCaseDialog(QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle(QStringLiteral("New OpenFOAM Case"));
    setModal(true);
    setMinimumSize(790, 610);
    resize(820, 620);
    setStyleSheet(WbTheme::styleSheet());

    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(30, 26, 30, 22);
    root->setSpacing(12);

    // Header
    auto *head = new QHBoxLayout();
    head->setSpacing(12);
    auto *logo = new QLabel(this);
    logo->setPixmap(WbTheme::logo(40, devicePixelRatioF()));
    head->addWidget(logo, 0, Qt::AlignTop);
    auto *headText = new QVBoxLayout();
    headText->setSpacing(2);
    auto *title = new QLabel(QStringLiteral("Create a new simulation"), this);
    title->setObjectName(QStringLiteral("WbDialogTitle"));
    headText->addWidget(title);
    auto *subtitle = new QLabel(QStringLiteral("Start from a verified OpenFOAM v2606 (ESI) template. Every file is written locally and stays fully editable."), this);
    subtitle->setObjectName(QStringLiteral("WbDialogSubtitle"));
    subtitle->setWordWrap(true);
    headText->addWidget(subtitle);
    head->addLayout(headText, 1);
    root->addLayout(head);
    root->addSpacing(4);

    auto *tplLabel = new QLabel(QStringLiteral("TEMPLATE"), this);
    tplLabel->setObjectName(QStringLiteral("WbPanelEyebrow"));
    root->addWidget(tplLabel);
    auto *cards = new QHBoxLayout();
    cards->setSpacing(12);
    for (const TemplateInfo &info : templates()) {
        auto *card = new TemplateCard(info, this);
        card->onClick = [this, id = info.id]() { selectTemplate(id); };
        m_cards.append(card);
        cards->addWidget(card);
    }
    cards->addStretch(1);
    root->addLayout(cards);
    root->addSpacing(2);

    auto *locLabel = new QLabel(QStringLiteral("CASE LOCATION"), this);
    locLabel->setObjectName(QStringLiteral("WbPanelEyebrow"));
    root->addWidget(locLabel);

    auto *form = new QVBoxLayout();
    form->setSpacing(8);

    auto *nameRow = new QHBoxLayout();
    nameRow->setSpacing(8);
    auto *nameLabel = new QLabel(QStringLiteral("Case name"), this);
    nameLabel->setObjectName(QStringLiteral("WbFieldLabel"));
    nameLabel->setFixedWidth(86);
    m_nameEdit = new QLineEdit(this);
    m_nameEdit->setPlaceholderText(QStringLiteral("lidDrivenCavity"));
    m_nameEdit->setText(QStringLiteral("lidDrivenCavity"));
    m_nameEdit->setFixedHeight(34);
    nameRow->addWidget(nameLabel);
    nameRow->addWidget(m_nameEdit, 1);
    form->addLayout(nameRow);

    auto *locationRow = new QHBoxLayout();
    locationRow->setSpacing(8);
    auto *locName = new QLabel(QStringLiteral("Parent folder"), this);
    locName->setObjectName(QStringLiteral("WbFieldLabel"));
    locName->setFixedWidth(86);
    m_locationEdit = new QLineEdit(this);
    m_locationEdit->setFixedHeight(34);
    QString defaultLocation = QSettings().value(QStringLiteral("workbench/newCaseDir")).toString();
    if (defaultLocation.isEmpty()) {
        QString docs = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
        if (docs.isEmpty()) docs = QDir::homePath();
        defaultLocation = QDir(docs).filePath(QStringLiteral("OpenFOAM Cases"));
    }
    m_locationEdit->setText(QDir::toNativeSeparators(defaultLocation));
    auto *browse = new QPushButton(QStringLiteral("Browse…"), this);
    browse->setIcon(WbTheme::icon(QStringLiteral("folder-open"), QColor(0x3C, 0x5A, 0x7E), 15));
    browse->setIconSize(QSize(15, 15));
    browse->setFixedHeight(34);
    browse->setCursor(Qt::PointingHandCursor);
    locationRow->addWidget(locName);
    locationRow->addWidget(m_locationEdit, 1);
    locationRow->addWidget(browse);
    form->addLayout(locationRow);
    root->addLayout(form);

    auto *previewRow = new QHBoxLayout();
    previewRow->setSpacing(8);
    auto *previewLabel = new QLabel(QStringLiteral("Creates"), this);
    previewLabel->setObjectName(QStringLiteral("WbFieldLabel"));
    previewLabel->setFixedWidth(86);
    m_targetPreview = new QLabel(this);
    m_targetPreview->setObjectName(QStringLiteral("WbDialogNote"));
    m_targetPreview->setTextInteractionFlags(Qt::TextSelectableByMouse);
    m_targetPreview->setWordWrap(true);
    previewRow->addWidget(previewLabel, 0, Qt::AlignTop);
    previewRow->addWidget(m_targetPreview, 1);
    root->addLayout(previewRow);

    m_errorLabel = new QLabel(this);
    m_errorLabel->setObjectName(QStringLiteral("WbErrorLabel"));
    m_errorLabel->setWordWrap(true);
    m_errorLabel->setMinimumHeight(18);
    root->addWidget(m_errorLabel);
    root->addStretch(1);

    auto *foot = new QHBoxLayout();
    auto *note = new QLabel(QStringLiteral("No OpenFOAM installation is required to create the case files. The runtime is only used when you run commands."), this);
    note->setObjectName(QStringLiteral("WbDialogNote"));
    note->setWordWrap(true);
    foot->addWidget(note, 1);
    auto *cancel = new QPushButton(QStringLiteral("Cancel"), this);
    cancel->setMinimumWidth(88);
    cancel->setFixedHeight(34);
    cancel->setCursor(Qt::PointingHandCursor);
    m_createBtn = new QPushButton(QStringLiteral("Create case"), this);
    m_createBtn->setProperty("variant", QStringLiteral("primary"));
    m_createBtn->setIcon(WbTheme::icon(QStringLiteral("new-case"), QColor(Qt::white), 15));
    m_createBtn->setIconSize(QSize(15, 15));
    m_createBtn->setMinimumWidth(124);
    m_createBtn->setFixedHeight(34);
    m_createBtn->setCursor(Qt::PointingHandCursor);
    m_createBtn->setDefault(true);
    foot->addWidget(cancel);
    foot->addWidget(m_createBtn);
    root->addLayout(foot);

    connect(browse, &QPushButton::clicked, this, &WbNewCaseDialog::browseLocation);
    connect(cancel, &QPushButton::clicked, this, &QDialog::reject);
    connect(m_createBtn, &QPushButton::clicked, this, &WbNewCaseDialog::createCase);
    connect(m_nameEdit, &QLineEdit::textChanged, this, [this](const QString &) {
        if (!m_updatingName) m_nameEdited = true;
        validate();
    });
    connect(m_locationEdit, &QLineEdit::textChanged, this, [this](const QString &) { validate(); });

    selectTemplate(QStringLiteral("cavity"));
    validate();
    m_nameEdit->setFocus();
    m_nameEdit->selectAll();
}

void WbNewCaseDialog::selectTemplate(const QString &id)
{
    m_templateId = id;
    for (TemplateCard *card : m_cards) {
        const bool on = card->id() == id;
        card->setSelectedState(on);
    }
    for (const TemplateInfo &t : templates()) {
        if (t.id == id) {
            if (!m_nameEdited) {
                m_updatingName = true;
                m_nameEdit->setText(t.defaultName);
                m_updatingName = false;
            }
            break;
        }
    }
    validate();
}

void WbNewCaseDialog::browseLocation()
{
    const QString start = QDir::fromNativeSeparators(m_locationEdit->text().trimmed());
    QString dir = QFileDialog::getExistingDirectory(this, QStringLiteral("Choose parent folder"),
        QDir(start).exists() ? start : QDir::homePath(),
        QFileDialog::ShowDirsOnly | QFileDialog::DontResolveSymlinks);
    if (!dir.isEmpty()) m_locationEdit->setText(QDir::toNativeSeparators(dir));
}

void WbNewCaseDialog::validate()
{
    const QString name = m_nameEdit->text().trimmed();
    const QString loc = QDir::fromNativeSeparators(m_locationEdit->text().trimmed());
    QString error;
    if (name.isEmpty()) {
        error = QStringLiteral("Enter a case name.");
    } else if (!QRegularExpression(QStringLiteral("^[A-Za-z0-9][A-Za-z0-9_.-]*$")).match(name).hasMatch()
               || name == QStringLiteral(".") || name == QStringLiteral("..")) {
        error = QStringLiteral("Use letters, digits, dots, dashes or underscores; start with a letter or digit.");
    } else if (loc.isEmpty()) {
        error = QStringLiteral("Choose a parent folder for the case.");
    } else {
        const QString target = QDir(loc).filePath(name);
        if (QFileInfo::exists(target)) {
            error = QStringLiteral("A folder named \"%1\" already exists there. Choose another name or location.").arg(name);
        } else {
            m_targetPreview->setText(QDir::toNativeSeparators(target));
        }
    }
    if (error.isEmpty()) {
        if (m_targetPreview->text().isEmpty()) m_targetPreview->setText(QDir::toNativeSeparators(QDir(loc).filePath(name)));
    } else {
        m_targetPreview->setText(QStringLiteral("—"));
    }
    m_errorLabel->setText(error);
    m_createBtn->setEnabled(error.isEmpty());
}

bool WbNewCaseDialog::copyTemplateTo(const QString &templateId, const QString &targetDir, QString *error)
{
    const QString sourceRoot = QStringLiteral(":/templates/") + templateId;
    if (!QDir(sourceRoot).exists()) {
        if (error) *error = QStringLiteral("Template resources for \"%1\" were not found in the application.").arg(templateId);
        return false;
    }
    QDir target(targetDir);
    if (target.exists()) {
        if (error) *error = QStringLiteral("Target folder already exists: %1").arg(QDir::toNativeSeparators(targetDir));
        return false;
    }
    if (!QDir().mkpath(targetDir)) {
        if (error) *error = QStringLiteral("Could not create the folder: %1").arg(QDir::toNativeSeparators(targetDir));
        return false;
    }
    int copied = 0;
    QDirIterator it(sourceRoot, QDir::Files, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const QString src = it.next();
        const QString rel = QDir(sourceRoot).relativeFilePath(src);
        const QString dst = target.filePath(rel);
        QDir().mkpath(QFileInfo(dst).absolutePath());
        if (!QFile::copy(src, dst)) {
            if (error) *error = QStringLiteral("Could not write %1").arg(QDir::toNativeSeparators(dst));
            QDir(targetDir).removeRecursively();
            return false;
        }
        QFile::setPermissions(dst, QFile::ReadOwner | QFile::WriteOwner | QFile::ReadGroup | QFile::ReadOther);
        ++copied;
    }
    if (copied == 0) {
        if (error) *error = QStringLiteral("Template \"%1\" contains no files.").arg(templateId);
        QDir(targetDir).removeRecursively();
        return false;
    }
    return true;
}

void WbNewCaseDialog::createCase()
{
    validate();
    if (!m_createBtn->isEnabled()) return;
    const QString name = m_nameEdit->text().trimmed();
    const QString loc = QDir::fromNativeSeparators(m_locationEdit->text().trimmed());
    const QString target = QDir(loc).filePath(name);
    QString error;
    if (!QDir().mkpath(loc)) {
        m_errorLabel->setText(QStringLiteral("Could not create the parent folder: %1").arg(QDir::toNativeSeparators(loc)));
        return;
    }
    if (!copyTemplateTo(m_templateId, target, &error)) {
        m_errorLabel->setText(error);
        return;
    }
    m_createdPath = target;
    QSettings().setValue(QStringLiteral("workbench/newCaseDir"), loc);
    accept();
}
