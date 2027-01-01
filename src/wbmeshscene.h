#ifndef WBMESHSCENE_H
#define WBMESHSCENE_H

#include <QColor>
#include <QHash>
#include <QPointF>
#include <QRectF>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QVector>
#include <QWidget>
#include <memory>

#include "ofmeshreader.h"
#include "offieldreader.h"
#include "ofpostgeom.h"
#include "offielddisplay.h"

class QComboBox;
class QCheckBox;
class QFrame;
class QLabel;
class QPushButton;
class QScrollArea;
class QSlider;
class QSpinBox;
class QTimer;
class QVBoxLayout;
class OFPlotDialog;
struct OFColorMap;
class OFSurfaceRaster;

// Central scene of the OpenFOAM Workbench.
//
// Three states share one dark engineering viewport:
//   Welcome — no case is open; branded start surface with primary actions.
//   NoMesh  — a case is open but constant/polyMesh is missing or unreadable.
//   Mesh    — an interactive perspective preview of the boundary patches.
//
// The widget is intentionally self-contained (own painting, palette and
// buttons) so it can be embedded in any QMainWindow/QSplitter without relying
// on a global stylesheet.  It only depends on Qt Widgets and OFMeshReader.
class WbMeshScene : public QWidget
{
    Q_OBJECT

public:
    enum class State { Welcome, NoMesh, Mesh };

    explicit WbMeshScene(QWidget *parent = nullptr);
    ~WbMeshScene() override;

    // ── Case / mesh lifecycle ──────────────────────────────────────────
    void showWelcome();                       // no case open
    void setCase(const QString &casePath);    // load <case>/constant/polyMesh
    void reloadMesh();                        // re-read the current case
    void clearCase();                         // return to Welcome
    // Re-read the field catalogue and the selected field's values for the same
    // case without rebuilding the mesh or resetting the camera, locks,
    // representation, Slice/Clip state or hidden patches.  Used after solver /
    // post-processing runs that cannot have changed the mesh.
    void refreshCaseData();

    // ── View controls ──────────────────────────────────────────────────
    void fitView();
    void setWireframe(bool on);
    bool isWireframe() const { return m_wireframe; }
    // "Shape only" hides the per-face mesh lines (and floor grid) so only the
    // overall geometry/patch surfaces remain visible.
    void setShapeOnly(bool on);
    bool isShapeOnly() const { return m_shapeOnly; }
    // Boundary visibility list (ParaView-style): show/hide individual patches.
    void setBoundaryPanelVisible(bool visible);
    bool isBoundaryPanelVisible() const { return m_showBoundaryPanel; }
    void setDimensionsVisible(bool visible);
    bool isDimensionsVisible() const { return m_showDimensions; }
    // Field colouring (ParaView-style scalar/vector display).
    bool isFieldActive() const { return m_fieldActive; }
    QString currentFieldName() const;
    bool isPlaying() const { return m_playing; }
    // Time / view locks, projection and display representation (v3.8).
    bool isTimeLocked() const { return m_lockTime; }
    void setTimeLocked(bool locked);
    bool isViewLocked() const { return m_lockView; }
    void setViewLocked(bool locked);
    bool isPerspective() const { return m_perspective; }
    void setPerspective(bool perspective);
    void saveSnapshot();
    bool saveSnapshotTo(const QString &filePath);

    QString statusText() const;
    QString casePath() const { return m_casePath; }
    bool hasMesh() const { return m_state == State::Mesh; }
    int meshCellCount() const { return m_mesh.cellCount; }
    int meshFaceCount() const { return int(m_mesh.faces.size()); }
    int meshPatchCount() const { return int(m_legend.size()); }
    int processorCount() const { return m_mesh.parallel ? m_mesh.processorCount : 0; }
    State state() const { return m_state; }

    QSize sizeHint() const override { return QSize(1000, 640); }
    QSize minimumSizeHint() const override { return QSize(520, 360); }

signals:
    void newCaseRequested();
    void openCaseRequested();
    void sampleCaseRequested();
    void openFileRequested(const QString &relativePath);
    void runBlockMeshRequested();
    void meshLoaded(const QString &casePath, int cells, int faces, int patches);
    void meshLoadFailed(const QString &casePath, const QString &reason);
    void snapshotSaved(const QString &filePath);

protected:
    void paintEvent(QPaintEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void mouseDoubleClickEvent(QMouseEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;
    void leaveEvent(QEvent *event) override;
    void hideEvent(QHideEvent *event) override;

private:
    struct LegendEntry
    {
        QString name;
        QString type;
        QColor color;
        int count = 0;
    };

    struct RenderFace
    {
        QVector<int> indices;
        QColor color;
        int patch = -1;
        bool ghost = false; // empty / frontAndBack: drawn as a translucent ghost
        int face = -1;      // global face index in polyMesh (owner lookup)
    };

    struct WelcomeMetrics
    {
        bool artVisible = false;
        bool compact = false;
        int titlePixelSize = 42;
        int textWidth = 600;
        QRectF eyebrow;
        QRectF accentLine;
        QRectF title;
        QRectF description;
        QRectF featureRow;
        QRectF footer;
        QRectF artRect;
        QVector<QRectF> buttonRects;
    };

    struct NoMeshMetrics
    {
        QRectF card;
        QRectF iconRect;
        QRectF titleRect;
        QRectF descRect;
        QRectF noteRect;
        QRectF primaryButton;
        QRectF secondaryButton;
    };

    enum class DragMode { None, Orbit, Pan };
    enum class PostMode { None, Slice, Clip };
    enum class Representation { Field, Contour, Vectors };

    // ── Setup / state transitions ──────────────────────────────────────
    void createButtons();
    void createToolbarDecor();
    void createBoundaryPanel();
    void createFieldBar();
    void createPlaneRow();
    void layoutFieldBar();
    void clearFieldState();
    void refreshFieldCatalog(const QString &keepField = QString());
    // Quiet refresh while a solver writes new time directories: updates the
    // field list and TIME entries without resetting the camera, Slice/Clip or
    // the selected field; follows the newest time when the user was already
    // on the latest one.
    QString fieldCatalogSignature() const;
    void refreshFieldCatalogLive(const QString &signature = QString(), bool reloadValues = false);
    void populateFieldTimes(const OFFieldInfo &info);
    void loadSelectedField();
    void updateFieldBarState();
    void setPlaying(bool playing);
    void advancePlayback();
    void stopPlayback();
    void stepTime(int delta, bool toEnd);
    void applyTimeIndex(int index);
    void updateTimeControls();
    void updateViewControlsState();
    void updateRepresentationControls();
    void setRepresentation(Representation rep);
    void rebuildDisplayGeometry();
    void clearDisplayGeometry();
    void setPostMode(PostMode mode);
    void rebuildPostGeometry();
    void resetPostState();
    QVector<bool> visibleFaceMask() const;
    void createViewBar();
    void layoutViewBar();
    void setViewDirection(int axis, bool positive);
    void rotateView(int degrees);
    void openPlotDialog();
    void closePlotDialog();
    void updatePlotProbe();
    bool pickProbeCell(const QPointF &pos);
    void exportAnimation();
    // Colour / display controls (ParaView-style presets, point data, patch colours).
    QColor mapColor(double t) const;
    void computePointValues();
    double pointValueAt(int vertex) const;
    void chooseColorPreset();
    void chooseLabelColor();
    void choosePatchColor(int patchIndex);
    void resetPatchColors();
    void refreshBoundarySwatches();
    QColor fieldColorForValue(double value) const;
    void rebuildBoundaryPanel();
    void layoutBoundaryPanel();
    void updateBoundaryPanelState();
    void setAllBoundariesVisible(bool visible);
    void updateButtonLayout();
    void updateCursor();
    WelcomeMetrics welcomeMetrics() const;
    NoMeshMetrics noMeshMetrics() const;
    void buildRenderData();
    void resetCaseData();

    // ── Painting ───────────────────────────────────────────────────────
    void paintBackground(QPainter &p) const;
    void paintWelcome(QPainter &p) const;
    void paintWelcomeArt(QPainter &p, const WelcomeMetrics &m) const;
    void paintNoMesh(QPainter &p) const;
    void paintMesh(QPainter &p) const;
    void paintPostGeometry(QPainter &p, const QPointF &origin, double focal,
                           double distance) const;
    void paintFieldPointData(QPainter &p, const QPointF &origin, double focal,
                             double distance) const;
    void paintPostPointData(QPainter &p, const QPointF &origin, double focal,
                            double distance) const;
    void paintContour(QPainter &p, const QPointF &origin, double focal,
                      double distance) const;
    void paintVectorGlyphs(QPainter &p, const QPointF &origin, double focal,
                           double distance) const;
    // Shared full-frame software-raster buffers (reused across paints while
    // this scene is visible; released on hide / case reset).
    OFSurfaceRaster &beginRaster(int w, int h, int supersample) const;
    void paintProbeMarker(QPainter &p, const QPointF &origin, double focal,
                          double distance) const;
    void paintHud(QPainter &p) const;
    void paintAxes(QPainter &p) const;
    void paintViewCube(QPainter &p) const;
    void paintLegend(QPainter &p) const;
    void paintFieldLegend(QPainter &p) const;
    void paintToast(QPainter &p) const;

    // ── Helpers ────────────────────────────────────────────────────────
    QVector3D rotateToCamera(const QVector3D &worldPoint, bool translateToCenter) const;
    bool isThin2D() const;
    QPointF viewOrigin(double w, double h) const;
    double viewAutoFit(double w, double h) const;
    QPointF projectCameraPoint(const QVector3D &camPoint, const QPointF &origin,
                               double focal, double distance) const;
    void setToast(const QString &text, bool error = false);
    void clearToast();

    // ── State ──────────────────────────────────────────────────────────
    State m_state = State::Welcome;
    QString m_casePath;
    QString m_caseName;
    QString m_loadError;
    OFMeshData m_mesh;
    QVector<RenderFace> m_renderFaces;
    QVector<LegendEntry> m_legend;
    bool m_truncated = false;
    float m_roll = 0.0f;

    // Camera (world centre and sphere radius are recomputed on load).
    QVector3D m_center;
    float m_radius = 1.0f;
    float m_yaw = -32.0f;
    float m_pitch = 24.0f;
    float m_zoom = 1.0f;
    QPointF m_pan;
    bool m_wireframe = false;
    bool m_shapeOnly = false;
    bool m_perspective = true;  // perspective projection (OFF = orthographic)
    bool m_lockView = false;    // freeze camera: orbit/pan/zoom/axis views disabled
    bool m_dragging = false;
    DragMode m_dragMode = DragMode::None;
    QPointF m_lastMouse;

    // Child controls (real QPushButtons for mouse + keyboard accessibility).
    QPushButton *m_newCaseBtn = nullptr;
    QPushButton *m_openCaseBtn = nullptr;
    QPushButton *m_sampleBtn = nullptr;
    QPushButton *m_runMeshBtn = nullptr;
    QPushButton *m_openDictBtn = nullptr;
    QPushButton *m_boundaryBtn = nullptr;
    QPushButton *m_dimsBtn = nullptr;
    QPushButton *m_surfaceBtn = nullptr;
    QPushButton *m_wireBtn = nullptr;
    QPushButton *m_snapBtn = nullptr;
    QPushButton *m_sliceBtn = nullptr;
    QPushButton *m_clipBtn = nullptr;
    QPushButton *m_plotBtn = nullptr;
    QFrame *m_viewBar = nullptr;
    QRectF m_toolbarRect;
    QVector<QPushButton *> m_viewActionButtons;
    QPushButton *m_perspBtn = nullptr;
    QPushButton *m_lockViewBtn = nullptr;
    QLabel *m_toolbarCaptions[3] = { nullptr, nullptr, nullptr };
    QFrame *m_toolSeparators[2] = { nullptr, nullptr };

    // Interactive boundary list (bottom-right overlay).  The compact painted
    // legend is used only when the user closes this list.
    QFrame *m_boundaryPanel = nullptr;
    QScrollArea *m_boundaryScroll = nullptr;
    QWidget *m_boundaryRows = nullptr;
    QVBoxLayout *m_boundaryLayout = nullptr;
    QLabel *m_boundaryCount = nullptr;
    QPushButton *m_boundaryAllBtn = nullptr;
    QPushButton *m_boundaryNoneBtn = nullptr;
    QPushButton *m_boundaryResetBtn = nullptr;
    QSet<int> m_hiddenPatches;
    bool m_showBoundaryPanel = true;
    bool m_showDimensions = true;

    // Field display controls and the currently loaded cell values.
    QFrame *m_fieldBar = nullptr;
    QComboBox *m_fieldCombo = nullptr;
    QComboBox *m_timeCombo = nullptr;
    QComboBox *m_componentCombo = nullptr;
    QLabel *m_timeLabel = nullptr;
    QLabel *m_componentLabel = nullptr;
    QLabel *m_fieldErrorLabel = nullptr;
    QLabel *m_dataLabel = nullptr;
    QComboBox *m_dataCombo = nullptr;
    QPushButton *m_playBtn = nullptr;
    QPushButton *m_firstBtn = nullptr;
    QPushButton *m_prevBtn = nullptr;
    QPushButton *m_nextBtn = nullptr;
    QPushButton *m_lastBtn = nullptr;
    QPushButton *m_lockTimeBtn = nullptr;
    QSpinBox *m_frameSpin = nullptr;
    QLabel *m_frameMaxLabel = nullptr;
    QPushButton *m_animateBtn = nullptr;
    QPushButton *m_paletteBtn = nullptr;
    QPushButton *m_labelColorBtn = nullptr;
    QLabel *m_repLabel = nullptr;
    QComboBox *m_repCombo = nullptr;
    QWidget *m_contourControls = nullptr;
    QWidget *m_vectorControls = nullptr;
    QSpinBox *m_isoLevelsSpin = nullptr;
    QSlider *m_isoValueSlider = nullptr;
    QLabel *m_isoSliderLabel = nullptr;
    QLabel *m_isoValueLabel = nullptr;
    QSlider *m_opacitySlider = nullptr;
    QLabel *m_opacityLabel = nullptr;
    QLabel *m_opacityValueLabel = nullptr;
    QSlider *m_densitySlider = nullptr;
    QLabel *m_densityValueLabel = nullptr;
    QSlider *m_scaleSlider = nullptr;
    QLabel *m_scaleValueLabel = nullptr;
    QTimer *m_playTimer = nullptr;
    QTimer *m_fieldPollTimer = nullptr;
    QString m_fieldCatalogSignature;
    bool m_playing = false;
    QList<OFFieldInfo> m_fieldInfos;
    OFFieldData m_fieldData;
    QVector<QColor> m_fieldCellColors;
    double m_fieldMin = 0.0;
    double m_fieldMax = 0.0;
    bool m_fieldActive = false;
    QString m_fieldKeep;
    QString m_fieldError;
    QVector<double> m_fieldCellValues; // scalar value per cell (component applied)
    QVector<float> m_pointValues;      // scalar value per mesh vertex (Point Data)
    bool m_pointData = true;           // DATA: Point Data (smooth) / Cell Data
    bool m_lockTime = false;           // freeze the current time
    Representation m_rep = Representation::Field;
    int m_isoLevels = 4;               // Contour: number of iso values (1..10)
    int m_isoPercent = 500;            // single-level contour position (0..1000)
    int m_opacityPercent = 100;        // Contour / Vectors opacity (0..100)
    int m_density = 5;                 // Vectors: sampling density (1..10)
    int m_vectorScalePercent = 300;    // Vectors: arrow length scale (percent)
    QVector<OFIsoSurface> m_isoSurfaces;
    OFGlyphMesh m_glyphMesh;
    double m_legendTop = 174.0;        // computed from the field bar height
    double m_dataBarBottom = 174.0;    // bottom of the data bar (kept during export)
    QString m_colorPreset;             // ParaView-style colour map preset name
    bool m_colorInverted = false;
    // Cached resolution of m_colorPreset -> static OFColorMaps preset.  Colour
    // mapping runs per vertex/glyph during paint, so skipping the name lookup
    // on every sample removes ~16 string comparisons per call.
    mutable const OFColorMap *m_colorMap = nullptr;
    mutable QString m_colorMapPreset;
    mutable std::unique_ptr<OFSurfaceRaster> m_spareRaster;
    mutable int m_spareRasterW = 0;
    mutable int m_spareRasterH = 0;
    mutable int m_spareRasterSS = 0;
    QColor m_legendLabelColor = QColor(0xE8, 0xF2, 0xFF);
    QHash<QString, QColor> m_patchColorOverrides;
    mutable QRectF m_fieldLegendRect;

    // ── Slice / Clip post-processing ───────────────────────────────────
    QWidget *m_planeRow = nullptr;
    QLabel *m_postModeLabel = nullptr;
    QComboBox *m_axisCombo = nullptr;
    QSlider *m_posSlider = nullptr;
    QLabel *m_posValueLabel = nullptr;
    QCheckBox *m_invertCheck = nullptr;
    QPushButton *m_postCloseBtn = nullptr;
    PostMode m_postMode = PostMode::None;
    int m_postAxis = 2;
    int m_postPercent = 500;
    bool m_postInvert = false;
    OFPostGeometry m_postGeom;
    bool m_postGeomValid = false;
    QVector<OFPostPolygon> m_postPolys;

    // ── Plot over Time ─────────────────────────────────────────────────
    OFPlotDialog *m_plotDialog = nullptr;
    bool m_probePickMode = false;
    int m_probeCell = -1;
    QString m_plotField;
    QString m_plotComponent;
    QStringList m_plotTimes;
    QVector<double> m_plotX; // numeric time values for OFPlotSeries
    QVector<double> m_plotMin;
    QVector<double> m_plotMean;
    QVector<double> m_plotMax;
    QVector<double> m_plotProbe;
    bool m_plotHasData = false;

    // True while frames are being captured for an animation export (overlays
    // are hidden so the exported frames show only the scene).
    bool m_exporting = false;

    // Transient toast feedback.
    QString m_toastText;
    bool m_toastError = false;
    QTimer *m_toastTimer = nullptr;
};

#endif // WBMESHSCENE_H
