#ifndef WBRUNPANEL_H
#define WBRUNPANEL_H

#include <QColor>
#include <QList>
#include <QStringList>
#include <QWidget>

#include "wbcase.h"

class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QLabel;
class QPlainTextEdit;
class QPushButton;
class QSpinBox;

// Right-hand "Run Setup" sheet. Configuration lives in editable controls;
// nothing is written back to the case until the user explicitly applies it.
class WbRunPanel : public QWidget
{
    Q_OBJECT

public:
    explicit WbRunPanel(QWidget *parent = nullptr);

    void setCase(const WbCase::CaseInfo &info);
    // Refresh disk-derived state for the same case without discarding the
    // user's Run Setup edits or workflow selection (used after runs, Apply and
    // case refreshes).  Falls back to setCase() for a different case.
    void refreshCaseInfo(const WbCase::CaseInfo &info, bool syncDisk = true);
    void clearCase();
    void setRuntimeInfo(const QString &status, bool configured, const QString &hint = QString(),
                        bool busy = false);
    void setRunning(bool running);
    void setStatusLine(const QString &text);
    void markApplied();
    bool isDirty() const { return m_dirty; }

    QString application() const;
    int cores() const;
    bool isParallel() const;
    QString startFrom() const;
    double endTime() const;
    double deltaT() const;
    int writeInterval() const;

    bool stepBlockMesh() const;
    bool stepCheckMesh() const;
    bool stepDecompose() const;
    bool stepSolve() const;
    bool stepReconstruct() const;
    bool stepPostProcess() const;

    QStringList pipelineCommands() const;
    QString solverCommand() const;

signals:
    void runWorkflowRequested();
    void runSolverRequested();
    void stopRequested();
    void applySettingsRequested();
    void configureRuntimeRequested();

private slots:
    void onSettingsChanged();

private:
    QWidget *makeCard(const QString &title, const QString &icon, const QColor &color);
    void refreshSolverDescription();
    void refreshStates();
    void updatePreview();
    void loadDiskSettings(const WbCase::CaseInfo &info);
    void loadFromInfo(const WbCase::CaseInfo &info);

    WbCase::CaseInfo m_info;
    bool m_hasCase = false;
    bool m_running = false;
    bool m_loading = false;
    bool m_dirty = false;

    QComboBox *m_appCombo = nullptr;
    QLabel *m_solverDesc = nullptr;
    QCheckBox *m_parallelCheck = nullptr;
    QSpinBox *m_coresSpin = nullptr;
    QComboBox *m_startCombo = nullptr;
    QDoubleSpinBox *m_endSpin = nullptr;
    QDoubleSpinBox *m_deltaSpin = nullptr;
    QSpinBox *m_writeSpin = nullptr;
    QPushButton *m_applyBtn = nullptr;
    QCheckBox *m_meshCheck = nullptr;
    QCheckBox *m_checkCheck = nullptr;
    QCheckBox *m_decomposeCheck = nullptr;
    QCheckBox *m_solveCheck = nullptr;
    QCheckBox *m_reconstructCheck = nullptr;
    QCheckBox *m_postCheck = nullptr;
    QPlainTextEdit *m_preview = nullptr;
    QLabel *m_runtimeLabel = nullptr;
    QPushButton *m_configureBtn = nullptr;
    QPushButton *m_runWorkflowBtn = nullptr;
    QPushButton *m_runSolverBtn = nullptr;
    QPushButton *m_stopBtn = nullptr;
    QLabel *m_statusLabel = nullptr;
    QWidget *m_content = nullptr;
    QList<QWidget*> m_editWidgets;
};

#endif // WBRUNPANEL_H
