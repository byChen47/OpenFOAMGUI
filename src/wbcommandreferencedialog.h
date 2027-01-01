#ifndef WBCOMMANDREFERENCEDIALOG_H
#define WBCOMMANDREFERENCEDIALOG_H

#include <QDialog>
#include <QString>

class QLabel;
class QLineEdit;
class QPushButton;
class QTreeWidget;

// Searchable reference of common OpenFOAM utilities, solvers, Allrun helpers
// and shell built-ins.  Double-clicking a row (or pressing Insert) hands the
// command name back to the caller, which places it in the console input.
class WbCommandReferenceDialog : public QDialog
{
    Q_OBJECT

public:
    explicit WbCommandReferenceDialog(QWidget *parent = nullptr);

    // Empty unless the dialog was accepted with a command selected.
    QString chosenCommand() const { return m_chosen; }

private slots:
    void applyFilter();
    void updateSelection();
    void insertSelected();
    void focusFirstResult();

private:
    void populate();

    QLineEdit *m_search = nullptr;
    QTreeWidget *m_tree = nullptr;
    QLabel *m_count = nullptr;
    QLabel *m_empty = nullptr;
    QPushButton *m_insert = nullptr;
    QString m_chosen;
    int m_total = 0;
};

#endif // WBCOMMANDREFERENCEDIALOG_H
