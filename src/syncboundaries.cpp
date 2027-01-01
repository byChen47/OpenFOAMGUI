#include "syncboundaries.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSet>
#include <QTextStream>
#include <QVector>

int SyncBoundaries::sync(const QString &casePath, QStringList *updatedFiles,
                         QString *errorMsg)
{
    auto setError = [&](const QString &msg) {
        if (errorMsg) *errorMsg = msg;
    };

    // 1. Find blockMeshDict
    QString bmdPath;
    QStringList bmdCandidates = {
        QDir(casePath).filePath("system/blockMeshDict"),
        QDir(casePath).filePath("constant/polyMesh/blockMeshDict"),
    };
    for (const auto &c : bmdCandidates) {
        if (QFileInfo::exists(c)) { bmdPath = c; break; }
    }
    if (bmdPath.isEmpty()) {
        setError("blockMeshDict not found in system/ or constant/polyMesh/.");
        return 0;
    }

    // 2. Parse boundary names from blockMeshDict
    QFile bmdFile(bmdPath);
    if (!bmdFile.open(QFile::ReadOnly | QFile::Text)) {
        setError("Cannot read blockMeshDict.");
        return 0;
    }
    QString bmdContent = QString::fromUtf8(bmdFile.readAll());
    bmdFile.close();

    QRegularExpression bndRe(R"(boundary\s*\()",
                             QRegularExpression::DotMatchesEverythingOption);
    auto bndStart = bndRe.match(bmdContent);
    if (!bndStart.hasMatch()) {
        setError("No 'boundary' block found in blockMeshDict.");
        return 0;
    }

    int startPos = bndStart.capturedEnd();
    int depth = 1;
    int endPos = -1;
    for (int i = startPos; i < bmdContent.size(); ++i) {
        if (bmdContent[i] == '(') depth++;
        else if (bmdContent[i] == ')') {
            depth--;
            if (depth == 0) { endPos = i; break; }
        }
    }
    if (endPos < 0) {
        setError("Could not parse boundary block in blockMeshDict.");
        return 0;
    }
    QString bndBody = bmdContent.mid(startPos, endPos - startPos);

    struct PatchInfo { QString name; QString type; };
    QVector<PatchInfo> patches;
    QRegularExpression patchRe(R"((\w+)\s*\{(.*?)\n\s*\})",
                               QRegularExpression::DotMatchesEverythingOption);
    auto it = patchRe.globalMatch(bndBody);
    while (it.hasNext()) {
        auto pm = it.next();
        PatchInfo pi;
        pi.name = pm.captured(1);
        QRegularExpression typeRe(R"(type\s+(\S+)\s*;)");
        auto tm = typeRe.match(pm.captured(2));
        pi.type = tm.hasMatch() ? tm.captured(1) : "patch";
        patches.append(pi);
    }
    if (patches.isEmpty()) {
        setError("No patches found in blockMeshDict boundary.");
        return 0;
    }

    // 3. Find first time directory (0/ or 0.orig/)
    QString timeDir;
    QDir caseDir(casePath);
    auto entries = caseDir.entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
    for (const auto &e : entries) {
        if (e == "0" || e == "0.orig" || e.startsWith("0.")) {
            timeDir = caseDir.filePath(e);
            break;
        }
    }
    if (timeDir.isEmpty()) {
        setError("No 0/ or 0.orig/ time directory found.");
        return 0;
    }

    // 4. Sync each field file
    QDir td(timeDir);
    auto fieldFiles = td.entryInfoList(QDir::Files | QDir::NoDotAndDotDot, QDir::Name);
    int updatedCount = 0;

    for (const auto &fi : fieldFiles) {
        QString fn = fi.fileName();
        if (fn == "uniform" || fn.endsWith(".foam") || fn.endsWith(".orig"))
            continue;

        QFile fieldFile(fi.absoluteFilePath());
        if (!fieldFile.open(QFile::ReadOnly | QFile::Text)) continue;
        QString content = QString::fromUtf8(fieldFile.readAll());
        fieldFile.close();

        // Detect field type from FoamFile header
        QString foamClass;
        QRegularExpression classRe(R"(class\s+(\S+)\s*;)");
        auto cm = classRe.match(content);
        if (cm.hasMatch()) foamClass = cm.captured(1);

        // Parse boundaryField block by brace depth
        QRegularExpression bfStartRe(R"(boundaryField\s*\{)");
        auto bfStart = bfStartRe.match(content);
        if (!bfStart.hasMatch()) continue;

        int bfOpenPos = bfStart.capturedEnd() - 1;
        int bfDepth = 1;
        int bfClosePos = -1;
        for (int i = bfOpenPos + 1; i < content.size(); ++i) {
            if (content[i] == '{') bfDepth++;
            else if (content[i] == '}') {
                bfDepth--;
                if (bfDepth == 0) { bfClosePos = i; break; }
            }
        }
        if (bfClosePos < 0) continue;

        QString bfContent = content.mid(bfOpenPos + 1, bfClosePos - bfOpenPos - 1);

        // Collect existing patch names
        QSet<QString> existingPatches;
        QRegularExpression existRe(R"((\w+)\s*\{(?!\s*\|))");
        auto eit = existRe.globalMatch(bfContent);
        while (eit.hasNext()) {
            auto em = eit.next();
            existingPatches.insert(em.captured(1));
        }

        // Build default BC entries for missing patches
        QStringList newEntries;
        for (const auto &p : patches) {
            if (existingPatches.contains(p.name)) continue;

            QString bcType;
            if (p.type == "empty") {
                bcType = "empty";
            } else if (p.type == "symmetry" || p.type == "symmetryPlane") {
                bcType = "symmetry";
            } else if (p.type == "wedge") {
                bcType = "wedge";
            } else if (p.type == "cyclic" || p.type == "cyclicAMI") {
                bcType = "cyclic";
            } else if (p.type == "wall") {
                QString fnLower = fn.toLower();
                if (fnLower == "u" || fnLower == "v")
                    bcType = "noSlip";
                else if (fnLower == "p" || fnLower == "p_rgh")
                    bcType = "fixedFluxPressure";
                else if (fnLower == "k")
                    bcType = "kqRWallFunction";
                else if (fnLower == "epsilon")
                    bcType = "epsilonWallFunction";
                else if (fnLower == "omega")
                    bcType = "omegaWallFunction";
                else if (fnLower == "nut" || fnLower == "alphat")
                    bcType = "nutkWallFunction";
                else if (fnLower == "t" || foamClass.contains("Scalar"))
                    bcType = "zeroGradient";
                else
                    bcType = "zeroGradient";
            } else {
                bcType = "zeroGradient";
            }

            QString entry = QString(
                "        %1\n        {\n"
                "            type            %2;\n"
                "        }\n").arg(p.name, bcType);
            newEntries.append(entry);
        }

        if (newEntries.isEmpty()) continue;

        // Insert before closing }
        QString insertion = newEntries.join("");
        content = content.left(bfClosePos) + insertion + content.mid(bfClosePos);

        // Write back
        if (fieldFile.open(QFile::WriteOnly | QFile::Text | QFile::Truncate)) {
            QTextStream out(&fieldFile);
            out << content;
            fieldFile.close();
            updatedCount++;
            if (updatedFiles) updatedFiles->append(fi.absoluteFilePath());
        }
    }

    return updatedCount;
}
