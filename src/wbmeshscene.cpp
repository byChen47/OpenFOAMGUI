#include "wbmeshscene.h"

#include <QApplication>
#include <QCheckBox>
#include <QColorDialog>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFontMetricsF>
#include <QFormLayout>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QLinearGradient>
#include <QLocale>
#include <QMouseEvent>
#include <QMessageBox>
#include <QPainter>
#include <QPainterPath>
#include <QPen>
#include <QPixmap>
#include <QPolygonF>
#include <QProgressDialog>
#include <QPushButton>
#include <QRadialGradient>
#include <QRegularExpression>
#include <QResizeEvent>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QSizePolicy>
#include <QSlider>
#include <QSpinBox>
#include <QStandardPaths>
#include <QStringList>
#include <QTimer>
#include <QVBoxLayout>
#include <QWheelEvent>
#include <QtMath>
#include <QHideEvent>

#include <algorithm>
#include <cmath>
#include <functional>
#include <limits>
#include <utility>
#include <vector>

#include "ofgifwriter.h"
#include "ofcasesource.h"
#include "ofcolormap.h"
#include "ofcolormapdialog.h"
#include "ofplotdialog.h"
#include "ofsurfaceraster.h"

namespace {

constexpr int kMaxPreviewFaces = 40000;
constexpr double kFovDegrees = 32.0;

const QColor kAccent("#2B8CFF");
const QColor kAmber("#F2B84B");
const QColor kInk("#F2F7FD");
const QColor kMuted("#A2B8D4");
const QColor kDim("#6F8CAE");

// A plain QFrame accepts its own clicks; QWidget otherwise propagates an
// unhandled press to the scene, which would start an orbit while the user is
// interacting with the boundary list.
class BoundaryPanel : public QFrame
{
public:
    using QFrame::QFrame;

protected:
    void mousePressEvent(QMouseEvent *e) override { e->accept(); }
    void mouseDoubleClickEvent(QMouseEvent *e) override { e->accept(); }
    void mouseMoveEvent(QMouseEvent *e) override { e->accept(); }
    void mouseReleaseEvent(QMouseEvent *e) override { e->accept(); }
    void wheelEvent(QWheelEvent *e) override { e->accept(); }
};

// One clickable boundary row.  The checkbox, swatch and meta label are made
// mouse-transparent so a click anywhere on the row toggles the patch; the
// checkbox still exposes its normal accessible Toggle pattern.
class BoundaryRow : public QWidget
{
public:
    using QWidget::QWidget;
    std::function<void()> clicked;

protected:
    void mousePressEvent(QMouseEvent *e) override
    {
        if (e->button() == Qt::LeftButton) {
            e->accept();
            if (clicked)
                clicked();
            return;
        }
        QWidget::mousePressEvent(e);
    }
    void mouseDoubleClickEvent(QMouseEvent *e) override
    {
        if (e->button() == Qt::LeftButton) {
            e->accept();
            return;
        }
        QWidget::mouseDoubleClickEvent(e);
    }
};

QColor rgba(int r, int g, int b, int a)
{
    return QColor(r, g, b, qBound(0, a, 255));
}

QColor withAlpha(QColor c, int a)
{
    c.setAlpha(qBound(0, a, 255));
    return c;
}

QFont uiFont(int pixelSize, QFont::Weight weight = QFont::Normal, qreal letterSpacing = 0.0)
{
    QFont f(QStringLiteral("Segoe UI"));
    f.setPixelSize(pixelSize);
    f.setWeight(weight);
    if (!qFuzzyIsNull(letterSpacing)) {
        f.setLetterSpacing(QFont::AbsoluteSpacing, letterSpacing);
    }
    return f;
}

void drawGlassRect(QPainter &p, const QRectF &r, qreal radius, const QColor &fill,
                   const QColor &border, qreal borderWidth = 1.0)
{
    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setBrush(fill);
    p.setPen(QPen(border, borderWidth));
    p.drawRoundedRect(r.adjusted(0.5, 0.5, -0.5, -0.5), radius, radius);
    p.restore();
}

QString compactNumber(int value)
{
    return QLocale(QLocale::English, QLocale::UnitedStates).toString(value);
}

QString fieldNumber(double value)
{
    if (std::abs(value) < 1e-12)
        value = 0.0;
    return QLocale::c().toString(value, 'g', 4);
}

QVector3D cameraRotate(const QVector3D &v, double yawDeg, double pitchDeg)
{
    const double yaw = qDegreesToRadians(yawDeg);
    const double pitch = qDegreesToRadians(pitchDeg);
    const double x1 = v.x() * std::cos(yaw) + v.z() * std::sin(yaw);
    const double z1 = -v.x() * std::sin(yaw) + v.z() * std::cos(yaw);
    const double y1 = v.y();
    const double y2 = y1 * std::cos(pitch) - z1 * std::sin(pitch);
    const double z2 = y1 * std::sin(pitch) + z1 * std::cos(pitch);
    return QVector3D(float(x1), float(y2), float(z2));
}

// A soft isometric wireframe cube used on the welcome screen.  This is
// deliberately independent from the mesh camera: it is an illustrative
// blueprint, not a model of the current case.
void paintBlueprintCube(QPainter &p, const QPointF &center, double s, double alphaScale)
{
    const double yaw = -32.0;
    const double pitch = 22.0;
    const double px = 1.0, py = 0.82, pz = 0.86; // slight anisotropic cube

    auto project = [&](const QVector3D &v) {
        const QVector3D c = cameraRotate(v, yaw, pitch);
        const double camDist = 5.4;
        const double focal = s * 2.45;
        const double k = focal / std::max(0.5, camDist - c.z());
        return QPointF(center.x() + c.x() * k, center.y() - c.y() * k);
    };

    auto pt = [&](double x, double y, double z) {
        return QVector3D(float(x * px), float(y * py), float(z * pz));
    };

    // 1. Visible outer faces, far to near.
    struct FaceDef
    {
        QVector3D a, b, c, d;
        QColor color;
    };
    const QVector<FaceDef> faces = {
        {pt(-1, -1, -1), pt(-1, 1, -1), pt(-1, 1, 1), pt(-1, -1, 1), QColor("#1F59A8")},
        {pt(1, -1, -1), pt(1, -1, 1), pt(1, 1, 1), pt(1, 1, -1), QColor("#2E6FD0")},
        {pt(-1, -1, -1), pt(-1, -1, 1), pt(1, -1, 1), pt(1, -1, -1), QColor("#18467F")},
        {pt(-1, 1, -1), pt(1, 1, -1), pt(1, 1, 1), pt(-1, 1, 1), QColor("#4B93EE")},
        {pt(-1, -1, -1), pt(1, -1, -1), pt(1, 1, -1), pt(-1, 1, -1), QColor("#1A4C8C")},
        {pt(-1, -1, 1), pt(-1, 1, 1), pt(1, 1, 1), pt(1, -1, 1), QColor("#3579D6")},
    };
    struct ProjectedFace
    {
        QPolygonF poly;
        double depth = 0.0;
        QColor color;
    };
    std::vector<ProjectedFace> visible;
    for (const auto &f : faces) {
        const QVector3D n = QVector3D::crossProduct(f.b - f.a, f.c - f.a).normalized();
        const QVector3D cn = cameraRotate(n, yaw, pitch);
        if (cn.z() <= 0.03f) {
            continue;
        }
        ProjectedFace pf;
        const QVector3D corners[4] = {f.a, f.b, f.c, f.d};
        double depth = 0.0;
        for (const auto &corner : corners) {
            depth += cameraRotate(corner, yaw, pitch).z();
            pf.poly << project(corner);
        }
        pf.depth = depth / 4.0;
        pf.color = f.color;
        visible.push_back(pf);
    }
    std::sort(visible.begin(), visible.end(),
              [](const ProjectedFace &a, const ProjectedFace &b) { return a.depth < b.depth; });
    for (const auto &f : visible) {
        QColor fill = f.color;
        fill.setAlpha(qBound(0, int(58 * alphaScale), 255));
        QColor edge = QColor("#8EC9FF");
        edge.setAlpha(qBound(0, int(155 * alphaScale), 255));
        p.setBrush(fill);
        p.setPen(QPen(edge, 1.1));
        p.drawPolygon(f.poly);
    }

    // 2. Volumetric lattice lines.
    constexpr int n = 4;
    QVector<QVector3D> pts;
    pts.reserve((n + 1) * (n + 1) * (n + 1));
    for (int k = 0; k <= n; ++k) {
        for (int j = 0; j <= n; ++j) {
            for (int i = 0; i <= n; ++i) {
                const double x = -1.0 + 2.0 * i / n;
                const double y = -1.0 + 2.0 * j / n;
                const double z = -1.0 + 2.0 * k / n;
                pts.append(QVector3D(float(x * px), float(y * py), float(z * pz)));
            }
        }
    }
    auto at = [&](int i, int j, int k) { return pts[(k * (n + 1) + j) * (n + 1) + i]; };

    QPainterPath inner;
    QPainterPath boundary;
    auto addLine = [&](const QVector3D &a, const QVector3D &b, bool isBoundary) {
        QPainterPath &path = isBoundary ? boundary : inner;
        const QPointF pa = project(a);
        const QPointF pb = project(b);
        path.moveTo(pa);
        path.lineTo(pb);
    };
    for (int k = 0; k <= n; ++k) {
        for (int j = 0; j <= n; ++j) {
            for (int i = 0; i < n; ++i) {
                addLine(at(i, j, k), at(i + 1, j, k),
                        j == 0 || j == n || k == 0 || k == n);
            }
        }
    }
    for (int k = 0; k <= n; ++k) {
        for (int i = 0; i <= n; ++i) {
            for (int j = 0; j < n; ++j) {
                addLine(at(i, j, k), at(i, j + 1, k),
                        i == 0 || i == n || k == 0 || k == n);
            }
        }
    }
    for (int j = 0; j <= n; ++j) {
        for (int i = 0; i <= n; ++i) {
            for (int k = 0; k < n; ++k) {
                addLine(at(i, j, k), at(i, j, k + 1),
                        i == 0 || i == n || j == 0 || j == n);
            }
        }
    }
    p.setBrush(Qt::NoBrush);
    QColor innerColor = QColor(102, 172, 255);
    innerColor.setAlpha(qBound(0, int(30 * alphaScale), 255));
    p.setPen(QPen(innerColor, 0.9));
    p.drawPath(inner);
    QColor boundaryColor = QColor(128, 196, 255);
    boundaryColor.setAlpha(qBound(0, int(115 * alphaScale), 255));
    p.setPen(QPen(boundaryColor, 1.0));
    p.drawPath(boundary);

    // 3. Glowing outer silhouette.
    QPainterPath outline;
    const QVector3D corners[8] = {
        pt(-1, -1, -1), pt(1, -1, -1), pt(1, 1, -1), pt(-1, 1, -1),
        pt(-1, -1, 1),  pt(1, -1, 1),  pt(1, 1, 1),  pt(-1, 1, 1),
    };
    const int edges[12][2] = {{0, 1}, {1, 2}, {2, 3}, {3, 0}, {4, 5}, {5, 6},
                              {6, 7}, {7, 4}, {0, 4}, {1, 5}, {2, 6}, {3, 7}};
    for (const auto &e : edges) {
        outline.moveTo(project(corners[e[0]]));
        outline.lineTo(project(corners[e[1]]));
    }
    QColor glowColor = QColor(73, 158, 255);
    glowColor.setAlpha(qBound(0, int(42 * alphaScale), 255));
    p.setPen(QPen(glowColor, 4.5, Qt::SolidLine, Qt::RoundCap));
    p.drawPath(outline);
    QColor crispColor = QColor(177, 222, 255);
    crispColor.setAlpha(qBound(0, int(170 * alphaScale), 255));
    p.setPen(QPen(crispColor, 1.25, Qt::SolidLine, Qt::RoundCap));
    p.drawPath(outline);

    // 4. A handful of warm sensor/nodes on the top face.
    const QVector3D topNodes[4] = {
        pt(0.72, 1.0, 0.72), pt(-0.72, 1.0, 0.72),
        pt(0.72, 1.0, -0.72), pt(-0.72, 1.0, -0.72),
    };
    for (const auto &node : topNodes) {
        const QPointF q = project(node);
        QRadialGradient g(q, 11.0);
        QColor warm = QColor(kAmber);
        warm.setAlpha(qBound(0, int(105 * alphaScale), 255));
        g.setColorAt(0.0, warm);
        warm.setAlpha(0);
        g.setColorAt(1.0, warm);
        p.setBrush(g);
        p.setPen(Qt::NoPen);
        p.drawEllipse(q, 11.0, 11.0);
        QColor core = QColor("#FFE2A8");
        core.setAlpha(qBound(0, int(235 * alphaScale), 255));
        p.setBrush(core);
        p.drawEllipse(q, 2.1, 2.1);
    }
}

} // namespace

// ═══════════════════════════════════════════════════════════════════════════
// Construction
// ═══════════════════════════════════════════════════════════════════════════

WbMeshScene::WbMeshScene(QWidget *parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("wbMeshScene"));
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    setMouseTracking(true);
    setFocusPolicy(Qt::StrongFocus);
    setAttribute(Qt::WA_OpaquePaintEvent, false);
    setAccessibleName(QStringLiteral("Mesh scene"));
    setMinimumSize(320, 240);

    // Self-contained styling for the real child buttons.  The scene itself is
    // painted with QPainter, so this stylesheet only affects the buttons.
    setStyleSheet(QStringLiteral(R"QSS(
        QPushButton {
            font-family: "Segoe UI";
            font-size: 13px;
            font-weight: 600;
            outline: none;
        }
        QPushButton[wbRole="primary"] {
            background: #2B8CFF;
            color: #FFFFFF;
            border: 1px solid #5EB0FF;
            border-radius: 8px;
            padding: 0px 16px;
        }
        QPushButton[wbRole="primary"]:hover { background: #48A0FF; border-color: #8CC8FF; }
        QPushButton[wbRole="primary"]:pressed { background: #1B78E8; border-color: #3C90F0; }
        QPushButton[wbRole="secondary"] {
            background: rgba(255, 255, 255, 20);
            color: #E7F1FD;
            border: 1px solid rgba(180, 212, 250, 72);
            border-radius: 8px;
            padding: 0px 15px;
        }
        QPushButton[wbRole="secondary"]:hover {
            background: rgba(120, 180, 255, 40);
            border-color: rgba(160, 210, 255, 150);
        }
        QPushButton[wbRole="secondary"]:pressed { background: rgba(60, 120, 200, 64); }
        QPushButton[wbRole="sample"] {
            background: rgba(242, 184, 75, 22);
            color: #F8D48F;
            border: 1px solid rgba(242, 184, 75, 138);
            border-radius: 8px;
            padding: 0px 15px;
        }
        QPushButton[wbRole="sample"]:hover {
            background: rgba(242, 184, 75, 42);
            border-color: rgba(255, 210, 130, 220);
            color: #FFE6B7;
        }
        QPushButton[wbRole="sample"]:pressed { background: rgba(200, 140, 40, 70); }
        QPushButton[wbRole="tool"] {
            background: rgba(9, 22, 39, 196);
            color: #D7E7FA;
            border: 1px solid rgba(155, 195, 240, 54);
            border-radius: 7px;
            font-size: 12px;
            font-weight: 600;
            padding: 0px 10px;
        }
        QPushButton[wbRole="tool"]:hover {
            background: rgba(31, 74, 124, 228);
            border-color: rgba(124, 190, 255, 165);
            color: #FFFFFF;
        }
        QPushButton[wbRole="tool"]:pressed { background: rgba(22, 57, 98, 240); }
        QPushButton[wbRole="tool"]:checked {
            background: rgba(43, 140, 255, 64);
            border-color: rgba(112, 184, 255, 188);
            color: #FFFFFF;
        }
        QPushButton[wbRole="tool"]:checked:hover {
            background: rgba(58, 152, 255, 92);
            border-color: rgba(150, 207, 255, 228);
        }
        QFrame#WbBoundaryPanel {
            background: rgba(7, 17, 31, 226);
            border: 1px solid rgba(140, 185, 235, 46);
            border-radius: 10px;
        }
        QLabel#WbBoundaryTitle {
            color: #8FC3FF;
            font-family: "Segoe UI";
            font-size: 10px;
            font-weight: 700;
            letter-spacing: 1.3px;
        }
        QLabel#WbBoundaryCount {
            color: #7690B0;
            font-family: "Segoe UI";
            font-size: 10px;
        }
        QPushButton#WbBoundaryChip {
            background: transparent;
            color: #A9C8EE;
            border: 1px solid rgba(155, 195, 240, 48);
            border-radius: 5px;
            padding: 0px 7px;
            min-height: 20px;
            max-height: 20px;
            min-width: 26px;
            font-family: "Segoe UI";
            font-size: 10px;
            font-weight: 600;
        }
        QPushButton#WbBoundaryChip:hover {
            background: rgba(44, 99, 164, 150);
            color: #FFFFFF;
            border-color: rgba(124, 190, 255, 150);
        }
        QPushButton#WbBoundaryChip:disabled {
            color: #4F637D;
            border-color: rgba(155, 195, 240, 20);
        }
        QScrollArea#WbBoundaryScroll {
            background: transparent;
            border: none;
        }
        QScrollArea#WbBoundaryScroll > QWidget > QWidget { background: transparent; }
        QWidget#WbBoundaryRows { background: transparent; }
        QCheckBox#WbBoundaryCheck {
            color: #D7E7FA;
            background: transparent;
            font-family: "Segoe UI";
            font-size: 11px;
            spacing: 5px;
        }
        QCheckBox#WbBoundaryCheck:hover { color: #FFFFFF; }
        QCheckBox#WbBoundaryCheck::indicator { width: 13px; height: 13px; }
        QLabel#WbBoundaryMeta {
            color: #738CA9;
            background: transparent;
            font-family: "Segoe UI";
            font-size: 10px;
        }
        QWidget#WbBoundaryRow { background: transparent; border-radius: 5px; }
        QWidget#WbBoundaryRow:hover { background: rgba(72, 128, 188, 36); }
        QScrollArea#WbBoundaryScroll QScrollBar:vertical {
            background: transparent; width: 7px; margin: 1px;
        }
        QScrollArea#WbBoundaryScroll QScrollBar::handle:vertical {
            background: #2C4668; border-radius: 3px; min-height: 22px;
        }
        QScrollArea#WbBoundaryScroll QScrollBar::add-line:vertical,
        QScrollArea#WbBoundaryScroll QScrollBar::sub-line:vertical { height: 0; }
        QScrollArea#WbBoundaryScroll QScrollBar::add-page:vertical,
        QScrollArea#WbBoundaryScroll QScrollBar::sub-page:vertical { background: transparent; }
        QFrame#WbFieldBar {
            background: rgba(7, 17, 31, 226);
            border: 1px solid rgba(140, 185, 235, 46);
            border-radius: 10px;
        }
        QLabel#WbFieldBarLabel {
            color: #8FC3FF;
            font-family: "Segoe UI";
            font-size: 9px;
            font-weight: 700;
            letter-spacing: 1.2px;
        }
        QLabel#WbFieldError {
            color: #FFB38A;
            font-family: "Segoe UI";
            font-size: 10px;
        }
        QComboBox#WbFieldCombo {
            background: rgba(13, 30, 52, 236);
            color: #E3EEFB;
            border: 1px solid rgba(140, 185, 235, 62);
            border-radius: 6px;
            padding: 0px 22px 0px 9px;
            min-height: 26px;
            max-height: 26px;
            font-family: "Segoe UI";
            font-size: 11px;
        }
        QComboBox#WbFieldCombo:hover {
            border-color: rgba(124, 190, 255, 170);
            background: rgba(22, 48, 80, 240);
        }
        QComboBox#WbFieldCombo:disabled {
            color: #617A98;
            border-color: rgba(140, 185, 235, 28);
            background: rgba(13, 28, 47, 190);
        }
        QComboBox#WbFieldCombo::drop-down {
            border: none;
            width: 20px;
            subcontrol-origin: padding;
            subcontrol-position: center right;
        }
        QComboBox#WbFieldCombo::down-arrow {
            image: url(:/icons/chevron-down-light.svg);
            width: 11px;
            height: 11px;
        }
        QComboBox#WbFieldCombo QAbstractItemView {
            background: #FFFFFF;
            color: #1F2A3A;
            border: 1px solid #C9D4E2;
            selection-background-color: #E7F1FF;
            selection-color: #0B3B7E;
            outline: 0;
            padding: 4px;
            font-family: "Segoe UI";
            font-size: 11px;
        }
        QComboBox#WbFieldCombo QAbstractItemView::item { min-height: 24px; padding: 2px 6px; }
        QWidget#WbPlaneRow { background: transparent; }
        QLabel#WbPlaneLabel {
            color: #8FC3FF;
            font-family: "Segoe UI";
            font-size: 9px;
            font-weight: 700;
            letter-spacing: 1.2px;
        }
        QLabel#WbPlaneMode {
            color: #FFD08A;
            font-family: "Segoe UI";
            font-size: 10px;
            font-weight: 700;
            letter-spacing: 1.0px;
        }
        QLabel#WbPlaneValue {
            color: #DCE9F8;
            font-family: "Consolas";
            font-size: 11px;
        }
        QCheckBox#WbPlaneInvert {
            color: #D7E7FA;
            background: transparent;
            font-family: "Segoe UI";
            font-size: 11px;
            spacing: 5px;
        }
        QCheckBox#WbPlaneInvert::indicator { width: 13px; height: 13px; }
        QSlider#WbPlaneSlider { min-height: 18px; max-height: 18px; }
        QSlider#WbPlaneSlider::groove:horizontal {
            height: 3px;
            background: rgba(140, 185, 235, 70);
            border-radius: 2px;
        }
        QSlider#WbPlaneSlider::sub-page:horizontal {
            background: #2B8CFF;
            height: 3px;
            border-radius: 2px;
        }
        QSlider#WbPlaneSlider::handle:horizontal {
            background: #8CC8FF;
            border: 1px solid #2B8CFF;
            width: 12px;
            margin: -5px 0;
            border-radius: 6px;
        }
        QSlider#WbPlaneSlider::handle:horizontal:hover { background: #FFFFFF; }
        QPushButton#WbPlaneClose {
            background: transparent;
            color: #A9C8EE;
            border: 1px solid rgba(155, 195, 240, 48);
            border-radius: 5px;
            padding: 0px 8px;
            min-height: 20px;
            max-height: 20px;
            font-family: "Segoe UI";
            font-size: 10px;
            font-weight: 600;
        }
        QPushButton#WbPlaneClose:hover {
            background: rgba(44, 99, 164, 150);
            color: #FFFFFF;
            border-color: rgba(124, 190, 255, 150);
        }
        QPushButton#WbPlayButton {
            background: rgba(43, 140, 255, 58);
            color: #FFFFFF;
            border: 1px solid rgba(112, 184, 255, 168);
            border-radius: 6px;
            font-family: "Segoe UI";
            font-size: 11px;
            font-weight: 700;
            padding: 0px 10px;
            min-height: 26px;
            max-height: 26px;
        }
        QPushButton#WbPlayButton:hover { background: rgba(62, 154, 255, 96); }
        QPushButton#WbPlayButton:pressed { background: rgba(27, 110, 220, 150); }
        QPushButton#WbPlayButton:disabled, QPushButton#WbAnimButton:disabled {
            color: #5E7896;
            background: rgba(13, 28, 47, 170);
            border-color: rgba(140, 185, 235, 26);
        }
        QPushButton#WbAnimButton {
            background: rgba(13, 30, 52, 236);
            color: #D7E7FA;
            border: 1px solid rgba(140, 185, 235, 62);
            border-radius: 6px;
            font-family: "Segoe UI";
            font-size: 10px;
            font-weight: 600;
            padding: 0px 9px;
            min-height: 26px;
            max-height: 26px;
        }
        QPushButton#WbAnimButton:hover {
            border-color: rgba(124, 190, 255, 170);
            background: rgba(22, 48, 80, 240);
            color: #FFFFFF;
        }
        QPushButton#WbFieldChip {
            background: rgba(13, 30, 52, 236);
            color: #D7E7FA;
            border: 1px solid rgba(140, 185, 235, 62);
            border-radius: 6px;
            font-family: "Segoe UI";
            font-size: 10px;
            font-weight: 600;
            padding: 0px 8px;
            min-height: 26px;
            max-height: 26px;
        }
        QPushButton#WbFieldChip:hover {
            border-color: rgba(124, 190, 255, 170);
            background: rgba(22, 48, 80, 240);
            color: #FFFFFF;
        }
        QPushButton#WbFieldChip:disabled {
            color: #5E7896;
            background: rgba(13, 28, 47, 170);
            border-color: rgba(140, 185, 235, 26);
        }
        QPushButton#WbFieldChip:checked {
            color: #FFFFFF;
            background: rgba(43, 140, 255, 92);
            border-color: rgba(124, 190, 255, 200);
        }
        QPushButton#WbTimeStep {
            background: rgba(13, 30, 52, 236);
            color: #D7E7FA;
            border: 1px solid rgba(140, 185, 235, 62);
            border-radius: 6px;
            font-family: "Segoe UI";
            font-size: 10px;
            font-weight: 700;
            padding: 0px;
            min-height: 26px;
            max-height: 26px;
        }
        QPushButton#WbTimeStep:hover {
            border-color: rgba(124, 190, 255, 170);
            background: rgba(22, 48, 80, 240);
            color: #FFFFFF;
        }
        QPushButton#WbTimeStep:disabled {
            color: #4F6784;
            background: rgba(13, 28, 47, 150);
            border-color: rgba(140, 185, 235, 22);
        }
        QLabel#WbTimeMeta {
            color: #93AECA;
            font-family: "Consolas";
            font-size: 10px;
        }
        QSpinBox#WbFrameSpin, QSpinBox#WbParamSpin {
            background: rgba(13, 30, 52, 236);
            color: #E3EEFB;
            border: 1px solid rgba(140, 185, 235, 62);
            border-radius: 6px;
            padding: 0px 6px;
            min-height: 26px;
            max-height: 26px;
            font-family: "Segoe UI";
            font-size: 11px;
            selection-background-color: #2B8CFF;
            selection-color: #FFFFFF;
        }
        QSpinBox#WbFrameSpin::up-button, QSpinBox#WbFrameSpin::down-button { width: 0px; border: none; }
        QSpinBox#WbFrameSpin:disabled, QSpinBox#WbParamSpin:disabled {
            color: #617A98;
            border-color: rgba(140, 185, 235, 28);
            background: rgba(13, 28, 47, 190);
        }
        QSpinBox#WbParamSpin::up-button, QSpinBox#WbParamSpin::down-button {
            width: 16px;
            background: rgba(30, 66, 108, 180);
            border-left: 1px solid rgba(140, 185, 235, 40);
        }
        QSpinBox#WbParamSpin::up-button {
            subcontrol-origin: border;
            subcontrol-position: top right;
            border-top-right-radius: 6px;
        }
        QSpinBox#WbParamSpin::down-button {
            subcontrol-origin: border;
            subcontrol-position: bottom right;
            border-bottom-right-radius: 6px;
        }
        QWidget#WbContourControls, QWidget#WbVectorControls { background: transparent; }
        QLabel#WbParamValue {
            color: #DCE9F8;
            font-family: "Consolas";
            font-size: 10px;
        }
        QSlider#WbParamSlider { min-height: 18px; max-height: 18px; }
        QSlider#WbParamSlider::groove:horizontal {
            height: 3px;
            background: rgba(140, 185, 235, 70);
            border-radius: 2px;
        }
        QSlider#WbParamSlider::sub-page:horizontal {
            background: #2B8CFF;
            height: 3px;
            border-radius: 2px;
        }
        QSlider#WbParamSlider::handle:horizontal {
            background: #8CC8FF;
            border: 1px solid #2B8CFF;
            width: 12px;
            margin: -5px 0;
            border-radius: 6px;
        }
        QSlider#WbParamSlider::handle:horizontal:hover { background: #FFFFFF; }
        QSlider#WbParamSlider:disabled::sub-page:horizontal { background: rgba(140, 185, 235, 60); }
        QLabel#WbToolbarCaption {
            color: #7E9BBD;
            font-family: "Segoe UI";
            font-size: 8px;
            font-weight: 700;
            letter-spacing: 1.3px;
        }
        QFrame#WbToolSeparator {
            background: rgba(140, 185, 235, 58);
            border: none;
        }
        QFrame#WbViewBar {
            background: rgba(7, 17, 31, 226);
            border: 1px solid rgba(140, 185, 235, 46);
            border-radius: 10px;
        }
        QPushButton[wbRole="view"] {
            background: rgba(9, 22, 39, 196);
            color: #D7E7FA;
            border: 1px solid rgba(155, 195, 240, 54);
            border-radius: 6px;
            font-family: "Segoe UI";
            font-size: 10px;
            font-weight: 700;
            padding: 0px;
            min-height: 24px;
            max-height: 24px;
            min-width: 32px;
            max-width: 32px;
        }
        QPushButton[wbRole="view"]:hover {
            background: rgba(31, 74, 124, 228);
            border-color: rgba(124, 190, 255, 165);
            color: #FFFFFF;
        }
        QPushButton[wbRole="view"]:pressed { background: rgba(22, 57, 98, 240); }
        QPushButton[wbRole="view"]:checked {
            background: rgba(43, 140, 255, 92);
            border-color: rgba(124, 190, 255, 200);
            color: #FFFFFF;
        }
        QPushButton[wbRole="view"]:disabled {
            color: #4F6784;
            background: rgba(9, 22, 39, 120);
            border-color: rgba(155, 195, 240, 24);
        }
        QPushButton[wbRole="view"][wbWide="true"] {
            min-width: 48px;
            max-width: 48px;
            font-size: 9px;
        }
        QPushButton#WbBoundarySwatch {
            border-radius: 4px;
            border: 1px solid rgba(255, 255, 255, 110);
            padding: 0px;
            min-width: 15px; max-width: 15px;
            min-height: 15px; max-height: 15px;
            background: #5E7694;
        }
        QPushButton#WbBoundarySwatch:hover { border: 1px solid #FFFFFF; }
    )QSS"));

    createButtons();
    createToolbarDecor();
    createBoundaryPanel();
    createFieldBar();
    createPlaneRow();
    createViewBar();

    m_playTimer = new QTimer(this);
    m_playTimer->setInterval(450);
    connect(m_playTimer, &QTimer::timeout, this, &WbMeshScene::advancePlayback);

    // Live field/time catalogue while a solver is running: new time
    // directories and field files written during the run appear in the
    // FIELD/TIME selectors within about a second, without waiting for the run
    // to finish or resetting the camera/Slice/Clip state.
    m_fieldPollTimer = new QTimer(this);
    m_fieldPollTimer->setInterval(900);
    connect(m_fieldPollTimer, &QTimer::timeout, this, [this]() {
        if (m_exporting || m_state != State::Mesh || m_casePath.isEmpty() || !isVisible()
            || (window() && window()->isMinimized()))
            return;
        // Walk the case once: the signature computed here is handed to the
        // refresh instead of being computed a second time inside it.  The
        // signature now includes size/mtime, so overwritten field files reload
        // their values even when the field/time names are unchanged.
        const QString signature = fieldCatalogSignature();
        if (signature != m_fieldCatalogSignature)
            refreshFieldCatalogLive(signature, true);
    });

    m_toastTimer = new QTimer(this);
    m_toastTimer->setSingleShot(true);
    connect(m_toastTimer, &QTimer::timeout, this, &WbMeshScene::clearToast);

    updateButtonLayout();
    updateCursor();
}

WbMeshScene::~WbMeshScene() = default;

void WbMeshScene::createButtons()
{
    auto makeButton = [this](const QString &text, const char *role, const QString &accessibleName) {
        auto *btn = new QPushButton(text, this);
        btn->setProperty("wbRole", QString::fromLatin1(role));
        btn->setCursor(Qt::PointingHandCursor);
        btn->setFocusPolicy(Qt::NoFocus);
        btn->setAccessibleName(accessibleName);
        btn->hide();
        return btn;
    };

    // Opening an existing case is the primary action; creating a new case is
    // deliberately secondary so an opened case is never nudged towards "new".
    m_openCaseBtn = makeButton(QStringLiteral("Open case"), "primary", QStringLiteral("Open case"));
    m_newCaseBtn = makeButton(QStringLiteral("New case"), "secondary", QStringLiteral("New case"));
    m_sampleBtn = makeButton(QStringLiteral("Explore lid-driven cavity"), "sample",
                             QStringLiteral("Explore the lid-driven cavity sample case"));
    m_runMeshBtn = makeButton(QStringLiteral("Generate mesh with blockMesh"), "primary",
                              QStringLiteral("Generate mesh with blockMesh"));
    m_openDictBtn = makeButton(QStringLiteral("Open blockMeshDict"), "secondary",
                               QStringLiteral("Open system/blockMeshDict"));
    m_boundaryBtn = makeButton(QStringLiteral("Boundaries"), "tool",
                               QStringLiteral("Show or hide the boundary visibility list"));
    m_boundaryBtn->setCheckable(true);
    m_boundaryBtn->setChecked(true);
    m_dimsBtn = makeButton(QStringLiteral("Dimensions"), "tool",
                           QStringLiteral("Show or hide the domain size and volume"));
    m_dimsBtn->setCheckable(true);
    m_dimsBtn->setChecked(true);
    m_surfaceBtn = makeButton(QStringLiteral("Shape only"), "tool", QStringLiteral("Shape only view"));
    m_wireBtn = makeButton(QStringLiteral("Wireframe"), "tool", QStringLiteral("Toggle wireframe"));
    m_snapBtn = makeButton(QStringLiteral("Export PNG"), "tool", QStringLiteral("Export mesh snapshot"));
    m_sliceBtn = makeButton(QStringLiteral("Slice"), "tool", QStringLiteral("Slice plane"));
    m_sliceBtn->setCheckable(true);
    m_sliceBtn->setToolTip(QStringLiteral("Cut the field with an axis-aligned plane (ParaView-style Slice)"));
    m_clipBtn = makeButton(QStringLiteral("Clip"), "tool", QStringLiteral("Clip plane"));
    m_clipBtn->setCheckable(true);
    m_clipBtn->setToolTip(QStringLiteral("Keep one side of an axis-aligned plane and show the cut surface (ParaView-style Clip)"));
    m_plotBtn = makeButton(QStringLiteral("Plot"), "tool", QStringLiteral("Plot over time"));
    m_plotBtn->setToolTip(QStringLiteral("Plot the selected field over time (Min / Mean / Max and a probe cell)"));
    m_boundaryBtn->setToolTip(QStringLiteral("Show or hide the boundary visibility list (show/hide individual patches)"));
    m_dimsBtn->setToolTip(QStringLiteral("Show or hide the domain size and bounding-box volume"));
    m_surfaceBtn->setToolTip(QStringLiteral("Hide mesh lines and show only the overall shape"));
    m_wireBtn->setToolTip(QStringLiteral("Toggle shaded / wireframe"));
    m_snapBtn->setToolTip(QStringLiteral("Save a PNG or JPEG snapshot of the scene"));

    connect(m_newCaseBtn, &QPushButton::clicked, this, [this]() { emit newCaseRequested(); });
    connect(m_openCaseBtn, &QPushButton::clicked, this, [this]() { emit openCaseRequested(); });
    connect(m_sampleBtn, &QPushButton::clicked, this, [this]() { emit sampleCaseRequested(); });
    connect(m_runMeshBtn, &QPushButton::clicked, this, [this]() { emit runBlockMeshRequested(); });
    connect(m_openDictBtn, &QPushButton::clicked, this,
            [this]() { emit openFileRequested(QStringLiteral("system/blockMeshDict")); });
    // The public setters keep the button check state, the member flag and the
    // overlay layout in sync; the toggled signals drive them directly.
    connect(m_boundaryBtn, &QPushButton::toggled, this, &WbMeshScene::setBoundaryPanelVisible);
    connect(m_dimsBtn, &QPushButton::toggled, this, &WbMeshScene::setDimensionsVisible);
    connect(m_surfaceBtn, &QPushButton::clicked, this, [this]() { setShapeOnly(!m_shapeOnly); });
    connect(m_wireBtn, &QPushButton::clicked, this, [this]() { setWireframe(!m_wireframe); });
    connect(m_snapBtn, &QPushButton::clicked, this, &WbMeshScene::saveSnapshot);
    connect(m_sliceBtn, &QPushButton::clicked, this, [this]() {
        setPostMode(m_postMode == PostMode::Slice ? PostMode::None : PostMode::Slice);
    });
    connect(m_clipBtn, &QPushButton::clicked, this, [this]() {
        setPostMode(m_postMode == PostMode::Clip ? PostMode::None : PostMode::Clip);
    });
    connect(m_plotBtn, &QPushButton::clicked, this, &WbMeshScene::openPlotDialog);
}

// Small captions and separators that give the top-right command strip three
// readable groups: VIEW (mesh overlays), POST (field filters/analysis) and
// EXPORT.  They are positioned in updateButtonLayout().
void WbMeshScene::createToolbarDecor()
{
    const QString captions[3] = { QStringLiteral("VIEW"), QStringLiteral("POST"),
                                  QStringLiteral("EXPORT") };
    for (int i = 0; i < 3; ++i) {
        auto *label = new QLabel(captions[i], this);
        label->setObjectName(QStringLiteral("WbToolbarCaption"));
        label->setAlignment(Qt::AlignCenter);
        label->setAttribute(Qt::WA_TransparentForMouseEvents, true);
        label->hide();
        m_toolbarCaptions[i] = label;
    }
    for (int i = 0; i < 2; ++i) {
        auto *sep = new QFrame(this);
        sep->setObjectName(QStringLiteral("WbToolSeparator"));
        sep->setFixedWidth(1);
        sep->setAttribute(Qt::WA_TransparentForMouseEvents, true);
        sep->hide();
        m_toolSeparators[i] = sep;
    }
}

void WbMeshScene::createBoundaryPanel()
{
    auto *panel = new BoundaryPanel(this);
    m_boundaryPanel = panel;
    panel->setObjectName(QStringLiteral("WbBoundaryPanel"));
    panel->setAccessibleName(QStringLiteral("Boundary visibility"));
    panel->setFixedWidth(300);
    panel->hide();

    auto *root = new QVBoxLayout(panel);
    root->setContentsMargins(12, 10, 12, 10);
    root->setSpacing(7);

    auto *header = new QHBoxLayout();
    header->setContentsMargins(0, 0, 0, 0);
    header->setSpacing(6);
    auto *title = new QLabel(QStringLiteral("BOUNDARIES"), panel);
    title->setObjectName(QStringLiteral("WbBoundaryTitle"));
    header->addWidget(title);
    m_boundaryCount = new QLabel(panel);
    m_boundaryCount->setObjectName(QStringLiteral("WbBoundaryCount"));
    header->addWidget(m_boundaryCount);
    header->addStretch(1);

    auto makeChip = [&](const QString &text, const QString &tip) {
        auto *chip = new QPushButton(text, panel);
        chip->setObjectName(QStringLiteral("WbBoundaryChip"));
        chip->setCursor(Qt::PointingHandCursor);
        chip->setFocusPolicy(Qt::NoFocus);
        chip->setToolTip(tip);
        chip->setAccessibleName(tip);
        return chip;
    };
    m_boundaryAllBtn = makeChip(QStringLiteral("All"), QStringLiteral("Show all boundaries"));
    m_boundaryNoneBtn = makeChip(QStringLiteral("None"), QStringLiteral("Hide all boundaries"));
    m_boundaryResetBtn = makeChip(QStringLiteral("Reset"), QStringLiteral("Reset boundary colours to defaults"));
    header->addWidget(m_boundaryResetBtn);
    header->addWidget(m_boundaryAllBtn);
    header->addWidget(m_boundaryNoneBtn);
    root->addLayout(header);

    m_boundaryScroll = new QScrollArea(panel);
    m_boundaryScroll->setObjectName(QStringLiteral("WbBoundaryScroll"));
    m_boundaryScroll->setFrameShape(QFrame::NoFrame);
    m_boundaryScroll->setWidgetResizable(true);
    m_boundaryScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_boundaryScroll->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    m_boundaryScroll->setFocusPolicy(Qt::NoFocus);
    m_boundaryScroll->viewport()->setAutoFillBackground(false);
    m_boundaryRows = new QWidget(m_boundaryScroll);
    m_boundaryRows->setObjectName(QStringLiteral("WbBoundaryRows"));
    m_boundaryRows->setAutoFillBackground(false);
    m_boundaryLayout = new QVBoxLayout(m_boundaryRows);
    m_boundaryLayout->setContentsMargins(0, 0, 0, 0);
    m_boundaryLayout->setSpacing(0);
    m_boundaryLayout->setAlignment(Qt::AlignTop);
    m_boundaryScroll->setWidget(m_boundaryRows);
    root->addWidget(m_boundaryScroll);

    connect(m_boundaryAllBtn, &QPushButton::clicked, this, [this]() { setAllBoundariesVisible(true); });
    connect(m_boundaryNoneBtn, &QPushButton::clicked, this, [this]() { setAllBoundariesVisible(false); });
    connect(m_boundaryResetBtn, &QPushButton::clicked, this, &WbMeshScene::resetPatchColors);
}

void WbMeshScene::rebuildBoundaryPanel()
{
    if (!m_boundaryLayout || !m_boundaryPanel)
        return;
    while (QLayoutItem *item = m_boundaryLayout->takeAt(0)) {
        if (QWidget *widget = item->widget())
            widget->deleteLater();
        delete item;
    }
    m_hiddenPatches.clear();

    const QFont nameFont = uiFont(11);
    const QFont metaFont = uiFont(10);
    const QFontMetrics nameFm(nameFont);
    const QFontMetrics metaFm(metaFont);
    for (int i = 0; i < m_legend.size(); ++i) {
        const LegendEntry &entry = m_legend.at(i);
        auto *row = new BoundaryRow(m_boundaryRows);
        row->setObjectName(QStringLiteral("WbBoundaryRow"));
        row->setAttribute(Qt::WA_StyledBackground, true);
        row->setFixedHeight(29);
        row->setCursor(Qt::PointingHandCursor);
        auto *hl = new QHBoxLayout(row);
        hl->setContentsMargins(4, 2, 4, 2);
        hl->setSpacing(7);

        // The colour chip is its own button: clicking it opens a colour
        // chooser, while clicking anywhere else on the row still toggles the
        // patch.  (The chip must therefore NOT be mouse-transparent.)
        auto *swatch = new QPushButton(row);
        swatch->setObjectName(QStringLiteral("WbBoundarySwatch"));
        swatch->setFixedSize(15, 15);
        swatch->setCursor(Qt::PointingHandCursor);
        swatch->setFocusPolicy(Qt::NoFocus);
        swatch->setProperty("patchIndex", i);
        swatch->setStyleSheet(QStringLiteral("background:%1;").arg(entry.color.name()));
        swatch->setToolTip(QStringLiteral("Change the colour of %1").arg(entry.name));
        swatch->setAccessibleName(QStringLiteral("Boundary colour for %1").arg(entry.name));
        connect(swatch, &QPushButton::clicked, this, [this, i]() { choosePatchColor(i); });
        hl->addWidget(swatch, 0, Qt::AlignVCenter);

        auto *check = new QCheckBox(row);
        check->setObjectName(QStringLiteral("WbBoundaryCheck"));
        check->setFont(nameFont);
        check->setCursor(Qt::PointingHandCursor);
        check->setChecked(true);
        check->setText(nameFm.elidedText(entry.name, Qt::ElideMiddle, 122));
        check->setAccessibleName(QStringLiteral("Show boundary %1").arg(entry.name));
        const QString tip = QStringLiteral("%1  ·  %2  ·  %3 faces\nClick to show or hide this boundary in the scene.")
                                .arg(entry.name, entry.type, compactNumber(entry.count));
        check->setToolTip(tip);
        check->setAttribute(Qt::WA_TransparentForMouseEvents, true);
        hl->addWidget(check, 0, Qt::AlignVCenter);
        hl->addStretch(1);

        const QString metaText = QStringLiteral("%1 · %2").arg(entry.type, compactNumber(entry.count));
        auto *meta = new QLabel(metaFm.elidedText(metaText, Qt::ElideRight, 92), row);
        meta->setObjectName(QStringLiteral("WbBoundaryMeta"));
        meta->setFont(metaFont);
        meta->setToolTip(tip);
        meta->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
        meta->setAttribute(Qt::WA_TransparentForMouseEvents, true);
        hl->addWidget(meta, 0, Qt::AlignVCenter);

        row->clicked = [check]() { check->toggle(); };
        connect(check, &QCheckBox::toggled, this, [this, i](bool on) {
            if (on)
                m_hiddenPatches.remove(i);
            else
                m_hiddenPatches.insert(i);
            updateBoundaryPanelState();
            if (m_postMode == PostMode::Clip)
                rebuildPostGeometry();
            update();
        });
        m_boundaryLayout->addWidget(row);
    }
    updateBoundaryPanelState();
}

void WbMeshScene::updateBoundaryPanelState()
{
    if (!m_boundaryPanel || !m_boundaryCount)
        return;
    const int total = m_legend.size();
    int hidden = 0;
    for (int i = 0; i < total; ++i) {
        if (m_hiddenPatches.contains(i))
            ++hidden;
    }
    m_boundaryCount->setText(hidden > 0 ? QStringLiteral("%1 / %2 shown").arg(total - hidden).arg(total)
                                        : QStringLiteral("%1 patches").arg(total));
    if (m_boundaryAllBtn)
        m_boundaryAllBtn->setEnabled(hidden > 0);
    if (m_boundaryNoneBtn)
        m_boundaryNoneBtn->setEnabled(hidden < total);
}

void WbMeshScene::setAllBoundariesVisible(bool visible)
{
    const int total = m_legend.size();
    m_hiddenPatches.clear();
    if (!visible) {
        for (int i = 0; i < total; ++i)
            m_hiddenPatches.insert(i);
    }
    for (int i = 0; i < m_boundaryLayout->count(); ++i) {
        QWidget *row = m_boundaryLayout->itemAt(i)->widget();
        if (!row)
            continue;
        auto *check = row->findChild<QCheckBox *>(QStringLiteral("WbBoundaryCheck"));
        if (check) {
            QSignalBlocker blocker(check);
            check->setChecked(visible);
        }
    }
    updateBoundaryPanelState();
    if (m_postMode == PostMode::Clip)
        rebuildPostGeometry();
    update();
}

void WbMeshScene::choosePatchColor(int patchIndex)
{
    if (patchIndex < 0 || patchIndex >= m_legend.size())
        return;
    const LegendEntry &entry = m_legend.at(patchIndex);
    const QColor chosen = QColorDialog::getColor(
        entry.color, this, QStringLiteral("Boundary colour — ") + entry.name);
    if (!chosen.isValid())
        return;
    m_patchColorOverrides.insert(entry.name, chosen);
    m_legend[patchIndex].color = chosen;
    for (RenderFace &rf : m_renderFaces) {
        if (rf.patch == patchIndex)
            rf.color = chosen;
    }
    refreshBoundarySwatches();
    update();
}

void WbMeshScene::resetPatchColors()
{
    m_patchColorOverrides.clear();
    for (int i = 0; i < m_legend.size(); ++i) {
        const QVector3D rgb = OFMeshReader::colorForPatch(m_legend.at(i).name, m_legend.at(i).type);
        const QColor color = QColor::fromRgbF(qBound(0.0, double(rgb.x()), 1.0),
                                              qBound(0.0, double(rgb.y()), 1.0),
                                              qBound(0.0, double(rgb.z()), 1.0));
        m_legend[i].color = color;
        for (RenderFace &rf : m_renderFaces) {
            if (rf.patch == i)
                rf.color = color;
        }
    }
    refreshBoundarySwatches();
    update();
}

void WbMeshScene::refreshBoundarySwatches()
{
    if (!m_boundaryLayout)
        return;
    for (int i = 0; i < m_boundaryLayout->count(); ++i) {
        QWidget *row = m_boundaryLayout->itemAt(i)->widget();
        if (!row)
            continue;
        auto *swatch = row->findChild<QPushButton *>(QStringLiteral("WbBoundarySwatch"));
        if (!swatch)
            continue;
        const int index = swatch->property("patchIndex").toInt();
        if (index >= 0 && index < m_legend.size())
            swatch->setStyleSheet(QStringLiteral("background:%1;").arg(m_legend.at(index).color.name()));
    }
}

void WbMeshScene::layoutBoundaryPanel()
{
    if (!m_boundaryPanel || !m_boundaryScroll)
        return;
    const bool show = (m_state == State::Mesh) && m_showBoundaryPanel && !m_legend.isEmpty();
    if (!show) {
        m_boundaryPanel->hide();
        return;
    }

    const int panelW = qMin(300, qMax(240, width() - 20));
    const int rowH = 29;
    const double fixedH = 10.0 + 24.0 + 7.0 + 10.0;
    const int availableH = qMax(150, int(height() - 168));
    int listH = qMin(int(m_legend.size()) * rowH, int(availableH - fixedH));
    listH = qMax(58, listH);
    m_boundaryScroll->setFixedHeight(listH);
    m_boundaryScroll->setFixedWidth(panelW - 24);
    const int panelH = int(fixedH + listH);
    const int x = qMax(10, int(width() - 22 - panelW));
    const int y = qMax(10, int(height() - 22 - panelH));
    m_boundaryPanel->setGeometry(x, y, panelW, panelH);
    m_boundaryPanel->show();
    m_boundaryPanel->raise();
}

void WbMeshScene::setBoundaryPanelVisible(bool visible)
{
    m_showBoundaryPanel = visible;
    if (m_boundaryBtn) {
        QSignalBlocker blocker(m_boundaryBtn);
        m_boundaryBtn->setChecked(visible);
    }
    layoutBoundaryPanel();
    layoutViewBar();
    update();
}

void WbMeshScene::setDimensionsVisible(bool visible)
{
    m_showDimensions = visible;
    if (m_dimsBtn) {
        QSignalBlocker blocker(m_dimsBtn);
        m_dimsBtn->setChecked(visible);
    }
    update();
}

// ═══════════════════════════════════════════════════════════════════════════
// Field display (ParaView-style scalar / vector colouring)
// ═══════════════════════════════════════════════════════════════════════════

void WbMeshScene::createFieldBar()
{
    auto *bar = new BoundaryPanel(this); // overlay frame: consumes its own mouse events
    bar->setObjectName(QStringLiteral("WbFieldBar"));
    bar->setAccessibleName(QStringLiteral("Field display controls"));
    bar->hide();
    m_fieldBar = bar;

    auto *root = new QVBoxLayout(bar);
    root->setContentsMargins(12, 7, 12, 8);
    root->setSpacing(6);

    auto addLabel = [&](QHBoxLayout *row, const QString &text, QWidget *parent = nullptr) {
        auto *label = new QLabel(text, parent ? parent : bar);
        label->setObjectName(QStringLiteral("WbFieldBarLabel"));
        row->addWidget(label, 0, Qt::AlignVCenter);
        return label;
    };
    auto makeCombo = [&](const QString &accessible, const QString &tip, int minWidth, QWidget *parent) {
        auto *combo = new QComboBox(parent);
        combo->setObjectName(QStringLiteral("WbFieldCombo"));
        combo->setAccessibleName(accessible);
        combo->setToolTip(tip);
        combo->setMinimumWidth(minWidth);
        return combo;
    };
    auto makeStep = [&](const QString &text, const QString &accessible, const QString &tip) {
        auto *btn = new QPushButton(text, bar);
        btn->setObjectName(QStringLiteral("WbTimeStep"));
        btn->setAccessibleName(accessible);
        btn->setToolTip(tip);
        btn->setFocusPolicy(Qt::NoFocus);
        btn->setCursor(Qt::PointingHandCursor);
        btn->setFixedSize(28, 26);
        return btn;
    };

    // ── Row 1 · DATA: which field / component / interpolation to show ─────
    auto *dataRow = new QHBoxLayout();
    dataRow->setContentsMargins(0, 0, 0, 0);
    dataRow->setSpacing(6);

    addLabel(dataRow, QStringLiteral("FIELD"));
    m_fieldCombo = makeCombo(QStringLiteral("Physical field"),
                             QStringLiteral("Colour the mesh by an OpenFOAM volScalarField or volVectorField"),
                             150, bar);
    m_fieldCombo->setMaxVisibleItems(16);
    dataRow->addWidget(m_fieldCombo, 0, Qt::AlignVCenter);

    m_componentLabel = addLabel(dataRow, QStringLiteral("COMP"));
    m_componentCombo = makeCombo(QStringLiteral("Vector component"),
                                 QStringLiteral("Vector magnitude or a single component"), 96, bar);
    dataRow->addWidget(m_componentCombo, 0, Qt::AlignVCenter);

    m_dataLabel = addLabel(dataRow, QStringLiteral("DATA"));
    m_dataCombo = makeCombo(QStringLiteral("Field data mode"),
                            QStringLiteral("Point Data interpolates values at mesh vertices for a smooth field; Cell Data colours each cell"),
                            90, bar);
    m_dataCombo->addItem(QStringLiteral("Point Data"), QStringLiteral("point"));
    m_dataCombo->addItem(QStringLiteral("Cell Data"), QStringLiteral("cell"));
    m_dataCombo->setCurrentIndex(0);
    dataRow->addWidget(m_dataCombo, 0, Qt::AlignVCenter);

    m_fieldErrorLabel = new QLabel(QStringLiteral("Unavailable"), bar);
    m_fieldErrorLabel->setObjectName(QStringLiteral("WbFieldError"));
    m_fieldErrorLabel->setVisible(false);
    dataRow->addWidget(m_fieldErrorLabel, 0, Qt::AlignVCenter);
    dataRow->addStretch(1);
    root->addLayout(dataRow);

    // ── Row 2 · TIME: ParaView-style transport, time list, frame index ────
    auto *timeRow = new QHBoxLayout();
    timeRow->setContentsMargins(0, 0, 0, 0);
    timeRow->setSpacing(4);

    m_timeLabel = addLabel(timeRow, QStringLiteral("TIME"));
    m_firstBtn = makeStep(QStringLiteral("|◀"), QStringLiteral("First time step"),
                          QStringLiteral("Jump to the first time directory"));
    m_prevBtn = makeStep(QStringLiteral("◀"), QStringLiteral("Previous time step"),
                         QStringLiteral("Step back one time directory"));
    m_playBtn = new QPushButton(QStringLiteral("▶"), bar);
    m_playBtn->setObjectName(QStringLiteral("WbPlayButton"));
    m_playBtn->setAccessibleName(QStringLiteral("Play time sequence"));
    m_playBtn->setToolTip(QStringLiteral("Play through all time directories of the selected field (loops)"));
    m_playBtn->setFocusPolicy(Qt::NoFocus);
    m_playBtn->setCursor(Qt::PointingHandCursor);
    m_playBtn->setFixedWidth(30);
    m_nextBtn = makeStep(QStringLiteral("▶"), QStringLiteral("Next time step"),
                         QStringLiteral("Step forward one time directory"));
    m_lastBtn = makeStep(QStringLiteral("▶|"), QStringLiteral("Last time step"),
                         QStringLiteral("Jump to the latest time directory"));
    for (QPushButton *b : { m_firstBtn, m_prevBtn, m_playBtn, m_nextBtn, m_lastBtn })
        timeRow->addWidget(b, 0, Qt::AlignVCenter);

    m_timeCombo = makeCombo(QStringLiteral("Field time"),
                            QStringLiteral("Time directory used for the field"), 76, bar);
    timeRow->addWidget(m_timeCombo, 0, Qt::AlignVCenter);

    m_frameSpin = new QSpinBox(bar);
    m_frameSpin->setObjectName(QStringLiteral("WbFrameSpin"));
    m_frameSpin->setAccessibleName(QStringLiteral("Frame index"));
    m_frameSpin->setToolTip(QStringLiteral("Time directory index (0-based)"));
    m_frameSpin->setButtonSymbols(QAbstractSpinBox::NoButtons);
    m_frameSpin->setAlignment(Qt::AlignCenter);
    m_frameSpin->setRange(0, 0);
    m_frameSpin->setFixedWidth(50);
    timeRow->addWidget(m_frameSpin, 0, Qt::AlignVCenter);
    m_frameMaxLabel = new QLabel(QStringLiteral("max is 0"), bar);
    m_frameMaxLabel->setObjectName(QStringLiteral("WbTimeMeta"));
    m_frameMaxLabel->setToolTip(QStringLiteral("Highest time index; times are numbered from 0"));
    timeRow->addWidget(m_frameMaxLabel, 0, Qt::AlignVCenter);

    m_lockTimeBtn = new QPushButton(QStringLiteral("Lock time"), bar);
    m_lockTimeBtn->setObjectName(QStringLiteral("WbFieldChip"));
    m_lockTimeBtn->setCheckable(true);
    m_lockTimeBtn->setAccessibleName(QStringLiteral("Lock time"));
    m_lockTimeBtn->setToolTip(QStringLiteral("Freeze the current time: playback, stepping and auto-follow of new time directories are disabled"));
    m_lockTimeBtn->setFocusPolicy(Qt::NoFocus);
    m_lockTimeBtn->setCursor(Qt::PointingHandCursor);
    timeRow->addWidget(m_lockTimeBtn, 0, Qt::AlignVCenter);
    timeRow->addStretch(1);
    root->addLayout(timeRow);

    // ── Row 3 · DISPLAY: representation, contextual style, colour, export ─
    auto *displayRow = new QHBoxLayout();
    displayRow->setContentsMargins(0, 0, 0, 0);
    displayRow->setSpacing(6);

    m_repLabel = addLabel(displayRow, QStringLiteral("DISPLAY"));
    m_repCombo = makeCombo(QStringLiteral("Display representation"),
                           QStringLiteral("Field: coloured field · Contour: iso-lines / iso-surfaces · Vectors: arrows on the field"),
                           90, bar);
    m_repCombo->addItem(QStringLiteral("Field"), QStringLiteral("field"));
    m_repCombo->addItem(QStringLiteral("Contour"), QStringLiteral("contour"));
    m_repCombo->addItem(QStringLiteral("Vectors"), QStringLiteral("vectors"));
    m_repCombo->setCurrentIndex(0);
    displayRow->addWidget(m_repCombo, 0, Qt::AlignVCenter);

    // Contour styling (only visible for the Contour representation).
    m_contourControls = new QWidget(bar);
    m_contourControls->setObjectName(QStringLiteral("WbContourControls"));
    m_contourControls->setAttribute(Qt::WA_StyledBackground, false);
    auto *ch = new QHBoxLayout(m_contourControls);
    ch->setContentsMargins(0, 0, 0, 0);
    ch->setSpacing(5);
    addLabel(ch, QStringLiteral("LEVELS"), m_contourControls);
    m_isoLevelsSpin = new QSpinBox(m_contourControls);
    m_isoLevelsSpin->setObjectName(QStringLiteral("WbParamSpin"));
    m_isoLevelsSpin->setAccessibleName(QStringLiteral("Contour levels"));
    m_isoLevelsSpin->setToolTip(QStringLiteral("Number of evenly spaced iso values (1–10)"));
    m_isoLevelsSpin->setButtonSymbols(QAbstractSpinBox::PlusMinus);
    m_isoLevelsSpin->setRange(1, 10);
    m_isoLevelsSpin->setValue(m_isoLevels);
    m_isoLevelsSpin->setFixedWidth(58);
    ch->addWidget(m_isoLevelsSpin, 0, Qt::AlignVCenter);
    m_isoSliderLabel = addLabel(ch, QStringLiteral("ISO"), m_contourControls);
    m_isoValueSlider = new QSlider(Qt::Horizontal, m_contourControls);
    m_isoValueSlider->setObjectName(QStringLiteral("WbParamSlider"));
    m_isoValueSlider->setAccessibleName(QStringLiteral("Iso value"));
    m_isoValueSlider->setToolTip(QStringLiteral("Iso value for a single contour level"));
    m_isoValueSlider->setRange(0, 1000);
    m_isoValueSlider->setValue(m_isoPercent);
    m_isoValueSlider->setFixedWidth(76);
    m_isoValueSlider->setFocusPolicy(Qt::NoFocus);
    ch->addWidget(m_isoValueSlider, 0, Qt::AlignVCenter);
    m_isoValueLabel = new QLabel(m_contourControls);
    m_isoValueLabel->setObjectName(QStringLiteral("WbParamValue"));
    m_isoValueLabel->setMinimumWidth(40);
    ch->addWidget(m_isoValueLabel, 0, Qt::AlignVCenter);
    m_contourControls->hide();
    displayRow->addWidget(m_contourControls, 0, Qt::AlignVCenter);

    // Vector glyph styling (only visible for the Vectors representation).
    m_vectorControls = new QWidget(bar);
    m_vectorControls->setObjectName(QStringLiteral("WbVectorControls"));
    auto *vh = new QHBoxLayout(m_vectorControls);
    vh->setContentsMargins(0, 0, 0, 0);
    vh->setSpacing(5);
    addLabel(vh, QStringLiteral("DENSITY"), m_vectorControls);
    m_densitySlider = new QSlider(Qt::Horizontal, m_vectorControls);
    m_densitySlider->setObjectName(QStringLiteral("WbParamSlider"));
    m_densitySlider->setAccessibleName(QStringLiteral("Vector density"));
    m_densitySlider->setToolTip(QStringLiteral("Arrow density: 1 (sparse) … 10 (dense)"));
    m_densitySlider->setRange(1, 10);
    m_densitySlider->setValue(m_density);
    m_densitySlider->setFixedWidth(72);
    m_densitySlider->setFocusPolicy(Qt::NoFocus);
    vh->addWidget(m_densitySlider, 0, Qt::AlignVCenter);
    m_densityValueLabel = new QLabel(m_vectorControls);
    m_densityValueLabel->setObjectName(QStringLiteral("WbParamValue"));
    m_densityValueLabel->setMinimumWidth(24);
    vh->addWidget(m_densityValueLabel, 0, Qt::AlignVCenter);
    addLabel(vh, QStringLiteral("SCALE"), m_vectorControls);
    m_scaleSlider = new QSlider(Qt::Horizontal, m_vectorControls);
    m_scaleSlider->setObjectName(QStringLiteral("WbParamSlider"));
    m_scaleSlider->setAccessibleName(QStringLiteral("Vector scale"));
    m_scaleSlider->setToolTip(QStringLiteral("Arrow length scale (0.2× … 5.0×)"));
    m_scaleSlider->setRange(20, 500);
    m_scaleSlider->setValue(m_vectorScalePercent);
    m_scaleSlider->setFixedWidth(72);
    m_scaleSlider->setFocusPolicy(Qt::NoFocus);
    vh->addWidget(m_scaleSlider, 0, Qt::AlignVCenter);
    m_scaleValueLabel = new QLabel(m_vectorControls);
    m_scaleValueLabel->setObjectName(QStringLiteral("WbParamValue"));
    m_scaleValueLabel->setMinimumWidth(34);
    vh->addWidget(m_scaleValueLabel, 0, Qt::AlignVCenter);
    m_vectorControls->hide();
    displayRow->addWidget(m_vectorControls, 0, Qt::AlignVCenter);

    m_opacityLabel = addLabel(displayRow, QStringLiteral("OPACITY"));
    m_opacitySlider = new QSlider(Qt::Horizontal, bar);
    m_opacitySlider->setObjectName(QStringLiteral("WbParamSlider"));
    m_opacitySlider->setAccessibleName(QStringLiteral("Representation opacity"));
    m_opacitySlider->setToolTip(QStringLiteral("Opacity of contour surfaces and vector arrows (0–100%)"));
    m_opacitySlider->setRange(0, 100);
    m_opacitySlider->setValue(m_opacityPercent);
    m_opacitySlider->setFixedWidth(72);
    m_opacitySlider->setFocusPolicy(Qt::NoFocus);
    displayRow->addWidget(m_opacitySlider, 0, Qt::AlignVCenter);
    m_opacityValueLabel = new QLabel(bar);
    m_opacityValueLabel->setObjectName(QStringLiteral("WbParamValue"));
    m_opacityValueLabel->setMinimumWidth(34);
    displayRow->addWidget(m_opacityValueLabel, 0, Qt::AlignVCenter);
    displayRow->addStretch(1);

    m_paletteBtn = new QPushButton(QStringLiteral("Palette…"), bar);
    m_paletteBtn->setObjectName(QStringLiteral("WbFieldChip"));
    m_paletteBtn->setAccessibleName(QStringLiteral("Choose colour preset"));
    m_paletteBtn->setToolTip(QStringLiteral("Choose a ParaView-style colour-map preset (clicking the colour bar does the same)"));
    m_paletteBtn->setFocusPolicy(Qt::NoFocus);
    m_paletteBtn->setCursor(Qt::PointingHandCursor);
    displayRow->addWidget(m_paletteBtn, 0, Qt::AlignVCenter);

    m_labelColorBtn = new QPushButton(QStringLiteral("Labels…"), bar);
    m_labelColorBtn->setObjectName(QStringLiteral("WbFieldChip"));
    m_labelColorBtn->setAccessibleName(QStringLiteral("Colour bar label colour"));
    m_labelColorBtn->setToolTip(QStringLiteral("Change the colour of the colour-bar labels (right-click the colour bar also works)"));
    m_labelColorBtn->setFocusPolicy(Qt::NoFocus);
    m_labelColorBtn->setCursor(Qt::PointingHandCursor);
    displayRow->addWidget(m_labelColorBtn, 0, Qt::AlignVCenter);

    m_animateBtn = new QPushButton(QStringLiteral("Animation…"), bar);
    m_animateBtn->setObjectName(QStringLiteral("WbAnimButton"));
    m_animateBtn->setAccessibleName(QStringLiteral("Export field animation"));
    m_animateBtn->setToolTip(QStringLiteral("Export the selected field over all times as an animated GIF or PNG frame sequence"));
    m_animateBtn->setFocusPolicy(Qt::NoFocus);
    m_animateBtn->setCursor(Qt::PointingHandCursor);
    displayRow->addWidget(m_animateBtn, 0, Qt::AlignVCenter);
    root->addLayout(displayRow);

    // ── Signals ──────────────────────────────────────────────────────────
    connect(m_firstBtn, &QPushButton::clicked, this, [this]() { applyTimeIndex(0); });
    connect(m_prevBtn, &QPushButton::clicked, this, [this]() { stepTime(-1, false); });
    connect(m_nextBtn, &QPushButton::clicked, this, [this]() { stepTime(+1, false); });
    connect(m_lastBtn, &QPushButton::clicked, this, [this]() { stepTime(+1, true); });
    connect(m_playBtn, &QPushButton::clicked, this, [this]() { setPlaying(!m_playing); });
    connect(m_frameSpin, QOverload<int>::of(&QSpinBox::valueChanged), this, [this](int value) {
        if (m_lockTime || !m_timeCombo)
            return;
        if (value >= 0 && value < m_timeCombo->count() && value != m_timeCombo->currentIndex())
            m_timeCombo->setCurrentIndex(value);
    });
    connect(m_lockTimeBtn, &QPushButton::clicked, this, [this](bool checked) { setTimeLocked(checked); });
    connect(m_repCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int) {
        if (!m_repCombo)
            return;
        const QString data = m_repCombo->currentData().toString();
        if (data == QLatin1String("contour")) {
            setRepresentation(Representation::Contour);
        } else if (data == QLatin1String("vectors")) {
            const int fi = m_fieldCombo ? m_fieldCombo->currentIndex() - 1 : -1;
            const bool vectorField = fi >= 0 && fi < m_fieldInfos.size()
                                     && m_fieldInfos.at(fi).className == QLatin1String("volVectorField");
            if (!vectorField) {
                setToast(QStringLiteral("Vectors need a vector field such as U — select one in FIELD first."), true);
                QSignalBlocker blocker(m_repCombo);
                m_repCombo->setCurrentIndex(0);
                return;
            }
            setRepresentation(Representation::Vectors);
        } else {
            setRepresentation(Representation::Field);
        }
    });
    connect(m_isoLevelsSpin, QOverload<int>::of(&QSpinBox::valueChanged), this, [this](int value) {
        m_isoLevels = qBound(1, value, 10);
        updateRepresentationControls();
        rebuildDisplayGeometry();
        update();
    });
    connect(m_isoValueSlider, &QSlider::valueChanged, this, [this](int value) {
        m_isoPercent = qBound(0, value, 1000);
        updateRepresentationControls();
        rebuildDisplayGeometry();
        update();
    });
    connect(m_opacitySlider, &QSlider::valueChanged, this, [this](int value) {
        m_opacityPercent = qBound(0, value, 100);
        updateRepresentationControls();
        update();
    });
    connect(m_densitySlider, &QSlider::valueChanged, this, [this](int value) {
        m_density = qBound(1, value, 10);
        updateRepresentationControls();
        rebuildDisplayGeometry();
        update();
    });
    connect(m_scaleSlider, &QSlider::valueChanged, this, [this](int value) {
        m_vectorScalePercent = qBound(20, value, 500);
        updateRepresentationControls();
        rebuildDisplayGeometry();
        update();
    });
    connect(m_animateBtn, &QPushButton::clicked, this, &WbMeshScene::exportAnimation);
    connect(m_paletteBtn, &QPushButton::clicked, this, &WbMeshScene::chooseColorPreset);
    connect(m_labelColorBtn, &QPushButton::clicked, this, &WbMeshScene::chooseLabelColor);
    connect(m_dataCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int) {
        m_pointData = m_dataCombo && m_dataCombo->currentData().toString() == QLatin1String("point");
        update();
    });

    connect(m_fieldCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int) {
        if (!m_fieldCombo)
            return;
        setPlaying(false);
        closePlotDialog();
        const QString lockedTime = (m_lockTime && m_fieldActive && m_timeCombo)
                                       ? m_timeCombo->currentData().toString()
                                       : QString();
        const QString name = m_fieldCombo->currentData().toString();
        if (name.isEmpty()) {
            m_fieldActive = false;
            m_fieldData = OFFieldData();
            m_fieldCellColors.clear();
            m_fieldCellValues.clear();
            m_fieldError.clear();
            clearDisplayGeometry();
            if (m_postMode != PostMode::None)
                setPostMode(PostMode::None);
            updateFieldBarState();
            update();
            return;
        }
        const int idx = m_fieldCombo->currentIndex() - 1;
        if (idx >= 0 && idx < m_fieldInfos.size()) {
            populateFieldTimes(m_fieldInfos.at(idx));
            if (!lockedTime.isEmpty() && m_timeCombo) {
                const int ti = m_timeCombo->findData(lockedTime);
                if (ti >= 0) {
                    // populateFieldTimes() blocked signals; block this locked
                    // selection too so the single loadSelectedField() below is
                    // the only field read (it used to read the field twice).
                    QSignalBlocker blocker(m_timeCombo);
                    m_timeCombo->setCurrentIndex(ti);
                }
            }
            loadSelectedField();
        }
    });
    connect(m_timeCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int) {
        loadSelectedField();
    });
    connect(m_componentCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int) {
        closePlotDialog();
        loadSelectedField();
    });
}

namespace
{
// Scalar value of a cell-centred field for the active vector component
// ("mag", "x", "y", "z").  `index` is 0 for uniform fields.
double fieldScalarAt(const OFFieldData &data, const QString &component, int index)
{
    if (data.isVector) {
        const QVector3D v = data.vectors.value(index);
        if (component == QLatin1String("x"))
            return double(v.x());
        if (component == QLatin1String("y"))
            return double(v.y());
        if (component == QLatin1String("z"))
            return double(v.z());
        return double(v.length());
    }
    return data.scalars.value(index, qQNaN());
}

QString planeAxisName(int axis)
{
    return axis == 0 ? QStringLiteral("X") : (axis == 1 ? QStringLiteral("Y") : QStringLiteral("Z"));
}
}

void WbMeshScene::createPlaneRow()
{
    if (!m_fieldBar)
        return;
    auto *row = new QWidget(m_fieldBar);
    row->setObjectName(QStringLiteral("WbPlaneRow"));
    row->setAccessibleName(QStringLiteral("Slice and clip plane controls"));
    row->hide();
    m_planeRow = row;
    auto *hl = new QHBoxLayout(row);
    hl->setContentsMargins(0, 0, 0, 0);
    hl->setSpacing(6);

    auto addLabel = [&](const QString &text, const QString &objectName) {
        auto *label = new QLabel(text, row);
        label->setObjectName(objectName);
        hl->addWidget(label, 0, Qt::AlignVCenter);
        return label;
    };
    m_postModeLabel = addLabel(QStringLiteral("SLICE"), QStringLiteral("WbPlaneMode"));
    hl->addSpacing(6);
    addLabel(QStringLiteral("AXIS"), QStringLiteral("WbPlaneLabel"));
    m_axisCombo = new QComboBox(row);
    m_axisCombo->setObjectName(QStringLiteral("WbFieldCombo"));
    m_axisCombo->setAccessibleName(QStringLiteral("Plane axis"));
    m_axisCombo->setToolTip(QStringLiteral("Axis normal to the slice / clip plane"));
    m_axisCombo->addItem(QStringLiteral("X"), 0);
    m_axisCombo->addItem(QStringLiteral("Y"), 1);
    m_axisCombo->addItem(QStringLiteral("Z"), 2);
    m_axisCombo->setCurrentIndex(2);
    m_axisCombo->setFixedWidth(62);
    hl->addWidget(m_axisCombo, 0, Qt::AlignVCenter);
    hl->addSpacing(4);
    addLabel(QStringLiteral("POS"), QStringLiteral("WbPlaneLabel"));
    m_posSlider = new QSlider(Qt::Horizontal, row);
    m_posSlider->setObjectName(QStringLiteral("WbPlaneSlider"));
    m_posSlider->setAccessibleName(QStringLiteral("Plane position"));
    m_posSlider->setToolTip(QStringLiteral("Position of the plane along the selected axis"));
    m_posSlider->setRange(0, 1000);
    m_posSlider->setValue(500);
    m_posSlider->setMinimumWidth(150);
    m_posSlider->setMaximumWidth(240);
    m_posSlider->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    m_posSlider->setFocusPolicy(Qt::NoFocus);
    hl->addWidget(m_posSlider, 1, Qt::AlignVCenter);
    m_posValueLabel = new QLabel(row);
    m_posValueLabel->setObjectName(QStringLiteral("WbPlaneValue"));
    m_posValueLabel->setMinimumWidth(58);
    hl->addWidget(m_posValueLabel, 0, Qt::AlignVCenter);
    m_invertCheck = new QCheckBox(QStringLiteral("Invert"), row);
    m_invertCheck->setObjectName(QStringLiteral("WbPlaneInvert"));
    m_invertCheck->setAccessibleName(QStringLiteral("Invert clip side"));
    m_invertCheck->setToolTip(QStringLiteral("Keep the other side of the clip plane"));
    m_invertCheck->setFocusPolicy(Qt::NoFocus);
    hl->addWidget(m_invertCheck, 0, Qt::AlignVCenter);
    hl->addSpacing(4);
    m_postCloseBtn = new QPushButton(QStringLiteral("Close"), row);
    m_postCloseBtn->setObjectName(QStringLiteral("WbPlaneClose"));
    m_postCloseBtn->setAccessibleName(QStringLiteral("Close plane tool"));
    m_postCloseBtn->setToolTip(QStringLiteral("Close the Slice / Clip plane tool"));
    m_postCloseBtn->setFocusPolicy(Qt::NoFocus);
    m_postCloseBtn->setCursor(Qt::PointingHandCursor);
    hl->addWidget(m_postCloseBtn, 0, Qt::AlignVCenter);

    if (auto *rootLayout = qobject_cast<QVBoxLayout *>(m_fieldBar->layout()))
        rootLayout->addWidget(row);

    connect(m_axisCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int index) {
        m_postAxis = qBound(0, index, 2);
        rebuildPostGeometry();
    });
    connect(m_posSlider, &QSlider::valueChanged, this, [this](int value) {
        m_postPercent = qBound(0, value, 1000);
        rebuildPostGeometry();
    });
    connect(m_invertCheck, &QCheckBox::toggled, this, [this](bool checked) {
        m_postInvert = checked;
        rebuildPostGeometry();
    });
    connect(m_postCloseBtn, &QPushButton::clicked, this, [this]() { setPostMode(PostMode::None); });
}

// ── ParaView-style view controls ─────────────────────────────────────────────
// A compact ParaView-style view strip along the bottom: axis-aligned views
// (+X/-X/+Y/-Y/+Z/-Z), isometric, fit, and in-plane roll by ±90°.  These are
// the camera actions most used for locating features in a field view.
void WbMeshScene::createViewBar()
{
    auto *bar = new BoundaryPanel(this); // consumes its own mouse events
    bar->setObjectName(QStringLiteral("WbViewBar"));
    bar->setAccessibleName(QStringLiteral("View controls"));
    bar->hide();
    m_viewBar = bar;
    auto *row = new QHBoxLayout(bar);
    row->setContentsMargins(6, 6, 6, 6);
    row->setSpacing(4);

    auto add = [&](const QString &text, const QString &tip,
                   const QString &accessibleName, std::function<void()> action) {
        auto *btn = new QPushButton(text, bar);
        btn->setProperty("wbRole", QStringLiteral("view"));
        btn->setCursor(Qt::PointingHandCursor);
        btn->setFocusPolicy(Qt::NoFocus);
        btn->setToolTip(tip);
        btn->setAccessibleName(accessibleName);
        btn->setFixedSize(32, 24);
        connect(btn, &QPushButton::clicked, this, std::move(action));
        row->addWidget(btn);
        m_viewActionButtons.append(btn);
        return btn;
    };
    auto axisView = [this](int axis, bool positive) {
        return [this, axis, positive]() { setViewDirection(axis, positive); };
    };
    add(QStringLiteral("+X"), QStringLiteral("View from +X (look along −X)"),
        QStringLiteral("View from +X"), axisView(0, true));
    add(QStringLiteral("−X"), QStringLiteral("View from −X (look along +X)"),
        QStringLiteral("View from -X"), axisView(0, false));
    add(QStringLiteral("+Y"), QStringLiteral("View from +Y (look down)"),
        QStringLiteral("View from +Y"), axisView(1, true));
    add(QStringLiteral("−Y"), QStringLiteral("View from −Y (look up)"),
        QStringLiteral("View from -Y"), axisView(1, false));
    add(QStringLiteral("+Z"), QStringLiteral("View from +Z (front)"),
        QStringLiteral("View from +Z"), axisView(2, true));
    add(QStringLiteral("−Z"), QStringLiteral("View from −Z (back)"),
        QStringLiteral("View from -Z"), axisView(2, false));
    add(QStringLiteral("ISO"), QStringLiteral("Isometric view (fit)"),
        QStringLiteral("Isometric view"), [this]() { fitView(); });
    add(QStringLiteral("Fit"), QStringLiteral("Fit mesh to view"),
        QStringLiteral("Fit mesh to view"), [this]() { fitView(); });
    add(QStringLiteral("↺"), QStringLiteral("Roll view −90°"),
        QStringLiteral("Rotate view -90 degrees"), [this]() { rotateView(-90); });
    add(QStringLiteral("↻"), QStringLiteral("Roll view +90°"),
        QStringLiteral("Rotate view +90 degrees"), [this]() { rotateView(90); });

    auto *sep = new QFrame(bar);
    sep->setFixedSize(1, 20);
    sep->setStyleSheet(QStringLiteral("background: rgba(140, 185, 235, 58); border: none;"));
    row->addSpacing(3);
    row->addWidget(sep);
    row->addSpacing(3);

    auto addWide = [&](const QString &text, const QString &tip, const QString &accessibleName,
                       bool checkable) {
        auto *btn = new QPushButton(text, bar);
        btn->setProperty("wbRole", QStringLiteral("view"));
        btn->setProperty("wbWide", true);
        btn->setCursor(Qt::PointingHandCursor);
        btn->setFocusPolicy(Qt::NoFocus);
        btn->setToolTip(tip);
        btn->setAccessibleName(accessibleName);
        btn->setFixedSize(48, 24);
        btn->setCheckable(checkable);
        row->addWidget(btn);
        return btn;
    };
    m_perspBtn = addWide(QStringLiteral("Persp"),
                         QStringLiteral("Projection: perspective — click for orthographic"),
                         QStringLiteral("Perspective projection"), true);
    connect(m_perspBtn, &QPushButton::clicked, this, [this]() { setPerspective(!m_perspective); });
    m_lockViewBtn = addWide(QStringLiteral("Lock"),
                            QStringLiteral("Lock the view: orbit, pan, zoom, fit and axis views are disabled"),
                            QStringLiteral("Lock view"), true);
    connect(m_lockViewBtn, &QPushButton::clicked, this, [this](bool checked) { setViewLocked(checked); });
    updateViewControlsState();
}

void WbMeshScene::layoutViewBar()
{
    if (!m_viewBar)
        return;
    if (m_state != State::Mesh || width() < 760 || height() < 360) {
        m_viewBar->hide();
        return;
    }
    m_viewBar->adjustSize();
    const int w = qMax(m_viewBar->sizeHint().width(), m_viewBar->width());
    const int h = qMax(m_viewBar->sizeHint().height(), m_viewBar->height());
    // Bottom centre (ParaView's view toolbar position), shifted left when the
    // boundary panel occupies the bottom-right corner at this width.
    int x = qMax(100, (width() - w) / 2);
    const int y = height() - 22 - h;
    if (m_boundaryPanel && m_boundaryPanel->isVisible()) {
        const int panelLeft = m_boundaryPanel->geometry().left();
        if (x + w > panelLeft - 8)
            x = qMax(100, panelLeft - 8 - w);
    }
    m_viewBar->setGeometry(x, y, w, h);
    m_viewBar->show();
    m_viewBar->raise();
}

void WbMeshScene::setViewDirection(int axis, bool positive)
{
    if (m_state != State::Mesh || m_lockView)
        return;
    m_roll = 0.0f;
    m_zoom = 1.0f;
    m_pan = QPointF();
    m_dragging = false;
    m_dragMode = DragMode::None;
    if (axis == 0) {
        m_yaw = positive ? -90.0f : 90.0f;
        m_pitch = 0.0f;
    } else if (axis == 1) {
        m_yaw = 0.0f;
        m_pitch = positive ? 90.0f : -90.0f;
    } else {
        m_yaw = positive ? 0.0f : 180.0f;
        m_pitch = 0.0f;
    }
    update();
}

void WbMeshScene::rotateView(int degrees)
{
    if (m_state != State::Mesh || m_lockView)
        return;
    float roll = m_roll + float(degrees);
    while (roll > 180.0f)
        roll -= 360.0f;
    while (roll < -180.0f)
        roll += 360.0f;
    m_roll = roll;
    update();
}

// ── Time playback ────────────────────────────────────────────────────────────
void WbMeshScene::setPlaying(bool playing)
{
    if (playing) {
        if (m_lockTime) {
            playing = false;
        } else if (m_state != State::Mesh || !m_fieldActive || m_fieldInfos.isEmpty()) {
            setToast(QStringLiteral("Select a field before playing the time sequence."), true);
            playing = false;
        } else if (!m_timeCombo || m_timeCombo->count() < 2) {
            setToast(QStringLiteral("Only one time directory is available for this field."), true);
            playing = false;
        }
    }
    m_playing = playing;
    if (m_playTimer) {
        if (playing)
            m_playTimer->start();
        else
            m_playTimer->stop();
    }
    if (m_playBtn) {
        m_playBtn->setText(playing ? QStringLiteral("⏸") : QStringLiteral("▶"));
        m_playBtn->setAccessibleName(playing ? QStringLiteral("Pause time sequence")
                                             : QStringLiteral("Play time sequence"));
        m_playBtn->setToolTip(playing ? QStringLiteral("Pause time playback")
                                      : QStringLiteral("Play through all time directories of the selected field (loops)"));
    }
    update();
}

void WbMeshScene::stopPlayback()
{
    if (m_playing)
        setPlaying(false);
}

void WbMeshScene::advancePlayback()
{
    if (!m_playing || !m_timeCombo)
        return;
    const int count = m_timeCombo->count();
    if (count < 2) {
        stopPlayback();
        return;
    }
    const int next = (m_timeCombo->currentIndex() + 1) % count;
    m_timeCombo->setCurrentIndex(next); // triggers loadSelectedField() → new colours + legend
}

// ── Time transport, locks, projection and representation ─────────────────────
void WbMeshScene::applyTimeIndex(int index)
{
    if (m_lockTime || !m_timeCombo || index < 0 || index >= m_timeCombo->count())
        return;
    if (m_timeCombo->currentIndex() != index)
        m_timeCombo->setCurrentIndex(index);
}

void WbMeshScene::stepTime(int delta, bool toEnd)
{
    if (m_lockTime || !m_timeCombo || m_timeCombo->count() == 0)
        return;
    int idx = m_timeCombo->currentIndex();
    if (toEnd)
        idx = delta > 0 ? m_timeCombo->count() - 1 : 0;
    else
        idx = qBound(0, idx + delta, m_timeCombo->count() - 1);
    applyTimeIndex(idx);
}

void WbMeshScene::updateTimeControls()
{
    const bool hasField = m_fieldCombo && m_fieldCombo->currentIndex() > 0;
    const int count = m_timeCombo ? m_timeCombo->count() : 0;
    const int idx = m_timeCombo ? m_timeCombo->currentIndex() : -1;
    const bool multi = hasField && count > 1;
    const bool canStep = hasField && count > 0 && !m_lockTime;
    if (m_timeLabel)
        m_timeLabel->setVisible(hasField);
    if (m_timeCombo) {
        m_timeCombo->setVisible(hasField);
        m_timeCombo->setEnabled(hasField && !m_lockTime);
    }
    const bool stepVisible = hasField && count > 0;
    QPushButton *steps[] = { m_firstBtn, m_prevBtn, m_playBtn, m_nextBtn, m_lastBtn };
    for (QPushButton *b : steps) {
        if (b)
            b->setVisible(stepVisible);
    }
    if (m_firstBtn)
        m_firstBtn->setEnabled(canStep && idx > 0);
    if (m_prevBtn)
        m_prevBtn->setEnabled(canStep && idx > 0);
    if (m_nextBtn)
        m_nextBtn->setEnabled(canStep && idx >= 0 && idx < count - 1);
    if (m_lastBtn)
        m_lastBtn->setEnabled(canStep && idx >= 0 && idx < count - 1);
    if (m_playBtn)
        m_playBtn->setEnabled(multi && !m_lockTime);
    if (m_frameSpin) {
        m_frameSpin->setVisible(hasField);
        m_frameSpin->setEnabled(hasField && count > 0 && !m_lockTime);
        QSignalBlocker blocker(m_frameSpin);
        m_frameSpin->setRange(0, qMax(0, count - 1));
        m_frameSpin->setValue(qMax(0, idx));
    }
    if (m_frameMaxLabel) {
        m_frameMaxLabel->setVisible(hasField);
        m_frameMaxLabel->setText(QStringLiteral("max is %1").arg(qMax(0, count - 1)));
    }
    if (m_lockTimeBtn) {
        m_lockTimeBtn->setVisible(hasField);
        m_lockTimeBtn->setChecked(m_lockTime);
        m_lockTimeBtn->setText(m_lockTime ? QStringLiteral("Time locked") : QStringLiteral("Lock time"));
        m_lockTimeBtn->setAccessibleName(m_lockTime ? QStringLiteral("Unlock time")
                                                    : QStringLiteral("Lock time"));
        m_lockTimeBtn->setToolTip(m_lockTime
            ? QStringLiteral("Time is locked — click to allow stepping, playback and auto-follow again")
            : QStringLiteral("Freeze the current time: playback, stepping and auto-follow of new time directories are disabled"));
    }
}

void WbMeshScene::setTimeLocked(bool locked)
{
    m_lockTime = locked;
    if (m_lockTime)
        stopPlayback();
    if (m_lockTimeBtn) {
        QSignalBlocker blocker(m_lockTimeBtn);
        m_lockTimeBtn->setChecked(m_lockTime);
    }
    updateTimeControls();
    update();
}

void WbMeshScene::setViewLocked(bool locked)
{
    m_lockView = locked;
    if (m_lockView) {
        m_dragging = false;
        m_dragMode = DragMode::None;
    }
    if (m_lockViewBtn) {
        QSignalBlocker blocker(m_lockViewBtn);
        m_lockViewBtn->setChecked(m_lockView);
    }
    updateViewControlsState();
    updateCursor();
    update();
}

void WbMeshScene::setPerspective(bool perspective)
{
    if (m_lockView)
        return;
    m_perspective = perspective;
    updateViewControlsState();
    update();
}

void WbMeshScene::updateViewControlsState()
{
    const bool enabled = !m_lockView;
    for (QPushButton *b : std::as_const(m_viewActionButtons)) {
        if (b)
            b->setEnabled(enabled);
    }
    if (m_perspBtn) {
        m_perspBtn->setEnabled(enabled);
        m_perspBtn->setChecked(m_perspective);
        m_perspBtn->setText(m_perspective ? QStringLiteral("Persp") : QStringLiteral("Ortho"));
        m_perspBtn->setAccessibleName(m_perspective ? QStringLiteral("Perspective projection (on)")
                                                    : QStringLiteral("Orthographic projection (on)"));
        m_perspBtn->setToolTip(m_perspective
            ? QStringLiteral("Projection: perspective — click for orthographic")
            : QStringLiteral("Projection: orthographic — click for perspective"));
    }
    if (m_lockViewBtn) {
        QSignalBlocker blocker(m_lockViewBtn);
        m_lockViewBtn->setChecked(m_lockView);
        m_lockViewBtn->setText(m_lockView ? QStringLiteral("Locked") : QStringLiteral("Lock"));
        m_lockViewBtn->setAccessibleName(m_lockView ? QStringLiteral("Unlock view") : QStringLiteral("Lock view"));
        m_lockViewBtn->setToolTip(m_lockView
            ? QStringLiteral("View is locked — click to re-enable orbit, pan, zoom and axis views")
            : QStringLiteral("Lock the view: orbit, pan, zoom, fit and axis views are disabled"));
    }
}

void WbMeshScene::updateRepresentationControls()
{
    const int fi = m_fieldCombo ? m_fieldCombo->currentIndex() - 1 : -1;
    const bool hasField = fi >= 0 && fi < m_fieldInfos.size();
    const bool isContour = hasField && m_rep == Representation::Contour;
    const bool isVectors = hasField && m_rep == Representation::Vectors;
    if (m_repLabel)
        m_repLabel->setVisible(hasField);
    if (m_repCombo) {
        m_repCombo->setVisible(hasField);
        m_repCombo->setEnabled(hasField);
        const int want = m_rep == Representation::Contour ? 1
                         : (m_rep == Representation::Vectors ? 2 : 0);
        if (m_repCombo->currentIndex() != want) {
            QSignalBlocker blocker(m_repCombo);
            m_repCombo->setCurrentIndex(want);
        }
    }
    if (m_contourControls)
        m_contourControls->setVisible(isContour);
    if (m_vectorControls)
        m_vectorControls->setVisible(isVectors);
    // Contour always interpolates the vertex values (Point Data), so the DATA
    // toggle only applies to Field / Vectors backdrops.
    if (m_dataCombo)
        m_dataCombo->setEnabled(hasField && !isContour);
    const bool singleIso = isContour && m_isoLevels <= 1;
    if (m_isoSliderLabel)
        m_isoSliderLabel->setVisible(singleIso);
    if (m_isoValueSlider) {
        m_isoValueSlider->setVisible(singleIso);
        QSignalBlocker blocker(m_isoValueSlider);
        m_isoValueSlider->setValue(qBound(0, m_isoPercent, 1000));
    }
    if (m_isoValueLabel) {
        m_isoValueLabel->setVisible(singleIso);
        if (singleIso) {
            const double iso = m_fieldMin + (m_fieldMax - m_fieldMin) * (m_isoPercent / 1000.0);
            m_isoValueLabel->setText(fieldNumber(iso));
        }
    }
    if (m_isoLevelsSpin) {
        QSignalBlocker blocker(m_isoLevelsSpin);
        m_isoLevelsSpin->setValue(qBound(1, m_isoLevels, 10));
    }
    const bool styleVisible = isContour || isVectors;
    if (m_opacityLabel)
        m_opacityLabel->setVisible(styleVisible);
    if (m_opacitySlider) {
        m_opacitySlider->setVisible(styleVisible);
        QSignalBlocker blocker(m_opacitySlider);
        m_opacitySlider->setValue(qBound(0, m_opacityPercent, 100));
    }
    if (m_opacityValueLabel) {
        m_opacityValueLabel->setVisible(styleVisible);
        m_opacityValueLabel->setText(QStringLiteral("%1%").arg(m_opacityPercent));
    }
    if (m_densitySlider) {
        QSignalBlocker blocker(m_densitySlider);
        m_densitySlider->setValue(qBound(1, m_density, 10));
    }
    if (m_densityValueLabel)
        m_densityValueLabel->setText(QString::number(m_density));
    if (m_scaleSlider) {
        QSignalBlocker blocker(m_scaleSlider);
        m_scaleSlider->setValue(qBound(20, m_vectorScalePercent, 500));
    }
    if (m_scaleValueLabel)
        m_scaleValueLabel->setText(QString::number(m_vectorScalePercent / 100.0, 'f', 1) + QStringLiteral("×"));
    // Contextual controls (ISO slider, contour/vector rows) change the bar
    // width, so re-run the overlay layout after any visibility change.
    layoutFieldBar();
}

void WbMeshScene::setRepresentation(Representation rep)
{
    if (rep == Representation::Vectors) {
        const int fi = m_fieldCombo ? m_fieldCombo->currentIndex() - 1 : -1;
        const bool vectorField = fi >= 0 && fi < m_fieldInfos.size()
                                 && m_fieldInfos.at(fi).className == QLatin1String("volVectorField");
        if (!vectorField)
            rep = Representation::Field;
    }
    m_rep = rep;
    if (m_rep != Representation::Field) {
        if (m_postMode != PostMode::None)
            setPostMode(PostMode::None);
        closePlotDialog();
    }
    rebuildDisplayGeometry();
    updateFieldBarState();
    update();
}

void WbMeshScene::clearDisplayGeometry()
{
    m_isoSurfaces.clear();
    m_glyphMesh = OFGlyphMesh();
}

void WbMeshScene::rebuildDisplayGeometry()
{
    clearDisplayGeometry();
    if (m_state != State::Mesh || !m_fieldActive || m_fieldCellValues.isEmpty()
        || m_rep == Representation::Field)
        return;
    if (m_rep == Representation::Contour) {
        const double range = m_fieldMax - m_fieldMin;
        if (range > 1e-12) {
            QVector<double> isoValues;
            if (m_isoLevels <= 1) {
                isoValues.append(m_fieldMin + range * (qBound(0, m_isoPercent, 1000) / 1000.0));
            } else {
                for (int i = 0; i < m_isoLevels; ++i)
                    isoValues.append(m_fieldMin + range * (double(i + 1) / double(m_isoLevels + 1)));
            }
            m_isoSurfaces = ofIsoSurfaces(m_mesh, m_pointValues, m_fieldCellValues, isoValues);
        }
    } else if (m_rep == Representation::Vectors) {
        const int cells = m_mesh.cellCount;
        const int count = m_fieldData.isVector ? m_fieldData.vectors.size() : 0;
        if (m_fieldData.isVector && cells > 0 && (count == 1 || count >= cells)) {
            QVector<QVector3D> vectors;
            vectors.reserve(cells);
            for (int c = 0; c < cells; ++c)
                vectors.append(m_fieldData.vectors.at(count == 1 ? 0 : c));
            // Compress the magnitude range with a square root so that the many
            // slow cells still get visible arrows while the few fastest cells
            // do not dominate.  The direction and the [0, 1] length ordering
            // are preserved; the module's length formula then becomes
            //   L = spacing * 1.6 * scale * sqrt(|U| / max|U|).
            double maxMagnitude = 0.0;
            for (const QVector3D &v : std::as_const(vectors))
                maxMagnitude = std::max(maxMagnitude, double(v.length()));
            QVector<QVector3D> glyphVectors;
            glyphVectors.reserve(cells);
            for (const QVector3D &v : std::as_const(vectors)) {
                const double mag = double(v.length());
                if (mag > 1e-12 && maxMagnitude > 0.0) {
                    const double norm = std::sqrt(mag / maxMagnitude) * maxMagnitude;
                    glyphVectors.append(v * float(norm / mag));
                } else {
                    glyphVectors.append(QVector3D());
                }
            }
            const int target = 80 + m_density * 60; // 140 … 680 arrows
            m_glyphMesh = ofVectorGlyphs(m_mesh, glyphVectors, target, m_vectorScalePercent / 100.0);
        }
    }
}

// ── Slice / Clip ─────────────────────────────────────────────────────────────
QVector<bool> WbMeshScene::visibleFaceMask() const
{
    QVector<bool> mask(m_mesh.faces.size(), false);
    for (int i = 0; i < m_legend.size(); ++i) {
        if (m_hiddenPatches.contains(i))
            continue;
        const auto it = m_mesh.patches.constFind(m_legend.at(i).name);
        if (it == m_mesh.patches.constEnd())
            continue;
        for (const uint face : it.value()) {
            if (face < static_cast<uint>(mask.size()))
                mask[int(face)] = true;
        }
    }
    return mask;
}

void WbMeshScene::setPostMode(PostMode mode)
{
    if (m_state != State::Mesh)
        mode = PostMode::None;
    if (mode != PostMode::None) {
        if (m_rep != Representation::Field) {
            m_rep = Representation::Field;
            if (m_repCombo) {
                QSignalBlocker blocker(m_repCombo);
                m_repCombo->setCurrentIndex(0);
            }
            clearDisplayGeometry();
        }
        if (!m_fieldActive) {
            setToast(QStringLiteral("Select a field first — Slice and Clip colour cells by the active field."), true);
            mode = PostMode::None;
        } else if (m_mesh.cellCount <= 0 || m_mesh.owner.isEmpty()) {
            setToast(QStringLiteral("This mesh has no readable cell connectivity for Slice / Clip."), true);
            mode = PostMode::None;
        }
    }
    m_postMode = mode;
    if (m_sliceBtn) {
        QSignalBlocker blocker(m_sliceBtn);
        m_sliceBtn->setChecked(mode == PostMode::Slice);
    }
    if (m_clipBtn) {
        QSignalBlocker blocker(m_clipBtn);
        m_clipBtn->setChecked(mode == PostMode::Clip);
    }
    if (m_planeRow) {
        if (mode != PostMode::None) {
            if (m_axisCombo) {
                QSignalBlocker blocker(m_axisCombo);
                m_axisCombo->setCurrentIndex(qBound(0, m_postAxis, 2));
            }
            if (m_posSlider) {
                QSignalBlocker blocker(m_posSlider);
                m_posSlider->setValue(m_postPercent);
            }
            if (m_invertCheck) {
                QSignalBlocker blocker(m_invertCheck);
                m_invertCheck->setChecked(m_postInvert);
                m_invertCheck->setVisible(mode == PostMode::Clip);
            }
            if (m_postModeLabel)
                m_postModeLabel->setText(mode == PostMode::Slice ? QStringLiteral("SLICE") : QStringLiteral("CLIP"));
        }
        m_planeRow->setVisible(mode != PostMode::None);
    }
    rebuildPostGeometry();
    updateButtonLayout();
    updateFieldBarState();
}

void WbMeshScene::rebuildPostGeometry()
{
    if (m_postMode == PostMode::None || m_state != State::Mesh || m_mesh.cellCount <= 0
        || m_mesh.owner.isEmpty()) {
        m_postPolys.clear();
        update();
        return;
    }
    if (!m_postGeomValid) {
        m_postGeomValid = m_postGeom.build(m_mesh);
        if (!m_postGeomValid) {
            m_postPolys.clear();
            setToast(QStringLiteral("Cell connectivity is unavailable for Slice / Clip."), true);
            update();
            return;
        }
    }
    const int axis = qBound(0, m_postAxis, 2);
    const double lo = double(m_mesh.bounds[2 * axis]);
    const double hi = double(m_mesh.bounds[2 * axis + 1]);
    const double position = lo + (hi - lo) * (qBound(0, m_postPercent, 1000) / 1000.0);
    if (m_posValueLabel)
        m_posValueLabel->setText(QLocale::c().toString(position, 'g', 5));
    if (m_invertCheck)
        m_invertCheck->setVisible(m_postMode == PostMode::Clip);
    if (m_postModeLabel)
        m_postModeLabel->setText(m_postMode == PostMode::Slice ? QStringLiteral("SLICE") : QStringLiteral("CLIP"));
    if (m_postMode == PostMode::Slice)
        m_postPolys = m_postGeom.slice(axis, position);
    else
        m_postPolys = m_postGeom.clip(axis, position, m_postInvert, visibleFaceMask());
    update();
}

void WbMeshScene::resetPostState()
{
    m_postMode = PostMode::None;
    m_postGeomValid = false;
    m_postPolys.clear();
    m_probePickMode = false;
    m_probeCell = -1;
    m_plotHasData = false;
    closePlotDialog();
    if (m_planeRow)
        m_planeRow->hide();
    if (m_sliceBtn) {
        QSignalBlocker blocker(m_sliceBtn);
        m_sliceBtn->setChecked(false);
    }
    if (m_clipBtn) {
        QSignalBlocker blocker(m_clipBtn);
        m_clipBtn->setChecked(false);
    }
}

// ── Plot over Time ───────────────────────────────────────────────────────────
void WbMeshScene::closePlotDialog()
{
    m_probePickMode = false;
    m_probeCell = -1;
    if (m_plotDialog) {
        OFPlotDialog *dialog = m_plotDialog;
        m_plotDialog = nullptr;
        dialog->disconnect(this);
        dialog->close();
        dialog->deleteLater();
    }
    updateCursor();
    update();
}

void WbMeshScene::openPlotDialog()
{
    if (m_state != State::Mesh || !m_fieldActive || m_fieldInfos.isEmpty()) {
        setToast(QStringLiteral("Select a field first to plot it over time."), true);
        return;
    }
    const int index = m_fieldCombo ? m_fieldCombo->currentIndex() - 1 : -1;
    if (index < 0 || index >= m_fieldInfos.size())
        return;
    const OFFieldInfo info = m_fieldInfos.at(index);
    const int cells = m_mesh.cellCount;
    if (cells <= 0) {
        setToast(QStringLiteral("Cell data is unavailable for a Plot over Time."), true);
        return;
    }
    const QString component = m_componentCombo ? m_componentCombo->currentData().toString() : QString();
    const QString componentText = m_componentCombo ? m_componentCombo->currentText() : QString();

    stopPlayback();
    closePlotDialog();
    QApplication::setOverrideCursor(Qt::WaitCursor);
    m_plotTimes.clear();
    m_plotX.clear();
    m_plotMin.clear();
    m_plotMean.clear();
    m_plotMax.clear();
    m_plotProbe.clear();
    m_plotHasData = false;
    for (const QString &time : info.times) {
        OFFieldData data;
        QString error;
        if (!OFFieldReader::readField(m_casePath, info.name, time, data, &error)) {
            QApplication::restoreOverrideCursor();
            setToast(QStringLiteral("Plot over time failed at t = %1: %2").arg(time, error), true);
            return;
        }
        const int count = data.isVector ? data.vectors.size() : data.scalars.size();
        if (count <= 0 || (count != 1 && count < cells)) {
            QApplication::restoreOverrideCursor();
            setToast(QStringLiteral("Plot over time failed at t = %1: field has %2 values for %3 cells.")
                         .arg(time).arg(count).arg(cells), true);
            return;
        }
        double mn = std::numeric_limits<double>::infinity();
        double mx = -std::numeric_limits<double>::infinity();
        double sum = 0.0;
        int finiteCount = 0;
        for (int cell = 0; cell < cells; ++cell) {
            const int at = (count == 1) ? 0 : cell;
            const double v = fieldScalarAt(data, component, at);
            if (!std::isfinite(v))
                continue;
            mn = std::min(mn, v);
            mx = std::max(mx, v);
            sum += v;
            ++finiteCount;
        }
        if (!std::isfinite(mn) || !std::isfinite(mx)) {
            QApplication::restoreOverrideCursor();
            setToast(QStringLiteral("Plot over time failed at t = %1: no finite cell values.").arg(time), true);
            return;
        }
        m_plotTimes.append(time);
        m_plotX.append(time.toDouble());
        m_plotMin.append(mn);
        m_plotMean.append(sum / double(qMax(1, finiteCount)));
        m_plotMax.append(mx);
    }
    QApplication::restoreOverrideCursor();
    if (m_plotTimes.isEmpty()) {
        setToast(QStringLiteral("No time directories are available for this field."), true);
        return;
    }

    m_plotField = info.name;
    m_plotComponent = component;
    m_plotHasData = true;
    QString label = info.name;
    if (info.className == QLatin1String("volVectorField") && !componentText.isEmpty())
        label += QStringLiteral("  ·  ") + componentText;
    QVector<OFPlotSeries> series;
    series.append(OFPlotSeries{ QStringLiteral("Min"), m_plotX, m_plotMin, QColor("#3B82F6") });
    series.append(OFPlotSeries{ QStringLiteral("Mean"), m_plotX, m_plotMean, QColor("#16A34A") });
    series.append(OFPlotSeries{ QStringLiteral("Max"), m_plotX, m_plotMax, QColor("#DC2626") });
    const QString subtitle = QStringLiteral("%1  ·  %2 time directories  ·  %3 cells  ·  click the mesh to add a probe cell")
                                 .arg(m_caseName)
                                 .arg(m_plotTimes.size())
                                 .arg(compactNumber(cells));
    m_plotDialog = new OFPlotDialog(QStringLiteral("Plot over Time — ") + label, subtitle, series, this);
    m_plotDialog->setFieldName(info.name);
    connect(m_plotDialog, &QDialog::finished, this, [this](int) {
        m_probePickMode = false;
        m_probeCell = -1;
        if (m_plotDialog) {
            m_plotDialog->deleteLater();
            m_plotDialog = nullptr;
        }
        updateCursor();
        update();
    });
    m_plotDialog->show();
    m_probePickMode = true;
    updateCursor();
    setToast(QStringLiteral("Click on the mesh to place a probe cell; the plot updates with its time history."));
}

bool WbMeshScene::pickProbeCell(const QPointF &clickPos)
{
    if (m_state != State::Mesh || m_renderFaces.isEmpty() || m_mesh.owner.isEmpty())
        return false;
    const double w = width();
    const double h = height();
    const double tanHalf = std::tan(qDegreesToRadians(kFovDegrees * 0.5));
    const double autoFit = viewAutoFit(w, h);
    const double distance = double(m_radius) / tanHalf * 1.34 / (double(m_zoom) * autoFit);
    const double focal = std::min(w, h) * 0.5 / tanHalf;
    const QPointF origin = viewOrigin(w, h);

    double best = std::numeric_limits<double>::infinity();
    int bestFace = -1;
    for (const RenderFace &rf : m_renderFaces) {
        if (rf.patch >= 0 && m_hiddenPatches.contains(rf.patch))
            continue;
        QPointF centroid;
        int projected = 0;
        for (const int vi : rf.indices) {
            if (vi < 0 || vi >= m_mesh.vertices.size())
                continue;
            const QVector3D cam = rotateToCamera(m_mesh.vertices.at(vi), true);
            if (!(distance - double(cam.z()) > 0.2))
                continue;
            const QPointF sp = projectCameraPoint(cam, origin, focal, distance);
            if (!qIsNaN(sp.x()) && !qIsNaN(sp.y())) {
                centroid += sp;
                ++projected;
            }
        }
        if (projected < 3)
            continue;
        centroid /= double(projected);
        const double dx = centroid.x() - clickPos.x();
        const double dy = centroid.y() - clickPos.y();
        const double d2 = dx * dx + dy * dy;
        if (d2 < best) {
            best = d2;
            bestFace = rf.face;
        }
    }
    if (bestFace < 0 || bestFace >= m_mesh.owner.size())
        return false;
    // Require the click to be reasonably near a projected face centroid; the
    // tolerance scales with the viewport so it also works on small windows.
    const double tolerance = std::max(90.0, std::min(w, h) * 0.16);
    if (best > tolerance * tolerance)
        return false;
    const int cell = m_mesh.owner.at(bestFace);
    if (cell < 0 || cell >= m_mesh.cellCount)
        return false;
    m_probeCell = cell;
    return true;
}

void WbMeshScene::updatePlotProbe()
{
    if (!m_plotDialog || !m_plotHasData || m_probeCell < 0)
        return;
    const int cells = m_mesh.cellCount;
    if (m_probeCell >= cells)
        return;
    m_plotProbe.clear();
    m_plotProbe.reserve(m_plotTimes.size());
    QApplication::setOverrideCursor(Qt::WaitCursor);
    for (const QString &time : m_plotTimes) {
        OFFieldData data;
        QString error;
        double value = qQNaN();
        if (OFFieldReader::readField(m_casePath, m_plotField, time, data, &error)) {
            const int count = data.isVector ? data.vectors.size() : data.scalars.size();
            if (count == 1)
                value = fieldScalarAt(data, m_plotComponent, 0);
            else if (m_probeCell < count)
                value = fieldScalarAt(data, m_plotComponent, m_probeCell);
        }
        m_plotProbe.append(value);
    }
    QApplication::restoreOverrideCursor();
    if (!m_plotDialog)
        return;
    QVector<OFPlotSeries> series;
    series.append(OFPlotSeries{ QStringLiteral("Min"), m_plotX, m_plotMin, QColor("#3B82F6") });
    series.append(OFPlotSeries{ QStringLiteral("Mean"), m_plotX, m_plotMean, QColor("#16A34A") });
    series.append(OFPlotSeries{ QStringLiteral("Max"), m_plotX, m_plotMax, QColor("#DC2626") });
    series.append(OFPlotSeries{ QStringLiteral("Probe (cell %1)").arg(m_probeCell), m_plotX, m_plotProbe,
                                QColor("#F59E0B") });
    const QString subtitle = QStringLiteral("%1  ·  %2 time directories  ·  %3 cells  ·  probe cell %4 (owner of the clicked face)")
                                 .arg(m_caseName)
                                 .arg(m_plotTimes.size())
                                 .arg(compactNumber(cells))
                                 .arg(m_probeCell);
    m_plotDialog->setSeries(series, subtitle);
    setToast(QStringLiteral("Probe cell %1 added to the Plot over Time.").arg(m_probeCell));
}

void WbMeshScene::exportAnimation()
{
    if (m_state != State::Mesh || !m_fieldActive || m_fieldInfos.isEmpty()) {
        setToast(QStringLiteral("Select a field before exporting an animation."), true);
        return;
    }
    const int infoIndex = m_fieldCombo ? m_fieldCombo->currentIndex() - 1 : -1;
    if (infoIndex < 0 || infoIndex >= m_fieldInfos.size())
        return;
    const OFFieldInfo info = m_fieldInfos.at(infoIndex);
    if (info.times.size() < 2) {
        setToast(QStringLiteral("At least two time directories are needed for an animation."), true);
        return;
    }
    stopPlayback();
    const QString component = m_componentCombo ? m_componentCombo->currentData().toString() : QString();
    const QString componentText = m_componentCombo ? m_componentCombo->currentText() : QString();
    QString baseName = m_caseName + QLatin1Char('_') + info.name;
    if (info.className == QLatin1String("volVectorField") && !component.isEmpty())
        baseName += QLatin1Char('_') + component.toLower();
    baseName.replace(QRegularExpression(QStringLiteral(R"([^A-Za-z0-9_.\-])")), QStringLiteral("_"));
    const QString defaultStem = QDir(m_casePath).filePath(baseName);

    QDialog dialog(this);
    dialog.setWindowTitle(QStringLiteral("Export field animation"));
    dialog.setMinimumWidth(540);
    auto *root = new QVBoxLayout(&dialog);
    auto *form = new QFormLayout();
    form->setLabelAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    root->addLayout(form);

    auto *formatCombo = new QComboBox(&dialog);
    formatCombo->setObjectName(QStringLiteral("WbExportFormat"));
    formatCombo->addItem(QStringLiteral("Animated GIF (*.gif)"), QStringLiteral("gif"));
    formatCombo->addItem(QStringLiteral("PNG frame sequence (*.png)"), QStringLiteral("png"));
    auto *delaySpin = new QSpinBox(&dialog);
    delaySpin->setRange(20, 2000);
    delaySpin->setSingleStep(50);
    delaySpin->setValue(250);
    delaySpin->setSuffix(QStringLiteral(" ms"));
    delaySpin->setToolTip(QStringLiteral("Time each frame is displayed (GIF stores centiseconds)"));
    auto *widthSpin = new QSpinBox(&dialog);
    widthSpin->setRange(320, 1920);
    widthSpin->setSingleStep(80);
    widthSpin->setValue(960);
    widthSpin->setSuffix(QStringLiteral(" px"));
    widthSpin->setToolTip(QStringLiteral("GIF frames are scaled down to this width; PNG frames keep the viewport size"));
    auto *loopCheck = new QCheckBox(QStringLiteral("Loop forever"), &dialog);
    loopCheck->setChecked(true);
    auto *pathEdit = new QLineEdit(&dialog);
    pathEdit->setText(QDir::toNativeSeparators(defaultStem + QStringLiteral(".gif")));
    pathEdit->setMinimumWidth(320);
    auto *browseBtn = new QPushButton(QStringLiteral("Browse…"), &dialog);
    auto *pathRow = new QHBoxLayout();
    pathRow->setContentsMargins(0, 0, 0, 0);
    pathRow->addWidget(pathEdit, 1);
    pathRow->addWidget(browseBtn, 0);

    form->addRow(QStringLiteral("Format"), formatCombo);
    form->addRow(QStringLiteral("Frames"), new QLabel(
        QStringLiteral("%1 time directories · %2").arg(info.times.size()).arg(info.name), &dialog));
    form->addRow(QStringLiteral("Delay per frame"), delaySpin);
    form->addRow(QStringLiteral("GIF width"), widthSpin);
    form->addRow(QString(), loopCheck);
    form->addRow(QStringLiteral("Output"), pathRow);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    buttons->button(QDialogButtonBox::Ok)->setText(QStringLiteral("Export"));
    root->addWidget(buttons);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);

    auto updateFormat = [&]() {
        const bool gif = formatCombo->currentData().toString() == QLatin1String("gif");
        widthSpin->setEnabled(gif);
        loopCheck->setEnabled(gif);
        delaySpin->setEnabled(gif);
        const QString suffix = gif ? QStringLiteral(".gif") : QStringLiteral(".png");
        const QFileInfo fi(pathEdit->text().trimmed());
        if (fi.fileName().isEmpty())
            return;
        if (fi.suffix().compare(gif ? QStringLiteral("gif") : QStringLiteral("png"), Qt::CaseInsensitive) != 0)
            pathEdit->setText(QDir::toNativeSeparators(fi.path() + QLatin1Char('/') + fi.completeBaseName() + suffix));
    };
    connect(formatCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), &dialog, [&](int) { updateFormat(); });
    connect(browseBtn, &QPushButton::clicked, &dialog, [&]() {
        const bool gif = formatCombo->currentData().toString() == QLatin1String("gif");
        const QString filter = gif ? QStringLiteral("Animated GIF (*.gif)")
                                   : QStringLiteral("PNG frame sequence (*.png)");
        QString file = QFileDialog::getSaveFileName(&dialog, QStringLiteral("Export field animation"),
                                                    pathEdit->text(), filter);
        if (file.isEmpty())
            return;
        const QString suffix = gif ? QStringLiteral(".gif") : QStringLiteral(".png");
        if (!file.endsWith(suffix, Qt::CaseInsensitive))
            file += suffix;
        pathEdit->setText(QDir::toNativeSeparators(file));
    });

    if (dialog.exec() != QDialog::Accepted)
        return;
    const bool gif = formatCombo->currentData().toString() == QLatin1String("gif");
    QString path = pathEdit->text().trimmed();
    if (path.isEmpty()) {
        setToast(QStringLiteral("No output path was given."), true);
        return;
    }
    const QString suffix = gif ? QStringLiteral(".gif") : QStringLiteral(".png");
    if (!path.endsWith(suffix, Qt::CaseInsensitive))
        path += suffix;
    path = QDir::cleanPath(QFileInfo(path).absoluteFilePath());
    const QFileInfo outInfo(path);
    if (!QDir().mkpath(outInfo.absolutePath())) {
        QMessageBox::warning(this, QStringLiteral("Export animation"),
                             QStringLiteral("Cannot create the output folder:\n%1").arg(QDir::toNativeSeparators(outInfo.absolutePath())));
        return;
    }
    // A PNG sequence writes <stem>_0001.png, <stem>_0002.png, ... next to the
    // chosen .png name.  Refuse to overwrite an existing GIF without asking.
    if (gif && outInfo.exists()) {
        const auto answer = QMessageBox::question(
            this, QStringLiteral("Export animation"),
            QStringLiteral("Replace the existing file?\n%1").arg(QDir::toNativeSeparators(path)),
            QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
        if (answer != QMessageBox::Yes)
            return;
    }

    const int delayMs = delaySpin->value();
    const int maxWidth = widthSpin->value();
    const bool loop = loopCheck->isChecked();
    const int originalIndex = m_timeCombo ? m_timeCombo->currentIndex() : 0;
    const int frameCount = info.times.size();
    const QString pngStem = QDir(outInfo.absolutePath()).filePath(outInfo.completeBaseName());

    m_exporting = true;
    m_probePickMode = false;
    if (m_fieldBar)
        m_fieldBar->hide();
    if (m_boundaryPanel)
        m_boundaryPanel->hide();

    QList<QImage> frames;
    QStringList pngFiles;
    bool cancelled = false;
    QString failure;
    QProgressDialog progress(QStringLiteral("Rendering frames…"), QStringLiteral("Cancel"), 0, frameCount, this);
    progress.setWindowTitle(QStringLiteral("Export animation"));
    progress.setWindowModality(Qt::WindowModal);
    progress.setMinimumDuration(0);
    for (int i = 0; i < frameCount; ++i) {
        progress.setValue(i);
        progress.setLabelText(QStringLiteral("Rendering frame %1 of %2 · t = %3")
                                  .arg(i + 1).arg(frameCount).arg(info.times.at(i)));
        QApplication::processEvents();
        if (progress.wasCanceled()) {
            cancelled = true;
            break;
        }
        if (m_timeCombo)
            m_timeCombo->setCurrentIndex(i); // loads the field for this time
        QApplication::processEvents();
        update();
        QApplication::processEvents();
        const QImage image = grab().toImage().convertToFormat(QImage::Format_RGB32);
        if (image.isNull()) {
            failure = QStringLiteral("The scene could not be rendered at t = %1.").arg(info.times.at(i));
            break;
        }
        if (gif) {
            frames.append(image);
        } else {
            const QString file = QStringLiteral("%1_%2.png").arg(pngStem).arg(i + 1, 4, 10, QLatin1Char('0'));
            if (!image.save(file, "PNG")) {
                failure = QStringLiteral("Cannot write %1").arg(QDir::toNativeSeparators(file));
                break;
            }
            pngFiles.append(file);
        }
    }
    progress.setValue(frameCount);

    // Restore the UI: original time selection, overlays and playback state.
    if (m_timeCombo)
        m_timeCombo->setCurrentIndex(originalIndex);
    m_exporting = false;
    updateButtonLayout();
    update();
    QApplication::processEvents();

    if (cancelled) {
        for (const QString &file : std::as_const(pngFiles))
            QFile::remove(file);
        setToast(QStringLiteral("Animation export cancelled."));
        return;
    }
    if (!failure.isEmpty()) {
        for (const QString &file : std::as_const(pngFiles))
            QFile::remove(file);
        QMessageBox::warning(this, QStringLiteral("Export animation"), failure);
        setToast(QStringLiteral("Animation export failed."), true);
        return;
    }
    if (gif) {
        QString error;
        if (!OFGifWriter::write(path, frames, delayMs, loop, maxWidth, &error)) {
            QMessageBox::warning(this, QStringLiteral("Export animation"),
                                 QStringLiteral("Could not write the GIF:\n%1").arg(error));
            setToast(QStringLiteral("Animation export failed."), true);
            return;
        }
        const QFileInfo written(path);
        QMessageBox::information(
            this, QStringLiteral("Export animation"),
            QStringLiteral("Saved %1 frame%2 (%3 ms per frame, %4 px wide%5) to\n%6\n\n%7 KB")
                .arg(frames.size())
                .arg(frames.size() == 1 ? QString() : QStringLiteral("s"))
                .arg(delayMs)
                .arg(maxWidth)
                .arg(loop ? QStringLiteral(", looping") : QString())
                .arg(QDir::toNativeSeparators(path))
                .arg(QString::number((written.size() + 1023) / 1024)));
        setToast(QStringLiteral("GIF animation saved: %1 frames.").arg(frames.size()));
    } else {
        QMessageBox::information(
            this, QStringLiteral("Export animation"),
            QStringLiteral("Saved %1 PNG frame%2 to\n%3\n\nFrames are named %4_0001.png … %4_%5.png")
                .arg(pngFiles.size())
                .arg(pngFiles.size() == 1 ? QString() : QStringLiteral("s"))
                .arg(QDir::toNativeSeparators(outInfo.absolutePath()))
                .arg(outInfo.completeBaseName())
                .arg(pngFiles.size(), 4, 10, QLatin1Char('0')));
        setToast(QStringLiteral("PNG sequence saved: %1 frames.").arg(pngFiles.size()));
    }
}

QString WbMeshScene::currentFieldName() const
{
    return m_fieldCombo ? m_fieldCombo->currentData().toString() : QString();
}

void WbMeshScene::clearFieldState()
{
    setPlaying(false);
    resetPostState();
    m_fieldCellValues.clear();
    m_pointValues.clear();
    m_fieldInfos.clear();
    m_fieldData = OFFieldData();
    m_fieldCellColors.clear();
    m_fieldMin = 0.0;
    m_fieldMax = 0.0;
    m_fieldActive = false;
    m_fieldError.clear();
    if (m_fieldCombo) {
        QSignalBlocker blocker(m_fieldCombo);
        m_fieldCombo->clear();
        m_fieldCombo->addItem(QStringLiteral("None — patch colours"), QString());
        m_fieldCombo->setCurrentIndex(0);
    }
    if (m_timeCombo) {
        QSignalBlocker blocker(m_timeCombo);
        m_timeCombo->clear();
    }
    if (m_componentCombo) {
        QSignalBlocker blocker(m_componentCombo);
        m_componentCombo->clear();
    }
    updateFieldBarState();
    if (m_fieldBar)
        m_fieldBar->hide();
}

void WbMeshScene::refreshFieldCatalog(const QString &keepField)
{
    if (!m_fieldBar || !m_fieldCombo)
        return;
    setPlaying(false);
    m_fieldInfos = OFFieldReader::discoverFields(m_casePath);
    {
        QSignalBlocker blocker(m_fieldCombo);
        m_fieldCombo->clear();
        m_fieldCombo->addItem(QStringLiteral("None — patch colours"), QString());
        for (const OFFieldInfo &info : std::as_const(m_fieldInfos))
            m_fieldCombo->addItem(info.name, info.name);
        int select = 0;
        if (!keepField.isEmpty()) {
            const int found = m_fieldCombo->findData(keepField);
            if (found >= 0)
                select = found;
        }
        m_fieldCombo->setCurrentIndex(select);
    }
    m_fieldActive = false;
    m_fieldData = OFFieldData();
    m_fieldCellColors.clear();
    m_fieldCellValues.clear();
    m_fieldError.clear();
    clearDisplayGeometry();

    const int index = m_fieldCombo->currentIndex();
    if (index > 0 && index - 1 < m_fieldInfos.size()) {
        populateFieldTimes(m_fieldInfos.at(index - 1));
        loadSelectedField();
    } else {
        updateFieldBarState();
    }
    update();
}

QString WbMeshScene::fieldCatalogSignature() const
{
    if (m_casePath.isEmpty())
        return QString();
    const OFCaseSource source = OFCaseSourceUtil::resolve(m_casePath);
    QStringList parts;
    // For a decomposed case every processor has to finish writing a time
    // directory before the merged field can be read, so include all of them in
    // the signature (not just processor0).
    const QStringList roots = source.parallel ? source.processorDirs
                                              : QStringList{ source.timeRoot };
    for (const QString &root : roots) {
        if (source.parallel)
            parts << root;
        const QStringList times = OFCaseSourceUtil::numericalTimeDirectories(root);
        for (const QString &time : times) {
            const QDir timeDir(QDir(root).filePath(time));
            // Include size + modification time, not just names: a solver run
            // or reconstructPar that overwrites an existing field file must
            // change the signature so the values refresh in place.  A file
            // that is still being written changes again when it completes.
            const QFileInfoList files = timeDir.entryInfoList(QDir::Files | QDir::NoDotAndDotDot,
                                                              QDir::Name);
            QStringList items;
            items.reserve(files.size());
            for (const QFileInfo &fi : files) {
                items << fi.fileName() + QLatin1Char(':') + QString::number(fi.size())
                             + QLatin1Char(':') + QString::number(fi.lastModified().toMSecsSinceEpoch());
            }
            parts << time + QLatin1Char('[') + items.join(QLatin1Char(',')) + QLatin1Char(']');
        }
    }
    parts << (source.parallel ? QStringLiteral("parallel") : QStringLiteral("serial"));
    return parts.join(QLatin1Char(';'));
}

void WbMeshScene::refreshFieldCatalogLive(const QString &signature, bool reloadValues)
{
    if (!m_fieldBar || !m_fieldCombo || m_state != State::Mesh || m_casePath.isEmpty())
        return;
    m_fieldCatalogSignature = signature.isEmpty() ? fieldCatalogSignature() : signature;

    const QString keyField = currentFieldName();
    const QString oldTime = m_timeCombo ? m_timeCombo->currentData().toString() : QString();
    const bool wasAtLatest = m_timeCombo && m_timeCombo->count() > 0
                             && m_timeCombo->currentIndex() == m_timeCombo->count() - 1;
    const QString oldComp = m_componentCombo ? m_componentCombo->currentData().toString() : QString();
    const QVector<OFFieldInfo> infos = OFFieldReader::discoverFields(m_casePath);

    bool identical = (infos.size() == m_fieldInfos.size());
    for (int i = 0; identical && i < infos.size(); ++i) {
        identical = infos.at(i).name == m_fieldInfos.at(i).name
                    && infos.at(i).times == m_fieldInfos.at(i).times
                    && infos.at(i).className == m_fieldInfos.at(i).className;
    }
    if (identical) {
        // Quiet case refresh (after a solver / reconstruct run): the file names
        // and time directories are unchanged, but an existing field file may
        // have been overwritten.  Re-read the selected field at its current
        // time while keeping every view/display choice untouched.
        if (reloadValues && !currentFieldName().isEmpty()) {
            loadSelectedField();
            if (!m_fieldError.isEmpty())
                m_fieldCatalogSignature.clear(); // retry next tick (e.g. file mid-write)
        }
        return;
    }
    m_fieldInfos = infos;

    {
        QSignalBlocker blocker(m_fieldCombo);
        m_fieldCombo->clear();
        m_fieldCombo->addItem(QStringLiteral("None — patch colours"), QString());
        for (const OFFieldInfo &info : std::as_const(m_fieldInfos))
            m_fieldCombo->addItem(info.name, info.name);
        int select = 0;
        if (!keyField.isEmpty()) {
            const int found = m_fieldCombo->findData(keyField);
            if (found >= 0)
                select = found;
        }
        m_fieldCombo->setCurrentIndex(select);
    }

    const int index = m_fieldCombo->currentIndex();
    if (index > 0 && index - 1 < m_fieldInfos.size()) {
        const OFFieldInfo &info = m_fieldInfos.at(index - 1);
        populateFieldTimes(info); // component resets to Magnitude, time to latest
        if (m_componentCombo && !oldComp.isEmpty() && oldComp != QLatin1String("mag")) {
            const int ci = m_componentCombo->findData(oldComp);
            if (ci >= 0) {
                QSignalBlocker blocker(m_componentCombo);
                m_componentCombo->setCurrentIndex(ci);
            }
        }
        if (m_timeCombo) {
            int ti = m_timeCombo->count() - 1;
            if ((m_lockTime || !wasAtLatest) && !oldTime.isEmpty()) {
                const int found = m_timeCombo->findData(oldTime);
                if (found >= 0)
                    ti = found;
            }
            QSignalBlocker blocker(m_timeCombo);
            m_timeCombo->setCurrentIndex(ti);
        }
        loadSelectedField(); // new colours / range; keeps the camera, Slice/Clip, Plot and playback state
        if (!m_fieldError.isEmpty())
            m_fieldCatalogSignature.clear(); // retry next tick
    } else {
        // The previously selected field disappeared during the run.
        stopPlayback();
        closePlotDialog();
        m_fieldActive = false;
        m_fieldData = OFFieldData();
        m_fieldCellColors.clear();
        m_fieldCellValues.clear();
        m_fieldError.clear();
        clearDisplayGeometry();
        if (m_postMode != PostMode::None)
            setPostMode(PostMode::None);
        updateFieldBarState();
        update();
    }
    update();
}

void WbMeshScene::populateFieldTimes(const OFFieldInfo &info)
{
    if (!m_timeCombo || !m_componentCombo)
        return;
    {
        QSignalBlocker blocker(m_timeCombo);
        m_timeCombo->clear();
        for (const QString &time : info.times)
            m_timeCombo->addItem(time, time);
        if (m_timeCombo->count() > 0)
            m_timeCombo->setCurrentIndex(m_timeCombo->count() - 1); // latest time by default
    }
    {
        QSignalBlocker blocker(m_componentCombo);
        m_componentCombo->clear();
        if (info.className == QLatin1String("volVectorField")) {
            m_componentCombo->addItem(QStringLiteral("Magnitude"), QStringLiteral("mag"));
            m_componentCombo->addItem(QStringLiteral("X"), QStringLiteral("x"));
            m_componentCombo->addItem(QStringLiteral("Y"), QStringLiteral("y"));
            m_componentCombo->addItem(QStringLiteral("Z"), QStringLiteral("z"));
            m_componentCombo->setCurrentIndex(0);
        }
    }
}

void WbMeshScene::loadSelectedField()
{
    if (!m_fieldCombo)
        return;
    const QString field = m_fieldCombo->currentData().toString();
    if (field.isEmpty()) {
        stopPlayback();
        if (m_postMode != PostMode::None)
            setPostMode(PostMode::None);
        m_fieldActive = false;
        m_fieldData = OFFieldData();
        m_fieldCellColors.clear();
        m_fieldCellValues.clear();
        m_fieldError.clear();
        clearDisplayGeometry();
        updateFieldBarState();
        update();
        return;
    }
    const QString time = m_timeCombo ? m_timeCombo->currentData().toString() : QString();
    const bool wasActive = m_fieldActive;
    OFFieldData data;
    QString error;
    if (!OFFieldReader::readField(m_casePath, field, time, data, &error)) {
        m_fieldError = error;
        m_fieldActive = false;
        m_fieldData = OFFieldData();
        m_fieldCellColors.clear();
        m_fieldCellValues.clear();
        clearDisplayGeometry();
        stopPlayback();
        if (m_postMode != PostMode::None)
            setPostMode(PostMode::None);
        updateFieldBarState();
        update();
        return;
    }

    const int cells = m_mesh.cellCount;
    const int count = data.isVector ? data.vectors.size() : data.scalars.size();
    if (cells <= 0 || m_mesh.owner.isEmpty()) {
        m_fieldError = QStringLiteral("Owner data unavailable — cannot map cells to boundary faces.");
        m_fieldActive = false;
        m_fieldCellColors.clear();
        m_fieldCellValues.clear();
        clearDisplayGeometry();
        stopPlayback();
        if (m_postMode != PostMode::None)
            setPostMode(PostMode::None);
        updateFieldBarState();
        update();
        return;
    }
    if (count <= 0 || (count != 1 && count < cells)) {
        m_fieldError = QStringLiteral("Field has %1 cell values but the mesh has %2 cells.").arg(count).arg(cells);
        m_fieldActive = false;
        m_fieldCellColors.clear();
        m_fieldCellValues.clear();
        clearDisplayGeometry();
        stopPlayback();
        if (m_postMode != PostMode::None)
            setPostMode(PostMode::None);
        updateFieldBarState();
        update();
        return;
    }

    const QString component = m_componentCombo ? m_componentCombo->currentData().toString() : QString();
    QVector<double> values;
    values.reserve(cells);
    for (int cell = 0; cell < cells; ++cell) {
        const int idx = (count == 1) ? 0 : cell;
        values.append(fieldScalarAt(data, component, idx));
    }
    const auto range = std::minmax_element(values.cbegin(), values.cend());
    m_fieldMin = *range.first;
    m_fieldMax = *range.second;
    m_fieldData = data;
    m_fieldCellValues = values;
    m_fieldCellColors.clear();
    m_fieldCellColors.reserve(cells);
    for (const double value : std::as_const(values))
        m_fieldCellColors.append(fieldColorForValue(value));
    computePointValues();
    m_fieldError.clear();
    m_fieldActive = true;
    if (m_rep == Representation::Vectors && !data.isVector) {
        m_rep = Representation::Field;
        if (m_repCombo) {
            QSignalBlocker blocker(m_repCombo);
            m_repCombo->setCurrentIndex(0);
        }
    }

    // A 2D OpenFOAM mesh is one cell thick; a front (XY) view shows the field
    // like ParaView's +Z view.  3D cases keep the current orbit camera.
    if (!wasActive && !m_lockView) {
        const double dx = double(m_mesh.bounds[1] - m_mesh.bounds[0]);
        const double dy = double(m_mesh.bounds[3] - m_mesh.bounds[2]);
        const double dz = double(m_mesh.bounds[5] - m_mesh.bounds[4]);
        if (dz > 1e-9 && dz < 0.25 * std::max(dx, dy)) {
            m_yaw = 0.0f;
            m_pitch = 0.0f;
            m_roll = 0.0f;
            m_zoom = 1.0f;
            m_pan = QPointF();
            m_dragging = false;
        } else {
            // 3D mesh: keep the orbit orientation; viewAutoFit() frames the
            // mesh between the data bar and the bottom view bar.
            m_zoom = 1.0f;
            m_pan = QPointF();
        }
    }
    rebuildDisplayGeometry();
    updateFieldBarState();
    update();
}

QColor WbMeshScene::mapColor(double t) const
{
    // Resolve the preset once per preset change (the tables are static and
    // live for the whole process); colourAt() is then a small stop lookup.
    if (!m_colorMap || m_colorMapPreset != m_colorPreset) {
        m_colorMapPreset = m_colorPreset;
        const QString name = m_colorPreset.isEmpty() ? OFColorMaps::defaultPresetName() : m_colorPreset;
        m_colorMap = OFColorMaps::find(name);
        if (!m_colorMap)
            m_colorMap = OFColorMaps::find(OFColorMaps::defaultPresetName());
    }
    return m_colorMap ? m_colorMap->colorAt(t, m_colorInverted) : QColor();
}

QColor WbMeshScene::fieldColorForValue(double value) const
{
    const double range = m_fieldMax - m_fieldMin;
    const double t = range > 1e-12 ? qBound(0.0, (value - m_fieldMin) / range, 1.0) : 0.5;
    return mapColor(t);
}

// Point Data: average the cell values of every face incident on a mesh vertex
// (each adjacent cell contributes through each of its faces sharing the
// vertex).  Boundary renderings then interpolate these vertex values across
// each face, giving the smooth surface field ParaView shows for Point Data.
// Vertices are not merged across processor interfaces; each processor side
// averages its own cells.
void WbMeshScene::computePointValues()
{
    m_pointValues.clear();
    const int nVerts = m_mesh.vertices.size();
    const int nFaces = m_mesh.faces.size();
    if (nVerts <= 0 || nFaces <= 0 || m_mesh.owner.isEmpty() || m_fieldCellValues.isEmpty())
        return;
    QVector<float> sums(nVerts, 0.0f);
    QVector<int> counts(nVerts, 0);
    for (int f = 0; f < nFaces; ++f) {
        const QVector<uint> &face = m_mesh.faces.at(f);
        const int own = f < m_mesh.owner.size() ? m_mesh.owner.at(f) : -1;
        const int nb = f < m_mesh.neighbour.size() ? m_mesh.neighbour.at(f) : -1;
        const bool ownOk = own >= 0 && own < m_fieldCellValues.size();
        const bool nbOk = nb >= 0 && nb < m_fieldCellValues.size();
        if (!ownOk && !nbOk)
            continue;
        const float ownValue = ownOk ? float(m_fieldCellValues.at(own)) : 0.0f;
        const float nbValue = nbOk ? float(m_fieldCellValues.at(nb)) : 0.0f;
        for (const uint vi : face) {
            if (vi >= static_cast<uint>(nVerts))
                continue;
            const int v = int(vi);
            if (ownOk) {
                sums[v] += ownValue;
                ++counts[v];
            }
            if (nbOk) {
                sums[v] += nbValue;
                ++counts[v];
            }
        }
    }
    m_pointValues.resize(nVerts);
    for (int v = 0; v < nVerts; ++v)
        m_pointValues[v] = counts[v] > 0 ? sums[v] / float(counts[v])
                                         : std::numeric_limits<float>::quiet_NaN();
}

double WbMeshScene::pointValueAt(int vertex) const
{
    if (vertex < 0 || vertex >= m_pointValues.size())
        return qQNaN();
    return double(m_pointValues.at(vertex));
}

void WbMeshScene::chooseColorPreset()
{
    const QString current = m_colorPreset.isEmpty() ? OFColorMaps::defaultPresetName() : m_colorPreset;
    OFColorMapDialog dialog(current, m_colorInverted, this);
    if (dialog.exec() != QDialog::Accepted)
        return;
    m_colorPreset = dialog.selectedPreset();
    m_colorInverted = dialog.inverted();
    m_fieldCellColors.clear();
    m_fieldCellColors.reserve(m_fieldCellValues.size());
    for (const double value : std::as_const(m_fieldCellValues))
        m_fieldCellColors.append(fieldColorForValue(value));
    update();
}

void WbMeshScene::chooseLabelColor()
{
    const QColor chosen = QColorDialog::getColor(m_legendLabelColor, this,
                                                 QStringLiteral("Colour bar label colour"));
    if (!chosen.isValid())
        return;
    m_legendLabelColor = chosen;
    update();
}

void WbMeshScene::updateFieldBarState()
{
    if (!m_fieldBar)
        return;
    int infoIndex = -1;
    if (m_fieldCombo) {
        const int comboIndex = m_fieldCombo->currentIndex();
        if (comboIndex > 0 && comboIndex - 1 < m_fieldInfos.size())
            infoIndex = comboIndex - 1;
    }
    const bool hasFields = !m_fieldInfos.isEmpty();
    const bool hasField = infoIndex >= 0;
    const bool isVector = hasField && m_fieldInfos.at(infoIndex).className == QLatin1String("volVectorField");
    if (m_fieldCombo)
        m_fieldCombo->setEnabled(hasFields);
    if (m_componentLabel)
        m_componentLabel->setVisible(hasField && isVector);
    if (m_componentCombo) {
        m_componentCombo->setVisible(hasField && isVector);
        m_componentCombo->setEnabled(hasField && isVector);
    }
    if (m_dataLabel)
        m_dataLabel->setVisible(hasField);
    if (m_dataCombo) {
        m_dataCombo->setVisible(hasField);
        m_dataCombo->setEnabled(hasField);
    }
    if (m_fieldErrorLabel) {
        m_fieldErrorLabel->setVisible(!m_fieldError.isEmpty());
        m_fieldErrorLabel->setToolTip(m_fieldError);
    }
    // Slice / Clip / Plot operate on the plain Field representation; Contour
    // and Vectors replace it (switch back to Field to use them).
    const bool fieldRep = hasField && m_rep == Representation::Field;
    if (m_sliceBtn)
        m_sliceBtn->setEnabled(fieldRep);
    if (m_clipBtn)
        m_clipBtn->setEnabled(fieldRep);
    if (m_plotBtn)
        m_plotBtn->setEnabled(fieldRep);
    if (m_animateBtn)
        m_animateBtn->setEnabled(hasField);
    if (!hasField && m_playing)
        setPlaying(false);
    updateTimeControls();
    updateRepresentationControls();
    m_fieldBar->setToolTip(m_fieldError);
}

void WbMeshScene::layoutFieldBar()
{
    if (!m_fieldBar)
        return;
    if (m_exporting) {
        m_fieldBar->hide();
        return;
    }
    const bool show = (m_state == State::Mesh) && !m_fieldInfos.isEmpty();
    if (!show) {
        m_fieldBar->hide();
        m_legendTop = 174.0;
        m_dataBarBottom = 174.0;
        return;
    }
    if (m_fieldBar->layout())
        m_fieldBar->layout()->activate();
    m_fieldBar->adjustSize();
    const int w = qMin(m_fieldBar->sizeHint().width(), qMax(280, width() - 44));
    const int h = m_fieldBar->sizeHint().height();
    m_fieldBar->setGeometry(26, 114, w, h);
    m_dataBarBottom = 114.0 + h;
    m_legendTop = m_dataBarBottom + 12.0;
    m_fieldBar->show();
    m_fieldBar->raise();
}

// ═══════════════════════════════════════════════════════════════════════════
// Case / mesh lifecycle
// ═══════════════════════════════════════════════════════════════════════════

void WbMeshScene::resetCaseData()
{
    setPlaying(false);
    m_spareRaster.reset();
    m_spareRasterW = m_spareRasterH = m_spareRasterSS = 0;
    if (m_fieldPollTimer)
        m_fieldPollTimer->stop();
    m_fieldCatalogSignature.clear();
    resetPostState();
    m_postGeomValid = false;
    m_postPolys.clear();
    m_postAxis = 2;
    m_postPercent = 500;
    m_postInvert = false;
    m_lockTime = false;
    m_lockView = false;
    m_rep = Representation::Field;
    clearDisplayGeometry();
    m_legendTop = 174.0;
    m_dataBarBottom = 174.0;
    m_plotHasData = false;
    m_fieldCellValues.clear();
    m_casePath.clear();
    m_caseName.clear();
    m_loadError.clear();
    m_mesh = OFMeshData();
    m_renderFaces.clear();
    m_legend.clear();
    m_truncated = false;
    m_center = QVector3D(0, 0, 0);
    m_radius = 1.0f;
    m_yaw = -32.0f;
    m_pitch = 24.0f;
    m_roll = 0.0f;
    m_zoom = 1.0f;
    m_pan = QPointF();
    m_wireframe = false;
    m_shapeOnly = false;
    m_dragging = false;
    m_dragMode = DragMode::None;
    m_toolbarRect = QRectF();
    m_fieldLegendRect = QRectF();
    m_hiddenPatches.clear();
    m_patchColorOverrides.clear();
    if (m_repCombo) {
        QSignalBlocker blocker(m_repCombo);
        m_repCombo->setCurrentIndex(0);
    }
    if (m_lockTimeBtn) {
        QSignalBlocker blocker(m_lockTimeBtn);
        m_lockTimeBtn->setChecked(false);
    }
    if (m_lockViewBtn) {
        QSignalBlocker blocker(m_lockViewBtn);
        m_lockViewBtn->setChecked(false);
    }
    rebuildBoundaryPanel();
    if (m_boundaryPanel)
        m_boundaryPanel->hide();
    clearFieldState();
    updateViewControlsState();
    updateTimeControls();
    updateRepresentationControls();
    setToolTip(QString());
}

void WbMeshScene::showWelcome()
{
    m_fieldKeep.clear();
    resetCaseData();
    m_state = State::Welcome;
    m_toastText.clear();
    if (m_toastTimer) {
        m_toastTimer->stop();
    }
    updateButtonLayout();
    updateCursor();
    update();
}

void WbMeshScene::clearCase()
{
    showWelcome();
}

void WbMeshScene::setCase(const QString &casePath)
{
    const QString cleaned = QDir::cleanPath(casePath.trimmed());
    if (cleaned.isEmpty() || cleaned == QLatin1String(".")) {
        clearCase();
        return;
    }

    const QFileInfo fi(cleaned);
    const QString absolute = fi.absoluteFilePath();
    const QString name = QFileInfo(absolute).fileName();

    // Remember the field selection so a refresh after a solver run re-opens
    // the same field at its latest time.
    m_fieldKeep = currentFieldName();
    resetCaseData();
    m_casePath = absolute;
    m_caseName = name.isEmpty() ? absolute : name;
    m_wireframe = false;
    setToolTip(QString());
    reloadMesh();
}

void WbMeshScene::refreshCaseData()
{
    if (m_casePath.isEmpty())
        return;
    if (m_state != State::Mesh || m_mesh.cellCount <= 0) {
        // No mesh loaded yet (e.g. the first blockMesh of a workflow): fall
        // back to the full load path, which also fits the new mesh.
        reloadMesh();
        return;
    }
    // Quiet refresh: field catalogue + current field values only.
    refreshFieldCatalogLive(QString(), true);
}

void WbMeshScene::reloadMesh()
{
    if (m_casePath.isEmpty()) {
        showWelcome();
        return;
    }

    const QString keepField = !m_fieldKeep.isEmpty() ? m_fieldKeep : currentFieldName();
    m_fieldKeep.clear();

    setPlaying(false);
    resetPostState();
    m_postGeomValid = false;
    m_postPolys.clear();

    m_mesh = OFMeshData();
    m_renderFaces.clear();
    m_legend.clear();
    m_hiddenPatches.clear();
    rebuildBoundaryPanel();
    m_truncated = false;
    m_loadError.clear();
    m_toastText.clear();
    setToolTip(QString());
    if (m_toastTimer) {
        m_toastTimer->stop();
    }

    OFMeshReader reader;
    if (!reader.readMesh(m_casePath, m_mesh)) {
        m_loadError = reader.lastError();
        m_state = State::NoMesh;
        m_center = QVector3D(0, 0, 0);
        m_radius = 1.0f;
        m_yaw = -32.0f;
        m_pitch = 24.0f;
        m_zoom = 1.0f;
        m_pan = QPointF();
        m_dragging = false;
        m_dragMode = DragMode::None;
        setToolTip(m_loadError);
        updateButtonLayout();
        updateCursor();
        clearFieldState();
        if (m_fieldPollTimer)
            m_fieldPollTimer->stop();
        m_fieldCatalogSignature.clear();
        update();
        emit meshLoadFailed(m_casePath, m_loadError);
        return;
    }

    buildRenderData();

    const float dx = float(m_mesh.bounds[1] - m_mesh.bounds[0]);
    const float dy = float(m_mesh.bounds[3] - m_mesh.bounds[2]);
    const float dz = float(m_mesh.bounds[5] - m_mesh.bounds[4]);
    m_center = QVector3D(float((m_mesh.bounds[0] + m_mesh.bounds[1]) * 0.5),
                         float((m_mesh.bounds[2] + m_mesh.bounds[3]) * 0.5),
                         float((m_mesh.bounds[4] + m_mesh.bounds[5]) * 0.5));
    m_radius = 0.5f * std::sqrt(dx * dx + dy * dy + dz * dz);
    if (!(m_radius > 1e-9f)) {
        m_radius = 1.0f;
    }

    m_state = State::Mesh;
    fitView();
    refreshFieldCatalog(keepField);
    m_fieldCatalogSignature = fieldCatalogSignature();
    if (m_fieldPollTimer)
        m_fieldPollTimer->start();
    updateButtonLayout();
    updateCursor();
    update();

    emit meshLoaded(m_casePath, m_mesh.cellCount, int(m_mesh.faces.size()),
                    int(m_mesh.patchOrder.size()));
}

void WbMeshScene::buildRenderData()
{
    m_renderFaces.clear();
    m_legend.clear();
    m_truncated = false;

    QStringList names = m_mesh.patchOrder;
    if (names.isEmpty()) {
        names = m_mesh.patches.keys();
    }

    for (const QString &name : std::as_const(names)) {
        const auto it = m_mesh.patches.constFind(name);
        if (it == m_mesh.patches.constEnd()) {
            continue;
        }
        const QString type = m_mesh.patchTypes.value(name, QStringLiteral("patch"));
        const QVector3D rgb = OFMeshReader::colorForPatch(name, type);
        QColor color = QColor::fromRgbF(qBound(0.0, double(rgb.x()), 1.0),
                                       qBound(0.0, double(rgb.y()), 1.0),
                                       qBound(0.0, double(rgb.z()), 1.0));
        if (m_patchColorOverrides.contains(name))
            color = m_patchColorOverrides.value(name);
        const bool ghost = (type.compare(QStringLiteral("empty"), Qt::CaseInsensitive) == 0)
                           || name.compare(QStringLiteral("frontAndBack"), Qt::CaseInsensitive) == 0;

        LegendEntry legend;
        legend.name = name;
        legend.type = type;
        legend.color = color;
        legend.count = it.value().size();
        m_legend.append(legend);
        const int patchIndex = m_legend.size() - 1;

        for (const uint faceIndex : it.value()) {
            if (faceIndex >= static_cast<uint>(m_mesh.faces.size())) {
                continue;
            }
        if (m_renderFaces.size() >= kMaxPreviewFaces) {
                m_truncated = true;
                continue;
            }
            const QVector<uint> &rawFace = m_mesh.faces[int(faceIndex)];
            RenderFace rf;
            rf.indices.reserve(rawFace.size());
            for (const uint vertexIndex : rawFace) {
                if (vertexIndex < static_cast<uint>(m_mesh.vertices.size())) {
                    rf.indices.append(int(vertexIndex));
                }
            }
            if (rf.indices.size() < 3) {
                continue;
            }
            rf.color = color;
            rf.patch = patchIndex;
            rf.ghost = ghost;
            rf.face = int(faceIndex);
            m_renderFaces.append(rf);
        }
    }
    rebuildBoundaryPanel();
}

void WbMeshScene::fitView()
{
    if (m_lockView)
        return;
    m_yaw = -32.0f;
    m_pitch = 24.0f;
    m_roll = 0.0f;
    m_zoom = 1.0f;
    m_pan = QPointF();
    m_dragging = false;
    m_dragMode = DragMode::None;
    update();
}

void WbMeshScene::setWireframe(bool on)
{
    if (m_wireframe == on) {
        return;
    }
    m_wireframe = on;
    if (on) {
        m_shapeOnly = false;
    }
    updateButtonLayout();
    update();
}

void WbMeshScene::setShapeOnly(bool on)
{
    if (m_shapeOnly == on) {
        return;
    }
    m_shapeOnly = on;
    if (on) {
        m_wireframe = false;
    }
    updateButtonLayout();
    update();
}

QString WbMeshScene::statusText() const
{
    switch (m_state) {
    case State::Welcome:
        return QStringLiteral("No case open");
    case State::NoMesh:
        return QStringLiteral("Mesh not generated");
    case State::Mesh:
        if (m_mesh.cellCount > 0) {
            QString text = QStringLiteral("%1 cells · %2 faces · %3 patches")
                .arg(compactNumber(m_mesh.cellCount))
                .arg(compactNumber(int(m_mesh.faces.size())))
                .arg(m_legend.size());
            if (m_mesh.parallel && m_mesh.processorCount > 1)
                text += QStringLiteral(" · %1 processors").arg(m_mesh.processorCount);
            return text;
        }
        return QStringLiteral("%1 faces · %2 patches")
            .arg(compactNumber(int(m_mesh.faces.size())))
            .arg(m_legend.size());
    }
    return {};
}

// ═══════════════════════════════════════════════════════════════════════════
// Buttons and layout
// ═══════════════════════════════════════════════════════════════════════════

void WbMeshScene::updateButtonLayout()
{
    QPushButton *all[] = {m_newCaseBtn, m_openCaseBtn, m_sampleBtn, m_runMeshBtn,
                          m_openDictBtn, m_boundaryBtn, m_dimsBtn,
                          m_surfaceBtn, m_wireBtn, m_sliceBtn, m_clipBtn, m_plotBtn,
                          m_snapBtn};
    for (QPushButton *b : all) {
        if (b) {
            b->hide();
        }
    }
    m_toolbarRect = QRectF();
    if (m_boundaryPanel)
        m_boundaryPanel->hide();
    if (m_fieldBar)
        m_fieldBar->hide();
    if (m_viewBar)
        m_viewBar->hide();
    for (QLabel *caption : m_toolbarCaptions) {
        if (caption)
            caption->hide();
    }
    for (QFrame *sep : m_toolSeparators) {
        if (sep)
            sep->hide();
    }

    if (m_state == State::Welcome) {
        const WelcomeMetrics wm = welcomeMetrics();
        // Order must match welcomeMetrics(): texts and buttonRects are both
        // indexed as {Open case, New case, Explore lid-driven cavity}.
        QPushButton *btns[3] = {m_openCaseBtn, m_newCaseBtn, m_sampleBtn};
        for (int i = 0; i < 3 && i < wm.buttonRects.size(); ++i) {
            btns[i]->setGeometry(wm.buttonRects[i].toAlignedRect());
            btns[i]->show();
        }
        return;
    }

    if (m_state == State::NoMesh) {
        const NoMeshMetrics nm = noMeshMetrics();
        m_runMeshBtn->setGeometry(nm.primaryButton.toAlignedRect());
        m_openDictBtn->setGeometry(nm.secondaryButton.toAlignedRect());
        m_runMeshBtn->show();
        m_openDictBtn->show();
        return;
    }

    // Mesh scene toolbar (top-right), split into three labelled groups:
    // VIEW (overlays), POST (plane tools / analysis) and EXPORT.
    const bool compact = width() < 1080;
    const QString boundaryText = compact ? QStringLiteral("Bounds") : QStringLiteral("Boundaries");
    const QString dimsText = compact ? QStringLiteral("Size") : QStringLiteral("Dimensions");
    const QString shapeText = compact ? (m_shapeOnly ? QStringLiteral("Mesh") : QStringLiteral("Shape"))
                                      : (m_shapeOnly ? QStringLiteral("Show mesh") : QStringLiteral("Shape only"));
    const QString wireText = compact ? (m_wireframe ? QStringLiteral("Fill") : QStringLiteral("Wire"))
                                     : (m_wireframe ? QStringLiteral("Shaded") : QStringLiteral("Wireframe"));
    const QString snapText = compact ? QStringLiteral("PNG") : QStringLiteral("Export PNG");
    m_boundaryBtn->setText(boundaryText);
    m_dimsBtn->setText(dimsText);
    m_surfaceBtn->setText(shapeText);
    m_wireBtn->setText(wireText);
    m_snapBtn->setText(snapText);
    m_surfaceBtn->setToolTip(m_shapeOnly ? QStringLiteral("Show the mesh lines again")
                                         : QStringLiteral("Hide mesh lines and show only the overall shape"));
    m_surfaceBtn->setAccessibleName(m_shapeOnly ? QStringLiteral("Show mesh lines")
                                               : QStringLiteral("Shape only view"));
    m_wireBtn->setToolTip(m_wireframe ? QStringLiteral("Switch to shaded mesh")
                                      : QStringLiteral("Switch to wireframe"));
    m_wireBtn->setAccessibleName(m_wireframe ? QStringLiteral("Shaded view") : QStringLiteral("Wireframe view"));
    m_boundaryBtn->setAccessibleName(QStringLiteral("Boundary visibility list"));
    m_dimsBtn->setAccessibleName(QStringLiteral("Domain dimensions"));
    m_sliceBtn->setText(QStringLiteral("Slice"));
    m_clipBtn->setText(QStringLiteral("Clip"));
    m_plotBtn->setText(QStringLiteral("Plot"));
    m_sliceBtn->setAccessibleName(m_postMode == PostMode::Slice ? QStringLiteral("Slice plane (active)")
                                                                : QStringLiteral("Slice plane"));
    m_clipBtn->setAccessibleName(m_postMode == PostMode::Clip ? QStringLiteral("Clip plane (active)")
                                                              : QStringLiteral("Clip plane"));
    m_plotBtn->setAccessibleName(QStringLiteral("Plot over time"));

    const QFontMetricsF fm(uiFont(12, QFont::DemiBold));
    const double h = 32.0;
    const double gap = 8.0;
    const double extraGap = 14.0;
    const double right = 22.0;
    const double y = 20.0;

    struct ToolButton
    {
        QPushButton *button;
        QString text;
        int group;
    };
    const ToolButton tools[] = {
        { m_boundaryBtn, boundaryText, 0 },
        { m_dimsBtn, dimsText, 0 },
        { m_surfaceBtn, shapeText, 0 },
        { m_wireBtn, wireText, 0 },
        { m_sliceBtn, QStringLiteral("Slice"), 1 },
        { m_clipBtn, QStringLiteral("Clip"), 1 },
        { m_plotBtn, QStringLiteral("Plot"), 1 },
        { m_snapBtn, snapText, 2 },
    };
    double groupLeft[3] = { 0.0, 0.0, 0.0 };
    double groupRight[3] = { 0.0, 0.0, 0.0 };
    bool groupUsed[3] = { false, false, false };
    double x = width() - right;
    int previousGroup = -1;
    for (int i = int(sizeof(tools) / sizeof(tools[0])) - 1; i >= 0; --i) {
        if (previousGroup >= 0 && previousGroup != tools[i].group) {
            x -= extraGap;
        }
        const double w = fm.horizontalAdvance(tools[i].text) + 26.0;
        x -= w;
        tools[i].button->setGeometry(QRectF(x, y, w, h).toAlignedRect());
        tools[i].button->show();
        const int g = tools[i].group;
        if (!groupUsed[g]) {
            groupUsed[g] = true;
            groupLeft[g] = x;
            groupRight[g] = x + w;
        } else {
            groupLeft[g] = qMin(groupLeft[g], x);
            groupRight[g] = qMax(groupRight[g], x + w);
        }
        previousGroup = g;
        x -= gap;
    }
    const double leftX = x + gap;
    m_toolbarRect = QRectF(leftX, y, (width() - right) - leftX, h);
    // Captions above each group and thin separators between groups.
    for (int g = 0; g < 3; ++g) {
        if (!groupUsed[g] || !m_toolbarCaptions[g])
            continue;
        m_toolbarCaptions[g]->setGeometry(QRectF(groupLeft[g], 3.0,
                                                 groupRight[g] - groupLeft[g], 13.0).toAlignedRect());
        m_toolbarCaptions[g]->show();
    }
    int sepIndex = 0;
    for (int g = 0; g < 2; ++g) {
        if (!groupUsed[g] || !groupUsed[g + 1] || sepIndex >= 2 || !m_toolSeparators[sepIndex])
            continue;
        const double sepX = groupRight[g] + (gap + extraGap) * 0.5;
        m_toolSeparators[sepIndex]->setGeometry(QRectF(sepX, y + 6.0, 1.0, 20.0).toAlignedRect());
        m_toolSeparators[sepIndex]->show();
        ++sepIndex;
    }
    updateViewControlsState();
    layoutBoundaryPanel();
    layoutFieldBar();
    layoutViewBar();
}

WbMeshScene::WelcomeMetrics WbMeshScene::welcomeMetrics() const
{
    WelcomeMetrics m;
    const double w = qMax(1, width());
    const double h = qMax(1, height());

    m.artVisible = (w >= 900.0 && h >= 460.0 && w >= h * 1.35);
    m.compact = (w < 900.0);
    int titleSize = m.compact ? 34 : 42;
    const double left = qBound(40.0, w * 0.072, 96.0);
    m.textWidth = m.artVisible ? int(std::min(620.0, w * 0.53)) : int(w - 2.0 * left);
    m.textWidth = qMax(220, m.textWidth);

    const QString titleFull = QStringLiteral("Simulation workspace");
    QFont titleFont = uiFont(titleSize, QFont::Bold);
    QFontMetricsF tfm(titleFont);
    while (titleSize > 25 && tfm.horizontalAdvance(titleFull) > m.textWidth) {
        --titleSize;
        titleFont.setPixelSize(titleSize);
        tfm = QFontMetricsF(titleFont);
    }
    m.titlePixelSize = titleSize;

    // Keep in sync with paintWelcome(); both draw this exact description.
    const QString descText = QStringLiteral(
        "Open an existing OpenFOAM case, or start from a verified template, "
        "to pre-process, mesh, solve and review.");
    const QFont descFont = uiFont(14, QFont::Normal);
    const QFontMetricsF dfm(descFont);
    const double descH = dfm.boundingRect(QRectF(0, 0, m.textWidth, 240), Qt::TextWordWrap, descText).height();

    const QFont btnFont = uiFont(13, QFont::DemiBold);
    const QFontMetricsF bfm(btnFont);
    // Must stay in sync with createButtons() labels and updateButtonLayout()
    // button order. "Explore..." remains index 2 for the min-width rule below.
    const QString texts[3] = {QStringLiteral("Open case"), QStringLiteral("New case"),
                              QStringLiteral("Explore lid-driven cavity")};
    double widths[3];
    for (int i = 0; i < 3; ++i) {
        widths[i] = qMax(i == 2 ? 196.0 : 112.0, bfm.horizontalAdvance(texts[i]) + 42.0);
    }
    const double gap = 10.0;
    const double btnH = 44.0;
    const bool twoRows = (widths[0] + widths[1] + widths[2] + 2.0 * gap) > m.textWidth;
    const double buttonsH = twoRows ? (2.0 * btnH + gap) : btnH;

    const double eyebrowH = 16.0;
    const double titleGap = 38.0;
    const double descGap = 8.0;
    const double buttonGap = 22.0;
    const double featureH = 26.0;
    const double featureGap = 16.0;
    const double total = titleGap + tfm.height() + descGap + descH + buttonGap + buttonsH
                         + featureGap + featureH;
    double top = std::max(40.0, (h - total) * 0.5 - 6.0);
    if (top + total > h - 44.0) {
        top = std::max(24.0, h - 44.0 - total);
    }

    m.eyebrow = QRectF(left, top, m.textWidth, eyebrowH);
    m.accentLine = QRectF(left, top + 23.0, 42.0, 2.0);
    m.title = QRectF(left, top + titleGap, m.textWidth + 2.0, tfm.height());
    m.description = QRectF(left, m.title.bottom() + descGap, m.textWidth, descH);

    double by = m.description.bottom() + buttonGap;
    if (!twoRows) {
        double x = left;
        for (int i = 0; i < 3; ++i) {
            m.buttonRects.append(QRectF(x, by, widths[i], btnH));
            x += widths[i] + gap;
        }
    } else {
        m.buttonRects.append(QRectF(left, by, widths[0], btnH));
        m.buttonRects.append(QRectF(left + widths[0] + gap, by, widths[1], btnH));
        by += btnH + gap;
        m.buttonRects.append(QRectF(left, by, widths[2], btnH));
    }
    const double buttonsBottom = by + btnH;
    m.featureRow = QRectF(left, buttonsBottom + featureGap, m.textWidth, featureH);
    m.footer = QRectF(left, h - 30.0, w - 2.0 * left, 16.0);

    const double s = qBound(100.0, std::min(w, h) * 0.20, 160.0);
    const double artCenterX = w - 1.68 * s - 20.0;
    m.artRect = QRectF(artCenterX - s, h * 0.48 - s, 2.0 * s, 2.0 * s);
    return m;
}

WbMeshScene::NoMeshMetrics WbMeshScene::noMeshMetrics() const
{
    NoMeshMetrics m;
    const double w = qMax(1, width());
    const double h = qMax(1, height());
    const double cw = qMin(640.0, qMax(380.0, w - 40.0));
    double ch = 300.0;
    if (h < 560.0) {
        ch = 288.0;
    }
    if (h < 500.0) {
        ch = 276.0;
    }
    if (h < 430.0) {
        ch = 260.0;
    }
    const double minTop = h < 420.0 ? 62.0 : 86.0; // keep the card clear of the top HUD stats
    double cy = std::max(minTop, (h - ch) * 0.5 + 8.0);
    if (cy + ch > h - 12.0) {
        cy = std::max(minTop, h - 12.0 - ch);
        ch = std::max(180.0, std::min(ch, h - 12.0 - cy));
    }
    m.card = QRectF((w - cw) * 0.5, cy, cw, ch);
    // At short viewport heights the card compresses vertically: tighten gaps,
    // shorten the button row and drop the decorative note so that every
    // control remains inside the scene above the console.
    const bool compact = ch < 272.0;
    m.iconRect = QRectF(m.card.center().x() - 27.0, m.card.top() + (compact ? 10.0 : 24.0), 54.0, 54.0);
    m.titleRect = QRectF(m.card.left() + 24.0, m.iconRect.bottom() + (compact ? 6.0 : 14.0), cw - 48.0, compact ? 28.0 : 32.0);
    m.descRect = QRectF(m.card.left() + 30.0, m.titleRect.bottom() + (compact ? 3.0 : 6.0), cw - 60.0, compact ? 36.0 : 40.0);
    m.noteRect = QRectF(m.card.left() + 30.0, m.descRect.bottom() + 1.0, cw - 60.0, compact ? 0.0 : 18.0);

    const QFontMetricsF bfm(uiFont(13, QFont::DemiBold));
    double pW = qMax(158.0, bfm.horizontalAdvance(QStringLiteral("Generate mesh with blockMesh")) + 46.0);
    double sW = qMax(126.0, bfm.horizontalAdvance(QStringLiteral("Open blockMeshDict")) + 40.0);
    const double inner = cw - 44.0;
    if (pW + sW + 10.0 > inner) {
        const double scale = (inner - 10.0) / (pW + sW);
        pW *= scale;
        sW *= scale;
    }
    const double btnH = compact ? 36.0 : 40.0;
    const double by = m.card.bottom() - (compact ? 12.0 : 16.0) - btnH;
    const double total = pW + sW + 10.0;
    const double bx = m.card.center().x() - total * 0.5;
    m.primaryButton = QRectF(bx, by, pW, btnH);
    m.secondaryButton = QRectF(bx + pW + 10.0, by, sW, btnH);
    // When the viewport is short the card is compressed and the small
    // "EXPECTED · constant/polyMesh" note would sit underneath the buttons.
    // Drop it instead of letting painted text bleed out around the controls.
    if (m.noteRect.bottom() > m.primaryButton.top() - 6.0)
        m.noteRect = QRectF();
    return m;
}

void WbMeshScene::updateCursor()
{
    if (m_dragging) {
        setCursor(Qt::ClosedHandCursor);
    } else if (m_state == State::Mesh && m_probePickMode) {
        setCursor(Qt::CrossCursor);
    } else if (m_state == State::Mesh && !m_lockView) {
        setCursor(Qt::OpenHandCursor);
    } else {
        setCursor(Qt::ArrowCursor);
    }
}

void WbMeshScene::setToast(const QString &text, bool error)
{
    m_toastText = text;
    m_toastError = error;
    if (m_toastTimer) {
        m_toastTimer->start(2800);
    }
    update();
}

void WbMeshScene::clearToast()
{
    m_toastText.clear();
    m_toastError = false;
    update();
}

// ═══════════════════════════════════════════════════════════════════════════
// Snapshot
// ═══════════════════════════════════════════════════════════════════════════

void WbMeshScene::saveSnapshot()
{
    if (m_state != State::Mesh) {
        setToast(QStringLiteral("No mesh scene to export"), true);
        return;
    }
    QString dir = QStandardPaths::writableLocation(QStandardPaths::PicturesLocation);
    if (dir.isEmpty()) {
        dir = QDir::homePath();
    }
    const QString baseName = (m_caseName.isEmpty() ? QStringLiteral("mesh") : m_caseName)
                             + QStringLiteral("-mesh.png");
    const QString start = QDir(dir).filePath(baseName);
    QString selectedFilter;
    QString path = QFileDialog::getSaveFileName(
        window(), QStringLiteral("Export mesh snapshot"), start,
        QStringLiteral("PNG image (*.png);;JPEG image (*.jpg *.jpeg)"), &selectedFilter);
    if (path.isEmpty()) {
        return;
    }
    if (QFileInfo(path).suffix().isEmpty()) {
        path += selectedFilter.contains(QStringLiteral("JPEG"), Qt::CaseInsensitive)
                    ? QStringLiteral(".jpg")
                    : QStringLiteral(".png");
    }
    if (!saveSnapshotTo(path)) {
        setToast(QStringLiteral("Could not save snapshot"), true);
    }
}

bool WbMeshScene::saveSnapshotTo(const QString &filePath)
{
    if (filePath.isEmpty()) {
        return false;
    }
    // Hide toast so old feedback never leaks into the exported image.
    const QString oldToast = m_toastText;
    m_toastText.clear();
    repaint();
    const QPixmap shot = grab();
    m_toastText = oldToast;
    const bool ok = shot.save(filePath);
    if (ok) {
        setToast(QStringLiteral("Snapshot saved  ·  %1").arg(QFileInfo(filePath).fileName()));
        emit snapshotSaved(filePath);
    } else {
        setToast(QStringLiteral("Could not save snapshot  ·  %1").arg(QFileInfo(filePath).fileName()), true);
    }
    return ok;
}

// ═══════════════════════════════════════════════════════════════════════════
// Camera helpers
// ═══════════════════════════════════════════════════════════════════════════

QVector3D WbMeshScene::rotateToCamera(const QVector3D &worldPoint, bool translateToCenter) const
{
    QVector3D v = worldPoint;
    if (translateToCenter) {
        v -= m_center;
    }
    QVector3D cam = cameraRotate(v, m_yaw, m_pitch);
    // In-plane roll around the view axis (the ±90° view controls).
    if (std::abs(m_roll) > 1e-4f) {
        const double r = qDegreesToRadians(double(m_roll));
        const double cs = std::cos(r);
        const double sn = std::sin(r);
        const float x = float(double(cam.x()) * cs - double(cam.y()) * sn);
        const float y = float(double(cam.x()) * sn + double(cam.y()) * cs);
        cam.setX(x);
        cam.setY(y);
    }
    return cam;
}

// A quasi-2D OpenFOAM mesh is one cell thick with empty front/back patches;
// the same heuristic is used for the front view on first field activation and
// for the 3D framing adjustments below.
bool WbMeshScene::isThin2D() const
{
    const double dx = double(m_mesh.bounds[1] - m_mesh.bounds[0]);
    const double dy = double(m_mesh.bounds[3] - m_mesh.bounds[2]);
    const double dz = double(m_mesh.bounds[5] - m_mesh.bounds[4]);
    return dz > 1e-9 && dz < 0.25 * std::max(dx, dy);
}

// Projection centre for the scene.  While a field bar is open the top of the
// scene is covered by three control rows; 3D scenes are shifted down a little
// so the mesh stays clear of the bar (2D front views already fit below it).
QPointF WbMeshScene::viewOrigin(double w, double h) const
{
    if (m_fieldActive) {
        // Centre the mesh in the free canvas between the data bar and the
        // bottom view bar, so control rows never cover the geometry.
        const double availTop = m_dataBarBottom + 8.0;
        double availBottom = h - 70.0;
        if (availBottom < availTop + 80.0)
            availBottom = availTop + 80.0;
        return QPointF(w * 0.5 + m_pan.x(), (availTop + availBottom) * 0.5 + m_pan.y());
    }
    return QPointF(w * 0.5 + m_pan.x(), h * 0.535 + m_pan.y());
}

// Automatic fit factor for an active field: the scene shrinks the mesh when
// the data bar leaves less vertical room (3-row field bar, docked Console).
// m_zoom stays the user's relative zoom; Fit resets it to 1.
double WbMeshScene::viewAutoFit(double w, double h) const
{
    if (!m_fieldActive)
        return 1.0;
    const double availTop = m_dataBarBottom + 8.0;
    const double availBottom = h - 70.0; // view bar + bottom margin
    if (availBottom < availTop + 80.0)
        return 0.32;
    const double vh = availBottom - availTop;
    const double minSide = std::min(w, h);
    // Front view of a thin 2D plane ≈ 0.527·min(w,h) wide at zoom 1;
    // an isometric 3D mesh projects to roughly 0.64·min(w,h).
    const double natural = (isThin2D() ? 0.53 : 0.66) * minSide;
    return qBound(0.32, 0.94 * vh / natural, 1.15);
}

QPointF WbMeshScene::projectCameraPoint(const QVector3D &camPoint, const QPointF &origin,
                                        double focal, double distance) const
{
    double denom = qMax(1e-6, distance);
    if (m_perspective) {
        denom = distance - double(camPoint.z());
        if (!(denom > 1e-6)) {
            return QPointF(qQNaN(), qQNaN());
        }
    }
    const double k = focal / denom;
    return QPointF(origin.x() + double(camPoint.x()) * k,
                   origin.y() - double(camPoint.y()) * k);
}

// ═══════════════════════════════════════════════════════════════════════════
// Events
// ═══════════════════════════════════════════════════════════════════════════

void WbMeshScene::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    updateButtonLayout();
    update();
}

void WbMeshScene::paintEvent(QPaintEvent *event)
{
    Q_UNUSED(event);
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::TextAntialiasing, true);
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);

    paintBackground(p);

    switch (m_state) {
    case State::Welcome:
        paintWelcome(p);
        break;
    case State::NoMesh:
        paintNoMesh(p);
        break;
    case State::Mesh:
        paintMesh(p);
        break;
    }
    paintToast(p);
}

void WbMeshScene::mousePressEvent(QMouseEvent *event)
{
    if (m_state != State::Mesh) {
        QWidget::mousePressEvent(event);
        return;
    }
    // Clicking the colour legend opens the preset chooser; right-clicking it
    // opens the label-colour chooser.
    if (m_fieldActive && !m_fieldLegendRect.isEmpty()
        && m_fieldLegendRect.contains(event->position())) {
        if (event->button() == Qt::LeftButton) {
            chooseColorPreset();
            event->accept();
            return;
        }
        if (event->button() == Qt::RightButton) {
            chooseLabelColor();
            event->accept();
            return;
        }
    }
    const Qt::MouseButton button = event->button();
    if (button == Qt::LeftButton || button == Qt::RightButton || button == Qt::MiddleButton) {
        // Plot over Time probe mode: a click on the mesh picks the owner cell
        // of the nearest boundary face; clicks that miss the mesh still orbit.
        if (m_probePickMode && m_plotDialog && button == Qt::LeftButton
            && !(event->modifiers() & Qt::ShiftModifier)) {
            if (pickProbeCell(event->position())) {
                updatePlotProbe();
                update();
                event->accept();
                return;
            }
        }
        if (m_lockView) {
            // Camera is frozen; clicks still work for the legend and probes.
            event->accept();
            return;
        }
        m_dragMode = (button == Qt::LeftButton && !(event->modifiers() & Qt::ShiftModifier))
                         ? DragMode::Orbit
                         : DragMode::Pan;
        m_dragging = true;
        m_lastMouse = event->position();
        setCursor(Qt::ClosedHandCursor);
        event->accept();
        return;
    }
    QWidget::mousePressEvent(event);
}

void WbMeshScene::mouseMoveEvent(QMouseEvent *event)
{
    if (m_state == State::Mesh && m_dragging && !m_lockView) {
        const QPointF delta = event->position() - m_lastMouse;
        m_lastMouse = event->position();
        if (m_dragMode == DragMode::Orbit) {
            m_yaw += float(delta.x() * 0.38);
            m_pitch = qBound(-82.0f, m_pitch + float(delta.y() * 0.34), 82.0f);
        } else {
            m_pan += delta;
        }
        update();
        event->accept();
        return;
    }
    if (m_state == State::Mesh) {
        setCursor(m_probePickMode ? Qt::CrossCursor : Qt::OpenHandCursor);
    }
    QWidget::mouseMoveEvent(event);
}

void WbMeshScene::mouseReleaseEvent(QMouseEvent *event)
{
    if (m_dragging) {
        m_dragging = false;
        m_dragMode = DragMode::None;
        updateCursor();
        event->accept();
        return;
    }
    QWidget::mouseReleaseEvent(event);
}

void WbMeshScene::mouseDoubleClickEvent(QMouseEvent *event)
{
    if (m_state == State::Mesh && event->button() == Qt::LeftButton) {
        fitView();
        event->accept();
        return;
    }
    QWidget::mouseDoubleClickEvent(event);
}

void WbMeshScene::wheelEvent(QWheelEvent *event)
{
    if (m_state != State::Mesh) {
        QWidget::wheelEvent(event);
        return;
    }
    if (m_lockView) {
        event->accept();
        return;
    }
    int delta = event->angleDelta().y();
    if (delta == 0) {
        delta = event->pixelDelta().y();
    }
    if (delta != 0) {
        const double factor = std::pow(1.0015, delta);
        m_zoom = float(qBound(0.35, double(m_zoom) * factor, 3.0));
        update();
        event->accept();
        return;
    }
    QWidget::wheelEvent(event);
}

void WbMeshScene::leaveEvent(QEvent *event)
{
    if (!m_dragging) {
        setCursor(Qt::ArrowCursor);
    }
    QWidget::leaveEvent(event);
}

void WbMeshScene::hideEvent(QHideEvent *event)
{
    // Time playback only makes sense while the scene is on screen.
    stopPlayback();
    // Drop the reusable raster buffers while this tab is hidden so several
    // scenes do not each keep 25–60 MB resident; they are re-created on the
    // first paint after the tab is shown again.
    m_spareRaster.reset();
    m_spareRasterW = m_spareRasterH = m_spareRasterSS = 0;
    QWidget::hideEvent(event);
}

// ═══════════════════════════════════════════════════════════════════════════
// Painting — shared background
// ═══════════════════════════════════════════════════════════════════════════

void WbMeshScene::paintBackground(QPainter &p) const
{
    const double w = width();
    const double h = height();

    QLinearGradient bg(0, 0, w * 0.35, h);
    bg.setColorAt(0.0, QColor("#07111F"));
    bg.setColorAt(0.52, QColor("#0B1A2D"));
    bg.setColorAt(1.0, QColor("#10243D"));
    p.fillRect(rect(), bg);

    // Cool accent glow in the upper-right and a faint warm balance lower-left.
    QRadialGradient glow(QPointF(w * 0.78, h * 0.34), std::max(w, h) * 0.68);
    glow.setColorAt(0.0, rgba(35, 104, 178, 86));
    glow.setColorAt(0.45, rgba(23, 70, 126, 36));
    glow.setColorAt(1.0, rgba(10, 25, 45, 0));
    p.fillRect(rect(), glow);

    QRadialGradient lower(QPointF(w * 0.12, h * 0.96), std::max(w, h) * 0.55);
    lower.setColorAt(0.0, rgba(18, 73, 112, 38));
    lower.setColorAt(1.0, rgba(8, 20, 36, 0));
    p.fillRect(rect(), lower);

    // Very quiet engineering grid.
    p.save();
    p.setPen(QPen(rgba(130, 172, 224, 10), 1.0));
    const int step = 48;
    for (int x = (w > 1 ? int(w) % step : 0); x < int(w); x += step) {
        p.drawLine(QPointF(x, 0), QPointF(x, h));
    }
    for (int y = (h > 1 ? int(h) % step : 0); y < int(h); y += step) {
        p.drawLine(QPointF(0, y), QPointF(w, y));
    }
    p.restore();

    // Subtle edge vignette so HUD and cards read cleanly.
    QLinearGradient leftFade(0, 0, w * 0.22, 0);
    leftFade.setColorAt(0.0, rgba(3, 9, 17, 76));
    leftFade.setColorAt(1.0, rgba(3, 9, 17, 0));
    p.fillRect(QRectF(0, 0, w * 0.22, h), leftFade);
}

// ═══════════════════════════════════════════════════════════════════════════
// Painting — welcome
// ═══════════════════════════════════════════════════════════════════════════

void WbMeshScene::paintWelcome(QPainter &p) const
{
    const WelcomeMetrics m = welcomeMetrics();
    const double w = width();
    const double h = height();

    if (m.artVisible) {
        paintWelcomeArt(p, m);
    }

    // Eyebrow.
    p.setPen(Qt::NoPen);
    p.setBrush(kAmber);
    p.drawEllipse(QPointF(m.eyebrow.left() + 3.0, m.eyebrow.center().y()), 3.0, 3.0);
    p.setFont(uiFont(11, QFont::DemiBold, 1.6));
    p.setPen(QColor("#72BAFF"));
    p.drawText(QRectF(m.eyebrow.left() + 15.0, m.eyebrow.top(),
                      m.eyebrow.width() - 15.0, m.eyebrow.height()),
               Qt::AlignLeft | Qt::AlignVCenter,
               QStringLiteral("OPENFOAM WORKBENCH  /  v2606"));

    // Accent rule.
    p.setPen(Qt::NoPen);
    p.setBrush(kAccent);
    p.drawRoundedRect(m.accentLine, 1.0, 1.0);

    // Title, two-tone for hierarchy.
    QFont titleFont = uiFont(m.titlePixelSize, QFont::Bold);
    p.setFont(titleFont);
    const QFontMetricsF tfm(titleFont);
    const QString lead = QStringLiteral("Simulation ");
    const QString tail = QStringLiteral("workspace");
    const double baseline = m.title.top() + tfm.ascent();
    p.setPen(kInk);
    p.drawText(QPointF(m.title.left(), baseline), lead);
    p.setPen(QColor("#9CCBFF"));
    p.drawText(QPointF(m.title.left() + tfm.horizontalAdvance(lead), baseline), tail);

    // Description.
    p.setFont(uiFont(14, QFont::Normal));
    p.setPen(kMuted);
    p.drawText(m.description, Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap,
               QStringLiteral("Open an existing OpenFOAM case, or start from a verified template, "
                              "to pre-process, mesh, solve and review."));

    // Workflow pills.
    if (m.featureRow.height() > 0) {
        p.save();
        p.setClipRect(m.featureRow.adjusted(-2, -4, 2, 4));
        QFont ff = uiFont(10, QFont::DemiBold, 0.45);
        const QFontMetricsF ffm(ff);
        struct Step
        {
            const char *num;
            const char *label;
        };
        const Step steps[] = {{"01", "Pre-process"}, {"02", "Mesh"}, {"03", "Solve"}, {"04", "Post-process"}};
        double x = m.featureRow.left();
        const double cy = m.featureRow.center().y();
        for (const auto &s : steps) {
            const QString num = QString::fromLatin1(s.num);
            const QString label = QString::fromLatin1(s.label);
            const double nw = ffm.horizontalAdvance(num);
            const double lw = ffm.horizontalAdvance(label);
            const double pw = 10.0 + nw + 6.0 + lw + 11.0;
            const QRectF pill(x, cy - 12.0, pw, 24.0);
            drawGlassRect(p, pill, 12.0, rgba(255, 255, 255, 11), rgba(160, 200, 245, 32));
            p.setFont(ff);
            p.setPen(QColor("#70BAFF"));
            p.drawText(QRectF(x + 10.0, cy - 12.0, nw + 2.0, 24.0),
                       Qt::AlignLeft | Qt::AlignVCenter, num);
            p.setPen(QColor("#B8CCE3"));
            p.drawText(QRectF(x + 10.0 + nw + 6.0, cy - 12.0, lw + 2.0, 24.0),
                       Qt::AlignLeft | Qt::AlignVCenter, label);
            x += pw + 8.0;
        }
        p.restore();
    }

    // Footer meta line.
    if (h >= 400.0) {
        p.save();
        p.setPen(QPen(rgba(130, 170, 220, 26), 1.0));
        p.drawLine(QPointF(m.footer.left(), m.footer.top() - 10.0),
                   QPointF(m.footer.right(), m.footer.top() - 10.0));
        p.setFont(uiFont(9, QFont::DemiBold, 1.1));
        p.setPen(QColor("#58799B"));
        p.drawText(m.footer, Qt::AlignLeft | Qt::AlignVCenter,
        QStringLiteral("OPENFOAM v2606  ·  WORKBENCH 3.0"));
        if (w >= 760.0) {
            p.drawText(m.footer, Qt::AlignRight | Qt::AlignVCenter,
                       QStringLiteral("ASCII polyMesh preview  ·  Built for CFD"));
        }
        p.restore();
    }
}

void WbMeshScene::paintWelcomeArt(QPainter &p, const WelcomeMetrics &m) const
{
    const QPointF center = m.artRect.center();
    const double s = m.artRect.width() * 0.5;

    // Halo.
    QRadialGradient halo(center, s * 1.85);
    halo.setColorAt(0.0, rgba(47, 132, 255, 96));
    halo.setColorAt(0.42, rgba(36, 98, 187, 50));
    halo.setColorAt(1.0, rgba(20, 60, 120, 0));
    p.setPen(Qt::NoPen);
    p.setBrush(halo);
    p.drawEllipse(center, s * 1.85, s * 1.85);

    // Orbital lines — a quiet hint at rotation and CFD diagnostics.
    p.save();
    p.translate(center);
    p.rotate(-22.0);
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(rgba(108, 177, 255, 72), 1.1));
    p.drawEllipse(QPointF(0, 0), s * 1.55, s * 0.44);
    p.setPen(QPen(rgba(108, 177, 255, 40), 1.0, Qt::DashLine));
    p.drawEllipse(QPointF(0, 0), s * 1.66, s * 0.60);
    // Two small satellites on the orbit.
    p.setPen(Qt::NoPen);
    p.setBrush(QColor("#F2B84B"));
    p.drawEllipse(QPointF(s * 1.30, -s * 0.22), 3.2, 3.2);
    p.setBrush(QColor("#6FBDFF"));
    p.drawEllipse(QPointF(-s * 1.38, s * 0.08), 2.2, 2.2);
    p.restore();

    // Blueprint cube lattice.
    paintBlueprintCube(p, center, s, 1.0);

    // Small caption chip below the cube.
    const QString chip = QStringLiteral("BOUNDARY MESH  ·  ASCII");
    const QFont cf = uiFont(9, QFont::DemiBold, 1.2);
    const QFontMetricsF cfm(cf);
    const double cw = cfm.horizontalAdvance(chip) + 40.0;
    const QRectF pill(center.x() - cw * 0.5, center.y() + s * 1.20, cw, 28.0);
    drawGlassRect(p, pill, 14.0, rgba(8, 22, 40, 212), rgba(130, 180, 245, 46));
    p.setPen(Qt::NoPen);
    p.setBrush(QColor("#4ADE80"));
    p.drawEllipse(QPointF(pill.left() + 15.0, pill.center().y()), 3.0, 3.0);
    p.setFont(cf);
    p.setPen(QColor("#B4D0EF"));
    p.drawText(pill.adjusted(26.0, 0, -10.0, 0), Qt::AlignLeft | Qt::AlignVCenter, chip);
}

// ═══════════════════════════════════════════════════════════════════════════
// Painting — no mesh
// ═══════════════════════════════════════════════════════════════════════════

void WbMeshScene::paintNoMesh(QPainter &p) const
{
    const double w = width();
    const double h = height();
    const NoMeshMetrics m = noMeshMetrics();

    // Faint decorative rings behind the card.
    p.save();
    p.setBrush(Qt::NoBrush);
    for (int i = 0; i < 3; ++i) {
        const double r = std::min(w, h) * (0.38 + 0.12 * i);
        p.setPen(QPen(rgba(110, 170, 240, 18 - i * 4), 1.0));
        p.drawEllipse(QPointF(w * 0.5, h * 0.52), r, r);
    }
    p.restore();

    // Card shadow.
    drawGlassRect(p, m.card.translated(0.0, 7.0), 18.0, rgba(0, 6, 14, 86), rgba(0, 0, 0, 0), 0.0);
    // Card body.
    QLinearGradient cg(m.card.topLeft(), m.card.bottomLeft());
    cg.setColorAt(0.0, rgba(22, 45, 74, 238));
    cg.setColorAt(1.0, rgba(10, 25, 44, 244));
    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setBrush(cg);
    p.setPen(QPen(rgba(130, 182, 244, 52), 1.0));
    p.drawRoundedRect(m.card, 16.0, 16.0);
    // Top accent notch.
    p.setPen(Qt::NoPen);
    p.setBrush(kAccent);
    p.drawRoundedRect(QRectF(m.card.center().x() - 24.0, m.card.top(), 48.0, 3.0), 1.5, 1.5);
    p.restore();

    // Icon medallion.
    const QPointF ic = m.iconRect.center();
    QRadialGradient ig(ic, 46.0);
    ig.setColorAt(0.0, rgba(58, 142, 255, 66));
    ig.setColorAt(1.0, rgba(32, 86, 170, 8));
    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setPen(Qt::NoPen);
    p.setBrush(ig);
    p.drawEllipse(ic, 38.0, 38.0);
    p.setBrush(rgba(26, 64, 112, 205));
    p.setPen(QPen(rgba(120, 186, 255, 104), 1.2));
    p.drawEllipse(ic, 28.0, 28.0);

    // Wireframe cube + warm plus badge.
    QPolygonF topFace;
    topFace << QPointF(ic.x(), ic.y() - 16.5) << QPointF(ic.x() + 14.5, ic.y() - 8.0)
            << QPointF(ic.x(), ic.y() + 0.5) << QPointF(ic.x() - 14.5, ic.y() - 8.0);
    p.setBrush(rgba(70, 146, 255, 58));
    p.setPen(QPen(QColor("#8BCBFF"), 1.5));
    p.drawPolygon(topFace);
    p.setBrush(Qt::NoBrush);
    QPainterPath cube;
    cube.moveTo(ic.x() - 14.5, ic.y() - 8.0);
    cube.lineTo(ic.x() - 14.5, ic.y() + 7.0);
    cube.lineTo(ic.x(), ic.y() + 16.0);
    cube.lineTo(ic.x() + 14.5, ic.y() + 7.0);
    cube.lineTo(ic.x() + 14.5, ic.y() - 8.0);
    cube.moveTo(ic.x(), ic.y() + 0.5);
    cube.lineTo(ic.x(), ic.y() + 16.0);
    cube.moveTo(ic.x() - 14.5, ic.y() + 7.0);
    cube.lineTo(ic.x(), ic.y() + 0.5);
    cube.lineTo(ic.x() + 14.5, ic.y() + 7.0);
    p.setPen(QPen(QColor("#8BCBFF"), 1.5, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.drawPath(cube);
    // plus badge
    p.setPen(Qt::NoPen);
    p.setBrush(kAmber);
    p.drawEllipse(QPointF(ic.x() + 16.0, ic.y() + 13.0), 8.0, 8.0);
    p.setPen(QPen(QColor("#15243A"), 1.8, Qt::SolidLine, Qt::RoundCap));
    p.drawLine(QPointF(ic.x() + 12.2, ic.y() + 13.0), QPointF(ic.x() + 19.8, ic.y() + 13.0));
    p.drawLine(QPointF(ic.x() + 16.0, ic.y() + 9.2), QPointF(ic.x() + 16.0, ic.y() + 16.8));
    p.restore();

    // Title.
    p.save();
    p.setFont(uiFont(22, QFont::DemiBold));
    p.setPen(kInk);
    p.drawText(m.titleRect, Qt::AlignHCenter | Qt::AlignVCenter,
               QStringLiteral("Mesh not generated"));
    p.restore();

    // Description + status note.
    const bool missing = m_loadError.contains(QStringLiteral("not found"), Qt::CaseInsensitive);
    p.save();
    p.setFont(uiFont(12, QFont::Normal));
    p.setPen(kMuted);
    if (missing) {
        p.drawText(m.descRect, Qt::AlignHCenter | Qt::AlignTop | Qt::TextWordWrap,
                   QStringLiteral("No constant/polyMesh found for this case.\n"
                                  "Generate the volume mesh, then return to inspect it."));
        if (m.noteRect.height() > 0.0) {
            p.setFont(uiFont(9, QFont::DemiBold, 1.0));
            p.setPen(kDim);
            p.drawText(m.noteRect, Qt::AlignHCenter | Qt::AlignVCenter,
                       QStringLiteral("EXPECTED  ·  constant/polyMesh"));
        }
    } else {
        p.drawText(m.descRect, Qt::AlignHCenter | Qt::AlignTop,
                   QStringLiteral("The mesh could not be read by the ASCII preview."));
        if (m.noteRect.height() > 0.0) {
            p.setFont(uiFont(10, QFont::Normal));
            p.setPen(QColor("#F3BF67"));
            const QFontMetricsF fm(p.font());
            const QString note = fm.elidedText(m_loadError, Qt::ElideMiddle, m.noteRect.width() - 8.0);
            p.drawText(m.noteRect, Qt::AlignHCenter | Qt::AlignVCenter, note);
        }
    }
    p.restore();

    // Placeholder scene metadata: only on surfaces large enough that the
    // labels stay outside the card and clear of the orientation gizmo.
    if (w >= 700.0 && h >= 560.0) {
        p.save();
        p.setFont(uiFont(9, QFont::DemiBold, 1.2));
        p.setPen(rgba(130, 168, 214, 110));
        p.drawText(QRectF(26, h - 116.0, 200, 16), Qt::AlignLeft | Qt::AlignVCenter,
                   QStringLiteral("BOUNDARY PREVIEW"));
        p.setPen(rgba(130, 168, 214, 64));
        p.drawText(QRectF(w - 226, h - 116.0, 200, 16), Qt::AlignRight | Qt::AlignVCenter,
                   QStringLiteral("NO PATCHES LOADED"));
        p.restore();
    }

    paintHud(p);
    // Keep the orientation aids where there is room for them without touching
    // the centred card.  On very small surfaces the card takes priority.
    if (h >= 500.0) {
        if (w >= 840.0) {
            paintViewCube(p);
        }
        paintAxes(p);
    }
}

// ═══════════════════════════════════════════════════════════════════════════
// Painting — mesh scene
// ═══════════════════════════════════════════════════════════════════════════

void WbMeshScene::paintMesh(QPainter &p) const
{
    const double w = width();
    const double h = height();
    const double tanHalf = std::tan(qDegreesToRadians(kFovDegrees * 0.5));
    const double autoFit = viewAutoFit(w, h);
    const double distance = double(m_radius) / tanHalf * 1.34 / (double(m_zoom) * autoFit);
    const double focal = std::min(w, h) * 0.5 / tanHalf;
    const QPointF origin = viewOrigin(w, h);

    auto projectWorld = [&](const QVector3D &world, QPointF &out, double *depth) -> bool {
        const QVector3D cam = rotateToCamera(world, true);
        if (!(distance - double(cam.z()) > 0.2)) {
            return false;
        }
        out = projectCameraPoint(cam, origin, focal, distance);
        if (depth) {
            *depth = double(cam.z());
        }
        return true;
    };

    const bool fieldOn = m_fieldActive && !m_fieldCellColors.isEmpty();
    const bool postOn = (m_postMode != PostMode::None) && m_fieldActive;

    // ── Floor grid under the mesh (hidden in shape-only and field views) ──
    if (!m_shapeOnly && !fieldOn && !postOn) {
        const float dx = m_mesh.bounds[1] - m_mesh.bounds[0];
        const float dy = m_mesh.bounds[3] - m_mesh.bounds[2];
        const float dz = m_mesh.bounds[5] - m_mesh.bounds[4];
        const float extent = qMax(qMax(dx, dy), dz);
        const float floorY = float(m_mesh.bounds[2])
                             - qMax(0.10f * extent, 0.28f * m_radius);
        const float span = m_radius * 1.95f;
        const int divisions = 5;
        QPainterPath minor;
        const QPointF c2(m_center.x(), m_center.z());
        for (int i = -divisions; i <= divisions; ++i) {
            const float t = float(i) / float(divisions);
            const QVector3D a1(c2.x() + t * span, floorY, c2.y() - span);
            const QVector3D b1(c2.x() + t * span, floorY, c2.y() + span);
            const QVector3D a2(c2.x() - span, floorY, c2.y() + t * span);
            const QVector3D b2(c2.x() + span, floorY, c2.y() + t * span);
            QPointF pa, pb;
            if (projectWorld(a1, pa, nullptr) && projectWorld(b1, pb, nullptr)) {
                minor.moveTo(pa);
                minor.lineTo(pb);
            }
            if (projectWorld(a2, pa, nullptr) && projectWorld(b2, pb, nullptr)) {
                minor.moveTo(pa);
                minor.lineTo(pb);
            }
        }
        p.save();
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(rgba(98, 140, 194, 42), 1.0));
        p.drawPath(minor);
        // A slightly brighter ring at the centre of the floor adds depth.
        QPointF cFloor;
        if (projectWorld(QVector3D(m_center.x(), floorY, m_center.z()), cFloor, nullptr)) {
            QRadialGradient floorGlow(cFloor, std::min(w, h) * 0.30);
            floorGlow.setColorAt(0.0, rgba(49, 117, 196, 36));
            floorGlow.setColorAt(1.0, rgba(20, 58, 108, 0));
            p.setPen(Qt::NoPen);
            p.setBrush(floorGlow);
            p.drawEllipse(cFloor, std::min(w, h) * 0.30, std::min(w, h) * 0.30 * 0.5);
        }
        p.restore();
    }

    // ── Slice / Clip post-processing: cut polygons replace the normal faces ──
    if (postOn) {
        if (m_pointData && !m_wireframe)
            paintPostPointData(p, origin, focal, distance);
        else
            paintPostGeometry(p, origin, focal, distance);
        if (m_plotDialog && m_probeCell >= 0)
            paintProbeMarker(p, origin, focal, distance);
        paintHud(p);
        paintViewCube(p);
        paintAxes(p);
        paintFieldLegend(p);
        paintLegend(p);
        return;
    }

    // ── Contour representation: iso-lines / iso-surfaces replace the field ──
    if (fieldOn && m_rep == Representation::Contour) {
        paintContour(p, origin, focal, distance);
        paintHud(p);
        paintViewCube(p);
        paintAxes(p);
        paintFieldLegend(p);
        paintLegend(p);
        return;
    }

    // ── Point Data: smooth per-vertex interpolation (shaded / Shape only) ──
    if (fieldOn && m_pointData && !m_wireframe && !m_pointValues.isEmpty()) {
        paintFieldPointData(p, origin, focal, distance);
        if (m_rep == Representation::Vectors)
            paintVectorGlyphs(p, origin, focal, distance);
        if (m_plotDialog && m_probeCell >= 0)
            paintProbeMarker(p, origin, focal, distance);
        paintHud(p);
        paintViewCube(p);
        paintAxes(p);
        paintFieldLegend(p);
        paintLegend(p);
        return;
    }

    // ── Project boundary faces and sort them ────────────────────────────
    struct ProjectedFace
    {
        QPolygonF polygon;
        QColor fill;
        QColor edge;
        double sortDepth = 0.0;
        bool ghost = false;
        bool valid = false;
    };

    std::vector<ProjectedFace> projected;
    projected.reserve(size_t(m_renderFaces.size()));

    // In shape-only view the empty/frontAndBack patches are drawn once per
    // patch as a smooth screen-space convex hull.  Drawing their individual
    // translucent cells would put a faint grid back over the shape.
    struct GhostPanel
    {
        int patch = -1;
        QColor color;
        QVector<QPointF> points;
        double depthSum = 0.0;
        int count = 0;
    };
    QVector<GhostPanel> ghostPanels;

    const QVector3D lightDir = QVector3D(-0.38f, 0.58f, 0.72f).normalized();

    for (const RenderFace &rf : m_renderFaces) {
        if (rf.patch >= 0 && m_hiddenPatches.contains(rf.patch))
            continue;
        ProjectedFace pf;
        pf.ghost = rf.ghost;
        const int n = rf.indices.size();
        if (n < 3) {
            continue;
        }
        QVector<QVector3D> camPts;
        camPts.reserve(n);
        pf.polygon.reserve(n);
        double depthSum = 0.0;
        bool ok = true;
        for (const int vi : rf.indices) {
            if (vi < 0 || vi >= m_mesh.vertices.size()) {
                ok = false;
                break;
            }
            const QVector3D cam = rotateToCamera(m_mesh.vertices[vi], true);
            QPointF sp;
            if (!(distance - double(cam.z()) > 0.2)) {
                ok = false;
                break;
            }
            sp = projectCameraPoint(cam, origin, focal, distance);
            if (qIsNaN(sp.x()) || qIsNaN(sp.y())) {
                ok = false;
                break;
            }
            pf.polygon << sp;
            camPts << cam;
            depthSum += double(cam.z());
        }
        if (!ok || pf.polygon.size() < 3) {
            continue;
        }

        if (m_shapeOnly && rf.ghost && !fieldOn) {
            GhostPanel *panel = nullptr;
            for (GhostPanel &candidate : ghostPanels) {
                if (candidate.patch == rf.patch) {
                    panel = &candidate;
                    break;
                }
            }
            if (!panel) {
                GhostPanel created;
                created.patch = rf.patch;
                created.color = rf.color;
                ghostPanels.append(created);
                panel = &ghostPanels.last();
            }
            for (const QPointF &pt : pf.polygon) {
                panel->points.append(pt);
            }
            panel->depthSum += depthSum;
            ++panel->count;
            continue;
        }

        // Newell normal for a robust polygon normal (non-planar quads too).
        QVector3D normal(0, 0, 0);
        for (int i = 0; i < n; ++i) {
            const QVector3D &a = camPts[i];
            const QVector3D &b = camPts[(i + 1) % n];
            normal += QVector3D((a.y() - b.y()) * (a.z() + b.z()),
                                (a.z() - b.z()) * (a.x() + b.x()),
                                (a.x() - b.x()) * (a.y() + b.y()));
        }
        if (normal.lengthSquared() > 1e-14f) {
            normal.normalize();
        } else {
            normal = QVector3D(0, 0, 1);
        }
        const double diffuse = std::abs(double(QVector3D::dotProduct(normal, lightDir)));
        const double brightness = 0.46 + 0.58 * diffuse;

        QColor fieldColor;
        bool hasFieldColor = false;
        if (fieldOn && rf.face >= 0 && rf.face < m_mesh.owner.size()) {
            const int cell = m_mesh.owner.at(rf.face);
            if (cell >= 0 && cell < m_fieldCellColors.size()) {
                fieldColor = m_fieldCellColors.at(cell);
                hasFieldColor = true;
            }
        }

        if (hasFieldColor) {
            // Cell-centred field colour on the boundary face adjacent to the
            // owning cell (for a 2D mesh this is the whole front/back plane).
            if (m_wireframe) {
                pf.fill = QColor(Qt::transparent);
                pf.edge = withAlpha(fieldColor.lighter(132), 235);
            } else {
                pf.fill = withAlpha(fieldColor, 255);
                pf.edge = m_shapeOnly ? withAlpha(fieldColor, 0)
                                      : withAlpha(fieldColor.darker(155), rf.ghost ? 30 : 42);
            }
        } else if (rf.ghost) {
            pf.fill = withAlpha(rf.color, m_shapeOnly ? 40 : 56);
            pf.edge = m_shapeOnly ? withAlpha(rf.color.lighter(125), 48)
                                  : QColor(168, 201, 240, m_wireframe ? 120 : 104);
        } else if (m_wireframe) {
            pf.fill = QColor(Qt::transparent);
            pf.edge = withAlpha(rf.color.lighter(142), 230);
        } else {
            const int r = qBound(0, int(rf.color.red() * brightness + 9.0), 255);
            const int g = qBound(0, int(rf.color.green() * brightness + 11.0), 255);
            const int b = qBound(0, int(rf.color.blue() * brightness + 14.0), 255);
            pf.fill = QColor(r, g, b, 250);
            // Shape-only view: no per-face grid lines.  Edge colour equals the
            // fill so coplanar faces of a patch merge into one continuous
            // surface; wireframe mode is handled separately above.
            pf.edge = m_shapeOnly ? QColor(r, g, b, 250) : rgba(8, 20, 36, 132);
        }
        const double avgDepth = depthSum / double(n);
        pf.sortDepth = (rf.ghost && !fieldOn) ? (-1.0e9 + avgDepth) : avgDepth;
        pf.valid = true;
        projected.push_back(pf);
    }

    if (m_shapeOnly && !ghostPanels.isEmpty()) {
        const auto cross = [](const QPointF &o, const QPointF &a, const QPointF &b) {
            return (a.x() - o.x()) * (b.y() - o.y()) - (a.y() - o.y()) * (b.x() - o.x());
        };
        for (const GhostPanel &gp : ghostPanels) {
            if (gp.points.size() < 3) {
                continue;
            }
            QVector<QPointF> pts = gp.points;
            std::sort(pts.begin(), pts.end(), [](const QPointF &a, const QPointF &b) {
                return a.x() < b.x() || (qFuzzyCompare(a.x() + 1.0, b.x() + 1.0) && a.y() < b.y());
            });
            QVector<QPointF> unique;
            unique.reserve(pts.size());
            for (const QPointF &pt : pts) {
                if (unique.isEmpty() || std::abs(pt.x() - unique.last().x()) > 0.01
                    || std::abs(pt.y() - unique.last().y()) > 0.01) {
                    unique.append(pt);
                }
            }
            if (unique.size() < 3) {
                continue;
            }
            QVector<QPointF> hull;
            hull.reserve(unique.size() * 2);
            for (const QPointF &pt : unique) {
                while (hull.size() >= 2
                       && cross(hull.at(hull.size() - 2), hull.last(), pt) <= 0.0) {
                    hull.removeLast();
                }
                hull.append(pt);
            }
            const int lowerSize = hull.size();
            for (int i = unique.size() - 2; i >= 0; --i) {
                const QPointF &pt = unique.at(i);
                while (hull.size() > lowerSize
                       && cross(hull.at(hull.size() - 2), hull.last(), pt) <= 0.0) {
                    hull.removeLast();
                }
                hull.append(pt);
            }
            if (hull.size() > 1) {
                hull.removeLast();
            }
            if (hull.size() < 3) {
                continue;
            }
            ProjectedFace panelFace;
            panelFace.polygon = QPolygonF(hull);
            panelFace.fill = withAlpha(gp.color, 42);
            panelFace.edge = withAlpha(gp.color.lighter(125), 52);
            panelFace.ghost = true;
            panelFace.valid = true;
            panelFace.sortDepth = -1.0e9 + (gp.depthSum / double(qMax(1, gp.count)));
            projected.push_back(panelFace);
        }
    }

    std::sort(projected.begin(), projected.end(),
              [](const ProjectedFace &a, const ProjectedFace &b) {
                  return a.sortDepth < b.sortDepth;
              });

    // Anti-aliasing on dense previews is expensive; keep the interaction smooth.
    p.save();
    p.setRenderHint(QPainter::Antialiasing, m_renderFaces.size() <= 14000);
    if (m_wireframe) {
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(QColor(210, 228, 250, 210), 1.0));
        for (const auto &pf : projected) {
            if (!pf.valid) {
                continue;
            }
            QPen pen(pf.edge, pf.ghost ? 0.8 : 1.0);
            pen.setJoinStyle(Qt::RoundJoin);
            p.setPen(pen);
            p.drawPolygon(pf.polygon);
        }
    } else {
        for (const auto &pf : projected) {
            if (!pf.valid) {
                continue;
            }
            QColor fill = pf.fill;
            if (m_rep == Representation::Vectors && !m_glyphMesh.triangles.isEmpty()
                && m_opacityPercent > 0) {
                fill = QColor(int(fill.red() * 0.40), int(fill.green() * 0.40),
                              int(fill.blue() * 0.40), fill.alpha());
            }
            p.setBrush(fill);
            QPen pen(pf.edge, pf.ghost ? 0.75 : 0.9);
            pen.setJoinStyle(Qt::RoundJoin);
            p.setPen(pen);
            p.drawPolygon(pf.polygon);
        }
    }
    p.restore();

    if (fieldOn && m_rep == Representation::Vectors)
        paintVectorGlyphs(p, origin, focal, distance);

    if (m_plotDialog && m_probeCell >= 0)
        paintProbeMarker(p, origin, focal, distance);

    // ── HUD and overlays ────────────────────────────────────────────────
    paintHud(p);
    paintViewCube(p);
    paintAxes(p);
    paintFieldLegend(p);
    paintLegend(p);
}

// ═══════════════════════════════════════════════════════════════════════════
// Painting — HUD, orientation, legend, toast
// ═══════════════════════════════════════════════════════════════════════════

void WbMeshScene::paintPostGeometry(QPainter &p, const QPointF &origin, double focal,
                                    double distance) const
{
    if (m_postPolys.isEmpty())
        return;
    struct PostFace
    {
        QPolygonF polygon;
        QColor fill;
        QColor edge;
        double depth = 0.0;
        bool ghostEdge = false;
    };
    std::vector<PostFace> projected;
    projected.reserve(size_t(m_postPolys.size()));
    const QVector3D lightDir = QVector3D(-0.38f, 0.58f, 0.72f).normalized();

    for (const OFPostPolygon &poly : m_postPolys) {
        const int n = poly.points.size();
        if (n < 3)
            continue;
        QPolygonF screen;
        screen.reserve(n);
        QVector<QVector3D> camPts;
        camPts.reserve(n);
        double depthSum = 0.0;
        bool ok = true;
        for (const QVector3D &world : poly.points) {
            const QVector3D cam = rotateToCamera(world, true);
            if (!(distance - double(cam.z()) > 0.2)) {
                ok = false;
                break;
            }
            const QPointF sp = projectCameraPoint(cam, origin, focal, distance);
            if (qIsNaN(sp.x()) || qIsNaN(sp.y())) {
                ok = false;
                break;
            }
            screen << sp;
            camPts << cam;
            depthSum += double(cam.z());
        }
        if (!ok || screen.size() < 3)
            continue;

        QVector3D normal(0, 0, 0);
        for (int i = 0; i < n; ++i) {
            const QVector3D &a = camPts[i];
            const QVector3D &b = camPts[(i + 1) % n];
            normal += QVector3D((a.y() - b.y()) * (a.z() + b.z()),
                                (a.z() - b.z()) * (a.x() + b.x()),
                                (a.x() - b.x()) * (a.y() + b.y()));
        }
        if (normal.lengthSquared() > 1e-14f)
            normal.normalize();
        else
            normal = QVector3D(0, 0, 1);
        const double diffuse = std::abs(double(QVector3D::dotProduct(normal, lightDir)));

        QColor base("#6FA8DC");
        if (poly.cell >= 0 && poly.cell < m_fieldCellColors.size())
            base = m_fieldCellColors.at(poly.cell);
        else if (poly.cell >= 0 && poly.cell < m_fieldCellValues.size())
            base = fieldColorForValue(m_fieldCellValues.at(poly.cell));

        // Cut faces are lit a little brighter so the cut surface stays close
        // to the legend colour while still reading as a 3D surface; clipped
        // boundary faces use the same lighting model as the normal mesh.
        const double shade = poly.cut ? (0.86 + 0.20 * diffuse) : (0.60 + 0.42 * diffuse);
        const QColor shaded(qBound(0, int(base.red() * shade + 4.0), 255),
                            qBound(0, int(base.green() * shade + 4.0), 255),
                            qBound(0, int(base.blue() * shade + 4.0), 255));

        PostFace pf;
        pf.polygon = screen;
        if (m_wireframe) {
            pf.fill = QColor(Qt::transparent);
            pf.edge = withAlpha(base.lighter(138), 235);
        } else {
            pf.fill = shaded;
            pf.edge = m_shapeOnly ? shaded
                                  : (poly.cut ? withAlpha(base.darker(165), 78)
                                              : withAlpha(base.darker(170), 84));
            pf.ghostEdge = !poly.cut;
        }
        pf.depth = depthSum / double(n);
        projected.push_back(pf);
    }

    std::sort(projected.begin(), projected.end(),
              [](const PostFace &a, const PostFace &b) { return a.depth < b.depth; });

    p.save();
    p.setRenderHint(QPainter::Antialiasing, projected.size() <= 14000);
    for (const PostFace &pf : projected) {
        p.setBrush(pf.fill);
        QPen pen(pf.edge, pf.ghostEdge ? 0.8 : 0.9);
        pen.setJoinStyle(Qt::RoundJoin);
        p.setPen(pen);
        p.drawPolygon(pf.polygon);
    }
    p.restore();
}

// Point Data on the boundary faces: values live at mesh vertices and are
// interpolated across each face, so the resulting image is smooth across cell
// boundaries (ParaView's Point Data look) instead of one flat colour per cell.
// Rasterisation uses a software z-buffer; cell edges are painted afterwards
// unless Shape only is active.
// One reusable rasterizer per scene: OFSurfaceRaster's constructor clears its
// colour + depth buffers (25 MB at 1195x695, ~49 MB at 1600x1000), and paint
// runs on every interaction.  Reusing the buffers via clear() gave 13–20 %
// faster Field/Contour/Vectors frames in the audit benchmark (up to ~31 % for
// Vectors/Point Data), with identical pixels.  The buffer is released when the
// scene tab is hidden or the case is reset.
OFSurfaceRaster &WbMeshScene::beginRaster(int w, int h, int supersample) const
{
    if (!m_spareRaster || m_spareRasterW != w || m_spareRasterH != h
        || m_spareRasterSS != supersample) {
        m_spareRaster = std::make_unique<OFSurfaceRaster>(w, h, supersample);
        m_spareRasterW = w;
        m_spareRasterH = h;
        m_spareRasterSS = supersample;
    } else {
        m_spareRaster->clear();
    }
    return *m_spareRaster;
}

void WbMeshScene::paintFieldPointData(QPainter &p, const QPointF &origin, double focal,
                                      double distance) const
{
    if (m_pointValues.isEmpty() || m_fieldCellValues.isEmpty())
        return;
    const int w = qMax(1, width());
    const int h = qMax(1, height());
    const double range = m_fieldMax - m_fieldMin;
    // In the Vectors representation the field is only a backdrop: dim it so
    // the arrows (coloured by the same map) stand out clearly.
    const double backdropDim = (m_rep == Representation::Vectors
                                && !m_glyphMesh.triangles.isEmpty() && m_opacityPercent > 0)
                                   ? 0.40 : 1.0;
    const int nVerts = m_pointValues.size();
    QVector<float> vr(nVerts, 0.0f), vg(nVerts, 0.0f), vb(nVerts, 0.0f);
    QVector<bool> haveColour(nVerts, false);
    for (int v = 0; v < nVerts; ++v) {
        const double value = double(m_pointValues.at(v));
        if (!std::isfinite(value))
            continue;
        const double t = range > 1e-12 ? qBound(0.0, (value - m_fieldMin) / range, 1.0) : 0.5;
        const QColor c = mapColor(t);
        vr[v] = float(c.red() * backdropDim);
        vg[v] = float(c.green() * backdropDim);
        vb[v] = float(c.blue() * backdropDim);
        haveColour[v] = true;
    }

    const int supersample = (m_renderFaces.size() <= 14000) ? 2 : 1;
    OFSurfaceRaster &raster = beginRaster(w, h, supersample);
    QVector<QPolygonF> edgePolygons;
    if (!m_shapeOnly)
        edgePolygons.reserve(m_renderFaces.size());

    for (const RenderFace &rf : m_renderFaces) {
        if (rf.patch >= 0 && m_hiddenPatches.contains(rf.patch))
            continue;
        const int n = rf.indices.size();
        if (n < 3)
            continue;
        QVector<OFRasterVertex> verts;
        verts.reserve(n);
        QPolygonF screen;
        screen.reserve(n);
        bool ok = true;
        for (int k = 0; k < n; ++k) {
            const int vi = rf.indices.at(k);
            if (vi < 0 || vi >= m_mesh.vertices.size() || vi >= nVerts || !haveColour.at(vi)) {
                ok = false;
                break;
            }
            const QVector3D cam = rotateToCamera(m_mesh.vertices.at(vi), true);
            if (!(distance - double(cam.z()) > 0.2)) {
                ok = false;
                break;
            }
            const QPointF sp = projectCameraPoint(cam, origin, focal, distance);
            if (qIsNaN(sp.x()) || qIsNaN(sp.y())) {
                ok = false;
                break;
            }
            OFRasterVertex rv;
            rv.x = float(sp.x());
            rv.y = float(sp.y());
            rv.z = float(cam.z());
            rv.r = vr.at(vi);
            rv.g = vg.at(vi);
            rv.b = vb.at(vi);
            verts.append(rv);
            screen << sp;
        }
        if (!ok || verts.size() < 3)
            continue;
        // OpenFOAM faces are convex polygons; a triangle fan is sufficient.
        for (int k = 1; k + 1 < verts.size(); ++k)
            raster.addTriangle(verts.at(0), verts.at(k), verts.at(k + 1));
        if (!m_shapeOnly)
            edgePolygons.append(screen);
    }

    if (!raster.isEmpty()) {
        p.save();
        p.setRenderHint(QPainter::SmoothPixmapTransform, true);
        p.drawImage(QPoint(0, 0), raster.image());
        p.restore();
    }
    if (!m_shapeOnly && !edgePolygons.isEmpty()) {
        p.save();
        p.setRenderHint(QPainter::Antialiasing, true);
        p.setBrush(Qt::NoBrush);
        QPen pen(QColor(8, 20, 36, 62), 0.8);
        pen.setJoinStyle(Qt::RoundJoin);
        p.setPen(pen);
        for (const QPolygonF &poly : std::as_const(edgePolygons))
            p.drawPolygon(poly);
        p.restore();
    }
}

// Point Data on Slice / Clip polygons: each polygon vertex lies on a cell
// edge, so its value is interpolated between the Point Data values of the two
// edge endpoints (or taken at the endpoint when the vertex coincides with a
// mesh vertex).  Cut and clipped boundary polygons get the same lighting as
// in Cell Data mode.
void WbMeshScene::paintPostPointData(QPainter &p, const QPointF &origin, double focal,
                                     double distance) const
{
    if (m_postPolys.isEmpty() || m_pointValues.isEmpty())
        return;
    const int w = qMax(1, width());
    const int h = qMax(1, height());
    const int supersample = (m_postPolys.size() <= 14000) ? 2 : 1;
    OFSurfaceRaster &raster = beginRaster(w, h, supersample);
    const QVector3D lightDir = QVector3D(-0.38f, 0.58f, 0.72f).normalized();
    const double range = m_fieldMax - m_fieldMin;
    QVector<QPolygonF> edgePolygons;
    if (!m_shapeOnly)
        edgePolygons.reserve(m_postPolys.size());

    for (const OFPostPolygon &poly : m_postPolys) {
        const int n = poly.points.size();
        if (n < 3)
            continue;
        QVector<QVector3D> camPts;
        camPts.reserve(n);
        QPolygonF screen;
        screen.reserve(n);
        QVector<double> scalars;
        scalars.reserve(n);
        bool ok = true;
        for (int k = 0; k < n; ++k) {
            const QVector3D cam = rotateToCamera(poly.points.at(k), true);
            if (!(distance - double(cam.z()) > 0.2)) {
                ok = false;
                break;
            }
            const QPointF sp = projectCameraPoint(cam, origin, focal, distance);
            if (qIsNaN(sp.x()) || qIsNaN(sp.y())) {
                ok = false;
                break;
            }
            double value = qQNaN();
            if (k < poly.samples.size()) {
                const OFPostSample &s = poly.samples.at(k);
                const double va = pointValueAt(s.a);
                if (s.b >= 0) {
                    const double vb = pointValueAt(s.b);
                    value = va + (vb - va) * double(s.t);
                } else {
                    value = va;
                }
            }
            if (!std::isfinite(value)) {
                if (poly.cell >= 0 && poly.cell < m_fieldCellValues.size())
                    value = m_fieldCellValues.at(poly.cell);
                else {
                    ok = false;
                    break;
                }
            }
            camPts << cam;
            screen << sp;
            scalars << value;
        }
        if (!ok || camPts.size() < 3)
            continue;

        QVector3D normal(0, 0, 0);
        for (int i = 0; i < n; ++i) {
            const QVector3D &a = camPts[i];
            const QVector3D &b = camPts[(i + 1) % n];
            normal += QVector3D((a.y() - b.y()) * (a.z() + b.z()),
                                (a.z() - b.z()) * (a.x() + b.x()),
                                (a.x() - b.x()) * (a.y() + b.y()));
        }
        if (normal.lengthSquared() > 1e-14f)
            normal.normalize();
        else
            normal = QVector3D(0, 0, 1);
        const double diffuse = std::abs(double(QVector3D::dotProduct(normal, lightDir)));
        const double shade = poly.cut ? (0.86 + 0.20 * diffuse) : (0.60 + 0.42 * diffuse);

        QVector<OFRasterVertex> verts;
        verts.reserve(n);
        for (int k = 0; k < n; ++k) {
            const double t = range > 1e-12 ? qBound(0.0, (scalars.at(k) - m_fieldMin) / range, 1.0) : 0.5;
            const QColor base = mapColor(t);
            OFRasterVertex rv;
            rv.x = float(screen.at(k).x());
            rv.y = float(screen.at(k).y());
            rv.z = float(camPts.at(k).z());
            rv.r = float(qBound(0, int(base.red() * shade + 4.0), 255));
            rv.g = float(qBound(0, int(base.green() * shade + 4.0), 255));
            rv.b = float(qBound(0, int(base.blue() * shade + 4.0), 255));
            verts.append(rv);
        }
        for (int k = 1; k + 1 < verts.size(); ++k)
            raster.addTriangle(verts.at(0), verts.at(k), verts.at(k + 1));
        if (!m_shapeOnly)
            edgePolygons.append(screen);
    }

    if (!raster.isEmpty()) {
        p.save();
        p.setRenderHint(QPainter::SmoothPixmapTransform, true);
        p.drawImage(QPoint(0, 0), raster.image());
        p.restore();
    }
    if (!m_shapeOnly && !edgePolygons.isEmpty()) {
        p.save();
        p.setRenderHint(QPainter::Antialiasing, true);
        p.setBrush(Qt::NoBrush);
        QPen pen(QColor(8, 20, 36, 60), 0.8);
        pen.setJoinStyle(Qt::RoundJoin);
        p.setPen(pen);
        for (const QPolygonF &poly : std::as_const(edgePolygons))
            p.drawPolygon(poly);
        p.restore();
    }
}

// Contour representation (ParaView-style): iso-surfaces built by marching
// tetrahedra over the cells, shaded and rasterised with the software z-buffer.
// In a thin 2D mesh the iso-surfaces are thin sheets through the cell layer and
// read as iso-lines in the usual front/iso views.  Each level is coloured by
// its own iso value on the active colour map; OPACITY blends the result.
void WbMeshScene::paintContour(QPainter &p, const QPointF &origin, double focal,
                               double distance) const
{
    if (m_isoSurfaces.isEmpty())
        return;
    int total = 0;
    for (const OFIsoSurface &surface : std::as_const(m_isoSurfaces))
        total += surface.triangles.size();
    if (total == 0)
        return;
    const int alpha = qBound(0, int(std::lround(m_opacityPercent / 100.0 * 255.0)), 255);
    if (alpha <= 0)
        return;
    const int w = qMax(1, width());
    const int h = qMax(1, height());
    const int supersample = total <= 16000 ? 2 : 1;
    OFSurfaceRaster &raster = beginRaster(w, h, supersample);
    const QVector3D lightDir = QVector3D(-0.38f, 0.58f, 0.72f).normalized();
    const double range = m_fieldMax - m_fieldMin;
    const float alphaF = float(alpha) / 255.0f;

    auto shadeColor = [](const QColor &base, double shade) {
        return QVector3D(float(qBound(0, int(base.red() * shade + 6.0), 255)),
                         float(qBound(0, int(base.green() * shade + 6.0), 255)),
                         float(qBound(0, int(base.blue() * shade + 6.0), 255)));
    };

    for (const OFIsoSurface &surface : std::as_const(m_isoSurfaces)) {
        const double t = range > 1e-12 ? qBound(0.0, (surface.value - m_fieldMin) / range, 1.0) : 0.5;
        const QColor base = mapColor(t);
        for (const OFIsoTriangle &tri : std::as_const(surface.triangles)) {
            const QVector3D world[3] = { tri.a, tri.b, tri.c };
            QVector3D cam[3];
            QPointF screen[3];
            bool ok = true;
            for (int k = 0; k < 3; ++k) {
                cam[k] = rotateToCamera(world[k], true);
                if (!(distance - double(cam[k].z()) > 0.2)) {
                    ok = false;
                    break;
                }
                screen[k] = projectCameraPoint(cam[k], origin, focal, distance);
                if (qIsNaN(screen[k].x()) || qIsNaN(screen[k].y())) {
                    ok = false;
                    break;
                }
            }
            if (!ok)
                continue;
            QVector3D normal = QVector3D::crossProduct(cam[1] - cam[0], cam[2] - cam[0]);
            double diffuse = 0.70;
            if (normal.lengthSquared() > 1e-16f) {
                normal.normalize();
                diffuse = std::abs(double(QVector3D::dotProduct(normal, lightDir)));
            }
            const QVector3D rgb = shadeColor(base, 0.70 + 0.34 * diffuse);
            OFRasterVertex v[3];
            for (int k = 0; k < 3; ++k) {
                v[k].x = float(screen[k].x());
                v[k].y = float(screen[k].y());
                v[k].z = float(cam[k].z());
                v[k].r = rgb.x();
                v[k].g = rgb.y();
                v[k].b = rgb.z();
            }
            raster.addTriangle(v[0], v[1], v[2], alphaF);
        }
    }
    if (!raster.isEmpty()) {
        p.save();
        p.setRenderHint(QPainter::SmoothPixmapTransform, true);
        p.drawImage(QPoint(0, 0), raster.image());
        p.restore();
    }
}

// Vector cloud: arrow glyphs sampled over the cells, laid over the coloured
// field, oriented by the full cell vector and coloured by the active scalar
// component (magnitude by default).  Same z-buffer rasteriser as Point Data.
void WbMeshScene::paintVectorGlyphs(QPainter &p, const QPointF &origin, double focal,
                                    double distance) const
{
    if (m_glyphMesh.triangles.isEmpty() || m_fieldCellValues.isEmpty())
        return;
    const int alpha = qBound(0, int(std::lround(m_opacityPercent / 100.0 * 255.0)), 255);
    if (alpha <= 0)
        return;
    const int w = qMax(1, width());
    const int h = qMax(1, height());
    const int total = int(m_glyphMesh.triangles.size());
    const int supersample = total <= 24000 ? 2 : 1;
    OFSurfaceRaster &raster = beginRaster(w, h, supersample);
    const QVector3D lightDir = QVector3D(-0.38f, 0.58f, 0.72f).normalized();
    const double range = m_fieldMax - m_fieldMin;
    const float alphaF = float(alpha) / 255.0f;

    for (const OFGlyphTriangle &tri : std::as_const(m_glyphMesh.triangles)) {
        if (tri.arrow < 0 || tri.arrow >= m_glyphMesh.arrows.size())
            continue;
        const OFGlyphArrow &arrow = m_glyphMesh.arrows.at(tri.arrow);
        if (arrow.cell < 0 || arrow.cell >= m_fieldCellValues.size())
            continue;
        const double t = range > 1e-12
                             ? qBound(0.0, (m_fieldCellValues.at(arrow.cell) - m_fieldMin) / range, 1.0)
                             : 0.5;
        // Lift the dark end of the colour map a little: glyphs must read
        // against the dimmed field backdrop even for small velocities.
        const QColor raw = mapColor(t);
        const QColor base(qMin(255, int(raw.red() * 0.92 + 30.0)),
                          qMin(255, int(raw.green() * 0.92 + 30.0)),
                          qMin(255, int(raw.blue() * 0.92 + 30.0)));
        const QVector3D world[3] = { tri.a, tri.b, tri.c };
        QVector3D cam[3];
        QPointF screen[3];
        bool ok = true;
        for (int k = 0; k < 3; ++k) {
            cam[k] = rotateToCamera(world[k], true);
            if (!(distance - double(cam[k].z()) > 0.2)) {
                ok = false;
                break;
            }
            screen[k] = projectCameraPoint(cam[k], origin, focal, distance);
            if (qIsNaN(screen[k].x()) || qIsNaN(screen[k].y())) {
                ok = false;
                break;
            }
        }
        if (!ok)
            continue;
        QVector3D normal = QVector3D::crossProduct(cam[1] - cam[0], cam[2] - cam[0]);
        double diffuse = 0.75;
        if (normal.lengthSquared() > 1e-16f) {
            normal.normalize();
            diffuse = std::abs(double(QVector3D::dotProduct(normal, lightDir)));
        }
        const double shade = 0.80 + 0.32 * diffuse;
        OFRasterVertex v[3];
        for (int k = 0; k < 3; ++k) {
            v[k].x = float(screen[k].x());
            v[k].y = float(screen[k].y());
            v[k].z = float(cam[k].z());
            v[k].r = float(qBound(0, int(base.red() * shade + 8.0), 255));
            v[k].g = float(qBound(0, int(base.green() * shade + 8.0), 255));
            v[k].b = float(qBound(0, int(base.blue() * shade + 8.0), 255));
        }
        raster.addTriangle(v[0], v[1], v[2], alphaF);
    }
    if (!raster.isEmpty()) {
        p.save();
        p.setRenderHint(QPainter::SmoothPixmapTransform, true);
        p.drawImage(QPoint(0, 0), raster.image());
        p.restore();
    }
}

void WbMeshScene::paintProbeMarker(QPainter &p, const QPointF &origin, double focal,
                                   double distance) const
{
    if (m_exporting)
        return; // transient probe marker is not part of an exported frame
    if (m_probeCell < 0 || m_mesh.owner.isEmpty() || !m_plotDialog)
        return;
    QPointF centroid;
    int projected = 0;
    for (const RenderFace &rf : m_renderFaces) {
        if (rf.face < 0 || rf.face >= m_mesh.owner.size() || m_mesh.owner.at(rf.face) != m_probeCell)
            continue;
        if (rf.patch >= 0 && m_hiddenPatches.contains(rf.patch))
            continue;
        for (const int vi : rf.indices) {
            if (vi < 0 || vi >= m_mesh.vertices.size())
                continue;
            const QVector3D cam = rotateToCamera(m_mesh.vertices.at(vi), true);
            if (!(distance - double(cam.z()) > 0.2))
                continue;
            const QPointF sp = projectCameraPoint(cam, origin, focal, distance);
            if (!qIsNaN(sp.x()) && !qIsNaN(sp.y())) {
                centroid += sp;
                ++projected;
            }
        }
    }
    if (projected <= 0)
        return;
    centroid /= double(projected);

    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(QColor(255, 208, 138, 70), 5.0));
    p.drawEllipse(centroid, 8.0, 8.0);
    p.setPen(QPen(QColor("#FFD08A"), 2.0));
    p.drawEllipse(centroid, 8.0, 8.0);
    p.setPen(QPen(QColor("#FFE6B7"), 1.4));
    p.drawLine(centroid - QPointF(13.0, 0.0), centroid - QPointF(5.0, 0.0));
    p.drawLine(centroid + QPointF(5.0, 0.0), centroid + QPointF(13.0, 0.0));
    p.drawLine(centroid - QPointF(0.0, 13.0), centroid - QPointF(0.0, 5.0));
    p.drawLine(centroid + QPointF(0.0, 5.0), centroid + QPointF(0.0, 13.0));

    const QString label = QStringLiteral("probe · cell %1").arg(m_probeCell);
    const QFont font = uiFont(9, QFont::DemiBold);
    p.setFont(font);
    const QFontMetricsF fm(font);
    const double tw = fm.horizontalAdvance(label) + 16.0;
    const QRectF chip(centroid.x() + 14.0, centroid.y() - 28.0, tw, 19.0);
    p.setPen(QPen(QColor(255, 208, 138, 130), 1.0));
    p.setBrush(QColor(7, 17, 31, 226));
    p.drawRoundedRect(chip, 5.0, 5.0);
    p.setPen(QColor("#FFE6B7"));
    p.drawText(chip, Qt::AlignCenter, label);
    p.restore();
}

void WbMeshScene::paintHud(QPainter &p) const
{
    const double w = width();

    p.save();
    QLinearGradient topFade(0, 0, 0, 126);
    topFade.setColorAt(0.0, rgba(4, 11, 21, 168));
    topFade.setColorAt(0.62, rgba(4, 11, 21, 72));
    topFade.setColorAt(1.0, rgba(4, 11, 21, 0));
    p.fillRect(QRectF(0, 0, w, 126), topFade);
    p.restore();

    const double left = 26.0;
    const bool hasTools = (m_state == State::Mesh) && !m_toolbarRect.isEmpty();
    const double maxTitleW = hasTools ? std::max(140.0, m_toolbarRect.left() - 24.0 - left)
                                      : std::max(140.0, w - 2.0 * left);

    // Eyebrow dot + label.
    QColor dotColor = (m_state == State::Mesh) ? QColor("#4ADE80") : kAmber;
    p.setPen(Qt::NoPen);
    p.setBrush(dotColor);
    p.drawEllipse(QPointF(left + 3.0, 27.0), 3.0, 3.0);
    p.setFont(uiFont(10, QFont::DemiBold, 1.5));
    p.setPen(QColor("#70B8FF"));
    p.drawText(QRectF(left + 15.0, 18.0, 260.0, 18.0), Qt::AlignLeft | Qt::AlignVCenter,
               QStringLiteral("MESH SCENE"));

    // Case name.
    p.setFont(uiFont(18, QFont::DemiBold));
    p.setPen(kInk);
    const QFontMetricsF nameFm(p.font());
    const QString nameText = nameFm.elidedText(
        m_caseName.isEmpty() ? QStringLiteral("Untitled case") : m_caseName,
        Qt::ElideRight, maxTitleW);
    p.drawText(QRectF(left, 38.0, maxTitleW, 26.0), Qt::AlignLeft | Qt::AlignVCenter, nameText);

    // Stats.
    p.setFont(uiFont(11, QFont::Normal));
    p.setPen(QColor("#91ABC9"));
    QString stats;
    if (m_state == State::Mesh) {
        QStringList parts;
        if (m_mesh.cellCount > 0) {
            parts << QStringLiteral("%1 cells").arg(compactNumber(m_mesh.cellCount));
        }
        if (m_mesh.parallel && m_mesh.processorCount > 1)
            parts << QStringLiteral("parallel ×%1").arg(m_mesh.processorCount);
        parts << QStringLiteral("%1 faces").arg(compactNumber(int(m_mesh.faces.size())));
        int shown = 0;
        for (int i = 0; i < m_legend.size(); ++i) {
            if (!m_hiddenPatches.contains(i))
                ++shown;
        }
        if (shown < m_legend.size())
            parts << QStringLiteral("%1 of %2 patches").arg(shown).arg(m_legend.size());
        else
            parts << QStringLiteral("%1 patches").arg(m_legend.size());
        stats = parts.join(QStringLiteral("  ·  "));
        if (m_truncated) {
            stats += QStringLiteral("  ·  preview capped at %1 faces")
                         .arg(compactNumber(kMaxPreviewFaces));
        }
    } else {
        stats = QStringLiteral("No mesh loaded  ·  constant/polyMesh");
    }
    const QFontMetricsF statsFm(p.font());
    const QString statsText = statsFm.elidedText(stats, Qt::ElideRight, w - 2.0 * left);
    p.drawText(QRectF(left, 64.0, w - 2.0 * left, 18.0), Qt::AlignLeft | Qt::AlignVCenter,
               statsText);

    // Domain size from the mesh bounding box.  This is deliberately the
    // overall domain extent (not a cell size) and is shown only in Mesh state.
    if (m_state == State::Mesh && m_showDimensions) {
        const double dx = double(m_mesh.bounds[1] - m_mesh.bounds[0]);
        const double dy = double(m_mesh.bounds[3] - m_mesh.bounds[2]);
        const double dz = double(m_mesh.bounds[5] - m_mesh.bounds[4]);
        if (dx > 0.0 && dy > 0.0 && dz > 0.0) {
            auto fmt = [](double v) {
                if (std::abs(v) < 1e-12)
                    return QStringLiteral("0");
                return QLocale::c().toString(v, 'g', 5);
            };
            const QString dims = QStringLiteral("Domain size  %1 × %2 × %3  ·  Volume %4")
                                     .arg(fmt(dx), fmt(dy), fmt(dz), fmt(dx * dy * dz));
            p.save();
            p.setFont(uiFont(10, QFont::Normal));
            p.setPen(QColor("#7FA3CB"));
            const QFontMetricsF dfm(p.font());
            const QString dimsText = dfm.elidedText(dims, Qt::ElideRight, w - 2.0 * left);
            p.drawText(QRectF(left, 84.0, w - 2.0 * left, 18.0), Qt::AlignLeft | Qt::AlignVCenter,
                       dimsText);
            p.restore();
        }
    }
}

void WbMeshScene::paintAxes(QPainter &p) const
{
    if (m_state == State::Welcome) {
        return;
    }
    const double h = height();
    const QPointF origin(54.0, h - 58.0);

    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setPen(QPen(rgba(140, 185, 235, 34), 1.0));
    p.setBrush(rgba(7, 18, 32, 188));
    p.drawEllipse(origin, 38.0, 38.0);

    const QVector3D axisVec[3] = {QVector3D(1, 0, 0), QVector3D(0, 1, 0), QVector3D(0, 0, 1)};
    const QColor axisColor[3] = {QColor("#FF6B6B"), QColor("#4ADE80"), QColor("#60A5FA")};
    const char *axisLabel[3] = {"X", "Y", "Z"};

    p.setFont(uiFont(9, QFont::Bold));
    for (int i = 0; i < 3; ++i) {
        const QVector3D cam = rotateToCamera(axisVec[i], false);
        QPointF dir(double(cam.x()), -double(cam.y()));
        const double len = std::hypot(dir.x(), dir.y());
        if (len > 1e-4) {
            dir /= len;
        } else {
            dir = QPointF(0.7, 0.7);
        }
        const QPointF tip = origin + dir * 22.0;
        p.setPen(QPen(axisColor[i], 2.0, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(origin, tip);
        p.setBrush(axisColor[i]);
        p.setPen(Qt::NoPen);
        p.drawEllipse(tip, 2.1, 2.1);

        p.setPen(axisColor[i].lighter(122));
        const QPointF label = origin + dir * 31.0;
        p.drawText(QRectF(label.x() - 10.0, label.y() - 9.0, 20.0, 18.0),
                   Qt::AlignCenter, QString::fromLatin1(axisLabel[i]));
    }
    p.setPen(Qt::NoPen);
    p.setBrush(QColor("#DCEBFC"));
    p.drawEllipse(origin, 2.0, 2.0);
    p.restore();
}

void WbMeshScene::paintViewCube(QPainter &p) const
{
    if (m_state == State::Welcome) {
        return;
    }
    const QPointF center(width() - 62.0, 108.0);
    const double radius = 40.0;
    const double size = 43.0;

    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setPen(QPen(rgba(140, 185, 235, 36), 1.0));
    p.setBrush(rgba(7, 18, 32, 190));
    p.drawEllipse(center, radius, radius);

    static const QVector3D corners[8] = {
        QVector3D(-0.5f, -0.5f, -0.5f), QVector3D(0.5f, -0.5f, -0.5f),
        QVector3D(0.5f, 0.5f, -0.5f),   QVector3D(-0.5f, 0.5f, -0.5f),
        QVector3D(-0.5f, -0.5f, 0.5f),  QVector3D(0.5f, -0.5f, 0.5f),
        QVector3D(0.5f, 0.5f, 0.5f),    QVector3D(-0.5f, 0.5f, 0.5f),
    };
    struct CubeFace
    {
        int idx[4];
        QVector3D normal;
        QColor base;
        const char *posLabel;
        const char *negLabel;
    };
    static const CubeFace faces[6] = {
        {{0, 3, 7, 4}, QVector3D(-1, 0, 0), QColor("#B84E5E"), "+X", "-X"},
        {{1, 5, 6, 2}, QVector3D(1, 0, 0),  QColor("#E56A6A"), "+X", "-X"},
        {{0, 4, 5, 1}, QVector3D(0, -1, 0), QColor("#2E9E70"), "+Y", "-Y"},
        {{3, 2, 6, 7}, QVector3D(0, 1, 0),  QColor("#45C58B"), "+Y", "-Y"},
        {{0, 1, 2, 3}, QVector3D(0, 0, -1), QColor("#3569C9"), "+Z", "-Z"},
        {{4, 7, 6, 5}, QVector3D(0, 0, 1),  QColor("#4C8DFF"), "+Z", "-Z"},
    };

    struct Vis
    {
        QPointF poly[4];
        QColor color;
        double depth = 0.0;
        const char *posLabel = "";
        const char *negLabel = "";
        bool positive = true;
    };
    std::vector<Vis> visible;
    for (const auto &f : faces) {
        const QVector3D cn = rotateToCamera(f.normal, false);
        if (cn.z() <= 0.02f) {
            continue;
        }
        Vis v;
        double depth = 0.0;
        for (int i = 0; i < 4; ++i) {
            const QVector3D c = rotateToCamera(corners[f.idx[i]], false);
            v.poly[i] = QPointF(center.x() + double(c.x()) * size,
                                center.y() - double(c.y()) * size);
            depth += double(c.z());
        }
        v.depth = depth / 4.0;
        v.color = f.base;
        v.posLabel = f.posLabel;
        v.negLabel = f.negLabel;
        // determine sign by matching normal component
        const float axisVal = f.normal.x() + f.normal.y() + f.normal.z();
        v.positive = axisVal > 0.0f;
        visible.push_back(v);
    }
    std::sort(visible.begin(), visible.end(),
              [](const Vis &a, const Vis &b) { return a.depth < b.depth; });

    p.setFont(uiFont(8, QFont::Bold));
    for (const auto &v : visible) {
        QColor fill = v.color;
        fill.setAlpha(205);
        p.setBrush(fill);
        p.setPen(QPen(rgba(225, 240, 255, 185), 1.0));
        p.drawPolygon(QPolygonF(QVector<QPointF>{v.poly[0], v.poly[1], v.poly[2], v.poly[3]}));
        const QPointF mid((v.poly[0].x() + v.poly[1].x() + v.poly[2].x() + v.poly[3].x()) * 0.25,
                          (v.poly[0].y() + v.poly[1].y() + v.poly[2].y() + v.poly[3].y()) * 0.25);
        p.setPen(rgba(255, 255, 255, v.positive ? 238 : 150));
        p.drawText(QRectF(mid.x() - 12.0, mid.y() - 8.0, 24.0, 16.0), Qt::AlignCenter,
                   QString::fromLatin1(v.positive ? v.posLabel : v.negLabel));
    }
    p.restore();
}

void WbMeshScene::paintFieldLegend(QPainter &p) const
{
    if (m_state != State::Mesh || !m_fieldActive || m_fieldCellColors.isEmpty())
        return;
    const double x = 26.0;
    // The legend sits just below the data bar; its height is tracked by
    // layoutFieldBar() so extra rows (time, display, plane) never overlap it.
    const double top = m_legendTop;
    const double cardW = 200.0;
    double barH = qBound(70.0, height() * 0.25, 190.0);
    barH = qMin(barH, height() - 96.0 - top - 64.0);
    barH = qMax(58.0, barH);
    const double cardH = barH + 64.0;
    m_fieldLegendRect = QRectF(x, top, cardW, cardH);
    drawGlassRect(p, m_fieldLegendRect, 10.0,
                  rgba(7, 17, 31, 222), rgba(140, 185, 235, 42));

    QString title = m_fieldData.name;
    if (m_fieldData.isVector) {
        const QString comp = m_componentCombo ? m_componentCombo->currentText() : QString();
        if (!comp.isEmpty())
            title += QStringLiteral("  ·  ") + comp;
    }
    p.save();
    p.setFont(uiFont(11, QFont::DemiBold));
    p.setPen(m_legendLabelColor);
    const QFontMetricsF titleFm(p.font());
    p.drawText(QRectF(x + 12.0, top + 9.0, cardW - 24.0, 18.0),
               Qt::AlignLeft | Qt::AlignVCenter,
               titleFm.elidedText(title, Qt::ElideRight, cardW - 24.0));

    p.setFont(uiFont(9));
    QColor subColor = m_legendLabelColor;
    subColor.setAlpha(168);
    p.setPen(subColor);
    const QString dataModeText = m_pointData ? QStringLiteral("Point") : QStringLiteral("Cell");
    const QString presetName = m_colorPreset.isEmpty() ? OFColorMaps::defaultPresetName() : m_colorPreset;
    const QString invertedSuffix = m_colorInverted ? QStringLiteral(" (inverted)") : QString();
    QString sub;
    if (m_rep == Representation::Contour)
        sub = QStringLiteral("t = %1  ·  Contour ×%2  ·  %3%4")
                  .arg(m_fieldData.time).arg(m_isoLevels).arg(presetName, invertedSuffix);
    else if (m_rep == Representation::Vectors)
        sub = QStringLiteral("t = %1  ·  Vectors  ·  %2%3")
                  .arg(m_fieldData.time, presetName, invertedSuffix);
    else
        sub = QStringLiteral("t = %1  ·  %2 Data  ·  %3%4")
                  .arg(m_fieldData.time, dataModeText, presetName, invertedSuffix);
    if (m_postMode != PostMode::None) {
        const int axis = qBound(0, m_postAxis, 2);
        const double lo = double(m_mesh.bounds[2 * axis]);
        const double hi = double(m_mesh.bounds[2 * axis + 1]);
        const double position = lo + (hi - lo) * (qBound(0, m_postPercent, 1000) / 1000.0);
        sub = QStringLiteral("t = %1  ·  %2 %3 = %4  ·  %5%6")
                  .arg(m_fieldData.time)
                  .arg(m_postMode == PostMode::Slice ? QStringLiteral("SLICE") : QStringLiteral("CLIP"))
                  .arg(planeAxisName(axis))
                  .arg(QLocale::c().toString(position, 'g', 4))
                  .arg(dataModeText)
                  .arg(m_postMode == PostMode::Clip && m_postInvert ? QStringLiteral(" · inverted") : QString());
    }
    const QFontMetricsF subFm(p.font());
    p.drawText(QRectF(x + 12.0, top + 28.0, cardW - 24.0, 14.0),
               Qt::AlignLeft | Qt::AlignVCenter,
               subFm.elidedText(sub, Qt::ElideRight, cardW - 24.0));
    p.restore();

    const QRectF bar(x + 14.0, top + 52.0, 14.0, barH);
    QLinearGradient grad(0, bar.top(), 0, bar.bottom());
    for (int i = 0; i <= 8; ++i) {
        const double t = double(i) / 8.0;
        grad.setColorAt(t, mapColor(1.0 - t)); // max at the top
    }
    p.save();
    QColor borderColor = m_legendLabelColor;
    borderColor.setAlpha(96);
    p.setPen(QPen(borderColor, 1.0));
    p.setBrush(grad);
    p.drawRoundedRect(bar, 3.0, 3.0);

    p.setFont(uiFont(9));
    const double labelX = bar.right() + 10.0;
    const double labelW = x + cardW - 10.0 - labelX;
    auto drawTick = [&](double value, double y) {
        p.setPen(QPen(borderColor, 1.0));
        p.drawLine(QPointF(bar.right() + 2.0, y), QPointF(bar.right() + 6.0, y));
        p.setPen(m_legendLabelColor);
        p.drawText(QRectF(labelX, y - 8.0, labelW, 16.0),
                   Qt::AlignLeft | Qt::AlignVCenter, fieldNumber(value));
    };
    const bool constant = (m_fieldMax - m_fieldMin) < 1e-12;
    if (constant) {
        drawTick(m_fieldMin, bar.center().y());
    } else {
        for (int i = 0; i < 5; ++i) {
            const double f = double(i) / 4.0;
            drawTick(m_fieldMax - (m_fieldMax - m_fieldMin) * f, bar.top() + barH * f);
        }
    }
    p.restore();
}

void WbMeshScene::paintLegend(QPainter &p) const
{
    if (m_state != State::Mesh || m_legend.isEmpty()) {
        return;
    }
    // The field colour bar replaces the patch legend while a field is shown.
    if (m_fieldActive) {
        return;
    }
    // The interactive boundary list replaces the compact legend while it is
    // open.  When it is closed, the legend still reflects visible patches.
    if (m_showBoundaryPanel) {
        return;
    }
    QVector<int> visibleIndices;
    for (int i = 0; i < m_legend.size(); ++i) {
        if (!m_hiddenPatches.contains(i))
            visibleIndices.append(i);
    }
    if (visibleIndices.isEmpty()) {
        return;
    }
    const double w = width();
    const double h = height();
    const int visibleCount = std::min(5, int(visibleIndices.size()));
    const int extra = visibleIndices.size() - visibleCount;

    const QFont nameFont = uiFont(11, QFont::Normal);
    const QFont typeFont = uiFont(9, QFont::Normal);
    const QFontMetricsF nfm(nameFont);
    const QFontMetricsF tfm(typeFont);

    double maxNameW = 0.0;
    double maxTypeW = 0.0;
    for (int i = 0; i < visibleCount; ++i) {
        const LegendEntry &entry = m_legend.at(visibleIndices.at(i));
        maxNameW = std::max(maxNameW, nfm.horizontalAdvance(entry.name));
        maxTypeW = std::max(maxTypeW, tfm.horizontalAdvance(entry.type));
    }
    maxNameW = std::min(maxNameW, 138.0);
    maxTypeW = std::min(maxTypeW, 86.0);

    const double panelW = std::max(174.0, 14.0 + 8.0 + 8.0 + maxNameW + 14.0 + maxTypeW + 14.0);
    const double rowH = 20.0;
    const double panelH = 12.0 + visibleCount * rowH + (extra > 0 ? 18.0 : 0.0) + 8.0;
    QRectF panel(w - 24.0 - panelW, h - 24.0 - panelH, panelW, panelH);

    drawGlassRect(p, panel, 10.0, rgba(7, 17, 31, 210), rgba(140, 185, 235, 38));

    p.save();
    p.setFont(nameFont);
    for (int i = 0; i < visibleCount; ++i) {
        const LegendEntry &e = m_legend.at(visibleIndices.at(i));
        const double cy = panel.top() + 12.0 + i * rowH + rowH * 0.5;
        p.setPen(Qt::NoPen);
        p.setBrush(e.color);
        p.drawEllipse(QPointF(panel.left() + 18.0, cy), 4.0, 4.0);
        p.setFont(nameFont);
        p.setPen(m_legendLabelColor);
        const QString name = nfm.elidedText(e.name, Qt::ElideRight, maxNameW);
        p.drawText(QRectF(panel.left() + 30.0, cy - 9.0, maxNameW + 2.0, 18.0),
                   Qt::AlignLeft | Qt::AlignVCenter, name);
        p.setFont(typeFont);
        QColor typeColor = m_legendLabelColor;
        typeColor.setAlpha(150);
        p.setPen(typeColor);
        const QString type = tfm.elidedText(e.type, Qt::ElideRight, maxTypeW);
        p.drawText(QRectF(panel.right() - 14.0 - maxTypeW, cy - 8.0, maxTypeW, 16.0),
                   Qt::AlignRight | Qt::AlignVCenter, type);
    }
    if (extra > 0) {
        p.setFont(uiFont(9, QFont::Normal));
        QColor extraColor = m_legendLabelColor;
        extraColor.setAlpha(150);
        p.setPen(extraColor);
        p.drawText(QRectF(panel.left() + 14.0, panel.bottom() - 24.0, panelW - 28.0, 16.0),
                   Qt::AlignLeft | Qt::AlignVCenter,
                   QStringLiteral("+%1 more visible patches").arg(extra));
    }
    p.restore();
}

void WbMeshScene::paintToast(QPainter &p) const
{
    if (m_exporting)
        return; // transient toast is not part of an exported frame
    if (m_toastText.isEmpty()) {
        return;
    }
    const QFont font = uiFont(11, QFont::DemiBold);
    const QFontMetricsF fm(font);
    const double tw = fm.horizontalAdvance(m_toastText);
    const double pillW = std::min(double(width()) - 48.0, tw + 48.0);
    const QRectF pill(width() * 0.5 - pillW * 0.5, height() - 52.0, pillW, 32.0);

    const QColor border = m_toastError ? QColor(255, 116, 116, 130) : QColor(74, 222, 128, 120);
    drawGlassRect(p, pill, 16.0, rgba(7, 19, 34, 238), border);
    p.setPen(Qt::NoPen);
    p.setBrush(m_toastError ? QColor("#FF7474") : QColor("#4ADE80"));
    p.drawEllipse(QPointF(pill.left() + 16.0, pill.center().y()), 3.2, 3.2);

    p.save();
    p.setFont(font);
    p.setPen(QColor("#E9F3FE"));
    const QFontMetricsF pf(p.font());
    const QString txt = pf.elidedText(m_toastText, Qt::ElideMiddle, pillW - 42.0);
    p.drawText(pill.adjusted(28.0, 0, -10.0, 0), Qt::AlignLeft | Qt::AlignVCenter, txt);
    p.restore();
}
