#ifndef WBNEWCASEDIALOG_H
#define WBNEWCASEDIALOG_H

#include <QDialog>
#include <QVector>

class QLabel;
class QLineEdit;
class QPushButton;
class TemplateCard;

// Pre-processing entry point: choose a v2606 template, name the case and
// materialise the full OpenFOAM case directory from embedded resources.
class WbNewCaseDialog : public QDialog
{
    Q_OBJECT

public:
    explicit WbNewCaseDialog(QWidget *parent = nullptr);

    QString createdCasePath() const { return m_createdPath; }
    QString selectedTemplate() const { return m_templateId; }
    static bool copyTemplateTo(const QString &templateId, const QString &targetDir, QString *error = nullptr);

private slots:
    void browseLocation();
    void validate();
    void createCase();

private:
    void selectTemplate(const QString &id);

    QString m_templateId = QStringLiteral("cavity");
    QString m_createdPath;
    bool m_nameEdited = false;
    bool m_updatingName = false;

    QLabel *m_errorLabel = nullptr;
    QLabel *m_targetPreview = nullptr;
    QLineEdit *m_nameEdit = nullptr;
    QLineEdit *m_locationEdit = nullptr;
    QPushButton *m_createBtn = nullptr;
    QVector<TemplateCard*> m_cards;
};

#endif // WBNEWCASEDIALOG_H
