#ifndef OFINTELLISENSE_H
#define OFINTELLISENSE_H

#include <QList>
#include <QString>
#include <QStringList>

// One completion suggestion.  `kind` is "key", "value", "directive" or
// "variable"; the editor uses it for VS Code-style kind icons and labels.
// `detail` is the right-hand type/description label shown next to the
// suggestion (e.g. "boundary condition", "solver · incompressible",
// "boolean", "ddt scheme").  The constructor defaults `detail` to an empty
// string, so the existing two-member initialisation `OFSuggestion{text, kind}`
// keeps compiling (without -Wmissing-field-initializers warnings) and keeps
// its old behaviour.
struct OFSuggestion
{
    QString text;
    QString kind;
    QString detail;

    OFSuggestion() = default;
    OFSuggestion(const QString &t, const QString &k, const QString &d = QString())
        : text(t), kind(k), detail(d)
    {
    }
};

// Context-aware OpenFOAM dictionary vocabulary.
//
// The data is generated from the bundled vscode-openfoam OpenFOAM-v2606
// keyword index and completion engine (tools/generate_openfoam_intellisense.py)
// and embedded as :/data/openfoam_intellisense.json.  For a known file
// (controlDict, U, fvSchemes, snappyHexMeshDict, ...) the word completion
// list starts with the keys and values observed for that file, followed by
// the shared vocabulary and a few essential grammar tokens.  Unknown
// dictionaries use the shared list.
//
// In addition, the data carries keyword -> setting value candidates
// ("settings" per file and a cross-file "globalSettings" fallback):
// application -> solvers/utilities, writeControl -> timeStep/runTime/...,
// boundary condition `type` -> fixedValue/zeroGradient/..., fvSchemes
// `default` -> scheme values, solver/preconditioner/smoother, decomposeParDict
// `method`, transportProperties `transportModel`, ...
class OFIntellisense
{
public:
    // File-specific entries first, then the shared vocabulary (deduplicated).
    static QList<OFSuggestion> suggestionsForFile(const QString &filePath);

    // Setting values for `keyword` in the dictionary at `filePath`, used by
    // the editor after `keyword ` (e.g. `writeControl ` in controlDict).
    //
    // The file key is resolved exactly like the other entry points (exact
    // basename first, then suffix fallbacks such as U.air -> U or
    // alpha.water.air -> alpha.water).  Lookup order:
    //   1. settings[fileKey][keyword] - exact keyword first, then a
    //      case-insensitive match;
    //   2. globalSettings[keyword] - only when the resolved file has no
    //      settings mapping at all (unknown dictionary, or a known file for
    //      which no keyword yielded candidates).  A known file never inherits
    //      another file's values for a keyword, so a keyword that exists in
    //      the file without value candidates (e.g. numeric entries such as
    //      startTime, tolerance, relTol) returns an empty list instead of
    //      unrelated candidates.
    //
    // Every returned entry has kind == "value" and the detail from the data
    // (possibly empty); the list is deduplicated by text and never contains
    // empty text.  Returns an empty list when no candidates are known.
    static QList<OFSuggestion> valuesForKeyword(const QString &filePath,
                                                const QString &keyword);
};

#endif // OFINTELLISENSE_H
