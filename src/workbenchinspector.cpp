#include "workbenchwindow.h"

#include "wbcase.h"
#include "wbcatalog.h"
#include "wbinspector.h"
#include "wbruntime.h"
#include "wbtheme.h"

#include <QDir>
#include <QFileInfo>
#include <QRegularExpression>

namespace
{
const QColor kGeo(0x2B, 0x7C, 0xB0);
const QColor kMesh(0x14, 0x6E, 0xF5);
const QColor kPhysics(0x7B, 0x61, 0xE8);
const QColor kRegions(0xF4, 0x7B, 0x20);
const QColor kFields(0x1E, 0x9B, 0x6A);
const QColor kRun(0x1E, 0x8B, 0x5F);
const QColor kResults(0x22, 0x9E, 0xC8);
const QColor kFile(0x52, 0x6D, 0x8D);
const QColor kQuality(0x3B, 0x86, 0xC7);

// QLabel wraps on spaces and some punctuation but not on Windows separators;
// insert zero-width break opportunities so long case paths wrap instead of
// being clipped inside the narrow Properties pane.
QString breakablePath(const QString &p)
{
    QString s = QDir::fromNativeSeparators(p);
    s.replace(QStringLiteral("/"), QStringLiteral("/\u200B"));
    return s;
}

QString joinLimited(const QStringList &list, int limit = 7)
{
    if (list.isEmpty()) return QStringLiteral("—");
    if (list.size() <= limit) return list.join(QStringLiteral(", "));
    return list.mid(0, limit).join(QStringLiteral(", ")) + QStringLiteral("  +%1 more").arg(list.size() - limit);
}

QString fieldPatchBC(const QString &fieldFile, const QString &patchName)
{
    const QString raw = WbCase::readTextFile(fieldFile);
    if (raw.isEmpty()) return QStringLiteral("—");
    const QString text = WbCase::stripComments(raw);
    QRegularExpression re(QStringLiteral("\\b%1\\s*\\{([^{}]*)\\}").arg(QRegularExpression::escape(patchName)));
    const auto m = re.match(text);
    if (!m.hasMatch()) return QStringLiteral("—");
    QRegularExpression typeRe(QStringLiteral("\\btype\\s+([^;]+);"));
    const auto tm = typeRe.match(m.captured(1));
    return tm.hasMatch() ? tm.captured(1).trimmed() : QStringLiteral("—");
}

QString fieldDimensions(const QString &fieldFile)
{
    const QString raw = WbCase::readTextFile(fieldFile, 16384);
    if (raw.isEmpty()) return QStringLiteral("—");
    QRegularExpression re(QStringLiteral("dimensions\\s+(\\[[^\\]]*\\])\\s*;"));
    const auto m = re.match(WbCase::stripComments(raw));
    return m.hasMatch() ? m.captured(1) : QStringLiteral("—");
}

QString patchColorName(const WbCase::PatchInfo &p)
{
    const QString name = p.name.toLower();
    const QString type = p.type.toLower();
    if (name.contains(QStringLiteral("moving")) || name.contains(QStringLiteral("lid"))) return QStringLiteral("Amber");
    if (type.contains(QStringLiteral("inlet"))) return QStringLiteral("Teal blue");
    if (type.contains(QStringLiteral("outlet"))) return QStringLiteral("Orange");
    if (type == QStringLiteral("wall")) return QStringLiteral("Steel blue");
    if (type == QStringLiteral("empty")) return QStringLiteral("Slate");
    return QStringLiteral("Cyan");
}

QString meshStateText(const WbCase::CaseInfo &info)
{
    if (!info.hasPolyMesh) return QStringLiteral("Not generated");
    if (info.cells > 0) return QStringLiteral("Generated · %1 cells").arg(info.cells);
    return QStringLiteral("Generated (statistics unavailable)");
}

int boundaryFaceCount(const WbCase::CaseInfo &info)
{
    int n = 0;
    for (const auto &p : info.patches) n += p.nFaces;
    return n;
}
}

void WorkbenchWindow::updateInspector(const QString &requestedNode)
{
    if (!m_inspector) return;
    if (!m_hasCase) {
        m_inspector->setEmpty(QStringLiteral("No case open"),
                              QStringLiteral("Open an OpenFOAM case to inspect its setup and results."));
        return;
    }

    using namespace WbCase;
    QString node = requestedNode;
    const CaseInfo &c = m_case;
    const QDir dir(c.casePath);
    const auto exists = [&](const QString &rel) { return QFileInfo::exists(dir.filePath(rel)); };
    const auto oneLine = [](double v) { return QString::number(v, 'g', 10); };
    const auto shortFile = [&](const QString &rel) { return exists(rel) ? rel : QStringLiteral("%1 (missing)").arg(rel); };

    auto sec = [](const QString &title, const QString &icon, const QColor &color) {
        WbPropSection s;
        s.title = title;
        s.icon = icon;
        s.color = color;
        return s;
    };
    auto item = [](WbPropSection &s, const QString &label, const QString &value, bool mono = false) {
        s.items.append({ label, value, mono });
    };
    auto act = [](WbPropSection &s, const QString &id, const QString &text, const QString &icon = QString(),
                  const QString &variant = QString(), bool enabled = true) {
        s.actions.append({ id, text, icon, variant, enabled });
    };
    QVector<WbPropSection> secs;

    QString headerTitle, headerSubtitle, headerIcon = QStringLiteral("cube"), headerBadge;
    QColor headerColor = WbTheme::Accent;

    auto buildRunControls = [&](WbPropSection &s) {
        item(s, QStringLiteral("Application"), c.application.isEmpty() ? QStringLiteral("—") : c.application, true);
        item(s, QStringLiteral("Start from"), QStringLiteral("%1  (startTime %2)").arg(c.startFrom, oneLine(c.startTime)));
        item(s, QStringLiteral("End time"), c.endTime > 0 ? oneLine(c.endTime) + QStringLiteral(" s") : QStringLiteral("—"));
        item(s, QStringLiteral("Time step"), c.deltaT > 0 ? oneLine(c.deltaT) + QStringLiteral(" s") : QStringLiteral("—"));
        item(s, QStringLiteral("Write interval"), QString::number(c.writeInterval));
        item(s, QStringLiteral("Processors"), c.processors > 1 ? QStringLiteral("%1  (decomposeParDict)").arg(c.processors) : QStringLiteral("1  (serial)"));
    };

    // ── Case root ─────────────────────────────────────────────────────
    if (node.isEmpty() || node == QStringLiteral("case")) {
        headerTitle = c.name;
        headerSubtitle = breakablePath(c.casePath);
        headerIcon = QStringLiteral("cube");
        headerColor = WbTheme::Accent;
        headerBadge = QStringLiteral("v2606");

        WbPropSection summary = sec(QStringLiteral("Case summary"), QStringLiteral("cube"), kGeo);
        item(summary, QStringLiteral("Case"), c.name);
        item(summary, QStringLiteral("Location"), breakablePath(c.casePath), true);
        item(summary, QStringLiteral("Target"), QStringLiteral("OpenFOAM v2606 (ESI)"));
        item(summary, QStringLiteral("Time dirs"), joinLimited(c.timeDirs, 6));
        item(summary, QStringLiteral("Log files"), QString::number(c.logFiles.size()));
        secs.append(summary);

        WbPropSection mesh = sec(QStringLiteral("Mesh"), QStringLiteral("mesh"), kMesh);
        item(mesh, QStringLiteral("State"), meshStateText(c));
        item(mesh, QStringLiteral("Cells"), QString::number(c.cells));
        item(mesh, QStringLiteral("Faces"), QString::number(c.faces));
        item(mesh, QStringLiteral("Points"), QString::number(c.points));
        item(mesh, QStringLiteral("Patches"), QString::number(c.patches.size()));
        secs.append(mesh);

        WbPropSection physics = sec(QStringLiteral("Physics & control"), QStringLiteral("atom"), kPhysics);
        item(physics, QStringLiteral("Application"), c.application.isEmpty() ? QStringLiteral("—") : c.application, true);
        item(physics, QStringLiteral("Turbulence"), c.turbulence.isEmpty() ? QStringLiteral("laminar") : c.turbulence);
        item(physics, QStringLiteral("Transport"), c.transportModel.isEmpty() ? QStringLiteral("—") : c.transportModel);
        item(physics, QStringLiteral("End time"), c.endTime > 0 ? oneLine(c.endTime) + QStringLiteral(" s") : QStringLiteral("—"));
        secs.append(physics);

        WbPropSection actions = sec(QStringLiteral("Quick actions"), QStringLiteral("zap"), WbTheme::Orange);
        act(actions, QStringLiteral("run:workflow"), QStringLiteral("Run workflow"), QStringLiteral("play"), QStringLiteral("primary"), c.hasPolyMesh || c.hasBlockMeshDict);
        act(actions, QStringLiteral("show:runSetup"), QStringLiteral("Run setup"), QStringLiteral("sliders"));
        act(actions, QStringLiteral("open:system/controlDict"), QStringLiteral("controlDict"), QStringLiteral("file-code"));
        act(actions, QStringLiteral("show:meshScene"), QStringLiteral("Mesh scene"), QStringLiteral("cube"));
        secs.append(actions);
    }
    // ── Geometry ──────────────────────────────────────────────────────
    else if (node == QStringLiteral("geometry")) {
        headerTitle = QStringLiteral("Geometry & case");
        headerSubtitle = QStringLiteral("Case setup files and mesh definition");
        headerIcon = QStringLiteral("cube");
        headerColor = kGeo;
        headerBadge = c.hasBlockMeshDict ? QStringLiteral("blockMesh") : QStringLiteral("incomplete");

        WbPropSection files = sec(QStringLiteral("Setup files"), QStringLiteral("folder"), kGeo);
        item(files, QStringLiteral("blockMeshDict"), shortFile(QStringLiteral("system/blockMeshDict")), true);
        item(files, QStringLiteral("controlDict"), shortFile(QStringLiteral("system/controlDict")), true);
        item(files, QStringLiteral("fvSchemes"), shortFile(QStringLiteral("system/fvSchemes")), true);
        item(files, QStringLiteral("fvSolution"), shortFile(QStringLiteral("system/fvSolution")), true);
        item(files, QStringLiteral("decomposeParDict"), shortFile(QStringLiteral("system/decomposeParDict")), true);
        secs.append(files);

        WbPropSection actions = sec(QStringLiteral("Actions"), QStringLiteral("zap"), WbTheme::Orange);
        act(actions, QStringLiteral("run:blockMesh"), QStringLiteral("Generate mesh"), QStringLiteral("mesh"),
            QStringLiteral("primary"), c.hasBlockMeshDict);
        act(actions, QStringLiteral("open:system/blockMeshDict"), QStringLiteral("Open blockMeshDict"), QStringLiteral("file-code"));
        act(actions, QStringLiteral("show:files"), QStringLiteral("Browse case files"), QStringLiteral("folder-open"));
        secs.append(actions);
    } else if (node == QStringLiteral("geometry:blockMeshDict")) {
        headerTitle = QStringLiteral("blockMeshDict");
        headerSubtitle = QStringLiteral("system/blockMeshDict  ·  block topology & patches");
        headerIcon = QStringLiteral("mesh");
        headerColor = kMesh;
        headerBadge = exists(QStringLiteral("system/blockMeshDict")) ? QStringLiteral("present") : QStringLiteral("missing");

        WbPropSection file = sec(QStringLiteral("Mesh definition"), QStringLiteral("file-code"), kMesh);
        item(file, QStringLiteral("File"), QStringLiteral("system/blockMeshDict"), true);
        item(file, QStringLiteral("Status"), exists(QStringLiteral("system/blockMeshDict")) ? QStringLiteral("Ready to mesh") : QStringLiteral("Missing"));
        item(file, QStringLiteral("Mesh"), meshStateText(c));
        item(file, QStringLiteral("Patches"), QString::number(c.patches.size()));
        secs.append(file);

        WbPropSection actions = sec(QStringLiteral("Actions"), QStringLiteral("zap"), WbTheme::Orange);
        act(actions, QStringLiteral("run:blockMesh"), QStringLiteral("Generate mesh"), QStringLiteral("mesh"),
            QStringLiteral("primary"), c.hasBlockMeshDict);
        act(actions, QStringLiteral("open:system/blockMeshDict"), QStringLiteral("Open in editor"), QStringLiteral("file-code"));
        act(actions, QStringLiteral("show:meshScene"), QStringLiteral("Mesh scene"), QStringLiteral("cube"));
        secs.append(actions);
    }
    // ── Mesh ──────────────────────────────────────────────────────────
    else if (node == QStringLiteral("mesh") || node == QStringLiteral("mesh:quality")) {
        if (node == QStringLiteral("mesh:quality")) {
            headerTitle = QStringLiteral("Mesh quality");
            headerSubtitle = QStringLiteral("checkMesh  ·  topology and geometry checks");
            headerIcon = QStringLiteral("check-circle");
            headerColor = kQuality;
            headerBadge = c.hasPolyMesh ? QStringLiteral("run checkMesh") : QStringLiteral("no mesh");
        } else {
            headerTitle = QStringLiteral("Mesh");
            headerSubtitle = QStringLiteral("constant/polyMesh");
            headerIcon = QStringLiteral("mesh");
            headerColor = kMesh;
            headerBadge = c.hasPolyMesh ? QStringLiteral("%1 cells").arg(c.cells > 0 ? QString::number(c.cells) : QStringLiteral("?")) : QStringLiteral("not generated");
        }
        WbPropSection stats = sec(QStringLiteral("Mesh statistics"), QStringLiteral("grid"), kMesh);
        item(stats, QStringLiteral("State"), meshStateText(c));
        item(stats, QStringLiteral("Cells"), QString::number(c.cells));
        item(stats, QStringLiteral("Faces"), QString::number(c.faces));
        item(stats, QStringLiteral("Points"), QString::number(c.points));
        item(stats, QStringLiteral("Boundary faces"), QString::number(boundaryFaceCount(c)));
        item(stats, QStringLiteral("Patches"), QString::number(c.patches.size()));
        secs.append(stats);

        WbPropSection quality = sec(QStringLiteral("Quality"), QStringLiteral("check-circle"), kQuality);
        item(quality, QStringLiteral("checkMesh"), c.hasPolyMesh ? QStringLiteral("Run checkMesh for the full quality report") : QStringLiteral("Mesh required first"));
        item(quality, QStringLiteral("Preview"), c.meshError.isEmpty() ? QStringLiteral("ASCII polyMesh ready for the 3D scene") : c.meshError);
        secs.append(quality);

        WbPropSection actions = sec(QStringLiteral("Actions"), QStringLiteral("zap"), WbTheme::Orange);
        if (!c.hasPolyMesh) {
            act(actions, QStringLiteral("run:blockMesh"), QStringLiteral("Generate mesh"), QStringLiteral("mesh"),
                QStringLiteral("primary"), c.hasBlockMeshDict);
        } else {
            act(actions, QStringLiteral("run:checkMesh"), QStringLiteral("Run checkMesh"), QStringLiteral("check-circle"),
                QStringLiteral("primary"), true);
        }
        act(actions, QStringLiteral("show:meshScene"), QStringLiteral("Mesh scene"), QStringLiteral("cube"));
        if (c.hasSnappyDict) act(actions, QStringLiteral("run:snappy"), QStringLiteral("SnappyHexMesh"), QStringLiteral("layers"));
        secs.append(actions);
    }
    // ── Physics ───────────────────────────────────────────────────────
    else if (node == QStringLiteral("physics")) {
        headerTitle = QStringLiteral("Physics");
        headerSubtitle = QStringLiteral("Models, transport and numerical methods");
        headerIcon = QStringLiteral("atom");
        headerColor = kPhysics;
        headerBadge = c.application.isEmpty() ? QStringLiteral("unset") : c.application;
        WbPropSection models = sec(QStringLiteral("Models"), QStringLiteral("atom"), kPhysics);
        item(models, QStringLiteral("Solver"), c.application.isEmpty() ? QStringLiteral("—") : c.application, true);
        item(models, QStringLiteral("Turbulence"), c.turbulence.isEmpty() ? QStringLiteral("laminar") : c.turbulence);
        item(models, QStringLiteral("Transport"), c.transportModel.isEmpty() ? QStringLiteral("—") : c.transportModel);
        item(models, QStringLiteral("Kinematic viscosity"), c.nu.isEmpty() ? QStringLiteral("—") : c.nu);
        item(models, QStringLiteral("Simulation"), QStringLiteral("%1 → %2 s").arg(c.startFrom, oneLine(c.endTime)));
        secs.append(models);

        WbPropSection dicts = sec(QStringLiteral("Dictionaries"), QStringLiteral("file-code"), WbTheme::Purple);
        item(dicts, QStringLiteral("Turbulence"), shortFile(QStringLiteral("constant/turbulenceProperties")), true);
        item(dicts, QStringLiteral("Transport"), shortFile(QStringLiteral("constant/transportProperties")), true);
        item(dicts, QStringLiteral("Discretisation"), shortFile(QStringLiteral("system/fvSchemes")), true);
        item(dicts, QStringLiteral("Linear solvers"), shortFile(QStringLiteral("system/fvSolution")), true);
        secs.append(dicts);

        WbPropSection actions = sec(QStringLiteral("Actions"), QStringLiteral("zap"), WbTheme::Orange);
        if (exists(QStringLiteral("constant/turbulenceProperties")))
            act(actions, QStringLiteral("open:constant/turbulenceProperties"), QStringLiteral("Turbulence properties"), QStringLiteral("wind"), QStringLiteral("primary"));
        if (exists(QStringLiteral("system/fvSchemes")))
            act(actions, QStringLiteral("open:system/fvSchemes"), QStringLiteral("fvSchemes"), QStringLiteral("grid"));
        if (exists(QStringLiteral("system/fvSolution")))
            act(actions, QStringLiteral("open:system/fvSolution"), QStringLiteral("fvSolution"), QStringLiteral("calculator"));
        act(actions, QStringLiteral("open:constant/transportProperties"), QStringLiteral("Transport properties"), QStringLiteral("file-code"));
        secs.append(actions);
    } else if (node == QStringLiteral("physics:solver")) {
        headerTitle = QStringLiteral("Solver");
        headerSubtitle = QStringLiteral("controlDict application  ·  run setup");
        headerIcon = QStringLiteral("zap");
        headerColor = kPhysics;
        headerBadge = c.application.isEmpty() ? QStringLiteral("unset") : c.application;
        QString family;
        for (const auto &s : WbCatalog::solvers()) if (s.name == c.application) { family = s.family; break; }
        WbPropSection solver = sec(QStringLiteral("Solver"), QStringLiteral("zap"), kPhysics);
        item(solver, QStringLiteral("Application"), c.application.isEmpty() ? QStringLiteral("—") : c.application, true);
        item(solver, QStringLiteral("Family"), family.isEmpty() ? QStringLiteral("—") : family);
        item(solver, QStringLiteral("Description"), WbCatalog::solverDescription(c.application));
        secs.append(solver);
        WbPropSection controls = sec(QStringLiteral("Simulation control"), QStringLiteral("clock"), kQuality);
        buildRunControls(controls);
        secs.append(controls);
        WbPropSection actions = sec(QStringLiteral("Actions"), QStringLiteral("zap"), WbTheme::Orange);
        act(actions, QStringLiteral("run:solver"), QStringLiteral("Run solver"), QStringLiteral("play"), QStringLiteral("primary"));
        act(actions, QStringLiteral("show:runSetup"), QStringLiteral("Run setup"), QStringLiteral("sliders"));
        act(actions, QStringLiteral("open:system/controlDict"), QStringLiteral("Open controlDict"), QStringLiteral("file-code"));
        secs.append(actions);
    } else if (node == QStringLiteral("physics:turbulence")) {
        headerTitle = QStringLiteral("Turbulence");
        headerSubtitle = QStringLiteral("constant/turbulenceProperties");
        headerIcon = QStringLiteral("wind");
        headerColor = kPhysics;
        headerBadge = c.turbulence.isEmpty() ? QStringLiteral("laminar") : c.turbulence;
        QString simType = c.turbulence.section(QStringLiteral(" · "), 0, 0).trimmed();
        if (c.turbulence == QStringLiteral("laminar")) simType = QStringLiteral("laminar");
        WbPropSection model = sec(QStringLiteral("Turbulence model"), QStringLiteral("wind"), kPhysics);
        item(model, QStringLiteral("Simulation type"), simType.isEmpty() ? QStringLiteral("—") : simType);
        item(model, QStringLiteral("Model"), c.turbulenceModel.isEmpty() ? QStringLiteral("—") : c.turbulenceModel);
        item(model, QStringLiteral("Transport"), c.transportModel.isEmpty() ? QStringLiteral("—") : c.transportModel);
        item(model, QStringLiteral("File"), shortFile(QStringLiteral("constant/turbulenceProperties")), true);
        secs.append(model);
        WbPropSection actions = sec(QStringLiteral("Actions"), QStringLiteral("zap"), WbTheme::Orange);
        act(actions, QStringLiteral("open:constant/turbulenceProperties"), QStringLiteral("Open turbulenceProperties"), QStringLiteral("wind"),
            QStringLiteral("primary"), exists(QStringLiteral("constant/turbulenceProperties")));
        act(actions, QStringLiteral("open:constant/transportProperties"), QStringLiteral("Transport properties"), QStringLiteral("sliders"));
        secs.append(actions);
    } else if (node == QStringLiteral("physics:transport")) {
        headerTitle = QStringLiteral("Transport properties");
        headerSubtitle = QStringLiteral("constant/transportProperties");
        headerIcon = QStringLiteral("sliders");
        headerColor = kPhysics;
        headerBadge = c.transportModel.isEmpty() ? QStringLiteral("transport") : c.transportModel;
        WbPropSection model = sec(QStringLiteral("Transport"), QStringLiteral("sliders"), kPhysics);
        item(model, QStringLiteral("Transport model"), c.transportModel.isEmpty() ? QStringLiteral("—") : c.transportModel);
        item(model, QStringLiteral("Kinematic viscosity"), c.nu.isEmpty() ? QStringLiteral("—") : c.nu);
        item(model, QStringLiteral("File"), shortFile(QStringLiteral("constant/transportProperties")), true);
        secs.append(model);
        WbPropSection actions = sec(QStringLiteral("Actions"), QStringLiteral("zap"), WbTheme::Orange);
        act(actions, QStringLiteral("open:constant/transportProperties"), QStringLiteral("Open in editor"), QStringLiteral("file-code"), QStringLiteral("primary"));
        if (exists(QStringLiteral("constant/turbulenceProperties")))
            act(actions, QStringLiteral("open:constant/turbulenceProperties"), QStringLiteral("Turbulence properties"), QStringLiteral("wind"));
        secs.append(actions);
    } else if (node == QStringLiteral("physics:schemes") || node == QStringLiteral("physics:solution")) {
        const bool isSchemes = node == QStringLiteral("physics:schemes");
        const QString rel = isSchemes ? QStringLiteral("system/fvSchemes") : QStringLiteral("system/fvSolution");
        headerTitle = isSchemes ? QStringLiteral("Discretisation") : QStringLiteral("Linear solvers");
        headerSubtitle = rel;
        headerIcon = isSchemes ? QStringLiteral("sliders") : QStringLiteral("calculator");
        headerColor = kPhysics;
        headerBadge = isSchemes ? QStringLiteral("fvSchemes") : QStringLiteral("fvSolution");
        WbPropSection file = sec(isSchemes ? QStringLiteral("Discretisation schemes") : QStringLiteral("Linear solvers & controls"),
                                 headerIcon, kPhysics);
        item(file, QStringLiteral("File"), shortFile(rel), true);
        item(file, QStringLiteral("Purpose"), isSchemes
            ? QStringLiteral("Time, gradient, divergence and Laplacian discretisation")
            : QStringLiteral("Linear solvers, algorithms, relaxation and residual control"));
        item(file, QStringLiteral("Status"), exists(rel) ? QStringLiteral("Ready") : QStringLiteral("Missing"));
        secs.append(file);
        WbPropSection actions = sec(QStringLiteral("Actions"), QStringLiteral("zap"), WbTheme::Orange);
        act(actions, QStringLiteral("open:") + rel, QStringLiteral("Open in editor"), QStringLiteral("file-code"),
            QStringLiteral("primary"), exists(rel));
        const QString alternate = isSchemes ? QStringLiteral("system/fvSolution") : QStringLiteral("system/fvSchemes");
        act(actions, QStringLiteral("open:") + alternate,
            isSchemes ? QStringLiteral("fvSolution") : QStringLiteral("fvSchemes"),
            isSchemes ? QStringLiteral("calculator") : QStringLiteral("grid"), QString(), exists(alternate));
        secs.append(actions);
    }
    // ── Regions & fields ──────────────────────────────────────────────
    else if (node == QStringLiteral("regions")) {
        headerTitle = QStringLiteral("Regions & boundaries");
        headerSubtitle = QStringLiteral("Boundary patches from constant/polyMesh/boundary");
        headerIcon = QStringLiteral("layers");
        headerColor = kRegions;
        headerBadge = QStringLiteral("%1 patches").arg(c.patches.size());
        QStringList types;
        for (const auto &p : c.patches) if (!types.contains(p.type)) types << p.type;
        WbPropSection patches = sec(QStringLiteral("Regions"), QStringLiteral("layers"), kRegions);
        item(patches, QStringLiteral("Patch count"), QString::number(c.patches.size()));
        item(patches, QStringLiteral("Boundary faces"), QString::number(boundaryFaceCount(c)));
        item(patches, QStringLiteral("Types"), joinLimited(types));
        item(patches, QStringLiteral("State"), c.hasPolyMesh ? QStringLiteral("Mesh ready") : QStringLiteral("Mesh not generated"));
        for (const auto &p : c.patches) {
            item(patches, p.name, QStringLiteral("%1  ·  %2 faces").arg(p.type).arg(p.nFaces));
        }
        secs.append(patches);
        WbPropSection actions = sec(QStringLiteral("Actions"), QStringLiteral("zap"), WbTheme::Orange);
        act(actions, QStringLiteral("open:0/U"), QStringLiteral("Velocity U"), QStringLiteral("file-code"), QStringLiteral("primary"), exists(QStringLiteral("0/U")));
        act(actions, QStringLiteral("open:0/p"), QStringLiteral("Pressure p"), QStringLiteral("file-text"), QString(), exists(QStringLiteral("0/p")));
        act(actions, QStringLiteral("sync:patches"), QStringLiteral("Sync patches"), QStringLiteral("sync"));
        secs.append(actions);
    } else if (node.startsWith(QStringLiteral("patch:"))) {
        const QString patchName = node.mid(6);
        const WbCase::PatchInfo *found = nullptr;
        for (const auto &p : c.patches) if (p.name == patchName) { found = &p; break; }
        if (!found) {
            node = QStringLiteral("case");
            updateInspector(node);
            return;
        }
        headerTitle = found->name;
        headerSubtitle = QStringLiteral("Boundary patch  ·  %1").arg(found->type);
        headerIcon = QStringLiteral("layers");
        headerColor = kRegions;
        headerBadge = found->type;
        WbPropSection patch = sec(QStringLiteral("Patch"), QStringLiteral("layers"), kRegions);
        item(patch, QStringLiteral("Name"), found->name, true);
        item(patch, QStringLiteral("Type"), found->type);
        item(patch, QStringLiteral("Faces"), QString::number(found->nFaces));
        item(patch, QStringLiteral("Start face"), QString::number(found->startFace));
        item(patch, QStringLiteral("Scene colour"), patchColorName(*found));
        secs.append(patch);
        WbPropSection bcs = sec(QStringLiteral("Boundary conditions"), QStringLiteral("sliders"), kPhysics);
        item(bcs, QStringLiteral("Velocity (0/U)"), fieldPatchBC(dir.filePath(QStringLiteral("0/U")), found->name));
        item(bcs, QStringLiteral("Pressure (0/p)"), fieldPatchBC(dir.filePath(QStringLiteral("0/p")), found->name));
        secs.append(bcs);
        WbPropSection actions = sec(QStringLiteral("Actions"), QStringLiteral("zap"), WbTheme::Orange);
        act(actions, QStringLiteral("open:0/U"), QStringLiteral("Velocity U"), QStringLiteral("file-code"), QStringLiteral("primary"), exists(QStringLiteral("0/U")));
        act(actions, QStringLiteral("open:0/p"), QStringLiteral("Pressure p"), QStringLiteral("file-text"), QString(), exists(QStringLiteral("0/p")));
        secs.append(actions);
    } else if (node == QStringLiteral("fields")) {
        headerTitle = QStringLiteral("Fields");
        headerSubtitle = QStringLiteral("Volume fields in 0/");
        headerIcon = QStringLiteral("file-code");
        headerColor = kFields;
        headerBadge = QStringLiteral("%1 fields").arg(c.fields.size());
        WbPropSection fields = sec(QStringLiteral("Initial fields"), QStringLiteral("file-code"), kFields);
        item(fields, QStringLiteral("Count"), QString::number(c.fields.size()));
        for (const auto &f : c.fields)
            item(fields, f.name, f.classType);
        secs.append(fields);
        WbPropSection actions = sec(QStringLiteral("Actions"), QStringLiteral("zap"), WbTheme::Orange);
        act(actions, QStringLiteral("open:0/U"), QStringLiteral("Velocity U"), QStringLiteral("file-code"), QStringLiteral("primary"), exists(QStringLiteral("0/U")));
        act(actions, QStringLiteral("open:0/p"), QStringLiteral("Pressure p"), QStringLiteral("file-text"), QString(), exists(QStringLiteral("0/p")));
        act(actions, QStringLiteral("show:files"), QStringLiteral("Browse files"), QStringLiteral("folder-open"));
        secs.append(actions);
    } else if (node.startsWith(QStringLiteral("field:"))) {
        const QString fieldName = node.mid(6);
        const WbCase::FieldInfo *found = nullptr;
        for (const auto &f : c.fields) if (f.name == fieldName) { found = &f; break; }
        if (!found) {
            node = QStringLiteral("case");
            updateInspector(node);
            return;
        }
        const QString rel = dir.relativeFilePath(found->filePath);
        headerTitle = found->name;
        headerSubtitle = QStringLiteral("%1  ·  %2").arg(rel, found->classType);
        headerIcon = QStringLiteral("file-code");
        headerColor = kFields;
        headerBadge = found->classType.contains(QStringLiteral("Vector")) ? QStringLiteral("vector")
            : found->classType.contains(QStringLiteral("Scalar")) ? QStringLiteral("scalar") : QStringLiteral("field");
        WbPropSection info = sec(QStringLiteral("Field"), QStringLiteral("file-code"), kFields);
        item(info, QStringLiteral("Object"), found->name, true);
        item(info, QStringLiteral("Class"), found->classType);
        item(info, QStringLiteral("Dimensions"), fieldDimensions(found->filePath), true);
        item(info, QStringLiteral("File"), rel, true);
        item(info, QStringLiteral("Size"), QString::number(QFileInfo(found->filePath).size()) + QStringLiteral(" bytes"));
        secs.append(info);
        WbPropSection actions = sec(QStringLiteral("Actions"), QStringLiteral("zap"), WbTheme::Orange);
        act(actions, QStringLiteral("open:") + rel, QStringLiteral("Open in editor"), QStringLiteral("file-code"), QStringLiteral("primary"));
        if (rel != QStringLiteral("0/U") && exists(QStringLiteral("0/U"))) act(actions, QStringLiteral("open:0/U"), QStringLiteral("Velocity U"), QStringLiteral("file-code"));
        if (rel != QStringLiteral("0/p") && exists(QStringLiteral("0/p"))) act(actions, QStringLiteral("open:0/p"), QStringLiteral("Pressure p"), QStringLiteral("file-text"));
        secs.append(actions);
    }
    // ── Run ───────────────────────────────────────────────────────────
    else if (node == QStringLiteral("run")) {
        headerTitle = QStringLiteral("Run");
        headerSubtitle = QStringLiteral("Solver, resources and workflow");
        headerIcon = QStringLiteral("play-circle");
        headerColor = kRun;
        headerBadge = QStringLiteral("%1 cores").arg(c.processors);
        WbPropSection controls = sec(QStringLiteral("Run control"), QStringLiteral("clock"), kRun);
        buildRunControls(controls);
        secs.append(controls);
        WbPropSection prep = sec(QStringLiteral("Readiness"), QStringLiteral("check-circle"), kQuality);
        item(prep, QStringLiteral("Mesh"), meshStateText(c));
        item(prep, QStringLiteral("Parallel dirs"), QFileInfo::exists(dir.filePath(QStringLiteral("processor0")))
            ? QStringLiteral("processor0/ present") : QStringLiteral("not decomposed"));
        item(prep, QStringLiteral("Runtime"), m_runtime ? m_runtime->statusText() : QStringLiteral("—"));
        item(prep, QStringLiteral("Execution"), m_runtime ? m_runtime->backendDescription() : QStringLiteral("—"));
        secs.append(prep);
        WbPropSection actions = sec(QStringLiteral("Actions"), QStringLiteral("zap"), WbTheme::Orange);
        act(actions, QStringLiteral("run:workflow"), QStringLiteral("Run workflow"), QStringLiteral("play"), QStringLiteral("primary"), c.hasPolyMesh || c.hasBlockMeshDict);
        act(actions, QStringLiteral("show:runSetup"), QStringLiteral("Run setup"), QStringLiteral("sliders"));
        act(actions, QStringLiteral("run:solver"), QStringLiteral("Run solver"), QStringLiteral("zap"), QString(), c.hasPolyMesh);
        act(actions, QStringLiteral("open:system/controlDict"), QStringLiteral("controlDict"), QStringLiteral("file-code"));
        secs.append(actions);
    } else if (node == QStringLiteral("run:control")) {
        headerTitle = QStringLiteral("controlDict");
        headerSubtitle = QStringLiteral("system/controlDict  ·  time control");
        headerIcon = QStringLiteral("file-code");
        headerColor = kRun;
        headerBadge = c.application.isEmpty() ? QStringLiteral("unset") : c.application;
        WbPropSection controls = sec(QStringLiteral("Simulation control"), QStringLiteral("clock"), kRun);
        buildRunControls(controls);
        secs.append(controls);
        WbPropSection actions = sec(QStringLiteral("Actions"), QStringLiteral("zap"), WbTheme::Orange);
        act(actions, QStringLiteral("open:system/controlDict"), QStringLiteral("Open in editor"), QStringLiteral("file-code"), QStringLiteral("primary"));
        act(actions, QStringLiteral("show:runSetup"), QStringLiteral("Run setup"), QStringLiteral("sliders"));
        act(actions, QStringLiteral("run:solver"), QStringLiteral("Run solver"), QStringLiteral("play"));
        secs.append(actions);
    } else if (node == QStringLiteral("run:decompose")) {
        headerTitle = QStringLiteral("Parallel decomposition");
        headerSubtitle = QStringLiteral("system/decomposeParDict");
        headerIcon = QStringLiteral("decompose");
        headerColor = kRun;
        headerBadge = QStringLiteral("%1 subdomains").arg(c.processors);
        const QString decRaw = WbCase::readTextFile(dir.filePath(QStringLiteral("system/decomposeParDict")));
        QRegularExpression methodRe(QStringLiteral("\\bmethod\\s+([^;\\s]+)\\s*;"));
        const auto mm = methodRe.match(WbCase::stripComments(decRaw));
        WbPropSection dec = sec(QStringLiteral("Decomposition"), QStringLiteral("decompose"), kRun);
        item(dec, QStringLiteral("Subdomains"), QString::number(c.processors));
        item(dec, QStringLiteral("Method"), mm.hasMatch() ? mm.captured(1) : QStringLiteral("—"));
        item(dec, QStringLiteral("File"), shortFile(QStringLiteral("system/decomposeParDict")), true);
        item(dec, QStringLiteral("Processor dirs"), QFileInfo::exists(dir.filePath(QStringLiteral("processor0")))
            ? QStringLiteral("present") : QStringLiteral("not generated"));
        secs.append(dec);
        WbPropSection actions = sec(QStringLiteral("Actions"), QStringLiteral("zap"), WbTheme::Orange);
        act(actions, QStringLiteral("run:decompose"), QStringLiteral("Decompose"), QStringLiteral("decompose"), QStringLiteral("primary"), c.hasPolyMesh);
        act(actions, QStringLiteral("run:reconstruct"), QStringLiteral("Reconstruct"), QStringLiteral("reconstruct"), QString(), c.hasPolyMesh);
        act(actions, QStringLiteral("open:system/decomposeParDict"), QStringLiteral("Open in editor"), QStringLiteral("file-code"));
        secs.append(actions);
    }
    // ── Results / logs ────────────────────────────────────────────────
    else if (node == QStringLiteral("results") || node == QStringLiteral("results:latest")) {
        headerTitle = node == QStringLiteral("results:latest") ? QStringLiteral("Latest results") : QStringLiteral("Results");
        headerSubtitle = QStringLiteral("Time directories, logs and post-processing");
        headerIcon = QStringLiteral("monitor");
        headerColor = kResults;
        headerBadge = QStringLiteral("t = %1").arg(c.latestTime.isEmpty() ? QStringLiteral("0") : c.latestTime);
        WbPropSection state = sec(QStringLiteral("Solution state"), QStringLiteral("clock"), kResults);
        item(state, QStringLiteral("Latest time"), c.latestTime.isEmpty() ? QStringLiteral("0") : c.latestTime);
        item(state, QStringLiteral("Time directories"), joinLimited(c.timeDirs, 8));
        item(state, QStringLiteral("Log files"), QString::number(c.logFiles.size()));
        item(state, QStringLiteral("Solver"), c.application.isEmpty() ? QStringLiteral("—") : c.application, true);
        secs.append(state);
        WbPropSection actions = sec(QStringLiteral("Post-processing"), QStringLiteral("zap"), WbTheme::Orange);
        act(actions, QStringLiteral("run:paraView"), QStringLiteral("Open ParaView"), QStringLiteral("eye"), QStringLiteral("primary"));
        act(actions, QStringLiteral("run:foamToVTK"), QStringLiteral("Write VTK"), QStringLiteral("download"), QString(), c.hasPolyMesh);
        act(actions, QStringLiteral("run:postProcess"), QStringLiteral("Post-process"), QStringLiteral("monitor"), QString(), c.hasPolyMesh);
        act(actions, QStringLiteral("saveLog"), QStringLiteral("Save log"), QStringLiteral("download"));
        secs.append(actions);
    } else if (node == QStringLiteral("logs")) {
        headerTitle = QStringLiteral("Logs");
        headerSubtitle = QStringLiteral("Solver and utility logs in the case root");
        headerIcon = QStringLiteral("file-text");
        headerColor = kResults;
        headerBadge = QStringLiteral("%1 files").arg(c.logFiles.size());
        WbPropSection logs = sec(QStringLiteral("Log files"), QStringLiteral("file-text"), kResults);
        if (c.logFiles.isEmpty()) {
            item(logs, QStringLiteral("Logs"), QStringLiteral("No log.* files found in this case yet."));
        } else {
            for (const QString &l : c.logFiles.mid(0, 10))
                item(logs, l, breakablePath(dir.filePath(l)), true);
        }
        secs.append(logs);
        WbPropSection actions = sec(QStringLiteral("Actions"), QStringLiteral("zap"), WbTheme::Orange);
        act(actions, QStringLiteral("openFolder"), QStringLiteral("Open case folder"), QStringLiteral("folder-open"), QStringLiteral("primary"));
        act(actions, QStringLiteral("show:console"), QStringLiteral("Show output"), QStringLiteral("terminal"));
        act(actions, QStringLiteral("saveLog"), QStringLiteral("Save console log"), QStringLiteral("download"));
        secs.append(actions);
    } else {
        // Unknown node — fall back to the case overview.
        updateInspector(QStringLiteral("case"));
        return;
    }

    m_inspector->setHeader(headerTitle, headerSubtitle, headerIcon, headerColor, headerBadge);
    m_inspector->setSections(secs);
}
