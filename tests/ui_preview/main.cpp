// Developer utility: renders the command palette offscreen so its layout and
// styling can be reviewed and documented without a display server.
//
// Usage: ui_preview <output.png>
#include <QApplication>
#include <QDir>
#include <QFileInfo>
#include <QHash>
#include <QPixmap>

#include "wbcommandpalette.h"
#include "wbcatalog.h"
#include "wbtheme.h"

namespace
{
QColor commandColor(const QString &category)
{
    const QString c = category.toLower();
    if (c.contains(QStringLiteral("mesh"))) return WbTheme::Accent;
    if (c.contains(QStringLiteral("parallel"))) return WbTheme::Purple;
    if (c.contains(QStringLiteral("post"))) return WbTheme::Cyan;
    if (c.contains(QStringLiteral("prepare"))) return WbTheme::Orange;
    return WbTheme::Green;
}

QString commandIcon(const QString &key)
{
    static const QHash<QString, QString> map = {
        { QStringLiteral("mesh"), QStringLiteral("mesh") },
        { QStringLiteral("snappy"), QStringLiteral("layers") },
        { QStringLiteral("surface"), QStringLiteral("layers") },
        { QStringLiteral("check"), QStringLiteral("check-circle") },
        { QStringLiteral("renumber"), QStringLiteral("grid") },
        { QStringLiteral("select"), QStringLiteral("filter") },
        { QStringLiteral("field"), QStringLiteral("file-code") },
        { QStringLiteral("patch"), QStringLiteral("layers") },
        { QStringLiteral("parallel"), QStringLiteral("decompose") },
        { QStringLiteral("merge"), QStringLiteral("reconstruct") },
        { QStringLiteral("chart"), QStringLiteral("monitor") },
        { QStringLiteral("export"), QStringLiteral("download") },
        { QStringLiteral("view"), QStringLiteral("eye") }
    };
    return map.value(key, QStringLiteral("command"));
}
}

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("OpenFOAM Workbench"));
    app.setOrganizationName(QStringLiteral("OpenFOAMGUI"));

    QVector<WbPaletteEntry> entries;
    for (const WbCommandDef &def : WbCatalog::commands()) {
        WbPaletteEntry e;
        e.id = QStringLiteral("cmd:") + def.id;
        e.title = def.title;
        e.description = def.description + QStringLiteral("  —  ") + def.commandLine();
        e.category = QStringLiteral("Command · ") + def.category;
        e.icon = commandIcon(def.icon);
        e.color = commandColor(def.category);
        entries.append(e);
    }
    auto addAction = [&](const QString &id, const QString &title, const QString &desc,
                         const QString &icon, const QColor &color) {
        WbPaletteEntry e;
        e.id = QStringLiteral("act:") + id;
        e.title = title;
        e.description = desc;
        e.category = QStringLiteral("Workspace");
        e.icon = icon;
        e.color = color;
        entries.append(e);
    };
    addAction(QStringLiteral("openCase"), QStringLiteral("Open Case…"),
              QStringLiteral("Choose an OpenFOAM case directory."), QStringLiteral("open-case"), WbTheme::Accent);
    addAction(QStringLiteral("newCase"), QStringLiteral("New Case…"),
              QStringLiteral("Create a case from a verified OpenFOAM v2606 template."), QStringLiteral("new-case"), WbTheme::Accent);
    addAction(QStringLiteral("sampleCase"), QStringLiteral("Open sample — lid-driven cavity"),
              QStringLiteral("Open the bundled 20 × 20 cavity with a pre-generated polyMesh."), QStringLiteral("cube"), WbTheme::Cyan);
    addAction(QStringLiteral("runSolver"), QStringLiteral("Run Solver"),
              QStringLiteral("Run the solver selected in Run Setup."), QStringLiteral("play"), WbTheme::Orange);
    addAction(QStringLiteral("showRunSetup"), QStringLiteral("Run Setup"),
              QStringLiteral("Open the solver, parallel and workflow settings in the left sidebar."), QStringLiteral("sliders"), WbTheme::Purple);
    addAction(QStringLiteral("runtimeSettings"), QStringLiteral("Runtime Settings…"),
              QStringLiteral("Detect OpenFOAM in WSL or edit the runtime environment in the left panel."), QStringLiteral("settings"), QColor(0x52, 0x6D, 0x8D));
    const QVector<QPair<QString, QString>> files = {
        { QStringLiteral("system/controlDict"), QStringLiteral("file-code") },
        { QStringLiteral("system/blockMeshDict"), QStringLiteral("file-code") },
        { QStringLiteral("system/fvSchemes"), QStringLiteral("file-code") },
        { QStringLiteral("constant/transportProperties"), QStringLiteral("file-code") },
        { QStringLiteral("0/U"), QStringLiteral("file-code") },
        { QStringLiteral("0/p"), QStringLiteral("file-text") }
    };
    for (const auto &f : files) {
        WbPaletteEntry e;
        e.id = QStringLiteral("file:") + f.first;
        e.title = QFileInfo(f.first).fileName();
        e.description = f.first;
        e.category = QStringLiteral("Case file");
        e.icon = f.second;
        e.color = QColor(0x52, 0x6D, 0x8D);
        entries.append(e);
    }

    QWidget host;
    host.resize(1400, 900);
    host.show();

    WbCommandPalette palette(&host);
    palette.setWindowFlags(Qt::Dialog | Qt::FramelessWindowHint);
    palette.setEntries(entries);
    palette.show();
    app.processEvents();

    const QString out = argc > 1 ? QString::fromLocal8Bit(argv[1]) : QStringLiteral("command_palette.png");
    QPixmap shot = palette.grab();
    if (!shot.save(out))
        return 1;
    return 0;
}
