#ifndef OFPLOTDIALOG_H
#define OFPLOTDIALOG_H

#include <QColor>
#include <QDialog>
#include <QString>
#include <QVector>

// One curve of the "Plot over Time" dialog.  The caller (WbMeshScene) samples
// the values; the dialog only lays them out, draws them and exports them.
struct OFPlotSeries
{
    QString name;          // Legend label, e.g. "Max", "Mean", "Min", "Probe (cell 123)".
    QVector<double> x;     // Time values (normally ascending; sorted for drawing).
    QVector<double> y;     // Sampled values; non-finite entries count as missing.
    QColor color;          // Line/marker colour; an invalid colour gets a palette colour.
};

class OFPlotCanvas;
class OFElidedLabel;
class QLabel;
class QPushButton;

// Non-modal "Plot over Time" dialog: a custom-painted line chart (Qt Widgets
// only, no Qt Charts) with a legend, adaptive 1/2/5 ticks, CSV export and a
// Close button.  The constructor never calls exec(); the caller shows the
// dialog with show() and keeps ownership.  Close, Esc and the window close
// button all go through QDialog::reject(), which emits QDialog::finished(int).
class OFPlotDialog : public QDialog
{
    Q_OBJECT

public:
    explicit OFPlotDialog(const QString &title, const QString &subtitle,
                          const QVector<OFPlotSeries> &series, QWidget *parent = nullptr);

    // Replace all series (e.g. after a probe cell was picked or moved), recompute
    // the axes/legend and repaint.  Keeps the window geometry.  The optional
    // subtitle is only applied when non-empty.  Calling setSeries(series) with a
    // single argument is the normal way to refresh a probe curve.
    void setSeries(const QVector<OFPlotSeries> &series, const QString &subtitle = QString());
    QVector<OFPlotSeries> series() const;

    // Field name used for the "# field:" CSV comment and the default file name.
    // Defaults to the part of the title after the dash: "Plot over Time — alpha.water"
    // gives "alpha.water".
    void setFieldName(const QString &fieldName);
    QString fieldName() const;

    // Default name offered by the file dialog, e.g. "plot_alpha.water.csv".
    QString suggestedCsvFileName() const;

    // Export the current series as UTF-8 CSV and report the result in the
    // footer (short "Exported …" note, full path in the tooltip).  Returns false
    // and fills errorMessage on failure.  The Export CSV… button, which asks for
    // the path with QFileDialog, uses this same function.
    bool exportCsv(const QString &filePath, QString *errorMessage = nullptr);

    // CSV writer shared by exportCsv() and tests: "# field:" / "# title:" /
    // "# subtitle:" comments, a "time,<series names>" column row, then the union
    // of every sampled time.  Missing/non-finite values are left as empty cells.
    // UTF-8 without BOM, LF line endings, ',' separated, RFC 4180 quoting.
    static bool writeCsv(const QString &filePath, const QVector<OFPlotSeries> &series,
                         const QString &fieldName = QString(), const QString &title = QString(),
                         const QString &subtitle = QString(), QString *errorMessage = nullptr);

private slots:
    void exportCsvInteractively();

private:
    void refreshHeader();
    void rebuild();
    void updateStatus();
    void setStatus(const QString &text, const QString &state, const QString &toolTip = QString());

    QString m_title;
    QString m_subtitle;
    QString m_fieldName;
    QVector<OFPlotSeries> m_series;
    QString m_lastExportPath;   // non-empty while the footer shows "Exported …"

    QLabel *m_titleLabel = nullptr;
    QLabel *m_subtitleLabel = nullptr;
    OFPlotCanvas *m_canvas = nullptr;
    OFElidedLabel *m_status = nullptr;
    QPushButton *m_exportBtn = nullptr;
    QPushButton *m_closeBtn = nullptr;
};

#endif // OFPLOTDIALOG_H
