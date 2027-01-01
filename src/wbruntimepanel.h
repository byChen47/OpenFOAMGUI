#ifndef WBRUNTIMEPANEL_H
#define WBRUNTIMEPANEL_H

#include <QStringList>
#include <QWidget>

#include "wbruntime.h"

class QComboBox;
class QFrame;
class QLabel;
class QLineEdit;
class QPushButton;
class QThread;

// Left-hand Runtime / environment settings page.
//
// On Windows the workbench talks to OpenFOAM directly through WSL.  This panel
// discovers the installed WSL distributions, locates an OpenFOAM bashrc inside
// them, verifies that blockMesh is reachable and keeps the verified runtime in
// the shared WbRuntime configuration.  Every probe runs on a worker thread so
// a cold WSL start never blocks the UI.
class WbRuntimePanel : public QWidget
{
    Q_OBJECT

public:
    explicit WbRuntimePanel(WbRuntime *runtime, QWidget *parent = nullptr);
    ~WbRuntimePanel() override;

    bool isBusy() const { return m_busy; }
    bool hasAttempted() const { return m_attempted; }
    QString statusDetail() const { return m_statusDetail; }

    // Short labels used by the header chip / run panel.
    QString chipStatus() const;
    QString chipDetail() const;

    // Discover OpenFOAM asynchronously.  With force == false an already
    // configured runtime is reused without touching WSL.
    void startDetection(bool force = false);

    // Verify the values currently shown in the form and save them only when
    // the probe succeeds.
    void applyFromFields();

signals:
    void stateChanged();
    void detectionFinished(bool ok, const QString &message);

private:
    struct DetectionOutcome
    {
        bool ok = false;
        bool autoMode = true;
        WbRuntime::Config config;
        QString details;
        QString error;
        QStringList distros;
    };

    void beginWork(const WbRuntime::Config &cfg, bool autoMode,
                   const QString &title, const QString &detail,
                   const QString &chipText);
    void handleOutcome(const DetectionOutcome &outcome);
    void onProgress(const QString &text);

    WbRuntime::Config configFromFields() const;
    void syncFieldsFromRuntime();
    void refreshStatusFromRuntime();
    void applyStatusStyle(const QString &state, const QString &dotColor);
    void setFieldsEnabled(bool enabled);
    void updatePlatformRows();
    void markDirty();
    void clearDirty();

    WbRuntime *m_runtime = nullptr;

    QFrame *m_statusCard = nullptr;
    QLabel *m_statusDot = nullptr;
    QLabel *m_statusTitleLabel = nullptr;
    QLabel *m_statusTextLabel = nullptr;
    QLabel *m_dirtyLabel = nullptr;
    QLabel *m_noteLabel = nullptr;

    QWidget *m_distroRow = nullptr;
    QWidget *m_shellRow = nullptr;
    QComboBox *m_distroCombo = nullptr;
    QLineEdit *m_shellEdit = nullptr;
    QLineEdit *m_bashrcEdit = nullptr;
    QLineEdit *m_nameEdit = nullptr;

    QPushButton *m_detectBtn = nullptr;
    QPushButton *m_applyBtn = nullptr;

    QThread *m_worker = nullptr;
    bool m_busy = false;
    bool m_attempted = false;
    bool m_dirty = false;
    bool m_syncing = false;
    QString m_statusTitle;
    QString m_statusDetail;
    QString m_chipBusyText;
    QString m_lastError;
};

#endif // WBRUNTIMEPANEL_H
