// Developer utility for OFPlotDialog: renders the dialog offscreen to PNG and
// self-tests the CSV writer and the non-modal open/close/setSeries behaviour.
//
// Usage (from tests/plot_preview):
//   plot_preview [scenario] [output.png] [--size WxH] [--csv out.csv]
//   plot_preview --selftest
//
// Scenarios: dambreak (default), empty, single, onepoint, pressure, scales,
//            mixed, longnames, dense, negative, scientific, longtext, probeupdate
//
// Offscreen run (Windows):
//   $env:QT_QPA_PLATFORM='offscreen'; $env:QT_QPA_FONTDIR='C:\Windows\Fonts'
//   .\release\plot_preview.exe dambreak dambreak.png
#include <QApplication>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QKeyEvent>
#include <QLabel>
#include <QPixmap>
#include <QPushButton>
#include <QSize>
#include <QStringList>
#include <QTemporaryDir>
#include <QTextStream>

#include <cmath>
#include <limits>

#include "ofplotdialog.h"
#include "wbtheme.h"

namespace
{
struct Scenario
{
    QString title;
    QString subtitle;
    QVector<OFPlotSeries> series;
};

OFPlotSeries makeSeries(const QString &name, const QVector<double> &x, const QVector<double> &y,
                        const QColor &color)
{
    OFPlotSeries s;
    s.name = name;
    s.x = x;
    s.y = y;
    s.color = color;
    return s;
}

QVector<double> linspace(double a, double b, int n)
{
    QVector<double> values;
    values.reserve(n);
    for (int i = 0; i < n; ++i)
        values.append(n <= 1 ? a : a + (b - a) * double(i) / double(n - 1));
    return values;
}

// Typical damBreak alpha.water statistics over 11 time directories plus a probe.
Scenario damBreakScenario()
{
    Scenario s;
    s.title = QStringLiteral("Plot over Time — alpha.water");
    s.subtitle = QStringLiteral("examples/damBreak · 11 time directories · cell-centred mean over 2,268 cells");
    const QVector<double> t = linspace(0.0, 0.5, 11);
    s.series << makeSeries(QStringLiteral("Max"), t,
                           { 1.0, 1.0, 0.999, 0.997, 0.994, 0.991, 0.987, 0.983, 0.978, 0.974, 0.969 },
                           WbTheme::Orange);
    s.series << makeSeries(QStringLiteral("Mean"), t,
                           { 0.138, 0.146, 0.155, 0.165, 0.176, 0.188, 0.201, 0.215, 0.229, 0.243, 0.257 },
                           WbTheme::Accent);
    s.series << makeSeries(QStringLiteral("Min"), t, QVector<double>(t.size(), 0.0), WbTheme::Green);
    s.series << makeSeries(QStringLiteral("Probe (cell 123)"), t,
                           { 0.02, 0.05, 0.12, 0.24, 0.41, 0.58, 0.71, 0.79, 0.83, 0.84, 0.82 },
                           WbTheme::Purple);
    return s;
}

Scenario emptyScenario()
{
    Scenario s;
    s.title = QStringLiteral("Plot over Time — p");
    s.subtitle = QStringLiteral("examples/damBreak · no time directories contain field data");
    return s;
}

Scenario singleScenario()
{
    Scenario s;
    s.title = QStringLiteral("Plot over Time — alpha.water");
    s.subtitle = QStringLiteral("examples/damBreak · one series on the shared linear Y axis");
    const QVector<double> t = linspace(0.0, 0.5, 11);
    s.series << makeSeries(QStringLiteral("Mean"), t,
                           { 0.138, 0.146, 0.155, 0.165, 0.176, 0.188, 0.201, 0.215, 0.229, 0.243, 0.257 },
                           WbTheme::Accent);
    return s;
}

Scenario onePointScenario()
{
    Scenario s;
    s.title = QStringLiteral("Plot over Time — p");
    s.subtitle = QStringLiteral("examples/damBreak · single time directory · one sample");
    s.series << makeSeries(QStringLiteral("Mean"), { 0.25 }, { 0.512 }, WbTheme::Accent);
    return s;
}

// Large absolute values (static pressure in Pa): checks 6-digit tick labels.
Scenario pressureScenario()
{
    Scenario s;
    s.title = QStringLiteral("Plot over Time — p");
    s.subtitle = QStringLiteral("examples/damBreak · 21 time directories · static pressure [Pa]");
    const QVector<double> t = linspace(0.0, 2.0, 21);
    QVector<double> mx, mean, mn;
    for (int i = 0; i < 21; ++i) {
        const double tt = t.at(i);
        mx.append(100560.0 + 32.0 * i + 55.0 * std::sin(tt * 3.4));
        mean.append(100320.0 + 22.0 * i + 9.0 * std::cos(tt * 2.1));
        mn.append(100180.0 + 11.0 * i + 6.0 * std::sin(tt * 1.3));
    }
    s.series << makeSeries(QStringLiteral("Max"), t, mx, WbTheme::Orange);
    s.series << makeSeries(QStringLiteral("Mean"), t, mean, WbTheme::Accent);
    s.series << makeSeries(QStringLiteral("Min"), t, mn, WbTheme::Green);
    s.series << makeSeries(QStringLiteral("Probe (cell 123)"), t,
                           { 100210.0, 100260.0, 100330.0, 100420.0, 100530.0, 100650.0, 100760.0,
                             100850.0, 100920.0, 100960.0, 100990.0, 101010.0, 101030.0, 101050.0,
                             101070.0, 101090.0, 101110.0, 101130.0, 101150.0, 101170.0, 101190.0 },
                           WbTheme::Purple);
    return s;
}

// Series with very different magnitudes: one linear shared Y axis keeps the
// scale honest; the small series stays close to the bottom.
Scenario scalesScenario()
{
    Scenario s;
    s.title = QStringLiteral("Plot over Time — U");
    s.subtitle = QStringLiteral("examples/damBreak · 11 time directories · magnitudes from 0.02 to 126 on one linear axis");
    const QVector<double> t = linspace(0.0, 0.5, 11);
    s.series << makeSeries(QStringLiteral("Max"), t,
                           { 92.0, 96.5, 101.0, 104.0, 108.5, 112.0, 115.0, 118.5, 121.0, 124.0, 126.5 },
                           WbTheme::Orange);
    s.series << makeSeries(QStringLiteral("Mean"), t,
                           { 2.4, 2.5, 2.6, 2.72, 2.85, 2.97, 3.1, 3.22, 3.35, 3.47, 3.6 },
                           WbTheme::Accent);
    s.series << makeSeries(QStringLiteral("Min"), t,
                           { 0.02, 0.025, 0.031, 0.036, 0.042, 0.048, 0.053, 0.059, 0.065, 0.071, 0.077 },
                           WbTheme::Green);
    return s;
}

// Different x grids and missing values: statistics on 0.05 s steps, probe on odd
// steps with one missing sample.  Exercises the union-of-times CSV layout.
Scenario mixedScenario()
{
    Scenario s;
    s.title = QStringLiteral("Plot over Time — alpha.water");
    s.subtitle = QStringLiteral("examples/damBreak · statistics on 0.05 s steps, probe on odd steps (one sample missing)");
    s.series << makeSeries(QStringLiteral("Mean"), { 0.0, 0.1, 0.2, 0.3, 0.4, 0.5 },
                           { 0.16, 0.18, 0.21, 0.24, 0.27, 0.30 }, WbTheme::Accent);
    s.series << makeSeries(QStringLiteral("Probe (cell 123)"), { 0.05, 0.15, 0.25, 0.35, 0.45 },
                           { 0.08, 0.22, qQNaN(), 0.55, 0.62 }, WbTheme::Purple);
    return s;
}

// Long legend labels: the legend has to wrap onto a second row.
Scenario longNamesScenario()
{
    Scenario s;
    s.title = QStringLiteral("Plot over Time — alpha.water");
    s.subtitle = QStringLiteral("examples/damBreak · 11 time directories · long series names wrap in the legend");
    const QVector<double> t = linspace(0.0, 0.5, 11);
    s.series << makeSeries(QStringLiteral("Max (cell-centred)"), t,
                           { 1.0, 1.0, 0.999, 0.997, 0.994, 0.991, 0.987, 0.983, 0.978, 0.974, 0.969 },
                           WbTheme::Orange);
    s.series << makeSeries(QStringLiteral("Mean (cell-centred)"), t,
                           { 0.138, 0.146, 0.155, 0.165, 0.176, 0.188, 0.201, 0.215, 0.229, 0.243, 0.257 },
                           WbTheme::Accent);
    s.series << makeSeries(QStringLiteral("Min (cell-centred)"), t, QVector<double>(t.size(), 0.0), WbTheme::Green);
    s.series << makeSeries(QStringLiteral("Probe (cell 123)"), t,
                           { 0.02, 0.05, 0.12, 0.24, 0.41, 0.58, 0.71, 0.79, 0.83, 0.84, 0.82 },
                           WbTheme::Purple);
    s.series << makeSeries(QStringLiteral("Probe (cell 124)"), t,
                           { 0.30, 0.35, 0.42, 0.50, 0.58, 0.64, 0.70, 0.74, 0.76, 0.75, 0.73 },
                           WbTheme::Cyan);
    s.series << makeSeries(QStringLiteral("Probe (cell 125)"), t,
                           { 0.75, 0.78, 0.80, 0.79, 0.76, 0.71, 0.65, 0.60, 0.56, 0.53, 0.51 },
                           WbTheme::Red);
    return s;
}

// 121 samples: stress-tests the polyline and the adaptive marker size.
Scenario denseScenario()
{
    Scenario s;
    s.title = QStringLiteral("Plot over Time — p_rgh");
    s.subtitle = QStringLiteral("examples/damBreak · 121 time directories · dense sampling");
    const QVector<double> t = linspace(0.0, 12.0, 121);
    QVector<double> mx, mean;
    for (double tt : t) {
        mx.append(0.5 + 0.42 * std::sin(tt) * std::exp(-tt / 7.0));
        mean.append(0.5 + 0.18 * std::sin(tt * 0.8 + 0.6) * std::exp(-tt / 9.0));
    }
    s.series << makeSeries(QStringLiteral("Max"), t, mx, WbTheme::Orange);
    s.series << makeSeries(QStringLiteral("Mean"), t, mean, WbTheme::Accent);
    return s;
}

// Signed values around zero: negative tick labels and a slightly darker zero line.
Scenario negativeScenario()
{
    Scenario s;
    s.title = QStringLiteral("Plot over Time — p_rgh");
    s.subtitle = QStringLiteral("examples/damBreak · 11 time directories · signed values around zero");
    const QVector<double> t = linspace(0.0, 0.5, 11);
    s.series << makeSeries(QStringLiteral("Max"), t,
                           { 40.0, 44.0, 49.0, 53.0, 57.0, 60.0, 62.0, 61.0, 58.0, 55.0, 52.0 }, WbTheme::Orange);
    s.series << makeSeries(QStringLiteral("Mean"), t,
                           { -10.0, -6.0, -2.0, 1.5, 4.0, 6.5, 8.0, 7.0, 5.0, 2.0, -1.0 }, WbTheme::Accent);
    s.series << makeSeries(QStringLiteral("Min"), t,
                           { -42.0, -39.0, -36.0, -35.0, -33.0, -31.0, -30.0, -32.0, -34.0, -37.0, -40.0 }, WbTheme::Green);
    return s;
}

// Very small magnitudes: the whole axis switches to consistent e-notation.
Scenario scientificScenario()
{
    Scenario s;
    s.title = QStringLiteral("Plot over Time — k");
    s.subtitle = QStringLiteral("examples/damBreak · 11 time directories · small values use scientific tick labels");
    const QVector<double> t = linspace(0.0, 0.5, 11);
    s.series << makeSeries(QStringLiteral("Max"), t,
                           { 1.2e-5, 1.35e-5, 1.5e-5, 1.72e-5, 1.95e-5, 2.2e-5, 2.45e-5, 2.62e-5, 2.75e-5, 2.86e-5, 2.96e-5 },
                           WbTheme::Orange);
    s.series << makeSeries(QStringLiteral("Mean"), t,
                           { 4.0e-6, 4.6e-6, 5.2e-6, 6.0e-6, 6.8e-6, 7.6e-6, 8.4e-6, 9.0e-6, 9.5e-6, 9.9e-6, 1.02e-5 },
                           WbTheme::Accent);
    return s;
}

// Long title and subtitle: both wrap, the chart shrinks but stays readable.
Scenario longTextScenario()
{
    Scenario s = damBreakScenario();
    s.title = QStringLiteral("Plot over Time — alpha.water (cell-centred mean over the full damBreak domain, water column collapse)");
    s.subtitle = QStringLiteral("examples/damBreak · 11 time directories (0 to 0.5 s) · cell-centred mean over 2,268 cells · "
                                "values computed from the selected field alpha.water after the solver finished writing the last time directory");
    return s;
}

Scenario scenarioData(const QString &name, bool *known)
{
    if (known)
        *known = true;
    if (name == QLatin1String("dambreak") || name == QLatin1String("probeupdate"))
        return damBreakScenario();
    if (name == QLatin1String("empty"))
        return emptyScenario();
    if (name == QLatin1String("single"))
        return singleScenario();
    if (name == QLatin1String("onepoint"))
        return onePointScenario();
    if (name == QLatin1String("pressure"))
        return pressureScenario();
    if (name == QLatin1String("scales"))
        return scalesScenario();
    if (name == QLatin1String("mixed"))
        return mixedScenario();
    if (name == QLatin1String("longnames"))
        return longNamesScenario();
    if (name == QLatin1String("dense"))
        return denseScenario();
    if (name == QLatin1String("negative"))
        return negativeScenario();
    if (name == QLatin1String("scientific"))
        return scientificScenario();
    if (name == QLatin1String("longtext"))
        return longTextScenario();
    if (known)
        *known = false;
    return Scenario();
}

void settle()
{
    QCoreApplication::processEvents();
    QCoreApplication::processEvents();
}

QString withSuffix(const QString &path, const QString &suffix)
{
    const QFileInfo info(path);
    const QString ext = info.suffix();
    const QString stem = ext.isEmpty() ? info.fileName() : info.fileName().left(info.fileName().size() - ext.size() - 1);
    return info.absolutePath() + QLatin1Char('/') + stem + suffix + (ext.isEmpty() ? QString() : QLatin1Char('.') + ext);
}

int runRender(const QString &scenarioName, const QString &output, const QSize &size, const QString &csvPath)
{
    QTextStream console(stdout);
    QTextStream err(stderr);

    bool known = false;
    const Scenario scenario = scenarioData(scenarioName, &known);
    if (!known) {
        err << "Unknown scenario: " << scenarioName << Qt::endl;
        return 2;
    }

    if (scenarioName == QLatin1String("probeupdate")) {
        // Mirrors the WbMeshScene flow: open the plot with Min/Mean/Max, click the
        // mesh to place a probe, update the already-open dialog via setSeries().
        QVector<OFPlotSeries> stats = scenario.series;
        stats.removeLast();
        OFPlotDialog dialog(scenario.title,
                            QStringLiteral("examples/damBreak · 11 time directories · click the mesh to place a probe cell"),
                            stats, nullptr);
        dialog.resize(size);
        dialog.show();
        settle();
        const QSize before = dialog.size();
        const QPixmap firstShot = dialog.grab();
        if (firstShot.isNull() || !firstShot.save(output)) {
            err << "Cannot save " << output << Qt::endl;
            return 1;
        }
        dialog.setSeries(scenario.series, scenario.subtitle);
        settle();
        const QSize after = dialog.size();
        const QString afterPath = withSuffix(output, QStringLiteral("_after"));
        const QPixmap secondShot = dialog.grab();
        if (secondShot.isNull() || !secondShot.save(afterPath)) {
            err << "Cannot save " << afterPath << Qt::endl;
            return 1;
        }
        console << "probeupdate: before=" << before.width() << 'x' << before.height()
                << " series=" << stats.size() << " -> after=" << after.width() << 'x' << after.height()
                << " series=" << dialog.series().size() << Qt::endl;
        console << "saved " << QDir::toNativeSeparators(QFileInfo(output).absoluteFilePath()) << Qt::endl;
        console << "saved " << QDir::toNativeSeparators(QFileInfo(afterPath).absoluteFilePath()) << Qt::endl;
        dialog.reject();
        return (before == after) ? 0 : 1;
    }

    OFPlotDialog dialog(scenario.title, scenario.subtitle, scenario.series, nullptr);
    dialog.resize(size);
    dialog.show();
    settle();
    const QPixmap shot = dialog.grab();
    if (shot.isNull() || !shot.save(output)) {
        err << "Cannot save " << output << Qt::endl;
        return 1;
    }
    console << "rendered " << scenarioName << ": " << dialog.width() << 'x' << dialog.height()
            << " logical, image " << shot.width() << 'x' << shot.height()
            << " (dpr " << shot.devicePixelRatio() << "), series=" << dialog.series().size()
            << ", modal=" << (dialog.isModal() ? "yes" : "no") << Qt::endl;
    console << "saved " << QDir::toNativeSeparators(QFileInfo(output).absoluteFilePath()) << Qt::endl;

    if (!csvPath.isEmpty()) {
        QString error;
        const bool ok = dialog.exportCsv(csvPath, &error);
        console << "csv " << (ok ? "ok" : "FAILED") << ": "
                << QDir::toNativeSeparators(QFileInfo(csvPath).absoluteFilePath())
                << (ok ? QString() : QStringLiteral(" — ") + error) << Qt::endl;
        if (!ok)
            return 1;
        // Grab once more so the "Exported …" footer note can be reviewed too.
        settle();
        const QString exportedPath = withSuffix(output, QStringLiteral("_exported"));
        const QPixmap exportedShot = dialog.grab();
        if (!exportedShot.isNull() && exportedShot.save(exportedPath))
            console << "saved " << QDir::toNativeSeparators(QFileInfo(exportedPath).absoluteFilePath()) << Qt::endl;
    }
    dialog.reject();
    return 0;
}

int runSelfTest()
{
    QTextStream console(stdout);
    int failures = 0;
    const auto check = [&console, &failures](bool ok, const QString &what) {
        console << (ok ? "[PASS] " : "[FAIL] ") << what << Qt::endl;
        if (!ok)
            ++failures;
    };

    QTemporaryDir temp;
    check(temp.isValid(), QStringLiteral("temporary directory available for CSV output"));

    // ── 1. Construction, non-modal lifecycle, finished() signal ─────────────
    const Scenario dam = damBreakScenario();
    OFPlotDialog dlg(dam.title, dam.subtitle, dam.series, nullptr);
    check(!dlg.isModal(), QStringLiteral("dialog is not modal"));
    check(dlg.windowModality() == Qt::NonModal, QStringLiteral("windowModality is Qt::NonModal"));
    check(dlg.windowTitle() == dam.title, QStringLiteral("window title follows title argument"));
    check(dlg.minimumSize() == QSize(600, 420), QStringLiteral("minimum size is 600x420"));
    check(dlg.size() == QSize(760, 520), QStringLiteral("default size is 760x520"));
    check(dlg.fieldName() == QStringLiteral("alpha.water"), QStringLiteral("field name derived from title: alpha.water"));
    check(dlg.suggestedCsvFileName() == QStringLiteral("plot_alpha.water.csv"),
          QStringLiteral("suggested CSV name is plot_alpha.water.csv"));
    check(dlg.series().size() == 4, QStringLiteral("series() returns the 4 constructed series"));

    auto *exportBtn = dlg.findChild<QPushButton *>(QStringLiteral("OFPlotExport"));
    auto *closeBtn = dlg.findChild<QPushButton *>(QStringLiteral("OFPlotClose"));
    check(exportBtn != nullptr && exportBtn->isEnabled(), QStringLiteral("Export CSV… button exists and is enabled with data"));
    check(closeBtn != nullptr, QStringLiteral("Close button exists"));

    int finishedCount = 0;
    int lastResult = -1;
    QObject::connect(&dlg, &QDialog::finished, &dlg, [&finishedCount, &lastResult](int result) {
        ++finishedCount;
        lastResult = result;
    });

    dlg.show();
    settle();
    check(dlg.isVisible(), QStringLiteral("show() displays the dialog without blocking"));
    if (closeBtn) {
        closeBtn->click();
        settle();
    }
    check(!dlg.isVisible(), QStringLiteral("Close button hides the dialog"));
    check(finishedCount == 1 && lastResult == int(QDialog::Rejected),
          QStringLiteral("Close button emits QDialog::finished(Rejected)"));

    dlg.show();
    settle();
    {
        QKeyEvent esc(QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier);
        QApplication::sendEvent(&dlg, &esc);
        settle();
    }
    check(!dlg.isVisible(), QStringLiteral("Esc hides the dialog"));
    check(finishedCount == 2 && lastResult == int(QDialog::Rejected),
          QStringLiteral("Esc emits QDialog::finished(Rejected)"));

    // The system window close button goes through QWidget::close() -> QDialog::closeEvent().
    dlg.show();
    settle();
    dlg.close();
    settle();
    check(!dlg.isVisible() && finishedCount == 3 && lastResult == int(QDialog::Rejected),
          QStringLiteral("window-close (close()) hides the dialog and emits QDialog::finished(Rejected)"));

    // ── 2. Live update via setSeries() (probe added after the dialog opened) ─
    dlg.show();
    settle();
    const QSize before = dlg.size();
    QVector<OFPlotSeries> stats = dam.series;
    stats.removeLast(); // Min/Mean/Max only, no probe yet
    dlg.setSeries(stats);
    settle();
    check(dlg.series().size() == 3, QStringLiteral("setSeries(series) replaces all series (4 -> 3)"));
    check(dlg.size() == before, QStringLiteral("setSeries keeps the window geometry"));
    check(exportBtn && exportBtn->isEnabled(), QStringLiteral("Export remains enabled after setSeries"));

    dlg.setSeries(dam.series, QStringLiteral("probe placed at cell 123"));
    settle();
    check(dlg.series().size() == 4, QStringLiteral("setSeries adds the probe curve (3 -> 4)"));
    check(dlg.size() == before, QStringLiteral("adding a probe keeps the window geometry"));

    dlg.setSeries({});
    settle();
    check(dlg.series().isEmpty(), QStringLiteral("setSeries({}) clears all series"));
    check(exportBtn && !exportBtn->isEnabled(), QStringLiteral("Export is disabled when there is no data"));

    dlg.setSeries({ makeSeries(QStringLiteral("Broken"), { 0.1, 0.2 }, { qQNaN(), qQNaN() }, WbTheme::Accent) });
    settle();
    check(dlg.series().size() == 1 && exportBtn && !exportBtn->isEnabled(),
          QStringLiteral("series whose samples are all NaN count as no data (Export disabled)"));

    dlg.setSeries(dam.series);
    settle();
    check(exportBtn && exportBtn->isEnabled(), QStringLiteral("Export is re-enabled when data returns"));
    dlg.reject();

    OFPlotDialog emptyDlg(QStringLiteral("Plot over Time — p"), QStringLiteral("no data"), {}, nullptr);
    auto *emptyExport = emptyDlg.findChild<QPushButton *>(QStringLiteral("OFPlotExport"));
    check(emptyExport && !emptyExport->isEnabled(), QStringLiteral("empty dialog disables Export CSV"));
    emptyDlg.show();
    settle();
    check(emptyDlg.isVisible(), QStringLiteral("empty dialog still shows (No data state)"));
    emptyDlg.reject();

    // ── 3. CSV writer: comments, union of times, gaps, NaN, quoting, UTF-8 ──
    QVector<OFPlotSeries> csvSeries;
    csvSeries << makeSeries(QStringLiteral("Max"), { 0.3, 0.0, 0.1, 0.2 }, { 0.125, 1.0, 0.5, 0.25 }, WbTheme::Orange)
              << makeSeries(QStringLiteral("Probe (cell 7)"), { 0.05, 0.15, 0.25 }, { 0.1, qQNaN(), 0.3 }, WbTheme::Purple)
              << makeSeries(QStringLiteral("Min, \"x\""), { 0.0, 0.3 }, { 0.0, 0.0 }, WbTheme::Green);
    OFPlotDialog csvDlg(QStringLiteral("Plot over Time — alpha.water"),
                        QStringLiteral("unit test · 混合网格 α"), csvSeries, nullptr);
    const QString csvPath = temp.filePath(QStringLiteral("mixed.csv"));
    csvDlg.show();
    settle();
    auto *statusLabel = csvDlg.findChild<QLabel *>(QStringLiteral("OFPlotStatus"));
    QString error;
    const bool wrote = csvDlg.exportCsv(csvPath, &error);
    check(wrote, QStringLiteral("exportCsv reports success") + (error.isEmpty() ? QString() : QStringLiteral(" — ") + error));
    check(statusLabel != nullptr
              && statusLabel->text() == QStringLiteral("Exported 3 series · 6 rows → mixed.csv"),
          QStringLiteral("footer reports the export: 'Exported 3 series · 6 rows → mixed.csv'"));
    if (statusLabel)
        console << "  footer status: " << statusLabel->text() << Qt::endl;

    QByteArray bytes;
    {
        QFile f(csvPath);
        if (f.open(QIODevice::ReadOnly))
            bytes = f.readAll();
    }
    check(!bytes.isEmpty(), QStringLiteral("CSV file is not empty"));
    check(!bytes.startsWith("\xEF\xBB\xBF"), QStringLiteral("CSV has no UTF-8 BOM"));

    QString expected;
    expected += QStringLiteral("# field: alpha.water\n");
    expected += QStringLiteral("# title: Plot over Time — alpha.water\n");
    expected += QStringLiteral("# subtitle: unit test · 混合网格 α\n");
    expected += QStringLiteral("time,Max,Probe (cell 7),\"Min, \"\"x\"\"\"\n");
    expected += QStringLiteral("0,1,,0\n");
    expected += QStringLiteral("0.05,,0.1,\n");
    expected += QStringLiteral("0.1,0.5,,\n");
    expected += QStringLiteral("0.2,0.25,,\n");
    expected += QStringLiteral("0.25,,0.3,\n");
    expected += QStringLiteral("0.3,0.125,,0\n");
    const bool exact = bytes == expected.toUtf8();
    check(exact, QStringLiteral("CSV bytes match the expected comments, header, row union and empty cells"));
    if (!exact) {
        console << "--- actual CSV ---\n" << QString::fromUtf8(bytes)
                << "--- expected CSV ---\n" << expected << Qt::endl;
    }
    check(bytes.startsWith("# field: alpha.water\n"), QStringLiteral("first CSV line is '# field: alpha.water'"));

    // Non-ASCII survives the UTF-8 round trip.
    check(QString::fromUtf8(bytes).contains(QStringLiteral("unit test · 混合网格 α")),
          QStringLiteral("UTF-8 subtitle round-trips (· 混合网格 α)"));

    // File name sanitising / explicit field names.
    csvDlg.setFieldName(QStringLiteral("U (x)"));
    check(csvDlg.suggestedCsvFileName() == QStringLiteral("plot_U_x.csv"),
          QStringLiteral("setFieldName(\"U (x)\") suggests plot_U_x.csv"));
    OFPlotDialog noFieldDlg(QStringLiteral("alpha.water"), QString(), {}, nullptr);
    check(noFieldDlg.suggestedCsvFileName() == QStringLiteral("plot_alpha.water.csv"),
          QStringLiteral("a title without a dash is used as the field name"));

    // Static writer: empty field derives from the title; empty subtitle is omitted.
    {
        const QString path = temp.filePath(QStringLiteral("static.csv"));
        QString e2;
        const bool ok2 = OFPlotDialog::writeCsv(path, csvSeries, QString(), QStringLiteral("Plot over Time — p_rgh"),
                                                QString(), &e2);
        QFile f(path);
        const QString content = f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()) : QString();
        check(ok2 && content.startsWith(QStringLiteral("# field: p_rgh\n# title: Plot over Time — p_rgh\ntime,")),
              QStringLiteral("static writeCsv derives an empty field from the title and skips an empty subtitle"));
        if (!ok2)
            console << "  static writeCsv error: " << e2 << Qt::endl;
    }

    // I/O failure is reported, not crashed on.
    {
        QString e3;
        const bool ok3 = csvDlg.exportCsv(temp.filePath(QStringLiteral("no/such/dir/out.csv")), &e3);
        check(!ok3 && !e3.isEmpty(), QStringLiteral("exportCsv returns false with a message for an unwritable path"));
        if (!e3.isEmpty())
            console << "  expected failure message: " << e3 << Qt::endl;
        check(statusLabel != nullptr && statusLabel->text().startsWith(QStringLiteral("Export failed")),
              QStringLiteral("footer reports a failed export without leaving the stale success note"));
        if (statusLabel)
            console << "  footer status after failure: " << statusLabel->text() << Qt::endl;
    }

    // Replacing an existing file works (QSaveFile commit).
    {
        QString e4;
        const bool ok4 = csvDlg.exportCsv(csvPath, &e4);
        check(ok4, QStringLiteral("exportCsv overwrites an existing CSV"));
        check(statusLabel != nullptr
                  && statusLabel->text() == QStringLiteral("Exported 3 series · 6 rows → mixed.csv"),
              QStringLiteral("footer returns to the success note after a successful retry"));
    }
    csvDlg.reject();

    console << Qt::endl << (failures == 0 ? "SELFTEST OK" : QStringLiteral("SELFTEST FAILED (%1)").arg(failures))
            << Qt::endl;
    return failures == 0 ? 0 : 1;
}
}

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("OpenFOAM Workbench"));
    app.setOrganizationName(QStringLiteral("OpenFOAMGUI"));

    QStringList args = app.arguments();
    args.removeFirst();

    if (args.contains(QStringLiteral("--help")) || args.contains(QStringLiteral("-h"))) {
        QTextStream(stdout) << "Usage: plot_preview [scenario] [output.png] [--size WxH] [--csv out.csv]\n"
                               "       plot_preview --selftest\n"
                               "Scenarios: dambreak, empty, single, onepoint, pressure, scales, mixed, longnames, dense,\n"
                               "           negative, scientific, longtext, probeupdate\n";
        return 0;
    }
    if (args.contains(QStringLiteral("--selftest")))
        return runSelfTest();

    QString scenario = QStringLiteral("dambreak");
    QString output = QStringLiteral("plot_preview.png");
    QString csvPath;
    QSize size(760, 520);
    int positional = 0;
    for (int i = 0; i < args.size(); ++i) {
        const QString &arg = args.at(i);
        if (arg == QLatin1String("--size") && i + 1 < args.size()) {
            const QStringList parts = args.at(++i).toLower().split(QLatin1Char('x'));
            if (parts.size() == 2) {
                const int w = parts.at(0).toInt();
                const int h = parts.at(1).toInt();
                if (w > 0 && h > 0)
                    size = QSize(w, h);
            }
        } else if (arg == QLatin1String("--csv") && i + 1 < args.size()) {
            csvPath = args.at(++i);
        } else if (arg.startsWith(QLatin1String("--"))) {
            // Ignore unknown options so the harness stays forgiving.
        } else if (positional == 0) {
            scenario = arg;
            ++positional;
        } else if (positional == 1) {
            output = arg;
            ++positional;
        }
    }
    return runRender(scenario, output, size, csvPath);
}
