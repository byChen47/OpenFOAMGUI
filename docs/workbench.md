# OpenFOAM Workbench 2606

This page describes the v3.0 workbench (renumbered from 3.9.0; program and Windows installer named **OpenFOAMworkbench**, executable `OpenFOAMworkbench.exe`): layout, workflow, the runtime bridge (persistent command worker with legacy fallback), live refresh, multiple mesh scenes, field visualisation (Point/Cell Data, Contour, Vectors) and post-processing, and how to extend it. The design goal is an engineering cockpit similar to **Simcenter STAR-CCM+**, adapted to OpenFOAM's case-on-disk model and the classic solver set of **OpenFOAM v2606 (ESI / OpenCFD)**. The legacy v2 interface has been removed completely; this workbench is the only UI.

![Workbench v3.8](images/field_point_data.png)

*The v3.8 release build with `examples/damBreak` (`alpha.water`, t = 0.5, Point Data, ISO): the window title is fixed to OpenFOAM Workbench; the ribbon spans the top; Workspace is a left dock; the toolbar is grouped VIEW / POST / EXPORT; the overlay bar has DATA / TIME / DISPLAY rows; the view bar ends with `Persp` and `Lock`.*

## Layout

```
┌──────────────────────────────────────────────────────────────────────────────┐
│ Window title bar: OpenFOAM Workbench (fixed; no case name or version)        │
├──────────────────────────────────────────────────────────────────────────────┤
│ Ribbon (QMainWindow menu widget, full width, 36 px): FILE … VIEW             │
│                    case chip · runtime · Search · ⌄ Commands                 │
│ Command area: hidden by default; opens from a tab, hides after a command     │
├──────────────────┬───────────────────────────────────────────────────────────┤
│ Workspace dock   │ QTabWidget: [Mesh Scene][Mesh Scene 2]… [editor tabs…]  │
│ (QDockWidget,    │                                                           │
│  left only,      │  Mesh Scene / welcome / no-mesh state                     │
│  380 px default) │                                                           │
│  Simulation      │                                                           │
│  Files           │                                                           │
│  Runtime         │                                                           │
│  Setup           │                                                           │
│  Properties      │                                                           │
│                  ├───────────────────────────────────────────────────────────┤
│                  │ Console dock (QDockWidget; hidden by default, bottom)       │
│                  │ only spans the central workspace, from Workspace's right    │
├──────────────────┴───────────────────────────────────────────────────────────┤
│ Status: state · detail · Console toggle · runtime · version                  │
└──────────────────────────────────────────────────────────────────────────────┘
```

The window is still a `QMainWindow`, now used as a dock-based shell. The ribbon is set with `setMenuWidget()` and spans the full window width at the top (36 px tab strip with the case chip, runtime chip, Search and **Commands** on the right). The command area starts collapsed; clicking a ribbon tab opens its page, **Commands / Hide** or clicking the active tab closes it, and executing a command hides it automatically. The case name (folder icon + elided text, full path in the tooltip) stays in the ribbon chip. **The OS title bar is fixed to `OpenFOAM Workbench`** — no case name and no 2606 — in both the constructor and `updateCaseHeader()`. **About** remains in **VIEW › About** and the command palette.

The left **Workspace** is a `QDockWidget` (`WbWorkspaceDock`) that is deliberately chrome-free: no title bar, no drag or close buttons, `allowedAreas` = left only, default width 380 px (minimum 340 px). It hosts the simulation tree, file browser and all three settings pages (Simulation / Files / Runtime / Setup / Properties). `setCorner(Qt::TopLeftCorner | Qt::BottomLeftCorner, Qt::LeftDockWidgetArea)` reserves the whole left column for it, so a **bottom-docked Console spans only the central workspace** — it starts at the Workspace's right edge and never extends under the Workspace. Measured UIA on a 1920×1020 window: `WbWorkspaceDock bounds=[0,73,425,911]`, `WbConsoleDock bounds=[426,747,1493,237]`. The central area is a `QTabWidget` holding the mesh-scene tabs (always first) and editor tabs.

The console is a `QDockWidget` (`WbConsoleDock`, title `Console`) hosting the existing `WbConsole`. It starts hidden and docked at the bottom; the status-bar **Console** button, **Ctrl+\`** or **VIEW › Output** toggles it, and starting a command opens it automatically. Its title bar can be dragged to the left, right, top or bottom dock areas or torn off as a standalone floating window; double-clicking the title bar floats or re-docks it, the title-bar close button hides it (keeping the status-bar toggle in sync), and the console's own hide button does the same. When re-shown, a left/right dock gets about 420 px of width, a top/bottom dock `clamp(24% of window height, 180, 320)` px of height, and a floating console is raised and activated. `workbench/consoleFloating`, `workbench/consoleDockArea` and `workbench/consoleFloatingGeometry` are stored in the user INI and restored at the next start, still hidden. `workbench/outerSizes` now stores a single Workspace width; old two-value entries (`340, 1195`) are accepted and the first value is used; the width is applied with `resizeDocks()`. **Reset layout** un-floats the console, returns it to the bottom and hides it, shows Workspace at 380 px, collapses the ribbon, selects Simulation and refits the current scene.

**Installed build and documentation entry.** The current release is **3.0** (renumbered from 3.9.0; features and audit unchanged). The Windows installer (Inno Setup 6.7.1, built from `packaging/OpenFOAMworkbench/`; see [Build Instructions](build.md)) installs `OpenFOAMworkbench.exe` together with the Qt runtime, `examples/`, rendered `README.html` / `README_CN.html`, the original READMEs/CHANGELOG and the complete `docs/` tree. It creates the Start-menu folder **OpenFOAMworkbench** (OpenFOAMworkbench, Documentation (English), Documentation (Chinese), Installation Notes, Sample Cases, Uninstall OpenFOAMworkbench) and an optional desktop shortcut. The default destination is Program Files, with a current-user option (`/CURRENTUSER` silently); uninstalling removes files, shortcuts and the uninstall entry but keeps user INI. The installed and portable builds share `%APPDATA%\OpenFOAMGUI\OpenFOAM Workbench.ini` (QSettings organisation unchanged), the window title stays `OpenFOAM Workbench`, the Debian binary stays `/usr/bin/openfoamgui` and the project file is still `OpenFOAMGUI.pro`, while the executable is `OpenFOAMworkbench.exe`. The installer is not code-signed (SmartScreen may warn), its wizard is English-only (the docs are bilingual) and it bundles no OpenFOAM solver. This round's CUA run checked the bottom-docked console and the UIA bounds; floating/side-docked console and dragging the Workspace dock were not re-captured (v3.7 mechanism unchanged).

![Welcome workspace](images/welcome.png)

*Welcome workspace before a case is opened: **Open case** is the primary action, with New case and the cavity sample kept secondary. The ribbon is collapsed, Workspace exposes all five tabs, and the runtime chip in the top strip confirms the auto-detected WSL environment.*

![Dockable console](images/console_dock.png)

*The console docked at the bottom spans only the central workspace (from the Workspace's right edge, never under Workspace): `alpha.water` on `damBreak` in Point Data, the view bar above the console dock and the Boundaries panel at the bottom-right. The dock title bar carries float/close buttons; the status-bar Console toggle is checked while the dock is visible.*

## Ribbon map

| Page | Groups | Main actions |
|------|--------|--------------|
| **FILE** | Case, Document, Workspace | Open Case, New Case, Sample Case, Save, Save All, Refresh, Close Case, Runtime, Exit |
| **GEOMETRY** | Case setup | Mesh Dict, Control Dict, Case Files |
| **MESH** | Generate, Parallel & quality, Scene | Generate Mesh (blockMesh), Snappy Mesh, Check Mesh, Renumber, Decompose, Reconstruct, Mesh Scene, Fit View, Mesh Info |
| **PHYSICS** | Models & numerics; Boundaries & fields | Turbulence (`turbulenceProperties`), Transport (`transportProperties`), fvSchemes, fvSolution; Velocity U (`0/U`), Pressure p (`0/p`), Regions, Fields, Sync Patches |
| **RUN** | Run, Setup, Parallel, Session | Run Solver (orange), Run Workflow, Stop, Run Setup, Control Dict, Decompose, Reconstruct, Clean time dirs, Output, Commands, Reference |
| **RESULTS** | Visualise, Inspect, Files | ParaView, Write VTK, Post-process, Latest Results, Save Log, Case Folder |
| **VIEW** | Panels, Scenes, Tools, Workspace | Explorer, Properties, Run Setup, Output, Commands, Reference, About, **New Mesh Scene** (`Ctrl+Shift+N`), **Rename Scene…** (`F2`), Simulation tree, Case files, Reset layout |

Buttons that depend on the case or on files inside it are disabled when not applicable (for example Snappy Mesh without `snappyHexMeshDict`, or Run while a command is running). The former separate REGIONS page was merged into PHYSICS in v3.2, and duplicated dictionary shortcuts were removed from GEOMETRY; the **Regions** tree node still exists in the simulation tree. In v3.3 the ribbon body is collapsed by default; tab clicks open it and the active tab or **Hide** collapses it.

## Opening and creating cases

- **Open Case** validates the chosen directory. If it is a tutorial parent, immediate child directories are checked and the user is asked to choose when several cases exist.
- **New Case** writes the selected template from `:/templates/<id>` to a new directory. It refuses existing targets, checks the case name, and remembers the last parent folder.
- **Sample Case** resolves, in order: `examples/lidDrivenCavity` next to the executable, `../examples/...`, the current directory, and the compile-time source directory.
- **Field demo** is the bundled `examples/damBreak`: a copy of the v2606 tutorial with real OpenFOAM v2206 results (`0` … `0.5`) for testing the field display. Opening the original tutorial folder works too, but it has `0.orig` only until its `Allrun` is run.
- Opening a case inspects it immediately: `controlDict` application/time controls, `constant/polyMesh` (owner/faces/patch stats), `boundary`, `0/` fields, `turbulenceProperties`, `transportProperties`, `decomposeParDict`, numeric time directories and root logs. No files are modified.

### Case inspection details

- Cells and faces come from the `owner` list: faces = number of labels, cells = max(owner)+1. Points are counted from `points` for modest-size meshes.
- Patches are read from `constant/polyMesh/boundary` with support for names containing `-`, `.` or `_`, and zero-face patches.
- Mesh preview parsing is ASCII-only; binary polyMesh is rejected with an explanation. Cell statistics may still be skipped or degraded for very large owner files.
- BC types shown in a patch's property page are read from `0/U` and `0/p` by locating the patch block and its `type` entry. This is a read-only convenience, not a full OpenFOAM dictionary parser.
- Time directories are numeric top-level folders, sorted descending; `0.orig` is not treated as the current field directory (the `0/` directory is preferred).

## Multiple Mesh Scenes

`WorkbenchWindow` keeps a list `m_scenes` of `WbMeshScene` widgets; `m_scene` remains the most recently active scene and `currentScene()` prefers the current tab when it is a scene. Entries:

- the **+** button at the top-right corner of the central tab bar (`WbAddSceneButton`, tooltip/accessible name `New Mesh Scene`);
- **VIEW → Scenes → New Mesh Scene** (`Ctrl+Shift+N`) and **Rename Scene…** (`F2` acts only while a scene tab is active; the ribbon/command action targets the current scene, or the most recently active scene when an editor tab is in front);
- two command-palette workspace actions (`newScene`, `renameScene`);
- the scene-tab context menu and a **double-click on a scene tab** for rename.

**Names.** The first scene is `Mesh Scene`; further scenes take the smallest free number starting at 2 (`Mesh Scene 2`, `Mesh Scene 3`, …). Rename uses `QInputDialog` titled `Rename Mesh Scene` with the prompt `Mesh Scene name:`, pre-filled with the current name. Input is trimmed, must be non-empty (an empty name re-prompts) and is cut to 60 characters; cancelling leaves the name unchanged. Renaming updates the tab text and tooltip immediately (`name — case` or `name — no case open`) and logs `Renamed Mesh Scene — old → new`; adding and closing log `Added Mesh Scene — …` and `Closed Mesh Scene — …`. Names are stored in the QObject dynamic property `wbSceneName` — **not in INI** — so a restart returns to a single `Mesh Scene`.

**Tabs and closing.** Scene tabs always precede editor tabs; `addMeshScene()` inserts at the end of the scene block. Close buttons are custom `WbSceneCloseButton` widgets (18×18, tooltip `Close Scene`, accessible name `Close Mesh Scene`) and exist only while more than one scene exists (`refreshSceneTabs()` drops QTabWidget's auto close button for scene tabs); the last scene can never be closed. `closeSceneTab()` switches to the left neighbour, or the right neighbour when closing the first scene. The scene-tab context menu offers Rename Scene…, New Mesh Scene, Fit view, Save scene snapshot… and (with >1 scene) Close Scene. `Ctrl+W` closes the active editor or — when the active tab is a scene with more than one scene open — the current scene. Closing a scene while a command runs is allowed and only affects the view; it never stops the run.

**Independent state, one case.** Every `WbMeshScene` is a full instance with its own field, time, Point/Cell mode, colour preset/Invert/label colour, representation (Field/Contour/Vectors) and its parameters, camera and projection, Slice/Clip, Lock time/Lock view, boundary visibility and colour overrides. A new scene loads the current case (`setCase(casePath)`) with `None — patch colours`; fields, camera and visibility are deliberately not copied. The case model remains single-case: opening a case, refreshing or finishing a run calls `setCase` on **all** scenes; closing the case clears all scenes while the scene tabs remain; an opened case selects the current (or first) scene. Run start/end selects the current scene rather than a hard-coded first scene, and the post-run refresh applies to every scene. Editor tabs can be opened, closed and reordered among themselves after the scene tabs (e.g. GEOMETRY → Control Dict opens `controlDict` after the scene block; closing it leaves the scenes intact). Closing all editors never closes a scene.

**Limits.** The scene list and names are session state; there is no cross-scene linking of Lock time/Lock view; scene tabs cannot be dragged to reorder; each scene holds its own copy of mesh and field data, so opening/refreshing a large case or running with many scenes loads the data N times and is slower.

![Multiple Mesh Scenes](images/mesh_scene_multi.png)

*Two scene tabs — `Mesh Scene` and a renamed `Velocity Vectors` (showing `U` in Vectors mode); the console is docked below the central workspace and the log records `Added Mesh Scene — Mesh Scene 2` and `Renamed Mesh Scene — Mesh Scene 2 → Velocity Vectors`.*

## Mesh scene

`WbMeshScene` has three states:

1. **Welcome** — no case open; primary **Open case**, secondary **New case**, and the cavity sample.
2. **NoMesh** — the case has no readable polyMesh; primary action runs blockMesh, secondary opens `system/blockMeshDict`. The card compresses on short viewports so controls are never hidden under the console.
3. **Mesh** — boundary patches are drawn with a software perspective renderer:
   - orbit with left drag, zoom with the wheel, pan with right/middle drag or Shift+left drag, double-click or Fit to refit; these gestures and all view-bar buttons are disabled while **Lock view** is on;
   - faces are depth-sorted and lit from two sides; `empty`/`frontAndBack` use translucent ghost colours; projection is perspective by default (FOV 32°) or orthographic;
   - **Toolbar groups.** The top-right toolbar is split into three labelled groups (8 px captions `VIEW`, `POST`, `EXPORT`, thin separators): VIEW = Boundaries · Dimensions · Shape only · Wireframe; POST = Slice · Clip · Plot; EXPORT = Export PNG. Fit lives on the bottom view bar and Animation… on the DISPLAY row. Below 1080 px scene width the captions shorten to Bounds / Size / Shape / Wire etc.;
   - **Field overlay bar** (`QFrame#WbFieldBar`, under the HUD at top-left) appears only when the case has a field catalogue; with a field selected it has DATA / TIME / DISPLAY rows, plus a fourth plane row while Slice/Clip is active — see [Field display rows](#field-display-rows). When the field list exists but None is selected, only the FIELD row and Palette…/Labels…/Animation… remain (Animation disabled); an empty field list hides the whole bar;
   - **Boundaries** opens the boundary visibility list at the bottom-right: a colour swatch button, checkbox, patch name, type and face count per patch, with **Reset**, **All** and **None** chips and a “2 / 3 shown” count. Each row is a clickable `BoundaryRow`: clicking anywhere except the colour swatch (name, type/count or blank space) toggles the patch (the checkbox stays keyboard/UIA-accessible; its mouse events pass through to the row). The colour swatch is its own button `WbBoundarySwatch` (tooltip `Change the colour of …`): it opens `QColorDialog` titled `Boundary colour — <patch>`, and the chosen colour is applied to the swatch, the legend colour and that patch's boundary faces in the scene. **Reset** restores the defaults from `OFMeshReader::colorForPatch()`. Overrides survive field changes (None and back) and F5 mesh reloads; a new or reopened case (including the post-run refresh through `resetCaseData()`) clears them, and they are never written to INI. Hidden patches are skipped by the shaded mesh, wireframe, Shape-only and field renderers (including the empty/frontAndBack convex hulls), so any subset of boundaries can be inspected in isolation. The HUD reports “2 of 3 patches” while patches are hidden. Closing the list with **Boundaries** restores the compact colour legend, filtered to visible patches;
   - **Dimensions** toggles the HUD line `Domain size  dx × dy × dz  ·  Volume  dx·dy·dz`, computed from the polyMesh bounding box. Values are formatted without units (OpenFOAM geometry is unitless) and describe the domain extent, not cell size;
   - **Shape only / Show mesh** toggle: Shape-only hides the per-face mesh lines and floor grid (empty patches are merged into smooth convex panels) so only the overall patch shape remains; **Wireframe** switches to edge-only view; Slice/Clip/Plot and Export PNG sit in the POST / EXPORT groups described above;
   - PNG/JPEG snapshot, orientation cube, XYZ axes, HUD with cells/faces/visible patches and domain size, compact patch legend with stable colours by name/type;
   - drawing is capped at 40,000 boundary faces and the HUD flags truncation;
   - **View controls** on the bottom bar provide axis views, ISO, Fit, ±90° roll, Persp/Ortho and Lock/Locked; the bar is shown in this Mesh state only when the scene is at least 760×360 px;
   - **Auto-framing** with a field active uses `viewOrigin()` / `viewAutoFit()` so the mesh sits between the data bar and the view bar and shrinks when the console is docked; non-field views return to the old 0.535·h origin — see [View controls, projection and Lock view](#view-controls-projection-and-lock-view).

![No mesh](images/no_mesh.png)

![Shape only](images/shape_view.png)

*Shape-only view: mesh lines and the floor grid are hidden; Show mesh returns to the full shaded mesh.*

![Boundary visibility](images/boundary_panel.png)

*Boundary list with `movingWall` hidden: the top strip is removed, the HUD counts 2 of 3 patches and the list shows “2 / 3 shown”. Hidden patches persist while the mesh is panned, rotated or switched to Shape only; **All** restores them.*

### View controls, projection and Lock view

The Mesh Scene draws a ParaView-style view bar at the bottom centre: a `QFrame#WbViewBar` with ten 32×24 px buttons — `+X`, `−X`, `+Y`, `−Y`, `+Z`, `−Z`, `ISO`, `Fit`, `↺`, `↻` — followed by a separator and two 48×24 px buttons: `Persp`/`Ortho` (projection) and `Lock`/`Locked` (view lock). Tooltips and accessible names: `View from ±X/±Y/±Z`, `Isometric view`, `Fit mesh to view`, `Rotate view ±90 degrees`, `Perspective projection` / `Orthographic projection`, `Lock view` / `Unlock view`.

- The bar is shown only in the Mesh state and only when the scene is at least 760 px wide and 360 px high (`layoutViewBar()`); it is hidden in the Welcome and NoMesh states and on other tabs.
- It is horizontally centred (at least 100 px from the left), sits 22 px above the bottom edge and shifts left when the Boundaries panel is open so the two never overlap. Because it is a child of the scene, a console docked at the bottom pushes it up; it stays above the console.
- `+X` / `−X` / `+Y` / `−Y` / `+Z` / `−Z` set an axis-aligned camera (`setViewDirection()`): yaw/pitch are set for that axis and roll, zoom and pan are reset.
- `ISO` calls `fitView()`: yaw −32°, pitch 24°, roll 0°, zoom 1 and pan 0 — the default isometric view.
- `Fit` also calls `fitView()`, i.e. it resets zoom, pan and roll as well as the orientation.
- `↺` / `↻` call `rotateView(±90)`: roll accumulates around the view axis and is wrapped to [−180°, 180°].
- `rotateToCamera()` applies yaw/pitch first and then rolls the camera-space x/y coordinates, so the shaded mesh, wireframe, Point Data rasters, Contour/Vectors, Slice/Clip polygons, view cube, XYZ axes and Plot probe picking all rotate together. `fitView()` and the mesh/case reload path reset roll to 0; free orbit (left drag), pan (right/middle drag) and wheel zoom are unchanged.
- **Perspective / orthographic.** `m_perspective` defaults to true; the button reads `Persp` and is checked while perspective is active, `Ortho` otherwise. `projectCameraPoint()` uses `focal / (distance − z)` for perspective (camera FOV 32°) and `focal / distance` for orthographic, dropping the z term. The same function is used by the mesh, boundaries, Slice/Clip, Contour, Vectors and probe picking; the view cube and axes keep their orientation. Clicking toggles `setPerspective()`; it is ignored while the view is locked. Verified in 2D damBreak and 3D cavity (perspective cube shows near/far size difference, orthographic edges stay parallel: compare `field_point_3d.png` with `field_point_3d_ortho.png`).
- **Lock view.** `setViewLocked(true)` disables all ten view buttons and the `Persp/Ortho` switch (`updateViewControlsState()`), sets the button text to `Locked` and the cursor to an arrow, and aborts any drag. Mouse orbit, pan, wheel zoom and double-click Fit are ignored while `m_lockView` is set; legend colour clicks and Plot probe clicks still work, and field/time/representation changes are not blocked. It is independent of Lock time, is per scene, resets on a new or cleared case, and is not written to INI. Snapshot and Animation are not blocked.
- **Auto-framing.** With a field active, `viewOrigin()` returns the centre of the free canvas between the data bar (`m_dataBarBottom + 8`) and the bottom view bar (`h − 70`), and `viewAutoFit()` scales it by `0.94 × usable height / natural`, where natural is `0.53·min(w,h)` for a thin 2D front view or `0.66·min(w,h)` for a 3D isometric view, clamped to [0.32, 1.15]. User wheel zoom (`m_zoom`) stays a relative factor and Fit/axis views reset it to 1. Without a field the old origin `h × 0.535` and zoom apply. Measured with a field active and the console hidden: the 2D mesh is about 380 px high and the 3D cube about 400 px, both fully below the data bar; with the console docked the scene shrinks and the mesh scales down to stay visible.

Verified in the release build on 2D damBreak (`−Y`, `+X`, `ISO`, `Fit`, `↺`/`↻` +90°, Persp/Ortho) and on 3D cavity (`−Y`, `+Z`, `↺`/`↻`, `Fit`, `ISO`, Persp/Ortho), with the view cube and axes following and no overlap with the Boundaries panel or the console dock; `mesh_scene_locks.png` shows both locks engaged. Not implemented: arbitrary roll input, camera save/bookmarks, streamlines or volume rendering (Contour/Vectors are the v3.8 additions; they are described below). On the 3D case only −Y and +Z were clicked individually this round; the other axes share `setViewDirection()`.

![3D perspective](images/field_point_3d.png)

*3D `cavity3D`, `U` magnitude in Point Data, perspective (`Persp`, FOV 32°): near faces are larger than far faces; the view bar reads `Persp`.*

![3D orthographic](images/field_point_3d_ortho.png)

*The same view switched to `Ortho`: parallel edges with no near/far scaling; the view bar reads `Ortho`.*

![Time and view locked](images/mesh_scene_locks.png)

*Both locks engaged: **Lock time** reads `Time locked` and disables the time controls; **Lock view** reads `Locked` and greys out the view bar (axis/ISO/Fit/roll, Persp/Ortho). Earlier `field_point_data.png` shows the unlocked state with `Persp`.*

### Physical field display (ParaView-style)

When the case contains ASCII field files, a `QFrame#WbFieldBar` appears top-left under the HUD. It is a compact overlay with up to four rows; its measured height drives the legend position and the scene auto-framing. An empty field catalogue hides the whole bar; with a catalogue but no field selected only the FIELD row and Palette… / Labels… / Animation… remain (Animation disabled).

#### Field display rows

- **Row 1 · DATA** — `FIELD` combo (`None — patch colours` plus the discovered fields), `COMP` (only for vector fields: Magnitude / X / Y / Z), `DATA` (`Point Data` / `Cell Data`; disabled and greyed while Contour is selected), and an inline error label.
- **Row 2 · TIME** — transport buttons `|◀` first, `◀` previous, `▶/⏸` play/pause (450 ms loop), `▶` next, `▶|` last; the `TIME` combo; a 0-based frame spin box; a `max is N` label (N = time count − 1); **Lock time** (reads `Time locked` when checked). See [Time controls and Lock time](#time-controls-and-lock-time).
- **Row 3 · DISPLAY** — `DISPLAY` combo **Field / Contour / Vectors**, followed by the contextual controls: Contour → `LEVELS` spin (1–10, default 4), an `ISO` slider (0–1000 → [min,max], shown only for `LEVELS=1`) and `OPACITY`; Vectors → `DENSITY` (1–10), `SCALE` (20–500 % → 0.2×–5.0×) and `OPACITY`; fixed at the end: `Palette…`, `Labels…`, `Animation…` (Animation disabled without a field).
- **Row 4 · plane row** — only while Slice or Clip is active: the `SLICE`/`CLIP` label, `AXIS` X/Y/Z, `POS` slider + value, `Invert` (Clip only) and `Close`.

Every field related control stays in this bar; the top-right toolbar only holds view/export/plot actions and the scene canvas is otherwise free.

- `OFFieldReader::discoverFields()` scans numeric time directories (plus `0` / `0.orig`) and identifies files whose `FoamFile` class is `volScalarField` or `volVectorField`; binary fields are skipped. Fields are ordered with `alpha.water`, `p_rgh`, `p`, `U`, `T`, `k`, `epsilon`, `omega`, `nut`, `alphat`, `nuTilda`, `rho` first, then alphabetically. Each field keeps only the times where it exists.
- **FIELD** lists `None — patch colours` plus the discovered fields. Choosing a field populates **TIME** (ascending; latest selected) and, for `volVectorField`, shows **COMP** with Magnitude / X / Y / Z. `U` defaults to magnitude.
- `OFFieldReader::readField()` parses `internalField uniform …` or `nonuniform List<scalar|vector> N ( … )`; it validates the declared count against the mesh cells and reports errors inline (`Unavailable`, tooltip explains). Binary field files produce a `foamFormatConvert -ascii` hint.
- In **Cell Data** mode colour comes from `OFMeshReader::owner`: every boundary face takes the value of its owning cell and maps through the active colour map (default **Cool to Warm**). In **Point Data** mode (the default) the scene first averages adjacent cell values at mesh vertices and interpolates them across each face; see [Point Data and Cell Data](#point-data-and-cell-data). For a 2D one-cell-thick mesh, the empty front/back faces cover the whole domain, yielding the same visual as ParaView's surface view; for 3D cases the boundary faces show values derived from the adjacent cells — the exact cell value in Cell Data, or the vertex-interpolated value in Point Data.
- A colour bar on the left shows the field name (plus component for vectors), time, min/max ticks and the gradient. Its subtitle reads `t = 0.5 · Point Data · Cool to Warm`, `t = 0.5 · Cell Data · Cool to Warm`, `t = 0.5 · Contour ×4 · Cool to Warm` or `t = 0.5 · Vectors · Cool to Warm` (with ` (inverted)` after the preset name when Invert is on); with Slice/Clip active it becomes `t = 0.5 · SLICE Z = 0.0073 · Point` or `CLIP X = 0.05 · Point · inverted`. The legend's top is derived from the measured data-bar height, so it moves down with the rows and never overlaps them. A uniform field shows one value. When a field is active the patch legend is replaced by this colour bar. Floor grid is hidden in field mode.
- Field colours are used in shaded mode (very subtle cell lines), **Shape only** (no lines or floor; empty patches are drawn per face rather than merged into hulls) and **Wireframe** (coloured edges; Wireframe always uses Cell Data colours). Hidden boundaries are still respected.
- On the first transition from no field to a field, 2D meshes (`dz < 0.25 × max(dx, dy)`) switch to a +Z front view; the camera still orbits/pans/zooms and **Fit view** resets it. Field selection is preserved across reloads and runs (by field name, latest time).
- The bundled **`examples/damBreak`** contains real `alpha.water`, `p_rgh`, `p`, `U`, `k`, `epsilon`, `nut`, `nuTilda` data at 0 … 0.5 s; the original `tutorials/.../damBreak/damBreak` folder keeps `0.orig` only and can be run with `Allrun` to produce the same fields.

![Field visualisation](images/field_view.png)

*`alpha.water` at t = 0.5 s from `examples/damBreak`.*

![Point Data](images/field_point_data.png)

*`alpha.water` at t = 0.5 s in `examples/damBreak` with **Point Data** (the default), ISO view with the bottom view bar and the Boundaries panel. Legend: `t = 0.5 · Point Data · Cool to Warm`.*

![Cell Data](images/field_cell_data.png)

*The same view with **Cell Data**: blocky per-cell colouring, legend `t = 0.5 · Cell Data · Cool to Warm`.*

#### Point Data and Cell Data

Once a field is active the DATA row of the field display bar shows a **DATA** selector with `Point Data` (default) and `Cell Data`; the selector is hidden when no field is active and disabled for Contour.

- **Cell Data** is the v3.6 behaviour: each cell has one value, and every boundary face, cut polygon or wireframe edge is painted with its owning cell's colour. Per-cell blockiness is visible on coarse meshes.
- **Contour** always uses the Point Data vertex values (`m_pointValues`) for iso-surface interpolation, so the `DATA` selector is disabled while Contour is active; Vectors keeps the base field in the selected Point/Cell mode (dimmed to 40%).
- **Point Data** computes one scalar per mesh vertex in `WbMeshScene::computePointValues()`: for every face (boundary and internal) each of its vertices accumulates the value of the face's owner cell and, when present, its neighbour cell; each vertex is then divided by its number of contributions. A vertex with no contribution stores NaN. Boundary faces are drawn as triangle fans through the software rasteriser `OFSurfaceRaster` (`ofsurfaceraster.*`, screen-space Gouraud interpolation, linear depth buffer, top-left fill rule, no OpenGL), with 2x supersampling when at most 14,000 faces are visible and 1x otherwise; 0.8 px translucent cell edges are drawn on top unless **Shape only** is active. Wireframe mode still uses Cell Data colours.
- Slice/Clip polygons also support Point Data: `OFPostGeometry` records, for each polygon vertex, the source cell edge as `OFPostSample{a, b, t}`, and `paintPostPointData()` evaluates `lerp(pointValue[a], pointValue[b], t)` (or `pointValue[a]` when `b < 0`), then applies the same lighting as the Cell Data path. A NaN value falls back to the polygon's owning cell value. In Cell Data mode the existing flat-colour renderer is used unchanged.
- The legend subtitle carries the mode: `t = 0.5 · Point Data · Cool to Warm` or `t = 0.5 · Cell Data · Cool to Warm` (with ` (inverted)` after the preset name when Invert is on). For planes it reads `t = 0.5 · SLICE Z = 0.0073 · Point` or `CLIP X = 0.05 · Point · inverted` — the mode is shortened to `Point` / `Cell` and the preset name is omitted.
- Min/Max — and therefore the legend ticks, Plot series and exported CSV — still come from the cell values in both modes; Point Data changes only how colours are interpolated in the picture.
- Verified on 2D damBreak (`alpha.water`, t = 0.5; Slice Z = 0.0073; Clip X = 0.292) and 3D cavity (`U` magnitude at t = 0.1; Slice Z/X, Clip X and Invert). On damBreak the view switches between the smooth Point Data surface and the blocky Cell Data picture without changing the camera.

Limitations (also in [Limitations and safety](#limitations-and-safety)): the vertex values are an approximation, not OpenFOAM's `boundaryField`; processor-interface vertices are not merged across processors; a boundary face with any NaN vertex is skipped by the Point Data renderer (Slice/Clip falls back to the cell value); CPU rasterisation costs more than flat polygons on very large meshes or heavy overdraw, and every animation frame is re-rasterised. The software rasteriser's own 236-check test and 1080p 40k-triangle benchmarks live in `tests/surface_raster_check/` (e.g. `mesh-40k` 24.7 ms at 1x, 53.9 ms at 2x; heavier `stress-40k` 308 ms at 1x).

#### Colour presets and legend-label colour

`OFColorMaps` (`ofcolormap.*`) holds 16 fixed ParaView-style colour tables sampled from ParaView's `ColorMaps.json` with the interpolation space ParaView uses for each preset (RGB or CIELAB): Fast, Turbo, Cool to Warm, Cool to Warm (Extended), Black-Body Radiation, X Ray, Inferno (matplotlib), Black, Blue and White, Blue Orange (divergent), Viridis (matplotlib), Cold and Hot, Linear Green (Gr4L), Rainbow Desaturated, Blue - Green - Orange, Rainbow Uniform and Yellow - Gray - Blue. The default **Cool to Warm** reproduces the previous hard-coded five-stop ramp (59/120/221/245/180 at 0 / 0.25 / 0.5 / 0.75 / 1, sampled at 17 evenly spaced stops), so existing views look the same; the other 15 are approximations of ParaView's LUTs (measured errors are listed in `tests/colormap_preview/README.md`).

`OFColorMapDialog` (`ofcolormapdialog.*`) is the ParaView-style **Choose Preset** dialog (window title `Choose Preset`):

- two columns of cards, each with a 20 px gradient bar and the preset name; search filters by case-insensitive substring and shows `n of 16 presets`; **Invert** mirrors every ramp and the footer preview; the footer shows a preview strip, the selected name and an `Inverted` tag; **OK** is disabled when nothing matches;
- mouse and keyboard: click selects, double-click applies; ↑/↓/PageUp/PageDown/Home/End move, Enter accepts, Esc cancels, Space toggles Invert when the checkbox has focus. Default size 760×560, minimum 600×420;
- opened from **Palette…** in the DISPLAY row or a left-click on the colour-bar legend. Applying recomputes the field colours, the legend ramp and the labels; **Invert** is stored with the preset;
- **Labels…** (or a right-click on the legend) opens `QColorDialog` titled `Colour bar label colour`; the chosen colour is used for the legend title, subtitle, tick labels, bar border and the compact patch legend. The default is `#E8F2FF`;
- both buttons stay enabled with no field selected so a preset or label colour can be chosen ready for the next field;
- persistence: preset, Invert and label colour are member state of `WbMeshScene`, so they survive field changes and across cases within the session (`resetCaseData()` does not touch them), but they are not written to INI; a restart returns to Cool to Warm, not inverted, `#E8F2FF`. Unknown preset names fall back to Cool to Warm.

Verified: selecting Viridis recolours the field and the legend, and the subtitle reads `Viridis (matplotlib)`; choosing a yellow label colour turns the legend title, subtitle and ticks yellow. `tests/colormap_preview/` contains the 194-check self-test, 9 dialog/overview screenshots and 17 swatch strips in `swatches/`.

![Choose Preset](images/colormap_presets.png)

*The **Choose Preset** dialog: 16 presets in two columns, search, Invert and a footer preview; Cool to Warm is selected by default.*

#### Live refresh of the field catalogue

`WbMeshScene` runs a 900 ms `QTimer` calling `refreshFieldCatalogLive()`. Its signature (`fieldCatalogSignature()`) resolves the active source with `OFCaseSourceUtil::resolve()` and lists the file names **plus each file's size and mtime** in every numerical time directory under `timeRoot` for serial cases, or under every `processor*` directory for parallel cases. If the signature is unchanged nothing happens; if it changed the field list is rediscovered with `OFFieldReader::discoverFields()` and compared against the current list (name, times, class). Hidden or minimised scenes skip the timer entirely; a failed read clears the signature so the next tick retries. Measured signature cost: serial about 1.4–3.4 → 2.8 ms, parallel-4 about 24–26 → 25.5 ms; `discoverFields` serial ~11–20 ms, parallel-4 ~56–65 ms. On a real change:

- the selected field and vector component are kept;
- if the user was on the latest time, the selection follows the new latest; otherwise the selected time is kept if it still exists; while **Lock time** is on the current time is always kept (the time list and `max is` still update), and if it disappears the selection falls back to the latest available;
- the camera, Slice/Clip geometry and an open Plot dialog are not reset (new colours/ranges are loaded through the same `loadSelectedField()` path);
- if the selected field disappeared, playback stops, Plot closes, the field state is cleared and any Slice/Clip mode is closed;
- polling is skipped while an animation export is running (`m_exporting`) and stopped when the case is cleared (`resetCaseData()`).

Verified on damBreak (t = 0.5 as latest): copying `0.5` to `0.55` (with only `alpha.water` added) while the app was open moved TIME from 0.5 to 0.55 and the legend to `t = 0.55` within about 2.6 s. Because the poll is 900 ms and a directory must contain the field files before discovery sees it, visible latency is typically 0.5–2 s. The size + mtime part of the signature detects an in-place field rewrite and a new file that is completed after a partial write; the Files tree signature still compares paths only, so appended logs do not rebuild the tree. Very long cases (e.g. 4 processors × 500 time directories) can still spend about 0.7–1.1 s per poll, and `discoverFields` resolves once more internally; field parsing is regex-based (a 1M-cell vector takes about 1.2–1.8 s) and Plot/probe still read every time synchronously.

### Display representations: Contour and Vectors

`DISPLAY` switches the Mesh Scene between three representations of the active field. **Field** is the Point/Cell coloured surface described above. **Contour** and **Vectors** are built by the UI-independent module `src/offielddisplay.*` (`ofIsoSurfaces()`, `ofGlyphCells()`, `ofVectorGlyphs()`, `ofCellCenters()`, `ofTypicalSpacing()`), which depends only on QtCore/QtGui and `OFMeshData` and returns world-space geometry; the scene colours, projects and z-buffers it. `tests/field_display_check/` has 317 checks and 3 preview images.

#### Contour

`ofIsoSurfaces(mesh, vertexValues, cellValues, isoValues)` decomposes every cell into tetrahedra (cell centroid + every cell face triangulated as a fan) and runs marching tetrahedra. Vertex values are the Point Data averages (`m_pointValues`); the centroid value is the cell value. A face shared by two cells uses the same vertex values/positions and cut points are canonicalised by vertex id, so the surface is watertight across cells. Only tets whose closed [min,max] range contains the iso value are cut; constant tets are skipped; zero-area/NaN triangles are never emitted, and a value equal to the global min/max (or outside it) produces no triangles.

- `LEVELS` (`m_isoLevels`, 1–10, default 4): when >1, the scene requests `min + range×(i+1)/(levels+1)` for i = 0…levels−1 (default 4 → 0.2 / 0.4 / 0.6 / 0.8 of the range); when 1, a single value at `min + range×ISO/1000` from the `ISO` slider (default 500 = midpoint). `LEVELS` uses a plus/minus spin box.
- Every level is coloured by its own iso value on the active ramp (`mapColor(value)` normalised to [min,max], so Invert applies), lit from two sides with `0.70+0.34|N·L|`, and drawn by `OFSurfaceRaster` with 2x supersampling when the total triangle count is ≤16,000 (1x otherwise) and a z-buffer. `OPACITY` is passed as alpha; below 1.0 the rasteriser blends, but the z-buffer does not sort semi-transparent triangles (overlapping translucent surfaces may not composite). Cell edges are not drawn in Contour/Vectors.
- In 2D thin meshes the iso-surfaces are thin sheets cutting through the cell layer and read as iso-lines; in 3D they are iso-surfaces; the faceting/stepping comes from the cell-level tetrahedralisation, not from smoothing.
- The legend subtitle is `t = 0.5 · Contour ×4 · Cool to Warm` (with `(inverted)`). `DATA` is disabled because Contour always uses Point Data. Verified: 2D damBreak `alpha.water` 4 levels; 3D cavity `U` magnitude 4 levels; `LEVELS=1` shows the ISO slider and a value of 1.954 on the test field.

![Contour on damBreak](images/mesh_scene_contour.png)

*2D `damBreak`, `alpha.water` at t = 0.5 s, Contour with LEVELS = 4 and OPACITY = 100%: iso-lines through the 2D cell layer; `DATA` is greyed out; legend `t = 0.5 · Contour ×4 · Cool to Warm`.*

![3D Contour](images/mesh_scene_contour_3d.png)

*3D `cavity3D`, `U` magnitude at t = 0.1, Contour with LEVELS = 4: four iso-surfaces coloured by their own iso values; the cell-level tetrahedral decomposition gives the faceted look.*

#### Vectors

- `ofGlyphCells(mesh, cellVectors, centers, targetCount)` picks cells by spatial binning: 2D bins for thin meshes (min bbox extent < 0.08×max) or 3D bins otherwise; one cell per occupied bin, preferring the largest |v| (ties: lower cell index); bin counts scale with the domain extents so their product is tuned to the target. Selection is deterministic and sorted.
- `ofVectorGlyphs()` builds each arrow from a 3-sided prism shaft and an 8-segment cone head (24 triangles per arrow), centred on the cell centre with `tip = center + dir×L/2`. The scene pre-compresses magnitudes with a square root, so `L = spacing×1.6×SCALE×sqrt(|U|/max|U|)`; `head = min(0.26×spacing, 0.55L)` and `shaft = min(0.085×spacing, 0.45×head)`; `spacing` is `sqrt(area/cells)` in 2D and `cbrt(volume/cells)` in 3D (`ofTypicalSpacing`).
- `DENSITY` 1–10 (default 5) sets the target to `80 + 60×density` arrows (140–680); the actual number depends on the mesh and occupied bins (379 on damBreak at the default). `SCALE` maps 20–500 % to 0.2×–5.0× (default 300 % = 3.0×); `OPACITY` is 0–100% and applies to arrows.
- The base field stays visible in the selected Point/Cell mode but is drawn at 40% brightness; arrows are coloured by the active scalar (|U| by default, or the selected X/Y/Z component) on the active ramp with the dark end lifted (`0.92×c + 30`), lit with `0.80+0.32|N·L|`, and drawn after the base field (the z-buffer sorts arrows only). Arrow opacity below 1.0 is not sorted against other arrows.
- Vectors requires a vector field: choosing Vectors while a scalar field is active is refused and a toast explains the requirement. Switching to Vectors closes Slice/Clip/Plot; arrows can overlay Wireframe and Shape only.
- Verified: 2D damBreak `U` at t = 0.5 (DENSITY 5, SCALE 3.0×; wind/vortex structure visible) and 3D cavity `U` at t = 0.1 (recirculation clearly visible).

![Vectors on damBreak](images/mesh_scene_vectors.png)

*2D `damBreak`, `U` at t = 0.5 s, Vectors with DENSITY = 5, SCALE = 3.0×, OPACITY = 100%: arrows at cell centres over a 40%-dimmed base field; legend `t = 0.5 · Vectors · Cool to Warm`.*

![3D Vectors](images/mesh_scene_vectors_3d.png)

*3D `cavity3D`, `U` magnitude at t = 0.1, Vectors (DENSITY = 5, SCALE = 3.0×, OPACITY = 100%): the lid-driven recirculation is visible; the base field is dimmed to 40%.*

**Performance** (`tests/field_display_check/selftest.log`): on real damBreak (2,268 cells) 5-level iso takes 5.88 ms for 4,196 triangles, glyph generation 399 arrows / 9,576 triangles takes 3.90 ms, `ofGlyphCells` 0.17 ms; `readMesh` is 88 ms including I/O. On a synthetic 2,268-cell layer, 4-level iso 4.83 ms (2,452 triangles) and glyph target 400 (400 arrows / 9,600 triangles) 5.40 ms. The self-test reports **317 checks / 0 failed**; `images/` holds `iso_surface_preview.png`, `contour_glyphs_preview.png` and `glyphs_3d_preview.png`.

### Parallel cases (`processor0…N`)

`OFCaseSource` (`ofcasesource.*`) resolves the active layout for a case directory. When `processor*` directories exist and their newest readable field time is newer than the root's (or the root has no results/mesh), the Mesh Scene reads the decomposed case the way ParaView does:

- `OFMeshReader::readMesh()` merges every `processorN/constant/polyMesh`: vertices and face indices are offset, `owner`/`neighbour` cell ids are shifted by the accumulated cell count, patches with the same name are concatenated, and processor-internal patches (`procBoundary*`, type `processor` / `processorCyclic`) are dropped. `neighbour` is stored as a full-length array with `-1` for boundary faces. `OFMeshData::parallel` / `processorCount` record the result.
- `OFFieldReader` reads each processor's file at the requested time and concatenates `internalField` values in processor order (the same order as the merged cells). A field that is `uniform` on some processors and `nonuniform` on others — common at t = 0, where `decomposePar` writes `uniform 0` for dry blocks of `alpha.water` — is expanded using that processor's owner cell count (cached from `constant/polyMesh/owner`). If all processors are uniform the merged field stays a single value. A processor with missing/binary data aborts the read with a `processorN: …` message.
- The HUD and status bar report `parallel ×N`; the status bar counts the merged mesh (e.g. 2,268 cells · 9,266 faces · 5 patches for the 4-processor damBreak). `WbCase::scanCase()` reads initial fields and time directories from `source.timeRoot`, so the Simulation tree's Fields and Latest time follow the processor results too.
- When reconstructed root results are at least as new as the processor results, the serial layout is used again. Detection uses only the newest field time in the root and processor0.

![Parallel fields](images/field_parallel.png)

*`damBreak-parallel` (4 processors, results only in `processor*`): merged `alpha.water` at t = 0.05.*

### Time controls and Lock time

The TIME row drives the field's time directories: `|◀` jumps to the first, `◀` steps back one, `▶/⏸` plays/pauses (every 450 ms, looping from the last directory to the first), `▶` steps forward one and `▶|` jumps to the last; the combo selects a directory directly, the 0-based frame spin box accepts a frame number, and `max is N` shows the last valid index (time count − 1). Each change calls the same `loadSelectedField()` used before, so colours, legend, HUD time, Contour/Vectors geometry and the field range follow. Playback stops when the field changes or is cleared, when the scene is hidden (tab switch, hideEvent), when the mesh reloads or fails, when the selected field disappears during a live refresh, while an animation export runs, and whenever **Lock time** is engaged. The play button is disabled when the field has a single time directory; first/previous are disabled at the first frame, next/last at the last.

**Lock time** freezes the current time (`m_lockTime`; button reads `Time locked`, is checked and highlighted): the time combo, all five transport buttons, playback and the frame spin box are disabled and playing stops (`setTimeLocked()` → `stopPlayback()` → `updateTimeControls()`). During live refresh the current time is kept while the field/time list and `max is` update; if the current time directory disappears, the selection falls back to the latest available. Switching fields while locked keeps the same time when the new field has that directory, otherwise the latest. Unlocking re-enables everything. Lock time does not block field/display/Contour/Vectors changes, legend edits or snapshot/animation; it is independent of Lock view, per scene, and resets on a new or cleared case.

Verified: `◀` from 0.5 → 0.45 with frame 9 and `max is 10`; while locked, adding a 0.55 directory kept TIME at 0.5 and updated `max is` to 11; after unlocking, `▶|` moved to 0.55; deleting 0.55 returned to 0.5 with `max is 10`. There is no playback speed control in v3.8.

### Slice and Clip

`OFPostGeometry` (`ofpostgeom.*`) builds cell topology once per mesh from `owner`/`neighbour` (cell→faces, unique-vertex bounds and centroid). The toolbar **Slice** and **Clip** actions open the fourth row of the field data bar (only while active). Both work on the **Field** representation only: switching DISPLAY to Contour or Vectors closes Slice/Clip and Plot and disables their buttons; selecting Slice/Clip while in another representation first switches back to Field (`setPostMode()`).

- **AXIS** selects X / Y / Z; **POS** maps a 0–1000 slider onto the mesh bounds and prints the actual coordinate; **Invert** (Clip only) keeps the opposite side; **Close** returns to the normal boundary view.
- **Slice** calls `OFPostGeometry::slice()`: for each cell whose bounds contain the plane, it intersects the cell's face edges with the plane (vertices lying on the plane included), deduplicates points, orders them around the centroid in the plane and emits a polygon. The plane is computed per cell, so it also works across processor boundaries in a merged mesh. When the plane coincides with a mesh face, both adjacent cells would emit the same polygon; the cell on the lower side is kept, with a fallback to the upper side at the domain's lower bound.
- **Clip** calls `OFPostGeometry::clip()`: the cut surface is exactly the slice at that plane, and every boundary face whose owner cell is on the kept side is clipped by the plane (Sutherland–Hodgman against one axis-aligned half-space). Only faces belonging to visible patches are eligible, so hidden boundaries and processor-internal faces never appear; internal faces are not drawn because the cut surface covers the plane.
- Cut polygons and clipped boundary polygons are rendered with the same perspective projection and lighting as the normal mesh, coloured from the active field/component. In **Cell Data** mode each polygon uses the owning cell's colour (`m_fieldCellColors`); in **Point Data** mode `paintPostPointData()` interpolates each vertex between the Point Data values of its source cell edge (`OFPostSample{a, b, t}`) and feeds the triangles to `OFSurfaceRaster` with the same lighting, so cut surfaces and clipped walls look as smooth as the boundary field. They respect Wireframe and Shape only; Slice/Clip require an active field (a toast explains otherwise). Geometry is rebuilt only when the axis, position, invert flag, hidden patches or mesh change; time/component changes merely recolour.
- The legend subtitle is `t = 0.5 · SLICE Z = 0.0073 · Point` or `t = 0.5 · CLIP X = 0.05 · Point · inverted`: it carries the time, the plane, the data mode (`Point` / `Cell`, shortened) and `inverted` for an inverted Clip; the preset name is not shown in plane mode. 2D cases benefit from the auto +Z camera (a Z slice at mid-depth is a full planar heat map); 3D cases show the plane in perspective.
- Verified in Point Data on 2D damBreak (t = 0.5, Slice Z = 0.0073, Clip X = 0.292) and 3D cavity (t = 0.1, `U` magnitude; Slice Z/X, Clip X and Invert). In Cell Data the previous flat-colour behaviour is unchanged.

![Slice](images/field_slice.png)

*`SLICE Z = 0.05` on the 3D cavity case (`U` magnitude).*

![Clip](images/field_clip.png)

*`CLIP X = 0.05`: kept X ≤ 0.05 half plus cut surface. **Invert** keeps X ≥ 0.05 ([image](images/field_clip_invert.png)).*

![Slice with Point Data](images/field_point_slice.png)

*2D `damBreak` at t = 0.5 s, **Point Data** Slice Z = 0.0073: the cut plane is interpolated at vertices and lit; legend `t = 0.5 · SLICE Z = 0.0073 · Point`.*

![3D Point Data](images/field_point_3d.png)

*3D `cavity3D` (1,000 cells, 3,300 faces) with `U` magnitude at t = 0.1 in **Point Data**, ISO view with the bottom view bar; legend `t = 0.1 · Point Data · Cool to Warm`.*

![3D Point Data slice](images/field_point_3d_slice.png)

*`SLICE Z = 0.05` on the 3D case in Point Data: legend `t = 0.1 · SLICE Z = 0.05 · Point`; the cut plane is smooth across cells.*

![3D Point Data clip](images/field_point_3d_clip.png)

*`CLIP X = 0.05` in Point Data: clipped original walls and cut surface are interpolated at vertices; legend `t = 0.1 · CLIP X = 0.05 · Point`. **Invert** keeps X ≥ 0.05 and adds `inverted` ([image](images/field_point_3d_clip_inverted.png)).*

### Plot over Time

**Plot** (Field representation only; disabled in Contour/Vectors and closed when switching to them) opens a non-modal `OFPlotDialog` (`ofplotdialog.*`, pure Qt Widgets, self-painted):

- On open, the scene reads the active field at every time directory in which it exists and computes the scalar component's Min / Mean / Max over all cells. These become three `OFPlotSeries` (blue / green / red); the dialog draws a titled chart with 1/2/5×10ⁿ ticks, grid, legend, X "Time" / Y "Value", and handles empty or all-NaN data with a "No data" state.
- While the dialog is open the scene enters probe mode (cross cursor). Clicking the mesh picks the owner cell of the nearest visible boundary face (projected face centroid within a tolerance scaled to the viewport); clicks that miss the mesh still orbit. The probe cell's value at every time is then read and appended as an amber `Probe (cell N)` series, the subtitle changes to `probe cell N (owner of the clicked face)`, and a crosshair with a `probe · cell N` chip is painted in the scene (also in Slice/Clip views). Moving the probe is a new click.
- **Export CSV…** writes UTF-8 (no BOM, LF) with `# field:`, `# title:`, `# subtitle:` comments, a `time,Min,Mean,Max,Probe (cell N)` header and the union of sampled times (missing/NaN cells empty). The footer reports the exported file.
- The plot is a snapshot: changing the field or vector component closes the dialog, and playback does not recompute the curves. Closing the dialog clears the probe. CSV/plot values are ASCII-read cell statistics, not a validated quantitative post-processor.

![Plot over Time](images/plot_over_time.png)

*Min / Mean / Max plus a probe curve for `U` magnitude on the 3D cavity case.*

![Probe marker](images/plot_probe_marker.png)

*Probe cell 61 marked on the mesh and confirmed by a toast.*

### Field animation export

**Animation…** opens a small dialog:

| Option | Meaning |
|--------|---------|
| Format | **Animated GIF** (`.gif`) or **PNG frame sequence** (`.png`) |
| Frames | read-only count of the time directories used; at least two are required |
| Delay per frame | GIF only, 20–2000 ms (default 250), rounded to GIF centiseconds (min 20 ms) |
| GIF width | GIF only, 320–1920 px (default 960); frames are downscaled proportionally, never upscaled |
| Loop forever | GIF only, writes a NETSCAPE2.0 loop-0 extension when checked |
| Output | path; Browse… uses a native save dialog with the matching filter |

**Animation…** now sits at the end of the DISPLAY row (disabled when no field is active). Export hides the field display bar (including the plane row) and the boundary list so the captured frames contain the scene, HUD, colour bar, toolbar, view cube and axes; the temporary Plot probe and toast are excluded, while the HUD, legend and toolbar are retained as documented. Lock time / Lock view do not block export and the frame is taken with the current DISPLAY representation. For every time directory it selects the time (which loads the field), paints and grabs the whole scene widget, then restores the original time, overlays and selection. A cancellable progress dialog is shown; failures remove partial PNG frames and report the error. PNG frames are written next to the chosen `.png` as `<stem>_0001.png …`. GIFs are encoded in-process by `OFGifWriter` (`ofgifwriter.*`): GIF89a, per-frame local 256-colour median-cut palette, 9–12 bit LZW with dictionary reset, full-canvas opaque frames, `QSaveFile` atomic write. No ffmpeg or Pillow is required at runtime. Field-catalogue polling is skipped while an export is running; with Point Data the whole scene is re-rasterised for every frame.

![GIF frame](images/field_animation_frame.png)

*A frame from the exported GIF (960×558, 250 ms/frame, looping).*

## Properties and Run Setup

Both pages live in the left Workspace dock and are opened on demand, so the 3D scene and editor keep the full right-hand width. Use **VIEW › Properties** (or the inspect commands such as Mesh Info / Regions / Fields / Latest Results) to show Properties, and **RUN › Run Setup** or **VIEW › Run Setup** to show Setup. Selecting a node in the Simulation tree updates the Properties content; switch to the Simulation tab to pick another node.

- **Properties** is context-sensitive to the selected tree node. Available views include case summary, geometry, blockMeshDict, mesh statistics, solver, turbulence, transport, discretisation, linear solvers, regions, individual patches, fields, an individual field, run readiness, controlDict, decomposition, latest results and logs. Actions open dictionary/field files in the editor, select another node, or start a run with the appropriate preflight.
- **Setup** is the solver/resource and workflow form. It contains:
  - Application combo (16 v2606 solvers) with a one-line description;
  - Parallel run + cores. Cases with an existing `processor0/` default to parallel using the current `decomposeParDict` count; otherwise serial is the default and checking Parallel run automatically ticks Decompose/Reconstruct;
  - Start from, end time, time step, write interval;
  - Workflow checkboxes: Generate mesh, Check mesh, Decompose, Solve, Reconstruct, Post-process;
  - a live command preview for both “Run workflow” and “Run solver only”. `refreshCaseInfo()` updates only the disk-derived state (solver description, availability, preview) on Apply / refresh / run end; it does **not** reset the six workflow checkboxes and reads application/parallel/time back only while the panel is not dirty. `dirty` is cleared when a case is opened or closed, the auto-ticked Generate mesh clears once a mesh exists, and after Apply the status bar reads `Settings applied. Review the command preview, then start.` Verified: unchecking Check mesh and ticking Post-process, then Apply and a full refresh, kept the preview at `icoFoam` + `postProcess -latestTime`.

### Explicit writes

Only **Apply to dictionaries** changes case files:

1. numeric checks (`endTime > 0`, `deltaT > 0`, write interval ≥ 1, non-empty application);
2. `system/controlDict` entries `application`, `startFrom`, `endTime`, `deltaT`, `writeInterval` are updated in place via atomic `QSaveFile`;
3. `system/decomposeParDict` gets `numberOfSubdomains` = cores (or 1 when serial) and `method scotch` if no method entry exists; a minimal dictionary is created if the file is missing;
4. the case is rescanned and the UI refreshed — the workflow checkboxes and unapplied edits in Run Setup are kept (`refreshCaseInfo()`).

If Run Setup has unapplied edits when Run Solver or Run Workflow is clicked, a dialog offers **Apply and run**, **Run with case files**, or **Cancel**. “Run with case files” uses the files on disk for `controlDict` and ignores panel-only time edits; workflow steps and the chosen application are still used for the command queue.

### Dockable output console

The console is a `QDockWidget` (`WbConsoleDock`, title `Console`) hosting `WbConsole`, not a fixed splitter pane. It is hidden at startup and after **Reset layout**, docked at the bottom. Because the `QMainWindow` corners assign the left dock area to the left, a bottom-docked console spans **only the central workspace** (Mesh Scene / editor tabs), starting at Workspace's right edge; Workspace itself is a full-height, chrome-free left dock (`WbWorkspaceDock`, no title bar, not draggable or closable). The status-bar **Console** button, **Ctrl+\`**, **RUN › Output** or **VIEW › Output** shows it; starting any solver, workflow or single command calls `showConsolePanel(true)` so output is visible, and the status-bar toggle reflects the visible state (including when the dock is closed from its own title bar or the console's hide button). When shown, `showConsolePanel()` resizes the dock: about 420 px wide when docked left or right, `clamp(24% of window height, 180, 320)` px high when docked top or bottom; a floating dock is raised and activated, and the command input receives focus on the next event-loop turn. Measured UIA on a 1920×1020 window: `WbWorkspaceDock [0,73,425,911]`, `WbConsoleDock [426,747,1493,237]`.

Drag the dock's title bar to another side (left / right / top / bottom) or tear it off to create a free-floating top-level window; double-click the title bar to float/re-dock (Qt's default floating button also does this). `workbench/consoleFloating`, `consoleDockArea` and `consoleFloatingGeometry` are saved to the user INI on close and restored at the next start; the dock still starts hidden, and selecting **Console** shows it at the saved dock area or floating geometry. `workbench/outerSizes` now stores a single Workspace width (old two-value entries use the first) and is applied via `resizeDocks()`. **Reset layout** un-floats the dock, puts it back at the bottom and hides it, shows Workspace at 380 px and selects Simulation. A floating console is a separate top-level window, so it is not captured by screenshots of the main window and does not resize with it. This round's CUA run checked the bottom-docked console and its UIA bounds; floating and side-docked console states were not re-captured (v3.7 mechanism unchanged).

The console behaves like a terminal surface: clicking anywhere on it — log viewport, header labels, background or input-bar padding — focuses the command line (`WbConsole::mousePressEvent` plus an event filter on the log viewport). Left-click on the log is consumed while the input is enabled; **Shift+drag** is passed through so log text can still be selected and copied. While a command runs the input is disabled, so the log keeps its normal selection behaviour. Run/Stop/Save/Clear and the icon buttons use `Qt::NoFocus`, so clicking them never steals keyboard focus and focus is returned to the prompt afterwards. Clicking elsewhere in the workbench or another application hides the completion popup.

**Large output and stop.** Raw worker output is buffered and flushed by a 16 ms timer / at most 1,000 lines per batch (`appendRaw`); the document is edited with a single cursor, same-colour runs are merged and the block cap is 5,500, so the previous per-line `remove(0, n)` (O(n²)) is gone. Read-only logs disable undo, `setProgress` de-duplicates updates, and `appendLog` / `flushRaw` / `plainText` / `clearLog` drain pending text first. Offscreen measurements on a synthetic 60k-line / 4.32 MB solver log: 4 KB chunks **26.2 s → 6.6 s**, 512 B chunks **22.0 s → 5.7 s**, a single big synchronous `appendRaw` **11.3 s → 16 ms** (full render about 6.5 s); 349 KB / 4,400 lines **1.20 s → 0.28 s**; 11/11 semantic checks pass. Stop is now delivered over the worker stdin pipe (see [Stopping](#stopping)).

### Command-line Tab completion

The console command line asks `WbCommandReference` and the open case directory for candidates:

| Cursor position | Candidates |
|-----------------|------------|
| command position (start, after `;`, `\|`, `&`, `(`, or an env assignment) | 69 commands: utilities, classic solvers, Allrun helpers and shell built-ins |
| after `-` | that command's flags plus the shared OpenFOAM flags, each with a short description (`-case`, `-parallel`, `-latestTime`, `-overwrite`, `-allGeometry`, …); shell built-ins only offer their own flags |
| after `-case`, `-wd`, `-dict`, `-time`, `-hostfile`, `cd` | folders or files from the case directory (relative paths such as `0/U`, `constant/`, `../other/` are supported); `-case` and `cd` list folders only |
| after `mpirun`, `mpiexec`, `foamJob`, `runApplication`, `runParallel` | option flags, then command names for the application argument |
| other argument | files and folders in the case directory (folders first, with `/` appended) |

A unique candidate is inserted immediately (with a trailing space, or `/` for folders). With several candidates the longest common prefix is inserted first, then a framed popup lists matches with a coloured kind dot, monospaced token and dim description. Tab / Shift+Tab / ↑ / ↓ cycle with live preview into the input, Enter accepts and runs, Esc dismisses; clicking a row inserts it. Typing, pasting or deleting closes the popup. Candidate matching is case-sensitive first, with a case-insensitive fallback when nothing matches. Paths containing spaces are inserted verbatim (escaping is not attempted).

Commands submitted through the console restore focus to the command input when they finish, provided the workbench is still active and the user is not typing in another editor. This allows a sequence of commands to be entered without clicking the prompt again. The popup is a child overlay of the workbench window so it can extend above the short console pane without being clipped.

## Running commands

### Entry points

- **Run Solver** — runs `solver` (serial) or `mpirun -np N solver -parallel`. Parallel runs require `processor0/`; the UI explains how to decompose. A missing mesh prompts to generate it.
- **Run Workflow** — builds the ordered command list from Run Setup: `blockMesh` → `checkMesh` → `decomposePar` (when parallel) → solver → `reconstructPar` → `postProcess`. Each step runs as its own command through the runtime (a separate subshell inside the persistent worker when available); the next step starts only after the previous exits with code 0. A failure aborts the pipeline.
- **Ribbon/Inspector single commands** — blockMesh, snappyHexMesh, checkMesh, renumberMesh, decomposePar, reconstructPar, foamToVTK, postProcess, with preflight checks for required dictionaries, mesh and processor directories.
- **Console command line** — any text is executed inside the case directory via the configured runtime, e.g. `checkMesh`, `sleep 25`, `foamDictionary ...`, `ls -la`. History is available with ↑/↓.

### Run state

- Commands are queued by `WorkbenchWindow`; `WbRuntime` executes one command at a time (in the worker's subshell, or in the legacy per-command process).
- Runtime `commandStarted` is echoed with the `›` command style.
- Output is streamed as UTF-8, buffered into lines and colour-classified: `Time =` lines, solver progress, warnings, errors, `Mesh OK`, completion lines.
- For solver steps, `Time =` lines drive the progress bar against the case end time. Other steps show step-based progress.
- The console header shows the current step, elapsed time and a Stop button. Since v3.0 Stop writes `OFWB_STOP` / `OFWB_KILL` to the worker stdin; the worker signals the command's process group (`SIGTERM`, escalating to `SIGKILL` after 1.5 s) without terminating itself, so an orphaned solver in WSL is avoided and the next command can run immediately; the `stop()` call no longer launches `wsl.exe` and returns in about 0 ms, and `stop → finished` takes about 10–29 ms. See [Stopping](#stopping).
- On completion `finishRun()` rescans the case once; the last step no longer performs an intermediate full refresh, and intermediate steps rebuild the simulation tree/scene only when `scanCase` actually changed (no-op steps such as `checkMesh` do not re-read mesh/fields). After blockMesh or snappyHexMesh the scene is fitted automatically; on failure the console is surfaced for debugging.
- **Read-only Console commands skip reloads.** A successful command consisting only of `echo`, `pwd`, `ls`, `cat`, `head`, `tail`, `grep`, `wc`, `env`, `printenv`, `which`, `type`, `date`, `cal`, `uptime`, `whoami`, `id`, `uname`, `hostname`, `ps`, `df`, `du`, `stat`, `file`, `realpath`, `readlink`, `dirname`, `basename`, `true`, `false`, `test`, `sleep` or `foamListTimes` (composable with `;`, `|`, `&`) does not trigger `scanCase` / Files / scene reloads. Redirects (`>` `<`), command substitution (`$(` / `${`), backticks, newlines, `env <cmd>`, `foamListTimes -rm`, `date -s`, `hostname NAME`, `file -C` and similar are conservatively excluded; every non-read-only Console command, and any failed or stopped run, keeps the full refresh. Verified: `echo hello-audit` and `foamListTimes` left `p` + Contour + the selected time untouched; `echo probe > audit_probe.txt` fully reloaded (Contour back to Field).
- **Quiet refresh vs. full reload.** A successful run whose last step is not `blockMesh` / `snappyHexMesh` / `renumberMesh` (solver alone, solver + postProcess/reconstruct workflow, single `checkMesh`) uses *quiet refresh*: the scene re-reads the field catalogue and current field values only and **keeps the camera, Lock time / Lock view, representation (Field/Contour/Vectors), Slice/Clip and hidden boundaries**. Workflows ending in a mesh step, other single commands, non-read-only Console commands, failures, stops, **F5** and **Clean time dirs** still do a full `setCase` and reset the view. Verified: on lidDrivenCavity an `icoFoam` + `postProcess` workflow (about 9.6 s) finished with `p` still in Contour, time at 0.5 (`max is 5`) and the workflow checkboxes preserved. The F5 log line is `Case refreshed — mesh and case data reloaded.`
- Static precompiled `QRegularExpression`s, single-`remove` progress parsing and `sameCaseInfo()` comparison avoid repeated work between steps; six command IDs without producers (`openFvSchemes` / `openFvSolution` / `openTransport` / `openDecompose` / `openTurbulence` / `openSnappy`) were removed.

### v2606 command catalogue

| Command | Default args | Category |
|---------|--------------|----------|
| `blockMesh` | — | Mesh |
| `snappyHexMesh` | `-overwrite` | Mesh |
| `surfaceFeatureExtract` | — | Mesh |
| `checkMesh` | — | Mesh |
| `renumberMesh` | `-overwrite` | Mesh |
| `topoSet` | — | Prepare |
| `setFields` | — | Prepare |
| `createPatch` | `-overwrite` | Mesh |
| `decomposePar` | — | Parallel |
| `reconstructPar` | — | Parallel |
| `postProcess` | `-latestTime` | Post |
| `foamToVTK` | `-latestTime` | Post |
| `paraFoam` | — | Post |

The ESI v2606 source tree has no `foamRun`; classic solver executables are offered instead. `WbCatalog::pipelineCommands()` adds `decomposePar` automatically when a parallel solver is requested without ticking Decompose.

## Runtime bridge

`WbRuntime` supports two backends:

- **Wsl** — Windows: `wsl.exe -d <distro> -- bash --noprofile --norc` for the persistent worker, or `wsl.exe -d <distro> -- bash <temp runner script>` for the legacy path;
- **LocalShell** — Linux/macOS or a configured local bash: `<shell> --noprofile --norc` for the worker, or `<shell> <temp runner script>` for legacy.

Two execution strategies exist for both backends. The default is the **persistent command worker**; the **legacy** one-process-per-command path is kept as an automatic fallback and can be forced for benchmarking. On the legacy path the runner script sources the configured OpenFOAM bashrc (failing loudly if it cannot), changes into the runtime path of the case and evaluates the command string, using a temporary script instead of forwarding a multi-line command through shell quoting. On Windows, absolute drive paths (`D:\case`) are mapped directly to `/mnt/d/case`, avoiding a separate `wslpath` process before every command; UNC and other unusual paths still go through `wslpath -a -u` with the `/mnt/<drive>` fallback. Both paths run commands in their own process group and stop them through a pidfile.

### Automatic discovery in WSL

On Windows the workbench runs commands directly through `wsl.exe`; there is no need to open a terminal. When no verified runtime is saved, startup calls `WbRuntimePanel::startDetection(false)`, which works on a background thread:

1. `WbRuntime::listDistros()` runs `wsl.exe -l -q` (with a legacy fallback) and yields the installed distributions.
2. Each distribution is searched for an OpenFOAM bashrc. Standard v2606 locations under `/opt/openfoam2606` and `/usr/lib/openfoam/openfoam2606` are checked first, then `~/OpenFOAM/OpenFOAM-v2606`, `~/OpenFOAM/openfoam2606`, `/opt/openfoam*`, `/usr/lib/openfoam/*` and finally `~/OpenFOAM/OpenFOAM-v*`. A previously saved bashrc is tried first for the saved distribution.
3. `WbRuntime::autoDetectBashrc()` writes a small temporary script and runs it with a non-login `bash`; this avoids both slow login profiles and `wsl.exe` re-parsing loops passed through `bash -c`.
4. `WbRuntime::probeConfig()` sources the candidate bashrc and checks `blockMesh`, `checkMesh`, `snappyHexMesh`, `decomposePar`, `simpleFoam` and `icoFoam`. It reports `OFWB_PROBE_OK` only when `blockMesh` is on PATH. The probe timeout is 30 s, the bashrc scan allows 20 s, and the whole scan is bounded so a cold or broken WSL cannot hang the UI.

The first call may wake a cold WSL VM (roughly 9–12 s here); later scans are much faster. A configuration is saved with `configured=true` only after a successful probe. If nothing is found, the badge reports **OpenFOAM not detected**, the status card explains the failure, and the user can edit the bashrc and use **Test & apply**.

The runtime settings live in the left **Runtime** sidebar tab (not a modal dialog): a status card, WSL distribution combo, bashrc field, display name, **Auto-detect** and **Test & apply**. A manual test that fails keeps the previously working connection and reports the error. The runtime chip at the right of the top strip, **File › Runtime**, Run Setup's **Configure** and the command palette all switch to this tab. A previously verified configuration is reused on the next launch without probing; **Auto-detect** forces a fresh scan.

![Runtime panel](images/runtime_panel.png)

*Left Runtime tab after connecting to the real OpenFOAM v2206 installation in WSL; the status card, detected bashrc and display name stay in one place.*

The test shim under `tests/mock-openfoam` exposes `blockMesh`, `checkMesh`, solvers and utilities to exercise this bridge without a real OpenFOAM installation. It prints a mock banner and writes no fake field results; blockMesh only recognises the 20×20×1 cavity seed. Never point production work at the shim. On the test machine, real end-to-end runs were also verified against an installed OpenFOAM v2206 in WSL; v2606 paths are preferred whenever present.

### Persistent command worker

`WbRuntime::warmUp()` starts one long-lived `wsl.exe -d <distro> -- bash --noprofile --norc` (or a local POSIX `bash --noprofile --norc`) and keeps its stdin open. The bootstrap sources the configured OpenFOAM bashrc exactly once, prints a READY sentinel carrying the worker pid, enables job control with `set -m`, and then loops on `IFS= read -r line`. The worker itself never runs a solver. `warmUp()` is called when the window is constructed with a saved runtime, when runtime state changes (auto-detection or **Test & apply**) and defensively at the start of each run; calls are idempotent. Changing the backend, distro, shell or bashrc changes the worker key and restarts the worker; if a worker-managed command is still running, the restart is deferred until it finishes.

**Wire protocol** (all sentinels are ASCII RS `0x1e` wrapped, so solver output cannot be mistaken for framing):

```
worker -> host   \036OFWB_READY:<pid>\036         bashrc loaded, loop running
                 \036OFWB_BOOT_FAIL\036          bashrc source failed, exit 127
host -> worker   OFWB_EXEC <runId> <pidfile> <base64-script>\n
worker -> host   \036OFWB_BEGIN_<runId>\036       child process group created
                 <raw command stdout+stderr bytes>
                 \036OFWB_END_<runId>:<rc>\036    wait() returned rc (143 = SIGTERM)
```

- Each command is a base64-encoded bash script built by `buildWorkerScript()` (change into the case path, trap/remove the pidfile, evaluate the command, no bashrc re-source). The worker decodes it with `base64 -d` / `-D`, evaluates it in a background subshell `( eval "$script" ) </dev/null 2>&1 &`, writes `$!` to the pidfile immediately after the fork, waits, removes the pidfile, terminates anything left in that process group, and prints END with the subshell's exit code. Command stdin is `/dev/null`; stderr is merged into stdout so ordering is preserved.
- The worker's own stderr is read on a separate channel, capped at 4 KB and discarded, so bash job notifications (`[1]+ Terminated …`) never leak into command output.
- Commands are written only after READY has been observed, so bash's parser cannot read ahead into command traffic. The boot timeout is 30 s (cold WSL starts can exceed 10 s); a command issued before READY does not wait — it takes the legacy path.
- **Stop signalling (v3.0).** While a worker command runs, the worker also listens on stdin for `OFWB_STOP` / `OFWB_KILL`; `stop()` writes one line instead of spawning `wsl.exe` and a helper script. Measured: the synchronous `stop()` call **171–184 ms → 0 ms** and `stop → finished` **170–194 ms → 10–29 ms** (10–32 ms inside functional runs); a command that ignores SIGTERM still gets the 1.5 s grace before SIGKILL (1837 → 1512 ms). The pidfile helper remains only as a fallback when the worker itself is unresponsive; the legacy fallback path is unchanged.
- A worker command killed by a signal reports exit code 128+sig (`143` for SIGTERM, `137` for SIGKILL) with `crashed=false`; the workbench treats a user Stop through its own `m_stopRequested` flag. Worker death mid-command reports `finished(-1, true)` with `OFWB_ERROR: Command worker terminated unexpectedly`, and the next command falls back to legacy while a new worker boots.

**Fallback and recovery.** The legacy one-`wsl.exe`-per-command path is used whenever the worker is not usable: not ready yet (cold WSL, first command too early), boot failed or cooling down (a 15 s cooldown after a boot failure or timeout), the worker process exited, the backend is a Windows "local shell" (e.g. Git Bash, where a POSIX process group cannot be signalled reliably), or the worker does not acknowledge a command within 6 s (it is then discarded and the command replayed through legacy). `OFWB_RUNTIME_LEGACY=1` forces the legacy path as an emergency switch or for like-for-like benchmarking. The legacy path creates one temporary runner script per command, redirects stdin from `/dev/null`, and uses a pidfile plus kill script so `stop()` terminates the process group too — the v3.7 rewrite also fixed the old implementation's failure to kill the Linux process group (its stop left a `sleep 30` alive on the test WSL build).

**Diagnostics.** Read-only accessors expose worker state: `isWorkerReady()`, `workerMode()` (`disabled` / `unavailable` / `available` / `booting` / `ready` / `running` / `boot-failed`), `workerError()` and `lastRunUsedWorker()`. Setting `OFWB_RUNTIME_DIAGNOSTICS=1` in the process environment **before launching the workbench** makes `run()`/`warmUp()` emit one-line notes through the normal console output: `[worker] ready pid=… after … ms (bashrc=…)`, `[worker] dispatch via=worker run=… pid=… (mode=…, warmup_age_ms=…)`, `[worker] dispatch via=legacy run=… (worker ready=…, mode=…, warmup_age_ms=…, error=…)` and `[worker] boot failed: …`. It is off by default so normal output stays clean. `OFWB_RUNTIME_LEGACY=1` selects the legacy path without any configuration change. Both variables are read with `qgetenv()` by the workbench process, not typed into the console, for example:

```powershell
$env:OFWB_RUNTIME_DIAGNOSTICS = "1"; .\release\OpenFOAMworkbench.exe
```

**Measured latency** (`tests/runtime_worker_check/`, the same `WbRuntime` compiled into a QCoreApplication harness, warm WSL, n = 7, `run()`→`finished`; logs in `results/`):

| Command | Worker, final run median [min–max] | New code, forced legacy | Frozen pre-worker implementation |
|---------|-------------------------------------|-------------------------|----------------------------------|
| `echo hello` | **21 ms** [19–22] (earlier run 15 [13–17]) | 1035 ms (earlier 806) | 768 ms (earlier 845) |
| `pwd` | **17 ms** [16–21] (earlier 13) | 885 ms (earlier 1018) | 703 ms (earlier 785) |
| `ls system \| head -3` | **22 ms** [21–27] (earlier 21) | 738 ms (earlier 805) | 713 ms (earlier 887) |

A re-run by the lead on the final build measured 22 / 19 / 23 ms for the same three commands (13 bench checks passed), consistent with the 15–23 ms range across runs.

Worker readiness: `warmUp()`→READY measured 15.9 s on a cold WSL and about 0.7–1.2 s on a warm WSL (1,234 ms in the final bench run; one slower run took 2.3 s). In the cold-start scenario (`--mode=cold`), the `echo` dispatched at t = 10 s went via legacy and took 5.97 s because WSL itself was still booting; READY arrived at 15.9 s and the next `echo` took 21 ms. A warm scenario saw READY at 0.72 s and both echoes via the worker (47 ms, 14 ms). The first command after a cold start may therefore still take the legacy path (roughly 0.8–6 s in practice); later commands use the worker.

In the release application (warm WSL, damBreak), reading the UI 100 ms after pressing Enter showed `Completed` for `echo …` in 3/3 consecutive attempts, whereas the old build needed about 0.8–0.9 s under the same conditions. `foamListTimes -latestTime` returned `0.5`; `sleep 20` displayed the running timer, and Stop produced `Stopped by user` within about 1.6 s with the process group terminated, after which an immediate `echo` still completed (the worker survived).

`tests/runtime_worker_check/` covers the protocol end to end — 122 checks on the worker path, 88 with forced legacy, plus 13 / 10 bench checks and 8 for the frozen baseline: readiness and early-command fallback, quoting/UTF-8/multi-line/binary-safe output, large outputs and commands, OpenFOAM environment and real `blockMesh`/`checkMesh`/`icoFoam` on a temporary cavity copy, stop and residual-process checks, bad-bashrc fallback and recovery, worker crash recovery, deferred configuration restart, 6 s protocol-timeout replay, and destructor cleanup. Note that on the installed v2206 `runApplication` is not defined by `etc/bashrc` (source `"$WM_PROJECT_DIR/bin/tools/RunFunctions"` first) and `foamCleanCase` does not exist there. On the worker path, `$$` inside a command is the worker bash PID; `$BASHPID` is the command subshell. When a command's subshell exits, background children left in its process group are terminated so they cannot leak output into a later command; the legacy path leaves such children detached as before.

### Stopping

`WbRuntime::run()` allocates a unique pidfile under `/tmp` and passes it in the `OFWB_EXEC` line; the worker writes `$!` there right after the fork. Since v3.0 the normal worker stop writes `OFWB_STOP` (then `OFWB_KILL` after the 1.5 s grace if the command is still alive) to the worker's stdin — no `wsl.exe` launch, no temporary kill script, and `stop()` returns to the UI immediately; the worker's stdin loop is polled for these lines while `wait` is pending. If the worker itself does not respond, `stop()` falls back to the pidfile helper: a short kill script is executed via `wsl.exe -- bash --noprofile --norc <file>` (because `wsl.exe` mangles `$variables` passed through `bash -c` on some WSL builds) and signals `-PGID`; after another 1.5 s the worker is discarded and restarted with a 15 s cooldown. In the normal case the worker survives the stop, the next command runs immediately, and a stopped worker command reports exit code 143. The legacy path still uses the pidfile helper to signal the per-command group before the host process is terminated. The UI marks the run `Stopped by user` when the user requested it, regardless of the abnormal exit code.

Destroying `WbRuntime` (application exit) kills a running worker command's process group (TERM then KILL), closes the worker's stdin, kills the worker bash by pid if it does not exit, and removes legacy runner scripts, local pidfiles and any `/tmp/ofwb-*.pid` left behind.

## Command palette

`Ctrl+K` opens a frameless search popup containing:

- all 13 catalogue commands with their executable and arguments;
- workspace actions (New/Open/Sample case, Run Solver/Workflow, Run Setup, Save All, Refresh, Close Case, Open Folder, Runtime Settings — opens the left Runtime tab, Toggle Output, OpenFOAM Command Reference…, New Mesh Scene, Rename Scene…);
- recent cases that still exist;
- up to 180 files from the current case.

Tokens are matched against title, category, description and id; title matches rank higher. ↑/↓ navigate, Enter or click runs, Esc closes. The selected entry's description appears above the footer.

![Command palette](images/command_palette.png)

### Command Reference dialog

`VIEW › Reference`, `RUN › Reference` and the palette action **OpenFOAM Command Reference…** open `WbCommandReferenceDialog`. The same `WbCommandReference::commands()` catalogue that feeds Tab completion provides 69 entries across **Mesh**, **Parallel**, **Solver**, **Post**, **Utility**, **Script** and **Shell**, each with a usage line, one-line summary and useful options (WbCatalog's 16 classic solvers are included).

- Search is case-insensitive and accepts multiple whitespace-separated terms; every term must match the command name, usage, description, category or options (for example `mesh check` or `-case`). Category headings show the filtered count and disappear when empty; the counter reads “2 of 69 commands”.
- Rows are grouped in a three-column tree (Command · Usage · Description); tooltips show the full summary and option list. Enter in the search box moves focus to the first matching row.
- Double-clicking a row, or selecting it and pressing **Insert into console** (or Enter when the button is focused), closes the dialog, opens the console, fills `command ` and focuses the input. **Close** and Esc cancel.
- The footer lists the shared OpenFOAM flags; command-specific flags are visible in the usage column and in Tab completion.

![Command Reference](images/command_reference.png)

*The 69-command reference: seven categories, live search, usage/description columns and one-click insertion into the console.*

## Editing dictionaries and fields

There is no legacy wizard or second UI. All dictionary and field editing happens in the workbench's own editor tabs:

- Physics ribbon: **Turbulence** opens `constant/turbulenceProperties`, **Transport** opens `constant/transportProperties`, **fvSchemes** opens `system/fvSchemes`, **fvSolution** opens `system/fvSolution`. The same page's Boundaries & fields group opens **Velocity U** (`0/U`), **Pressure p** (`0/p`), Regions, Fields and Sync Patches.
- Geometry, Run and Properties provide direct shortcuts to `blockMeshDict`, `controlDict` and `decomposeParDict`; `system/snappyHexMeshDict` and any other case file can be opened from the Files tab in Workspace or from Properties. Scene tabs always precede editor tabs (`addMeshScene()` inserts after the last scene, `openFileByRelative()` appends editors); closing an editor never closes a scene, `Ctrl+W` closes the active editor or the current scene (with >1 scene), and `F2`/double-click/tab menu rename the scene — see [Multiple Mesh Scenes](#multiple-mesh-scenes).
- The **Files** explorer is a VS Code-style compact tree (`WbFileTree`): 23 px rows, thin SVG chevrons, rounded hover/selection; OpenFOAM-specific coloured icons distinguish fields (`file-field`, blue droplet), dictionaries (`file-dict` for `controlDict`, `fvSchemes`, `fvSolution`, `blockMeshDict`, `snappyHexMeshDict`, `*Properties`, …), polyMesh data (`file-mesh`), Allrun scripts (`file-script`), `.foam` markers (`file-foam`), code and text/logs. `0/`, `constant/` and `system/` are expanded with the case, together with their direct children; other folders (`0.orig`, numeric time directories, `postProcessing`, `sampleSets`, …) start collapsed and are **lazily loaded**: `populateFileDir()` creates them with a placeholder child, and `ensureFileChildren()` (called from the `itemExpanded` handler) reads the real children the first time the folder is expanded; empty or hidden-only folders show no expander. Expanding `postProcessing → sampleSets` lists 501 time directories (`0.00119048 … 0.99707, 1`), and expanding one time directory shows `gauge_1.vtp` / `gauge_2.vtp`. File and folder tooltips show the relative path. Clicking a chevron/folder toggles it; double-click or **Enter** on a file opens it (`QTreeWidget::itemActivated`). **No small caps:** the old 1,500-entry / depth-6 truncation has been removed; the safety limits are `kMaxFileEntries = 100000` and `kMaxFileDepth = 32`, so real cases such as the tutorial `damBreak/damBreak` (1,777 entries — 1,209 files + 568 directories — `postProcessing` holds only `sampleSets`: 501 time directories × `gauge_1.vtp`/`gauge_2.vtp` = 1,002 files) are shown completely. `QTreeWidget#WbFileTree` uses `ScrollPerPixel` with a `ScrollBarAsNeeded` vertical scrollbar and `setAutoScroll(true)`: the wheel/trackpad scroll smoothly and a normal vertical scrollbar (existing 9 px style) appears when content overflows; columns still follow the panel width and there is no horizontal scroll. **Filtering:** in Files mode, entering a filter term calls `ensureAllFilesLoaded()` first (it loads every unexpanded directory without changing expansion state), then filters recursively; files inside collapsed folders are therefore found and their ancestor chain is expanded (`gauge_2` matches 501 `postProcessing/sampleSets/<time>/gauge_2.vtp` files, about 27 rows visible at once). Clearing the filter restores the tree. **Live refresh:** `fileTreeSignature()` walks with the same generous safety limits (100,000 entries / depth 32), skipping hidden entries and a root `processor0`, and records only absolute paths — contents, sizes and modification times are never read. A `QTimer` compares the signature; `setCase()` and `refreshFilesIfChanged()` select the interval: `kFilePollFastMs = 500` for small trees and `kFilePollSlowMs = 1500` once the tree has more than `kLargeFileTreeEntries = 700` entries. Only a changed signature triggers `rebuildFiles()`; it saves and restores each expanded folder, the selected path and the vertical scroll position, loading expanded folders, ancestor chains and the selected path on demand under lazy loading, and restores `scrollPos` after layout. `setMode(Files)` checks immediately and the timer is stopped when the case is cleared. Appended log contents do not change the signature, so a running solver does not make the tree flicker or collapse folders. Verified on a temporary copy of the 1,777-entry case: with `postProcessing` and `sampleSets` expanded, `log.blockMesh` selected and the tree scrolled to the bottom, external additions `system/zzz_newDict`, `postProcessing/zzz_newProbe` and root `zzz_newRoot.txt` appeared within about 2–3 s with expansion, selection and scroll preserved; deleting them removed them with state preserved. v3.0: `setCase` skips `rebuildFiles()` when the case and `fileTreeSignature` are unchanged (expansion/selection/scroll kept) while still rebuilding the simulation tree and re-applying the filter; clearing a filter restores the pre-filter expansion, load-all happens once per filter session and switching/clearing the case drops the snapshot; polling runs only while the Files page is visible and the window is not minimised (`setMode(Files)` catches up immediately; F5/run end still refresh); the signature enumerates each directory once (`AllEntries`), reducing the 1,777-entry tutorial case from about 93–108 ms to 56–66 ms (≈ -40%) and a 189-entry sample from 6.4–7.1 ms to 3.5–3.9 ms; double-click/Enter toggles expansion once (`setExpandsOnDoubleClick(false)` plus an activation slot) and restore no longer auto-expands the direct children of a user-expanded top folder.
- Editor tabs support OpenFOAM syntax highlighting, completion, find/replace, comment toggling and saving. New or empty files under `0/`, a numeric time directory, `constant/` or `system/` are classified as OpenFOAM dictionaries immediately, so highlighting and completion work while the file is being written.
- **Context-aware completion.** `OFIntellisense::suggestionsForFile(filePath)` loads the embedded index `:/data/openfoam_intellisense.json` and returns `OFSuggestion { text, kind, detail }` entries for the current file first, followed by the shared vocabulary and a small essentials list. The generator stores keys and values separately (`files: {key: {keys, values}}`, `global: {keys, values}`), giving **59 file keys** (U, p, T, k, epsilon, omega, nut, alphat, alpha.water and other fields; controlDict, fvSchemes, fvSolution, blockMeshDict, snappyHexMeshDict, topoSetDict, setFieldsDict, createPatchDict, decomposeParDict, transportProperties, turbulenceProperties, thermophysicalProperties, dynamicMeshDict, …) and **713 shared words**. Unknown dictionaries fall back to the shared vocabulary. File keys match by basename, with `U.air` falling back to `U`; `alpha.water` and similar dotted names match exactly first.
- **Keyword settings.** `OFIntellisense::valuesForKeyword(filePath, keyword)` returns `kind == "value"` suggestions with a `detail` label (e.g. `boundary condition`, `write control`, `solver · incompressible`, `boolean`, `ddt scheme`) from the `settings` section of the JSON (per file) or `globalSettings` (only for unknown files). The generator harvests the bundled vscode-openfoam completion engine — `out/core/completions.js`, `dict.js`, `catalog.js`, `knowledge.js` (102 solvers, 161 utilities, 2,168 types) — on real v2606 tutorial files and synthetic dictionary contexts, then merges observed values from `data/keywords`. The result is 59 files / 1,040 keywords / 12,475 candidates plus 542 global keywords / 3,875 candidates in **949,689 bytes** of compact JSON. Numeric keys have no candidates; a known file never inherits another file's values for the same keyword. The generator (~3 s) and `tests/validate_intellisense_settings.py` reproduce/verify the data.
- **VS Code-style completion card.** `CodeEditor` keeps a `QStandardItemModel` of `OFSuggestion` entries plus a custom `EditorCompletionDelegate` installed on the `QCompleter` popup. Each row has a 15 px coloured kind tile (Key `K`, Value `=`, Directive `#`, Variable `$`, C++, Python, OpenFOAM, Header), the monospaced suggestion with the typed prefix highlighted, and a right-aligned kind label (or the keyword setting's `detail`); the selected row is a light-blue rounded card. The popup width is computed from the widest label + detail (360–680 px), shows up to 12 rows and uses the same card styling as the workbench. C/C++ `#include` completion uses the same model with `Header` entries.
- **Typing, Space and acceptance.** Typing one character in an OpenFOAM dictionary opens the completer (match-from-start, case-insensitive); C/C++/Python/bash keep the previous minimum of two characters and match-anywhere behaviour. Pressing **Space after a keyword** (or after `key =`) checks `openFoamValueContext()`: the line must be `key ` / `key = ` with the key being a single valid token and no `;`, `{` or `}` in the typed value. If `valuesForKeyword()` has candidates the popup lists only those values; typing further characters filters them, and the value insert replaces the whole typed value segment so multi-word values (`uniform (0 0 0)`, `bounded Gauss upwind`) are inserted whole. With a value popup open, Tab / Enter / **Space** accept the highlighted candidate; Esc closes. `Ctrl+Space` re-opens suggestions for the current word/keyword. Popups are suppressed after `//` and inside `/* … */`. Identifier scanning includes `#` and `$` so directives and variables such as `#include` can be completed too. Completion is vocabulary/knowledge-based, not a semantic validator.
- Missing files produce a clear message and are never created silently; use **New Case** or copy an existing dictionary if a case lacks one.
- The editor uses a soft light palette: blue dictionary keys, teal types and boundary conditions, ochre numbers/dimensions, terracotta strings, violet FoamFile keys/directives and slate italic comments. Bold weights were replaced by medium/demi-bold, the current line is a very pale blue, the gutter highlights the current line number and a subtle rule separates gutter from text; the completion card is white with a 1 px `#C9D4E2` border and 8 px radius. A numeric highlighting regex was also repaired in v3.5 so values such as `uniform 0.5` no longer trigger invalid-regex warnings.

The legacy v2 main window, Classic IDE, BC Studio, turbulence/schemes/snappy/dictionary wizard panels, Y+ and turbulence calculators, Run Python / Run C++ and dark theme have been deleted from the source, resources and build. Shared core components retained: `codeeditor.*`, `ofhighlighter.*`, `ofintellisense.*`, `languagedetector.*`, `linenumberarea.*`, `ofmeshreader.*` and `syncboundaries.*`.

## Extending

- **Add a command**: add a `WbCommandDef` in `WbCatalog::commands()`, map a ribbon button to a command id in `workbenchcommands.cpp`, and (for pipeline use) update `pipelineCommands()`. The palette picks it up automatically.
- **Add a solver**: append a `WbSolverDef` in `WbCatalog::solvers()`; Run Setup's combo and description follow.
- **Add a template**: add files under `src/templates/<id>/`, list them in `resources.qrc`, add a card description in `wbnewcasedialog.cpp`, and make sure the template directory contains no README (only case files).
- **Add an inspector node**: add a tree item in `wbsimulationtree.cpp` with a node id, then add a branch to `updateInspector()`. Actions for dictionaries use the `open:<relative-path>` inspector action.
- **Add an icon**: add an SVG body to `wbtheme.cpp`'s `iconBody()` table (use `R"SVG(... )SVG"` raw strings for bodies that contain `)"`), then reference it by name.
- **Add a reference/completion command**: add a `WbCommandRef` entry in `WbCommandReference::commands()` (and, for a solver, to `WbCatalog::solvers()`); the reference dialog, console Tab completion and palette action pick it up automatically. When the vscode-openfoam keyword data changes, rerun `python tools/generate_openfoam_intellisense.py` to refresh `src/data/openfoam_intellisense.json`; no manual editing of the JSON is needed.
- **Change the app icon**: edit `src/icons/openfoam-workbench.svg`, render PNGs with `tests/icon_preview`, then run `tools/make_app_icon.py --png-dir <dir> --out src/bychen.ico` (16/24/32/48/64/128/256; requires Pillow); `WbTheme::logo()` reads the same SVG resource.
- **Add a field visualisation / post-processing option**: `OFFieldReader` is independent of the scene; new readers can populate `OFMeshData::owner/neighbour` / `OFFieldData`. `WbMeshScene::refreshFieldCatalog()` / `refreshFieldCatalogLive()` and `loadSelectedField()` handle discovery, time/component selection and cell/point colouring; `OFPostGeometry` isolates cell-topology work (including `OFPostSample` source edges) for Slice/Clip; `OFSurfaceRaster` is a standalone CPU triangle rasteriser with its own test; `OFColorMaps` / `OFColorMapDialog` are independent of the scene; `OFPlotDialog` and `OFGifWriter` are standalone. `tests/editor_preview`, `tests/icon_preview`, `tests/plot_preview`, `tests/gif_writer_check`, `tests/colormap_preview`, `tests/surface_raster_check` and `tests/field_display_check` are offscreen render/test harnesses.
- **Add a field representation**: `src/offielddisplay.*` is UI-independent and returns world-space iso-surface/glyph triangles. To add a representation, add an enum value in `WbMeshScene` (`Representation`), populate `rebuildDisplayGeometry()` from `ofIsoSurfaces()` / `ofVectorGlyphs()` or a new module, add a `DISPLAY` item and contextual controls in `createFieldBar()`, and paint it in `paintEvent()`; remember to close Slice/Clip/Plot for non-Field modes (`setRepresentation()`) and to include the geometry in `clearDisplayGeometry()`. `tests/field_display_check` shows how to unit-test geometry with a synthetic mesh, performance timing and offscreen previews.
- **Add or adjust a colour preset**: the tables are fixed data in `ofcolormap.cpp`, returned in ParaView's preset order by `OFColorMaps::presets()`; the dialog and the legend read from that list. `tests/colormap_preview` asserts the current 16-preset set and its measured colours, so update its expectations (`--selftest`) together with the table.
- **Add a view control**: add a button in `WbMeshScene::createViewBar()` that calls `setViewDirection()`, `fitView()` or `rotateView()` (the existing wide buttons show how `Persp/Ortho` and `Lock` are wired through `updateViewControlsState()`); `layoutViewBar()` handles placement and the Boundaries-panel shift automatically. New action buttons must be appended to `m_viewActionButtons` so Lock view can disable them. Camera rotations go through `rotateToCamera()`, and projection through `projectCameraPoint()`, so new drawing code should use both to stay consistent with roll, perspective/orthographic and probe picking.
- **Add or change a scene action**: `WorkbenchWindow::addMeshScene()`, `renameScene()`, `closeSceneTab()`, `refreshSceneTabs()` and `sceneTabToolTip()` own the scene list/tab behaviour; `currentScene()`/`m_scene` decide where run and rename actions target. Keep scene tabs before editor tabs and keep the last scene unclosable. Scene names live in the `wbSceneName` dynamic property; persisting them would require a new QSettings key and restore loop.
- **Extend the local display state**: time transport and Lock time live in `updateTimeControls()` / `setTimeLocked()` / `applyTimeIndex()` / `stepTime()`; Lock view, projection and auto-framing in `setViewLocked()`, `updateViewControlsState()`, `setPerspective()`, `viewOrigin()` / `viewAutoFit()`. If you add a new per-scene setting, keep it as a member of `WbMeshScene` (not a global) so multiple scenes stay independent.
- **Tune the runtime worker**: the bootstrap/protocol lives in `WbRuntime::buildWorkerBootstrap()`, `buildWorkerScript()` and `parseWorkerBuffer()`; boot and stop timeouts are the constants at the top of `wbruntime.cpp` (`30 s` boot, `6 s` BEGIN, `15 s` cooldown, `1.5 s` stop escalation). After changing it, rebuild and run `tests/runtime_worker_check` (functional, forced legacy, bench, cold) and compare `results/`. Diagnostics are exposed through `OFWB_RUNTIME_DIAGNOSTICS=1`; `OFWB_RUNTIME_LEGACY=1` keeps the fallback path testable.

## Limitations and safety

- No real OpenFOAM binary is bundled; runtime state reflects only verified paths. Real runs were verified on OpenFOAM v2206 in WSL; v2606 binaries were not available on the test machine.
- Editing happens in the editor tabs; only explicit Save and explicit Apply write files.
- `Clean time dirs` asks for confirmation and refuses to delete non-numeric folders or `0/`.
- The mesh view is still a preview, not a full replacement for ParaView. **Cell Data** supports ASCII cell-centred scalar/vector values on boundary faces (2D cases and near-wall 3D values) and on axis-aligned Slice/Clip planes (convex-cell cross-sections coloured by the owning cell). **Point Data** interpolates approximate vertex values across boundary faces and Slice/Clip polygons (CPU software rasteriser); it is not OpenFOAM's `boundaryField` (no `boundaryField` or interpolation library is read), processor-interface vertices are not merged across processors, a boundary face with a NaN vertex is skipped while a Slice/Clip polygon falls back to the cell value, Wireframe keeps Cell Data colours, and legend/Plot/CSV Min/Max remain cell-based. Large meshes or heavy overdraw redraw more slowly than Cell Data. **Contour** is cell-level tetrahedral marching (faceted/stepped, not smooth or adaptive), empty at iso = global min/max, always uses Point Data vertex averages (DATA disabled), and semi-transparent iso-surfaces are not sorted by the z-buffer. **Vectors** requires a vector field (scalar fields are refused), picks arrows by spatial binning (target `80+60×DENSITY` = 140–680; 379 on damBreak by default), compresses lengths by `sqrt(|U|/max)` rather than linearly, dims the base field to 40% and lifts the arrow dark end by design, draws over the field, and does not sort semi-transparent arrows. Streamlines, volume rendering, arbitrary/multiple planes and `boundaryField` sampling are not available. Binary fields are skipped with a conversion hint.
- Parallel reading requires ASCII polyMesh and ASCII fields in every selected `processorN`; processor-internal patches are hidden, mixed uniform/non-uniform fields are expanded with owner cell counts, and layout detection is based on the newest field time in root vs processor0. Plot over Time is a snapshot (changing field/component closes it), the probe is the owner cell of the nearest visible boundary face, and animation export captures the viewport (GIF: 256-colour local palettes, no dithering/transparency, centisecond delays; field-catalogue polling is skipped during export and every Point Data frame is re-rasterised).
- Boundary visibility, Shape only, Dimensions and boundary colour overrides affect only the preview; they never modify mesh or field files. The dimension line is the unitless bounding-box extent and volume of the mesh, not a cell size and not a physical measurement. Overrides survive field switches (None and back) and F5 mesh reloads, are cleared by a new/reopened case (including the post-run refresh) and are not written to INI; **Reset** restores the defaults from `OFMeshReader::colorForPatch()`.
- The console is an optional `QDockWidget`, hidden at the bottom by default; its dock area and floating geometry are stored in the user INI and restored hidden at the next start, and **Reset layout** returns it to the bottom. A bottom-docked console spans only the central workspace: Workspace is a fixed, chrome-free left dock (no title bar, not draggable or closable), `outerSizes` stores just its width (old two-value entries use the first), and the window title is fixed to `OpenFOAM Workbench` (the case name is in the ribbon chip and tooltips). A floating console is a separate top-level window and does not resize with the main window. Preset, Invert and legend-label colour are session state — kept across cases but not written to INI — so a restart restores Cool to Warm, not inverted, and `#E8F2FF`.
- Live refresh: the Files tree signature compares paths only (no contents, sizes or mtime), so appended logs do not rebuild it; polling runs only while the Files page is visible and the window is not minimised (switching back catches up; no background walk on other pages); 500 ms for small trees and 1500 ms for large trees (>700 entries, `kFilePollFastMs` / `kFilePollSlowMs`). The first filter loads all unexpanded folders (may pause briefly on a large case); clearing restores the pre-filter expansion; safety limits remain 100,000 entries / depth 32. The field catalogue polls every 900 ms with a signature that includes file names and each file's **size + mtime** (in-place rewrites and completed partial writes are detected), skips hidden/minimised scenes and retries after a failed read; very long cases (e.g. 4 processors × 500 time directories) can still take about 0.7–1.1 s per poll, `discoverFields` resolves once more, field parsing is regex-based (a 1M-cell vector about 1.2–1.8 s), and Plot/probe still read every time synchronously. The field catalogue follows the latest time only when the user was already on the latest (or keeps the time under Lock time), keeps an older selected time, and does not reset camera, Slice/Clip or Plot; if the selected field disappears, playback stops, Plot closes and the field state clears.
- Commands in WSL run through the persistent worker by default; it falls back to the legacy one-`wsl.exe`-per-command path when not ready (cold WSL, early command), after a boot failure or during the 15 s cooldown, on worker exit, on a Windows "local shell" backend (e.g. Git Bash), or when the 6 s BEGIN acknowledgement times out. Cold-WSL READY took 15.9 s (30 s boot timeout), so the first command after a cold start may still use legacy. On the worker path `$$` is the worker bash pid (`$BASHPID` is the command subshell); background children left in the command's process group are terminated on subshell exit, while the legacy path leaves them detached. Since v3.0 Stop writes `OFWB_STOP`/`OFWB_KILL` to the worker stdin: `stop()` takes about 0 ms and `stop → finished` about 10–29 ms, a SIGTERM-ignoring command still gets the 1.5 s grace before SIGKILL, the pidfile helper is only a fallback for a wedged worker, and the legacy fallback path is unchanged. A worker stop that does not report END within 1.5 s + 1.5 s discards and restarts the worker. Timings are from this machine in a warm WSL.
- Multiple Mesh Scenes: the scene list and names are session state (a restart returns to a single `Mesh Scene`); there is no cross-scene linking of Lock time/Lock view and no tab drag-reorder; each scene holds its own mesh/field data and open/refresh/post-run applies `setCase` to every scene, so large cases or many scenes are slower; closing a scene while a command runs is visual only; closing the case clears all scenes but keeps the tabs; the last scene cannot be closed.
- The view bar offers ±X/±Y/±Z axis views, ISO, Fit, ±90° roll, Persp/Ortho and Lock/Locked; there is no free roll input or camera bookmark, free orbit/pan/zoom behaviour is unchanged, and the bar is hidden below a 760×360 px scene. With Lock view on, axis views, ISO, Fit, roll and the projection switch are disabled. Lock time freezes the current time while live refresh keeps it (a deleted current time falls back to the latest); both locks are per scene, not written to INI, reset on a new/cleared case, do not block snapshot/animation and are not linked across scenes.
- Auto-framing with a field uses `viewOrigin()`/`viewAutoFit()` (2D ≈0.53·min, 3D ≈0.66·min, 0.94 of the usable height, clamp 0.32–1.15); wheel zoom remains a relative `m_zoom`, non-field views keep the old 0.535·h origin, and very narrow windows (<~900 px) may crowd the data-bar controls. A bottom-docked console shrinks the scene and the mesh scales down.
- Refresh policy: successful read-only Console commands skip reloads; a successful non-mesh solver/post-processing run uses quiet refresh (camera, Lock time/Lock view, Field/Contour/Vectors, Slice/Clip, hidden boundaries and boundary colours preserved; fields/time re-read); F5, Clean time dirs, workflows ending in `blockMesh`/`snappyHexMesh`/`renumberMesh`, other single commands, non-read-only Console commands, failures and stops still fully `setCase` and reset the view. Quiet refresh is deliberately narrow — it applies only to the cases above.
- v3.0 CUA regression covered: version bar 3.0, read-only Console (`echo`/`foamListTimes`) keeping Contour and time, redirect commands fully reloading, Apply keeping the workflow, an `icoFoam` + `postProcess` workflow (about 9.6 s) quietly refreshing with Contour and time 0.5, Files filter/clear restoring expansion, and Enter toggling directories. A full Run Workflow including `blockMesh` and other mesh steps was not re-run end to end. No new unit tests were added for `workbenchrun` or the Files tree — verification relies on the existing tests, benchmarks and CUA run; the reverse-Clip ownership case when the plane coincides with a mesh face was only statically checked and is unchanged this round. Export frames keep HUD, legend and toolbar as documented, excluding only the temporary Plot probe and toast (the field display bar and boundary list are hidden). Screenshots were not retaken (old screenshots still show v3.8.x status-bar text; the UI appearance is unchanged). Details are in `docs/verification.md`.
- Windows installer: `OpenFOAMworkbench-Setup-3.0.exe` is about 46 MB and **not code-signed** (SmartScreen may warn about an unknown publisher); the wizard is English-only (the app and HTML docs are bilingual); no OpenFOAM solver is bundled, solving still needs WSL2 with OpenFOAM installed; there is no auto-update; uninstalling keeps user INI. The executable and Windows installer are named `OpenFOAMworkbench`, while the project file remains `OpenFOAMGUI.pro`, the QSettings organisation remains `OpenFOAMGUI`, the window title remains `OpenFOAM Workbench`, and the Debian package/command names (`openfoamgui`, `/usr/bin/openfoamgui`) are unchanged. The installer's final byte size/time/SHA-256 is recorded in `packaging/OpenFOAMworkbench/output/SHA256SUMS.txt`; the lead's re-check is recorded in `docs/verification.md`. Screenshots were not retaken after the rename (the UI is unchanged; old screenshots still show v3.8.x version text).
- Editor completion is a curated vocabulary and knowledge base from the v2606 tutorial/source index and the vscode-openfoam completion engine; it does not interpret boundary-condition semantics or check that a chosen model/BC combination is valid. `fvSchemes`' `default` candidates aggregate the ddt/grad/div/laplacian/interpolation/snGrad blocks and are distinguished only by their detail label.
- The bundled `damBreak` example result was produced with WSL OpenFOAM **v2206** (v2606 binaries were unavailable); it is a demo, not a validated reference solution. The original tutorial path under `OpenFOAM-v2606/tutorials/.../damBreak/damBreak` is untouched and contains `0.orig` only until its `Allrun` is executed.
- `channel` and `blank` templates are constructions validated statically; run them once in a real v2606 environment before relying on them for production.
