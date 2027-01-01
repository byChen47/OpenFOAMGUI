#include "wbcommandref.h"
#include "wbcatalog.h"

#include <QSet>

namespace
{
QStringList dedupe(QStringList values)
{
    QStringList out;
    QSet<QString> seen;
    for (const QString &value : values) {
        const QString trimmed = value.trimmed();
        if (trimmed.isEmpty() || seen.contains(trimmed))
            continue;
        seen.insert(trimmed);
        out.append(trimmed);
    }
    return out;
}
}

namespace WbCommandReference
{

QStringList genericOptions()
{
    return {
        QStringLiteral("-case"), QStringLiteral("-parallel"), QStringLiteral("-latestTime"),
        QStringLiteral("-time"), QStringLiteral("-overwrite"), QStringLiteral("-noZero"),
        QStringLiteral("-region"), QStringLiteral("-func"), QStringLiteral("-fields"),
        QStringLiteral("-noFunctionObjects"), QStringLiteral("-newTimes"), QStringLiteral("-force"),
        QStringLiteral("-dict"), QStringLiteral("-help"), QStringLiteral("-version")
    };
}

const QVector<WbCommandRef> &commands()
{
    static const QVector<WbCommandRef> list = [] {
        QVector<WbCommandRef> v;
        auto add = [&v](const QString &name, const QString &usage, const QString &category,
                        const QString &summary, const QStringList &options = QStringList()) {
            v.append(WbCommandRef{name, usage, category, summary, options});
        };

        // ── Mesh & preparation ──────────────────────────────────────────
        add(QStringLiteral("blockMesh"),
            QStringLiteral("blockMesh [-case <dir>] [-dict <file>] [-noClean]"),
            QStringLiteral("Mesh"),
            QStringLiteral("Generate a block-structured mesh from system/blockMeshDict."),
            {QStringLiteral("-case"), QStringLiteral("-dict"), QStringLiteral("-noClean"), QStringLiteral("-help")});
        add(QStringLiteral("snappyHexMesh"),
            QStringLiteral("snappyHexMesh [-overwrite] [-parallel] [-case <dir>]"),
            QStringLiteral("Mesh"),
            QStringLiteral("Generate a hex-dominant mesh around STL geometry using system/snappyHexMeshDict."),
            {QStringLiteral("-overwrite"), QStringLiteral("-parallel"), QStringLiteral("-case"), QStringLiteral("-help")});
        add(QStringLiteral("surfaceFeatureExtract"),
            QStringLiteral("surfaceFeatureExtract [-case <dir>]"),
            QStringLiteral("Mesh"),
            QStringLiteral("Extract surface features for snappyHexMesh."),
            {QStringLiteral("-case"), QStringLiteral("-help")});
        add(QStringLiteral("checkMesh"),
            QStringLiteral("checkMesh [-allGeometry] [-allTopology] [-writeSets] [-region <name>]"),
            QStringLiteral("Mesh"),
            QStringLiteral("Check topology and quality of constant/polyMesh."),
            {QStringLiteral("-allGeometry"), QStringLiteral("-allTopology"), QStringLiteral("-writeSets"),
             QStringLiteral("-region"), QStringLiteral("-latestTime"), QStringLiteral("-case"), QStringLiteral("-help")});
        add(QStringLiteral("renumberMesh"),
            QStringLiteral("renumberMesh [-overwrite] [-noFields]"),
            QStringLiteral("Mesh"),
            QStringLiteral("Renumber cells and faces to reduce matrix bandwidth."),
            {QStringLiteral("-overwrite"), QStringLiteral("-noFields"), QStringLiteral("-case"), QStringLiteral("-help")});
        add(QStringLiteral("createPatch"),
            QStringLiteral("createPatch [-overwrite] [-dict <file>]"),
            QStringLiteral("Mesh"),
            QStringLiteral("Create or modify patches from system/createPatchDict."),
            {QStringLiteral("-overwrite"), QStringLiteral("-dict"), QStringLiteral("-case"), QStringLiteral("-help")});
        add(QStringLiteral("topoSet"),
            QStringLiteral("topoSet [-dict <file>] [-noSync]"),
            QStringLiteral("Mesh"),
            QStringLiteral("Create cell, face and point sets/zones from system/topoSetDict."),
            {QStringLiteral("-dict"), QStringLiteral("-noSync"), QStringLiteral("-case"), QStringLiteral("-help")});
        add(QStringLiteral("setFields"),
            QStringLiteral("setFields [-dict <file>] [-noFunctionObjects]"),
            QStringLiteral("Mesh"),
            QStringLiteral("Initialise field regions from system/setFieldsDict."),
            {QStringLiteral("-dict"), QStringLiteral("-noFunctionObjects"), QStringLiteral("-case"), QStringLiteral("-help")});
        add(QStringLiteral("refineMesh"),
            QStringLiteral("refineMesh [-overwrite] [-dict <file>]"),
            QStringLiteral("Mesh"),
            QStringLiteral("Refine cells in selected zones using system/refineMeshDict."),
            {QStringLiteral("-overwrite"), QStringLiteral("-dict"), QStringLiteral("-case"), QStringLiteral("-help")});
        add(QStringLiteral("stitchMesh"),
            QStringLiteral("stitchMesh <masterPatch> <slavePatch> [-overwrite] [-partial]"),
            QStringLiteral("Mesh"),
            QStringLiteral("Merge two non-conformal patches."),
            {QStringLiteral("-overwrite"), QStringLiteral("-partial"), QStringLiteral("-case"), QStringLiteral("-help")});
        add(QStringLiteral("setsToZones"),
            QStringLiteral("setsToZones [-noFlipMap]"),
            QStringLiteral("Mesh"),
            QStringLiteral("Convert cell/face/point sets into zones."),
            {QStringLiteral("-noFlipMap"), QStringLiteral("-case"), QStringLiteral("-help")});
        add(QStringLiteral("transformPoints"),
            QStringLiteral("transformPoints [-rotate ...] [-translate ...] [-scale ...]"),
            QStringLiteral("Mesh"),
            QStringLiteral("Transform mesh points (translate, rotate, scale, mirror)."),
            {QStringLiteral("-rotate"), QStringLiteral("-translate"), QStringLiteral("-scale"),
             QStringLiteral("-case"), QStringLiteral("-help")});
        add(QStringLiteral("mergeMeshes"),
            QStringLiteral("mergeMeshes <masterCase> <addCase> [-overwrite]"),
            QStringLiteral("Mesh"),
            QStringLiteral("Merge two mesh cases into the master case."),
            {QStringLiteral("-overwrite"), QStringLiteral("-case"), QStringLiteral("-help")});
        add(QStringLiteral("splitMeshRegions"),
            QStringLiteral("splitMeshRegions -cellZones [-overwrite]"),
            QStringLiteral("Mesh"),
            QStringLiteral("Split a mesh into regions using cellZones."),
            {QStringLiteral("-cellZones"), QStringLiteral("-overwrite"), QStringLiteral("-case"), QStringLiteral("-help")});
        add(QStringLiteral("createBaffles"),
            QStringLiteral("createBaffles [-overwrite] [-dict <file>]"),
            QStringLiteral("Mesh"),
            QStringLiteral("Create internal baffles from selected faces."),
            {QStringLiteral("-overwrite"), QStringLiteral("-dict"), QStringLiteral("-case"), QStringLiteral("-help")});

        // ── Parallel ────────────────────────────────────────────────────
        add(QStringLiteral("decomposePar"),
            QStringLiteral("decomposePar [-force] [-latestTime] [-time <t>] [-region <name>]"),
            QStringLiteral("Parallel"),
            QStringLiteral("Decompose the mesh and fields into processor directories."),
            {QStringLiteral("-force"), QStringLiteral("-latestTime"), QStringLiteral("-time"),
             QStringLiteral("-region"), QStringLiteral("-fields"), QStringLiteral("-case"), QStringLiteral("-help")});
        add(QStringLiteral("reconstructPar"),
            QStringLiteral("reconstructPar [-latestTime] [-time <t>] [-newTimes] [-fields <list>]"),
            QStringLiteral("Parallel"),
            QStringLiteral("Reconstruct fields from processor directories into the case."),
            {QStringLiteral("-latestTime"), QStringLiteral("-time"), QStringLiteral("-newTimes"),
             QStringLiteral("-fields"), QStringLiteral("-noZero"), QStringLiteral("-region"),
             QStringLiteral("-case"), QStringLiteral("-help")});
        add(QStringLiteral("reconstructParMesh"),
            QStringLiteral("reconstructParMesh [-latestTime] [-mergeTol <tol>]"),
            QStringLiteral("Parallel"),
            QStringLiteral("Reconstruct the mesh from processor directories."),
            {QStringLiteral("-latestTime"), QStringLiteral("-mergeTol"), QStringLiteral("-case"), QStringLiteral("-help")});
        add(QStringLiteral("redistributePar"),
            QStringLiteral("redistributePar [-decompose] [-reconstruct] [-latestTime]"),
            QStringLiteral("Parallel"),
            QStringLiteral("Redistribute a decomposed case (change decomposition or reconstruct)."),
            {QStringLiteral("-decompose"), QStringLiteral("-reconstruct"), QStringLiteral("-latestTime"),
             QStringLiteral("-case"), QStringLiteral("-help")});
        add(QStringLiteral("mpirun"),
            QStringLiteral("mpirun -np <N> <solver> -parallel"),
            QStringLiteral("Parallel"),
            QStringLiteral("Launch an OpenFOAM solver or utility with MPI."),
            {QStringLiteral("-np"), QStringLiteral("-hostfile"), QStringLiteral("-bind-to"), QStringLiteral("-parallel")});

        // ── Post-processing ────────────────────────────────────────────
        add(QStringLiteral("postProcess"),
            QStringLiteral("postProcess -latestTime [-func <name>] [-fields <list>]"),
            QStringLiteral("Post"),
            QStringLiteral("Run function objects (forces, probes, fieldAverage, …) on the case."),
            {QStringLiteral("-latestTime"), QStringLiteral("-time"), QStringLiteral("-func"),
             QStringLiteral("-fields"), QStringLiteral("-noZero"), QStringLiteral("-region"),
             QStringLiteral("-case"), QStringLiteral("-help")});
        add(QStringLiteral("foamToVTK"),
            QStringLiteral("foamToVTK -latestTime [-fields <list>] [-ascii]"),
            QStringLiteral("Post"),
            QStringLiteral("Write the latest fields as VTK data for ParaView and other viewers."),
            {QStringLiteral("-latestTime"), QStringLiteral("-time"), QStringLiteral("-fields"),
             QStringLiteral("-ascii"), QStringLiteral("-binary"), QStringLiteral("-noZero"),
             QStringLiteral("-case"), QStringLiteral("-help")});
        add(QStringLiteral("paraFoam"),
            QStringLiteral("paraFoam [-case <dir>]"),
            QStringLiteral("Post"),
            QStringLiteral("Launch ParaView on the current case (requires ParaView/paraFoam)."),
            {QStringLiteral("-case"), QStringLiteral("-region"), QStringLiteral("-help")});
        add(QStringLiteral("foamToEnsight"),
            QStringLiteral("foamToEnsight -latestTime [-fields <list>]"),
            QStringLiteral("Post"),
            QStringLiteral("Convert fields to EnSight format."),
            {QStringLiteral("-latestTime"), QStringLiteral("-fields"), QStringLiteral("-case"), QStringLiteral("-help")});
        add(QStringLiteral("patchSummary"),
            QStringLiteral("patchSummary [-latestTime] [-fields <list>]"),
            QStringLiteral("Post"),
            QStringLiteral("Summarise patch field values (min/max/average) for selected fields."),
            {QStringLiteral("-latestTime"), QStringLiteral("-fields"), QStringLiteral("-case"), QStringLiteral("-help")});
        add(QStringLiteral("foamListTimes"),
            QStringLiteral("foamListTimes [-latestTime] [-noZero] [-rm]"),
            QStringLiteral("Utility"),
            QStringLiteral("List (or remove) the time directories in a case."),
            {QStringLiteral("-latestTime"), QStringLiteral("-noZero"), QStringLiteral("-rm"), QStringLiteral("-case")});

        // ── Utilities ───────────────────────────────────────────────────
        add(QStringLiteral("foamDictionary"),
            QStringLiteral("foamDictionary <file> -entry <key> [-value <value>]"),
            QStringLiteral("Utility"),
            QStringLiteral("Query or modify a dictionary entry (read, set, add, remove)."),
            {QStringLiteral("-entry"), QStringLiteral("-value"), QStringLiteral("-set"), QStringLiteral("-add"),
             QStringLiteral("-remove"), QStringLiteral("-expand"), QStringLiteral("-keywords"), QStringLiteral("-case")});
        add(QStringLiteral("foamFormatConvert"),
            QStringLiteral("foamFormatConvert [-ascii | -binary] [-latestTime] [-time <t>]"),
            QStringLiteral("Utility"),
            QStringLiteral("Convert case data between ASCII and binary formats."),
            {QStringLiteral("-ascii"), QStringLiteral("-binary"), QStringLiteral("-latestTime"), QStringLiteral("-time"),
             QStringLiteral("-case"), QStringLiteral("-help")});
        add(QStringLiteral("changeDictionary"),
            QStringLiteral("changeDictionary [-dict <file>] [-region <name>]"),
            QStringLiteral("Utility"),
            QStringLiteral("Apply dictionary changes to fields (e.g. update boundary values)."),
            {QStringLiteral("-dict"), QStringLiteral("-region"), QStringLiteral("-case"), QStringLiteral("-help")});
        add(QStringLiteral("mapFields"),
            QStringLiteral("mapFields <sourceCase> [-consistent] [-sourceTime <t>] [-targetTime <t>]"),
            QStringLiteral("Utility"),
            QStringLiteral("Map fields from a source case onto the current case."),
            {QStringLiteral("-consistent"), QStringLiteral("-sourceTime"), QStringLiteral("-targetTime"),
             QStringLiteral("-mapMethod"), QStringLiteral("-case"), QStringLiteral("-help")});
        add(QStringLiteral("surfaceCheck"),
            QStringLiteral("surfaceCheck <surfaceFile>"),
            QStringLiteral("Utility"),
            QStringLiteral("Check a surface geometry file for open edges and quality issues."),
            {QStringLiteral("-case"), QStringLiteral("-help")});
        add(QStringLiteral("foamHelp"),
            QStringLiteral("foamHelp <utility>"),
            QStringLiteral("Utility"),
            QStringLiteral("Print the built-in help text of an OpenFOAM utility."),
            {QStringLiteral("-help")});

        // ── Script helpers from the OpenFOAM bashrc ────────────────────
        add(QStringLiteral("runApplication"),
            QStringLiteral("runApplication <application> [args…]"),
            QStringLiteral("Script"),
            QStringLiteral("Allrun helper: run an OpenFOAM application with logging."),
            QStringList());
        add(QStringLiteral("runParallel"),
            QStringLiteral("runParallel <application> [args…]"),
            QStringLiteral("Script"),
            QStringLiteral("Allrun helper: run an OpenFOAM application in parallel with mpirun."),
            QStringList());

        // ── Classic solvers from the v2606 catalogue ────────────────────
        for (const WbSolverDef &solver : WbCatalog::solvers()) {
            add(solver.name,
                solver.name + QStringLiteral(" [-case <dir>] [-parallel]"),
                QStringLiteral("Solver"),
                solver.description,
                {QStringLiteral("-case"), QStringLiteral("-parallel"), QStringLiteral("-latestTime"),
                 QStringLiteral("-help")});
        }

        // ── Shell builtins for direct console use ──────────────────────
        add(QStringLiteral("cd"), QStringLiteral("cd <dir>"), QStringLiteral("Shell"),
            QStringLiteral("Change directory."), QStringList());
        add(QStringLiteral("ls"), QStringLiteral("ls [options] [path]"), QStringLiteral("Shell"),
            QStringLiteral("List directory contents."), {QStringLiteral("-l"), QStringLiteral("-a"), QStringLiteral("-h")});
        add(QStringLiteral("pwd"), QStringLiteral("pwd"), QStringLiteral("Shell"),
            QStringLiteral("Print the current working directory."), QStringList());
        add(QStringLiteral("cat"), QStringLiteral("cat <file>"), QStringLiteral("Shell"),
            QStringLiteral("Print file contents."), QStringList());
        add(QStringLiteral("tail"), QStringLiteral("tail -n <N> <file>"), QStringLiteral("Shell"),
            QStringLiteral("Show the last lines of a file."), {QStringLiteral("-n"), QStringLiteral("-f")});
        add(QStringLiteral("head"), QStringLiteral("head -n <N> <file>"), QStringLiteral("Shell"),
            QStringLiteral("Show the first lines of a file."), {QStringLiteral("-n")});
        add(QStringLiteral("grep"), QStringLiteral("grep -R <pattern> <path>"), QStringLiteral("Shell"),
            QStringLiteral("Search text in files."), {QStringLiteral("-R"), QStringLiteral("-n"), QStringLiteral("-i")});
        add(QStringLiteral("find"), QStringLiteral("find <path> -name <pattern>"), QStringLiteral("Shell"),
            QStringLiteral("Find files and directories."), {QStringLiteral("-name"), QStringLiteral("-type")});
        add(QStringLiteral("mkdir"), QStringLiteral("mkdir -p <dir>"), QStringLiteral("Shell"),
            QStringLiteral("Create directories."), {QStringLiteral("-p")});
        add(QStringLiteral("cp"), QStringLiteral("cp -r <src> <dst>"), QStringLiteral("Shell"),
            QStringLiteral("Copy files or directories."), {QStringLiteral("-r"), QStringLiteral("-v")});
        add(QStringLiteral("mv"), QStringLiteral("mv <src> <dst>"), QStringLiteral("Shell"),
            QStringLiteral("Move or rename files."), QStringList());
        add(QStringLiteral("rm"), QStringLiteral("rm -rf <path>"), QStringLiteral("Shell"),
            QStringLiteral("Remove files or directories."), {QStringLiteral("-r"), QStringLiteral("-f")});
        add(QStringLiteral("echo"), QStringLiteral("echo <text>"), QStringLiteral("Shell"),
            QStringLiteral("Print text."), QStringList());
        add(QStringLiteral("export"), QStringLiteral("export NAME=value"), QStringLiteral("Shell"),
            QStringLiteral("Set an environment variable."), QStringList());
        add(QStringLiteral("source"), QStringLiteral("source <file>"), QStringLiteral("Shell"),
            QStringLiteral("Load a shell file into the current shell."), QStringList());
        add(QStringLiteral("sleep"), QStringLiteral("sleep <seconds>"), QStringLiteral("Shell"),
            QStringLiteral("Pause for a number of seconds."), QStringList());
        add(QStringLiteral("which"), QStringLiteral("which <command>"), QStringLiteral("Shell"),
            QStringLiteral("Locate an executable on PATH."), QStringList());
        add(QStringLiteral("ps"), QStringLiteral("ps -ef"), QStringLiteral("Shell"),
            QStringLiteral("List running processes."), {QStringLiteral("-ef"), QStringLiteral("-aux")});
        add(QStringLiteral("pkill"), QStringLiteral("pkill -f <pattern>"), QStringLiteral("Shell"),
            QStringLiteral("Signal processes by name/pattern."), {QStringLiteral("-f"), QStringLiteral("-9")});
        return v;
    }();
    return list;
}

const WbCommandRef *find(const QString &name)
{
    const QString key = name.trimmed();
    if (key.isEmpty())
        return nullptr;
    for (const WbCommandRef &entry : commands()) {
        if (entry.name == key)
            return &entry;
    }
    return nullptr;
}

QStringList optionsFor(const QString &command)
{
    QStringList options;
    if (const WbCommandRef *entry = find(command)) {
        options = entry->options;
        // Shell built-ins do not understand OpenFOAM's executable flags.
        if (entry->category == QLatin1String("Shell"))
            return dedupe(options);
    }
    options += genericOptions();
    return dedupe(options);
}

} // namespace WbCommandReference
