#include <QApplication>
#include <QSettings>
#include <QIcon>
#include "workbenchwindow.h"

int main(int argc, char *argv[])
{
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
    QApplication::setAttribute(Qt::AA_EnableHighDpiScaling);
#endif
    QApplication::setHighDpiScaleFactorRoundingPolicy(
        Qt::HighDpiScaleFactorRoundingPolicy::PassThrough);

    QApplication app(argc, argv);
    app.setApplicationName("OpenFOAM Workbench");
    app.setApplicationVersion("3.0");
    app.setOrganizationName("OpenFOAMGUI");
    app.setWindowIcon(QIcon(":/bychen.ico"));

    QSettings::setDefaultFormat(QSettings::IniFormat);

    // A positional argument (or --case <dir>) opens a case on startup.
    QString startupCase;
    const QStringList args = app.arguments();
    for (int i = 1; i < args.size(); ++i) {
        if (args.at(i) == QStringLiteral("--case") && i + 1 < args.size()) {
            startupCase = args.at(++i);
            break;
        }
        if (!args.at(i).startsWith(QLatin1Char('-'))) {
            startupCase = args.at(i);
            break;
        }
    }

    WorkbenchWindow window(startupCase);
    window.show();

    return app.exec();
}
