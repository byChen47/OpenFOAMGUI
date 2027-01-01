#ifndef WBSIMULATIONTREE_H
#define WBSIMULATIONTREE_H

#include <QHash>
#include <QSet>
#include <QWidget>

#include "wbcase.h"

class QButtonGroup;
class QLabel;
class QLineEdit;
class QPushButton;
class QStackedWidget;
class QTimer;
class QTreeWidget;
class QTreeWidgetItem;

// Left-hand workspace panel. It hosts the STAR-CCM+ style simulation tree,
// the case file browser, and the settings pages that used to live in the
// right sheet: Runtime, Run Setup and Properties.
class WbSimulationTree : public QWidget
{
    Q_OBJECT

public:
    enum Mode { Simulation, Files, Runtime, RunSetup, Properties };

    explicit WbSimulationTree(QWidget *parent = nullptr);

    void setCase(const WbCase::CaseInfo &info);
    void clearCase();
    void setRuntimePage(QWidget *page);
    void setRunSetupPage(QWidget *page);
    void setPropertiesPage(QWidget *page);
    void setMode(Mode mode);
    void selectNode(const QString &nodeId, bool emitSignal = true);
    QString selectedNode() const { return m_selectedNode; }

signals:
    void nodeSelected(const QString &nodeId);
    void nodeActivated(const QString &nodeId);
    void fileActivated(const QString &filePath);
    void newCaseRequested();
    void refreshRequested();

private slots:
    void onFilterChanged(const QString &text);
    void onSimCurrentChanged(QTreeWidgetItem *current, QTreeWidgetItem *previous);
    void onSimDoubleClicked(QTreeWidgetItem *item, int column);
    void onFileDoubleClicked(QTreeWidgetItem *item, int column);
    void onFileContextMenu(const QPoint &pos);

private:
    QTreeWidgetItem *addNode(QTreeWidgetItem *parent, const QString &text, const QString &status,
                             const QString &icon, const QColor &color, const QString &nodeId,
                             bool bold = false);
    void rebuildSimulation();
    void rebuildFiles();
    // Files tree (v3.8.1): folders are populated lazily on first expansion so
    // large OpenFOAM cases (thousands of postProcessing / time files) open
    // instantly and remain fully scrollable.  No small entry cap truncates
    // the case; the safety limits below are far above realistic cases.
    void populateFileDir(QTreeWidgetItem *parent, const QString &dirPath, int childDepth,
                         bool autoExpandDirs);
    void ensureFileChildren(QTreeWidgetItem *item, bool autoExpandDirs);
    bool fileDirHasVisibleEntries(const QString &dirPath) const;
    void ensureAllFilesLoaded();
    QHash<QString, bool> fileExpansionState() const;
    void restoreFileExpansionState(const QHash<QString, bool> &state);
    // Cheap structural signature of the case directory (paths only, same skip
    // rules as the Files tree).  Polled while a case is open so new time
    // directories / field files show up during a solver run; the poll period
    // is relaxed for large trees.
    QString fileTreeSignature(int *entryCount = nullptr) const;
    void refreshFilesIfChanged(bool force = false);
    void showEmptyTree(QTreeWidget *tree);
    void applyFilter();
    QTreeWidgetItem *findNode(QTreeWidgetItem *parent, const QString &nodeId) const;

    WbCase::CaseInfo m_info;
    Mode m_mode = Simulation;
    QString m_filterText;
    QString m_selectedNode;

    QLabel *m_eyebrow = nullptr;
    QPushButton *m_newBtn = nullptr;
    QPushButton *m_refreshBtn = nullptr;
    QWidget *m_filterBar = nullptr;
    QLineEdit *m_filterEdit = nullptr;
    QPushButton *m_simButton = nullptr;
    QPushButton *m_filesButton = nullptr;
    QPushButton *m_runtimeButton = nullptr;
    QPushButton *m_runButton = nullptr;
    QPushButton *m_propsButton = nullptr;
    QButtonGroup *m_modeGroup = nullptr;
    QStackedWidget *m_stack = nullptr;
    QTreeWidget *m_simTree = nullptr;
    QTreeWidget *m_fileTree = nullptr;
    QTimer *m_filePollTimer = nullptr;
    QString m_fileSignature;
    QHash<QString, bool> m_fileExpansionBeforeFilter;
    bool m_fileFilterActive = false;
    bool m_fileFilterLoaded = false;
    QWidget *m_runtimePage = nullptr;
    QWidget *m_runSetupPage = nullptr;
    QWidget *m_propertiesPage = nullptr;
};

#endif // WBSIMULATIONTREE_H
