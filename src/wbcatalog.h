#ifndef WBCATALOG_H
#define WBCATALOG_H

#include <QString>
#include <QStringList>
#include <QVector>

// ---------------------------------------------------------------------------
// OpenFOAM Workbench — command and solver catalogue
//
// The catalogue is intentionally aligned with the ESI / OpenCFD OpenFOAM-v2606
// distribution that ships with this workspace.  In particular, v2606 exposes
// the classic solver executables (icoFoam, simpleFoam, pimpleFoam, ...) and
// utilities such as blockMesh, checkMesh, snappyHexMesh, decomposePar and
// postProcess.  It does not ship a "foamRun" executable, so that name is not
// offered here.
// ---------------------------------------------------------------------------

struct WbCommandDef
{
    QString id;            // Stable identifier, normally the executable name
    QString title;         // Human readable label shown in the ribbon / palette
    QString executable;    // Executable invoked inside the case directory
    QString args;          // Default arguments (empty when none)
    QString description;   // One-line explanation for the command palette
    QString category;      // Mesh, Prepare, Parallel, Post
    QString icon;          // Semantic icon key understood by the UI
    QString requiresFile;  // Case-relative dictionary that should exist (optional)
    bool    longRunning = false;

    // Complete executable command line, i.e. executable followed by args.
    QString commandLine() const
    {
        return args.trimmed().isEmpty() ? executable
                                        : executable + QLatin1Char(' ') + args.trimmed();
    }
};

struct WbSolverDef
{
    QString name;         // Executable name, e.g. "simpleFoam"
    QString family;       // Short classification, e.g. "Incompressible · steady"
    QString description;  // One-line description
};

namespace WbCatalog
{
    // All built-in commands, in presentation order.
    const QVector<WbCommandDef> &commands();

    // Look up a command by id.  Returns nullptr when unknown.
    const WbCommandDef *command(const QString &id);

    // Solvers commonly used with OpenFOAM-v2606.
    const QVector<WbSolverDef> &solvers();
    QStringList solverNames();

    // Description of a known solver, or a neutral fallback for unknown names.
    QString solverDescription(const QString &name);

    // Build the solver command for a core count.  Serial: "<solver>".
    // Parallel: "mpirun -np <cores> <solver> -parallel".
    QString commandForSolver(const QString &solver, int cores);

    // Build an ordered workflow command list.  The returned strings are
    // self-contained command lines; the runtime adds sourcing and `cd`.
    //
    // Order:
    //   blockMesh -> checkMesh -> decomposePar -> solver -> reconstructPar -> postProcess
    //
    // decomposePar is included when `decompose` is true.  It is also added
    // automatically when a parallel solver is requested and decomposePar was
    // not already requested.  Flags that are false are skipped.
    QStringList pipelineCommands(bool blockMesh,
                                 bool checkMesh,
                                 bool decompose,
                                 bool solve,
                                 bool reconstruct,
                                 bool postProcess,
                                 const QString &solver,
                                 int cores);
}

#endif // WBCATALOG_H
