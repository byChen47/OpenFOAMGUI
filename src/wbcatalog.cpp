#include "wbcatalog.h"

namespace WbCatalog
{

const QVector<WbCommandDef> &commands()
{
    static const QVector<WbCommandDef> list = {
        {
            QStringLiteral("blockMesh"),
            QStringLiteral("Generate Mesh"),
            QStringLiteral("blockMesh"),
            QString(),
            QStringLiteral("Generate the base mesh from system/blockMeshDict."),
            QStringLiteral("Mesh"),
            QStringLiteral("mesh"),
            QStringLiteral("system/blockMeshDict"),
            true
        },
        {
            QStringLiteral("snappyHexMesh"),
            QStringLiteral("Snappy Hex Mesh"),
            QStringLiteral("snappyHexMesh"),
            QStringLiteral("-overwrite"),
            QStringLiteral("Snap an STL surface onto the block mesh and add boundary layers."),
            QStringLiteral("Mesh"),
            QStringLiteral("snappy"),
            QStringLiteral("system/snappyHexMeshDict"),
            true
        },
        {
            QStringLiteral("surfaceFeatureExtract"),
            QStringLiteral("Extract Features"),
            QStringLiteral("surfaceFeatureExtract"),
            QString(),
            QStringLiteral("Extract surface features for snappyHexMesh from constant/triSurface."),
            QStringLiteral("Mesh"),
            QStringLiteral("surface"),
            QStringLiteral("system/surfaceFeatureExtractDict"),
            true
        },
        {
            QStringLiteral("checkMesh"),
            QStringLiteral("Check Mesh"),
            QStringLiteral("checkMesh"),
            QString(),
            QStringLiteral("Check topology and quality of constant/polyMesh."),
            QStringLiteral("Mesh"),
            QStringLiteral("check"),
            QStringLiteral("constant/polyMesh/points"),
            true
        },
        {
            QStringLiteral("renumberMesh"),
            QStringLiteral("Renumber Mesh"),
            QStringLiteral("renumberMesh"),
            QStringLiteral("-overwrite"),
            QStringLiteral("Renumber cells and faces to improve matrix bandwidth."),
            QStringLiteral("Mesh"),
            QStringLiteral("renumber"),
            QStringLiteral("constant/polyMesh/points"),
            true
        },
        {
            QStringLiteral("topoSet"),
            QStringLiteral("TopoSet"),
            QStringLiteral("topoSet"),
            QString(),
            QStringLiteral("Create cell, face and point zones from system/topoSetDict."),
            QStringLiteral("Prepare"),
            QStringLiteral("select"),
            QStringLiteral("system/topoSetDict"),
            false
        },
        {
            QStringLiteral("setFields"),
            QStringLiteral("Set Fields"),
            QStringLiteral("setFields"),
            QString(),
            QStringLiteral("Initialise field regions from system/setFieldsDict."),
            QStringLiteral("Prepare"),
            QStringLiteral("field"),
            QStringLiteral("system/setFieldsDict"),
            false
        },
        {
            QStringLiteral("createPatch"),
            QStringLiteral("Create Patch"),
            QStringLiteral("createPatch"),
            QStringLiteral("-overwrite"),
            QStringLiteral("Create or modify patches from system/createPatchDict."),
            QStringLiteral("Mesh"),
            QStringLiteral("patch"),
            QStringLiteral("system/createPatchDict"),
            true
        },
        {
            QStringLiteral("decomposePar"),
            QStringLiteral("Decompose for Parallel"),
            QStringLiteral("decomposePar"),
            QString(),
            QStringLiteral("Decompose the mesh into processor directories using system/decomposeParDict."),
            QStringLiteral("Parallel"),
            QStringLiteral("parallel"),
            QStringLiteral("system/decomposeParDict"),
            true
        },
        {
            QStringLiteral("reconstructPar"),
            QStringLiteral("Reconstruct Parallel Results"),
            QStringLiteral("reconstructPar"),
            QString(),
            QStringLiteral("Reconstruct fields from processor directories into the case."),
            QStringLiteral("Parallel"),
            QStringLiteral("merge"),
            QString(),
            true
        },
        {
            QStringLiteral("postProcess"),
            QStringLiteral("Run Post-Processing"),
            QStringLiteral("postProcess"),
            QStringLiteral("-latestTime"),
            QStringLiteral("Execute the function objects configured in system/controlDict."),
            QStringLiteral("Post"),
            QStringLiteral("chart"),
            QStringLiteral("system/controlDict"),
            true
        },
        {
            QStringLiteral("foamToVTK"),
            QStringLiteral("Export VTK"),
            QStringLiteral("foamToVTK"),
            QStringLiteral("-latestTime"),
            QStringLiteral("Write the latest fields as VTK data for external viewers."),
            QStringLiteral("Post"),
            QStringLiteral("export"),
            QStringLiteral("system/controlDict"),
            true
        },
        {
            QStringLiteral("paraFoam"),
            QStringLiteral("Open ParaView"),
            QStringLiteral("paraFoam"),
            QString(),
            QStringLiteral("Launch ParaView on the current case (requires a ParaView runtime)."),
            QStringLiteral("Post"),
            QStringLiteral("view"),
            QStringLiteral("system/controlDict"),
            true
        }
    };
    return list;
}

const WbCommandDef *command(const QString &id)
{
    const QString key = id.trimmed();
    if (key.isEmpty())
        return nullptr;

    const auto &list = commands();
    for (const auto &def : list) {
        if (def.id == key)
            return &def;
    }
    return nullptr;
}

const QVector<WbSolverDef> &solvers()
{
    static const QVector<WbSolverDef> list = {
        {
            QStringLiteral("icoFoam"),
            QStringLiteral("Incompressible · transient laminar"),
            QStringLiteral("Transient incompressible laminar flow solved with PISO. Ideal for the lid-driven cavity.")
        },
        {
            QStringLiteral("pisoFoam"),
            QStringLiteral("Incompressible · transient"),
            QStringLiteral("Transient incompressible solver using PISO, with laminar or turbulent closure.")
        },
        {
            QStringLiteral("pimpleFoam"),
            QStringLiteral("Incompressible · transient"),
            QStringLiteral("Transient incompressible solver using PIMPLE, suitable for larger time steps.")
        },
        {
            QStringLiteral("simpleFoam"),
            QStringLiteral("Incompressible · steady"),
            QStringLiteral("Steady-state incompressible RANS solver using SIMPLE.")
        },
        {
            QStringLiteral("nonNewtonianIcoFoam"),
            QStringLiteral("Incompressible · transient non-Newtonian"),
            QStringLiteral("Transient incompressible flow with a non-Newtonian viscosity model.")
        },
        {
            QStringLiteral("rhoSimpleFoam"),
            QStringLiteral("Compressible · steady"),
            QStringLiteral("Steady compressible RANS solver using SIMPLE.")
        },
        {
            QStringLiteral("rhoPimpleFoam"),
            QStringLiteral("Compressible · transient"),
            QStringLiteral("Transient compressible solver for turbulent or laminar flow using PIMPLE.")
        },
        {
            QStringLiteral("rhoCentralFoam"),
            QStringLiteral("Compressible · transient"),
            QStringLiteral("Density-based compressible solver using central Kurganov-Tadmor schemes.")
        },
        {
            QStringLiteral("interFoam"),
            QStringLiteral("Multiphase · VOF transient"),
            QStringLiteral("Two-phase interface capturing solver using the volume-of-fluid method.")
        },
        {
            QStringLiteral("interIsoFoam"),
            QStringLiteral("Multiphase · VOF isoAdvector"),
            QStringLiteral("Two-phase VOF solver using the isoAdvector interface reconstruction.")
        },
        {
            QStringLiteral("multiphaseInterFoam"),
            QStringLiteral("Multiphase · VOF transient"),
            QStringLiteral("Multi-phase volume-of-fluid solver for more than two incompressible fluids.")
        },
        {
            QStringLiteral("buoyantSimpleFoam"),
            QStringLiteral("Heat transfer · steady"),
            QStringLiteral("Steady compressible buoyancy-driven solver for heat transfer and ventilation.")
        },
        {
            QStringLiteral("buoyantPimpleFoam"),
            QStringLiteral("Heat transfer · transient"),
            QStringLiteral("Transient compressible buoyancy-driven solver for heat transfer and ventilation.")
        },
        {
            QStringLiteral("chtMultiRegionFoam"),
            QStringLiteral("Heat transfer · conjugate"),
            QStringLiteral("Conjugate heat transfer solver for multiple fluid and solid regions.")
        },
        {
            QStringLiteral("scalarTransportFoam"),
            QStringLiteral("Scalar transport · transient"),
            QStringLiteral("Transient solver for passive scalar transport on a prescribed velocity field.")
        },
        {
            QStringLiteral("potentialFoam"),
            QStringLiteral("Basic · potential flow"),
            QStringLiteral("Potential flow solver, commonly used to initialise velocity and pressure fields.")
        }
    };
    return list;
}

QStringList solverNames()
{
    QStringList names;
    const auto &list = solvers();
    names.reserve(list.size());
    for (const auto &solver : list)
        names.append(solver.name);
    return names;
}

QString solverDescription(const QString &name)
{
    const QString key = name.trimmed();
    const auto &list = solvers();
    for (const auto &solver : list) {
        if (solver.name == key)
            return solver.description;
    }
    return QStringLiteral("OpenFOAM solver executable (not in the built-in v2606 catalogue).");
}

QString commandForSolver(const QString &solver, int cores)
{
    const QString name = solver.trimmed();
    if (name.isEmpty())
        return QString();

    if (cores <= 1)
        return name;

    return QStringLiteral("mpirun -np %1 %2 -parallel").arg(cores).arg(name);
}

QStringList pipelineCommands(bool blockMesh,
                             bool checkMesh,
                             bool decompose,
                             bool solve,
                             bool reconstruct,
                             bool postProcess,
                             const QString &solver,
                             int cores)
{
    QStringList steps;
    const QString solverName = solver.trimmed();

    if (blockMesh) {
        if (const auto *def = command(QStringLiteral("blockMesh")))
            steps.append(def->commandLine());
        else
            steps.append(QStringLiteral("blockMesh"));
    }

    if (checkMesh) {
        if (const auto *def = command(QStringLiteral("checkMesh")))
            steps.append(def->commandLine());
        else
            steps.append(QStringLiteral("checkMesh"));
    }

    // A parallel solve requires a decomposed mesh.  If the user asked for a
    // parallel solver without ticking "Decompose", add decomposePar anyway.
    const bool parallelSolve = solve && cores > 1;
    if (decompose || parallelSolve)
        steps.append(QStringLiteral("decomposePar"));

    if (solve && !solverName.isEmpty())
        steps.append(commandForSolver(solverName, cores));

    if (reconstruct)
        steps.append(QStringLiteral("reconstructPar"));

    if (postProcess) {
        if (const auto *def = command(QStringLiteral("postProcess")))
            steps.append(def->commandLine());
        else
            steps.append(QStringLiteral("postProcess -latestTime"));
    }

    return steps;
}

} // namespace WbCatalog
