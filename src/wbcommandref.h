#ifndef WBCOMMANDREF_H
#define WBCOMMANDREF_H

#include <QString>
#include <QStringList>
#include <QVector>

// One entry in the searchable OpenFOAM command reference.  The same data
// drives the Command Reference dialog, the console Tab completion popup and
// the command descriptions shown while cycling completions.
struct WbCommandRef
{
    QString name;        // Executable or shell command typed in the console
    QString usage;       // Short usage line with the most useful options
    QString category;    // Mesh, Parallel, Solver, Post, Utility, Script, Shell
    QString summary;     // One-line explanation
    QStringList options; // Useful flags for this command
};

namespace WbCommandReference
{
    // Common v2606 utilities, classic solvers, script helpers and shell
    // builtins, in presentation order.
    const QVector<WbCommandRef> &commands();

    // Look up a command by executable name (case-sensitive).  nullptr if unknown.
    const WbCommandRef *find(const QString &name);

    // Flags that make sense after `command` (includes shared OpenFOAM flags).
    // Unknown commands still get the generic OpenFOAM flags.
    QStringList optionsFor(const QString &command);

    // Flags shared by most OpenFOAM executables.
    QStringList genericOptions();
}

#endif // WBCOMMANDREF_H
