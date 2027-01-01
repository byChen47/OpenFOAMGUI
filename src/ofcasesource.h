#ifndef OFCASESOURCE_H
#define OFCASESOURCE_H

#include <QString>
#include <QStringList>

// Where the workbench reads mesh and field data from.
//
// A normal (serial / reconstructed) case keeps `constant/polyMesh` and its
// time directories at the case root.  After `decomposePar` + an `mpirun` run
// the results usually live only in `processor0`, `processor1`, ... and the
// root keeps just the initial state.  OFCaseSource resolves which layout is
// current so both readers and the Mesh Scene agree:
//
//   serial   : meshRoot = case root,       timeRoot = case root
//   parallel : meshRoot = processor0,      timeRoot = processor0
//              processorDirs = every processorN directory (numerically sorted)
//
// Detection prefers the root when reconstructed results there are at least as
// new as the processor results, so a case that has been running in parallel
// and is later reconstructed is read as serial; if the processors hold newer
// times (or the root has no results / no mesh at all) the merged parallel
// view is used.  If processor directories exist but only the root has fields,
// the serial layout wins.
struct OFCaseSource
{
    bool parallel = false;
    int processors = 0;
    QString meshRoot;          // root or processor0
    QString timeRoot;          // root or processor0
    QStringList processorDirs; // absolute paths, naturally sorted (processor2 < processor10)
};

namespace OFCaseSourceUtil
{
// Numeric time directory names (plus `0.orig`) in ascending time order.  `0`
// sorts before `0.0`, and `0.orig` comes after an actual `0` directory.
QStringList numericalTimeDirectories(const QString &rootPath);

// Resolve the active layout for a case directory.
OFCaseSource resolve(const QString &casePath);
}

#endif // OFCASESOURCE_H
