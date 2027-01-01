# OpenFOAMworkbench v3.0 · OpenFOAM Workbench 2606

> **Version note:** the current release is **3.0**, renumbered from **3.9.0** at the user's request (features, code audit and installer payload are unchanged). Earlier entries — v3.8.1, v3.8.0, v3.7 and older, including the original 2027-01-01 v3.0.0 entry — keep their historical version numbers and figures.

A visual workbench for **OpenFOAM v2606 (ESI / OpenCFD)** rebuilt with a **Simcenter STAR-CCM+ inspired** engineering layout: the window title bar always reads **OpenFOAM Workbench**; a full-width 36 px ribbon strip sits on top (case chip, runtime chip, search and Commands on the right); the left **Workspace** is a left-only dock hosting the simulation tree and the Runtime / Setup / Properties pages; the central tab area holds one or more **Mesh Scenes** together with code editors; and the solver console can dock or float — when docked at the bottom it spans only the central workspace. It covers **pre-processing → mesh → physics & boundaries → solve → review** in one workspace, with ParaView-style boundary inspection, **field visualisation (Point/Cell Data, Contour, Vectors) and post-processing**, OpenFOAM-aware VS Code-style editing and terminal-style completion.

> **v3.8.0 — new shell and multiple Mesh Scenes, regrouped controls, Contour/Vectors, time/view locks, perspective/orthographic.** The title bar now reads only `OpenFOAM Workbench` (the case name stays in the ribbon chip). The ribbon is full-width at the top, Workspace is a left dock, and a bottom-docked Console spans only the central workspace from the Workspace's right edge — it can still be dragged to any side or floated. The central tabs support multiple **Mesh Scenes** (new via **+** / `Ctrl+Shift+N`, rename with `F2` or a double-click, context menu, close, independent field/time/palette/representation/camera/Slice-Clip/lock/boundary state). Mesh Scene's toolbar is grouped **VIEW / POST / EXPORT** and its overlay bar has **DATA / TIME / DISPLAY** rows plus a plane row: the time row adds `|◀ ◀ ▶/⏸ ▶ ▶|` transport, a frame index, `max is N` and **Lock time**; **DISPLAY** offers **Field / Contour / Vectors** — Contour builds 1–10 iso-levels with marching tetrahedra (`LEVELS`, single-level `ISO`, `OPACITY`), Vectors targets 140–680 arrows via a spatial-bin selection (`DENSITY`, `SCALE`, `OPACITY`, base field dimmed to 40%). The bottom view bar adds **Persp/Ortho** and **Lock/Locked** (which disables orbit/pan/zoom and axis views). Everything from v3.7 — Point/Cell Data, colour presets, Slice/Clip, Plot, animation, live refresh, the persistent worker and parallel reconstruction — remains.

> **v3.8.1 — complete Files tree for large cases.** Fixes Files tree truncation on large cases: subdirectories are now **lazily loaded** (read on first expand), the old 1,500-entry / depth-6 caps are replaced by safety limits of **100,000 entries / depth 32**; `WbFileTree` scrolls per pixel (`ScrollPerPixel`) with a normal vertical scrollbar when content overflows; a Files filter first loads every unexpanded directory and then filters recursively, so files inside collapsed folders are found; live refresh polls large trees (>700 entries) every **1500 ms** and small cases every 500 ms, keeping expansion, selection and scroll. The real tutorial `damBreak/damBreak` (**1,777 entries**: 1,209 files + 568 directories; `postProcessing` holds only `sampleSets` — 501 time directories × `gauge_1.vtp`/`gauge_2.vtp` = 1,002 files) can now be browsed, scrolled and searched completely — `system/`, the root logs and the tail of `postProcessing` are no longer lost. All v3.8.0 functionality remains.

> **v3.0 — full code audit, responsiveness and readability pass.** No visual redesign this round; the work is in runtime, refresh and rendering performance. **Stop now goes through the worker stdin pipe** (`OFWB_STOP`/`OFWB_KILL`, no `wsl.exe` launch): `stop()` call time **171–184 ms → 0 ms**, `stop → finished` **170–194 ms → 10–29 ms**, with the 1.5 s grace and SIGKILL escalation kept for commands that ignore SIGTERM. **Console large output is batched** (16 ms / up to 1,000 lines, fixing an O(n²) per-line delete): a 60k-line / 4.32 MB solver log drops from **26.2 s to 6.6 s** in 4 KB chunks, and one synchronous `appendRaw` from **11.3 s to 16 ms**. **Read-only Console commands** (`echo`/`pwd`/`ls`/`cat`/`grep`/`foamListTimes`, …) no longer reload the case or scenes; **quiet refresh** after a non-mesh solver/post-processing run (solver, postProcess, checkMesh, …) re-reads fields/time only and keeps camera, Lock time/Lock view, Field/Contour/Vectors, Slice/Clip and hidden boundaries — an `icoFoam` + `postProcess` workflow kept Contour and followed the run to 0.5; **Run Setup workflow checks survive Apply/refresh/run end**. Files polling runs only while the Files page is visible and the window is not minimised, the signature enumerates each directory once (1,777-entry tutorial case **93–108 → 56–66 ms**), and clearing a filter restores the previous expansion. **Per-scene software raster buffers are reused** (1600×1000 Vectors/PointData **151–157 → 127–134 ms**, Field/PointData **110–111 → 88–97 ms**, Contour×4 **59–67 → 51–57 ms**); the field-catalogue signature includes **size + mtime** (in-place rewrites detected) and hidden/minimised scenes are not polled. Final build **2,659,328 bytes / 0 errors / 0 warnings / 54 `object_script` entries and 55 objects (36 source + 17 moc + qrc_resources + Win32 resource), clean build 83.4 s**; the executable was renamed to `OpenFOAMworkbench.exe` and the renumbered 3.0 build is dated 2027-01-02 00:28:17 (3.0.0.0); screenshots were not retaken (UI unchanged; old screenshots still show v3.8.x status-bar text).

> **Windows installer and rename to OpenFOAMworkbench.** The program, installer and shortcuts are now named **OpenFOAMworkbench** (`OpenFOAMworkbench.exe`). The window title remains `OpenFOAM Workbench`; user settings remain at `%APPDATA%\OpenFOAMGUI\OpenFOAM Workbench.ini` (QSettings organisation unchanged); the project file is still `OpenFOAMGUI.pro`; Debian package and command names remain `openfoamgui` / `/usr/bin/openfoamgui`. The Inno Setup 6.7.1 installer `OpenFOAMworkbench-Setup-3.0.exe` (about 46 MB) installs to Program Files by default (a current-user install is selectable) and bundles the Qt runtime, examples, rendered `README.html`/`README_CN.html`, full `docs/` and an uninstaller. The installer is not code-signed (SmartScreen may warn about an unknown publisher), its wizard is English-only, and it does not bundle OpenFOAM — solving still needs WSL2 with OpenFOAM installed.

![OpenFOAM Workbench 3.8](docs/images/field_point_data.png)

*The v3.8 release build with `examples/damBreak` (`alpha.water`, t = 0.5, Point Data, ISO): the title bar reads **OpenFOAM Workbench**; the ribbon is full-width at the top; Workspace is a left dock; the top-right toolbar is grouped VIEW / POST / EXPORT; the overlay bar has DATA / TIME / DISPLAY rows (`|◀ ◀ ▶ ▶ ▶|`, frame 10, `max is 10`, Lock time, Palette… / Labels… / Animation…); the bottom view bar includes `Persp` and `Lock`. The console is hidden here.*

---

## What's new

| Area | Capability |
|------|------------|
| **Collapsible ribbon** | Seven focused pages: FILE / GEOMETRY / MESH / PHYSICS / RUN / RESULTS / VIEW. It starts as a slim tab strip; picking a tab opens its commands, **Commands / Hide** collapses it, and it hides automatically after running a command |
| **One sidebar, all settings** | **Workspace** is a left-only `QDockWidget` (no title bar, not draggable or closable; 380 px default, 340 px minimum) hosting the **Simulation**, **Files**, **Runtime**, **Setup** and **Properties** tabs; settings pages open from the VIEW / RUN ribbons |
| **Simulation tree** | Case → Geometry → Mesh → Physics → Regions → Fields → Run → Results, with status values such as cell count, solver, turbulence model, patch type and latest time |
| **Slim shell & new icon** | The 46 px dark brand bar is removed. The ribbon is the window's menu widget (`setMenuWidget()`), full-width at the top: FILE…VIEW on the left and the case chip, runtime chip, search and **Commands** toggle on the right. **The window title bar is fixed to `OpenFOAM Workbench`** — no case name or version; the case name lives in the ribbon chip and scene-tab tooltips. New OpenFOAM-inspired icon: blue tile, white mesh cube with a water wave, amber droplet (SVG logo + multi-size `.ico`) |
| **Files explorer** | VS Code-style compact tree with chevrons and OpenFOAM-aware coloured icons: fields (droplet), dictionaries (`controlDict`, `fvSchemes`, `blockMeshDict`, `*Properties`, …), polyMesh files, Allrun scripts, `.foam` markers, code/text/logs. 0/constant/system expand automatically while other folders are **lazily loaded** on first expand; **no small caps** (safety limits 100,000 entries / depth 32); **pixel scrolling** with a vertical scrollbar when content overflows; **filtering loads collapsed folders**, so hidden files are found; **live refresh** every 500 ms for small cases / 1500 ms for large trees (>700 entries), keeping expansion, selection and scroll; double-click or **Enter** opens a file; since v3.0 polling runs only while the Files page is visible and the window is not minimised (catch-up on switching back), `setCase` skips rebuilding when the signature is unchanged, and clearing a filter restores the previous expansion |
| **3D Mesh Scene** | Real boundary-patch preview from `constant/polyMesh`: **perspective** by default (FOV 32°, switchable to orthographic), depth sorting, lighting, ghosted empty faces, orbit / zoom / pan, wireframe, **Shape only**, **Boundaries** list (click anywhere on a row except the swatch to toggle; All/None; click the swatch to recolour a boundary, **Reset** restores defaults), **Dimensions**, view cube, axes, colour legend and PNG/JPEG snapshots. The top-right toolbar is grouped **VIEW** (Boundaries / Dimensions / Shape only / Wireframe), **POST** (Slice / Clip / Plot) and **EXPORT** (Export PNG); with a field active the mesh is auto-framed between the data bar and view bar and shrinks when the console is docked |
| **Multiple Mesh Scenes** | Several Mesh Scenes can share the central tab area: the **+** button on the tab bar, `Ctrl+Shift+N`, VIEW → Scenes → **New Mesh Scene**, the palette or the scene-tab context menu; `F2`, a double-click or **Rename Scene…** renames (defaults `Mesh Scene`, `Mesh Scene 2`, …). Each scene keeps its own field, time, Point/Cell mode, palette, representation (Field/Contour/Vectors) and parameters, camera, Slice/Clip, locks, boundary visibility and colours; a new scene loads the current case with patch colours. One case per session: open/refresh/post-run reloads every scene; at least one scene always remains; scene tabs stay before editor tabs |
| **View bar (ParaView-style)** | Bottom bar of Mesh Scene (shown when the scene is at least 760×360 px): `+X −X +Y −Y +Z −Z \| ISO Fit ↺ ↻ \| Persp/Ortho \| Lock/Locked` — axis views, isometric, fit, ±90° roll, **perspective/orthographic** and **Lock view**; the view cube, axes and probe picking follow; it shifts left for the Boundaries panel and sits above a bottom-docked console |
| **Perspective / orthographic** | `Persp` is the default (FOV 32°, near objects larger); `Ortho` drops the z term for a parallel projection. Mesh, boundaries, Slice/Clip, Contour, Vectors, probe picking and Plot share the projection; the view cube and axes keep their orientation. Compare `field_point_3d.png` (Persp) with `field_point_3d_ortho.png` (Ortho) |
| **Physical fields (ParaView-style)** | Mesh Scene can colour the mesh by ASCII `volScalarField` / `volVectorField` data: `alpha.water`, `p_rgh`, `p`, `U` (Magnitude / X / Y / Z), `k`, `epsilon`, `nut`, `nuTilda`, …; **DATA** switches **Point Data** (default, per-vertex) / **Cell Data** (flat per-cell); **DISPLAY** selects **Field / Contour / Vectors**; the **TIME** row has `\|◀ ◀ ▶/⏸ ▶ ▶\|`, a time combo, a frame index and `max is N`; **Palette…** opens a 16-preset ParaView-style **Choose Preset** dialog (search, Invert), **Labels…** changes the legend label colour (defaults: Cool to Warm, `#E8F2FF`); the colour bar shows the field, time and range. 2D meshes switch to a +Z front view; **the field catalogue refreshes every 900 ms**, adding new time directories to TIME without resetting the camera, Slice/Clip or Plot. **Parallel cases**: `processor0…N` meshes and fields are reconstructed automatically and the HUD/status bar reports `parallel ×N` |
| **Contour / Vectors** | **Contour**: `src/offielddisplay.*` decomposes each cell into centroid + face-fan tetrahedra and runs marching tetrahedra on Point Data vertex values; `LEVELS` 1–10 (default 4, values at `min + range×(i+1)/(levels+1)`), a single-level `ISO` slider when `LEVELS=1`, and `OPACITY`; each level takes its iso value's colour on the ramp (Invert included); legend `t = 0.5 · Contour ×4 · Cool to Warm`; 3D shows iso-surfaces, thin 2D layers read as iso-lines. **Vectors**: arrows (24 triangles each) on cells selected by 3D/2D spatial binning; `DENSITY` 1–10 (default 5 → target `80+60×density`, 140–680), `SCALE` 0.2×–5.0× (default 3.0×) and `OPACITY`; direction = cell vector, length compressed by `sqrt(\|U\|/max)`, arrow colour = active scalar with a lifted dark end, base field dimmed to 40%; legend `t = 0.5 · Vectors · Cool to Warm`; vector fields only. Both close Slice/Clip/Plot; Vectors can overlay Wireframe/Shape only |
| **Time and view locks** | **Lock time** (button becomes `Time locked`): freezes the current time and disables the time combo, transport, playback and frame spin; live refresh keeps the time while `max is` updates, and a deleted time falls back to the latest; switching fields keeps the same time when present. **Lock view** (button becomes `Locked`): disables drag orbit/pan, wheel zoom, double-click Fit, axis/ISO/Fit/roll and Persp/Ortho, while legend colour clicks, Plot probe clicks, field/time/display changes remain available. Independent of each other, per scene, not written to INI, reset on a new/cleared case, and neither blocks snapshot or animation |
| **Post-processing: Slice / Clip / Plot / animation** | **Slice**: axis-aligned plane (X/Y/Z + position slider) cuts cells and shows the field-coloured cross-section. **Clip**: keeps one side and renders clipped boundary faces plus the cut surface, with **Invert** and hidden-boundary support. Both interpolate **Point Data** at vertices with the same lighting (legend `SLICE Z = … · Point`), while **Cell Data** keeps flat per-cell colours. **Plot**: Min / Mean / Max curves over every time directory for the active field; click the mesh to add a **Probe (cell N)** curve and marker; **Export CSV…**. **Animation…**: export the whole time series as an **animated GIF** (built-in GIF89a / 256-colour / LZW / looping encoder, 960 px and 250 ms per frame by default) or a **PNG frame sequence**. Slice/Clip/Plot work only in **Field** mode and close when Contour/Vectors is selected |
| **Context Properties** | Opened from the VIEW ribbon into the Workspace dock; selection-aware case summary, mesh statistics, solver, turbulence/transport, per-patch BC types read from `0/U` and `0/p`, fields, run control, results and logs |
| **Run Setup** | Opened from the RUN or VIEW ribbon into the Workspace dock: solver/parallel resources, time controls, workflow steps, live command preview; explicit **Apply to dictionaries** writes `controlDict` / `decomposeParDict` |
| **Run workflow** | Run Solver / Run Workflow / Stop: `blockMesh → checkMesh → decomposePar → solver (-parallel) → reconstructPar → postProcess` with selectable steps, per-step status, streaming output and first-failure stop |
| **Smart refresh & Run Setup edits** | Successful read-only Console commands (`echo`/`pwd`/`ls`/`cat`/`grep`/`foamListTimes`, … composable with `; \| &`) skip case/scene reloads; a successful non-mesh solver/post-processing run (solver, postProcess, checkMesh, …) uses **quiet refresh** — fields/time are re-read while camera, Lock time/Lock view, Field/Contour/Vectors, Slice/Clip and hidden boundaries stay; workflows ending in `blockMesh`/`snappyHexMesh`/`renumberMesh`, other single commands, non-read-only Console commands, failures/stops, F5 and Clean time dirs still fully reload. **Run Setup workflow checks and unapplied edits survive Apply/refresh/run end** (`dirty` clears on case open/close); after Apply the status bar reads `Settings applied. Review the command preview, then start.` |
| **Dockable Console** | The console is a `QDockWidget`: hidden by default at the bottom; **when docked at the bottom it spans only the central workspace (Mesh Scene / editor tabs), starting at the Workspace's right edge — it does not extend under the full-height left Workspace dock**. Toggle it from the status bar **Console** button, **Ctrl+\`** or VIEW › Output; it opens automatically for runs. Drag its title bar to dock to the left/right/top/bottom or tear it off as a floating window; double-click the title bar to float/dock; the title-bar close button stays in sync with the status bar. Dock area and floating geometry are written to user INI and restored hidden at the next start; **Reset layout** puts it back at the bottom and hides it. Click **anywhere** in the console to type in the command line (like Windows Terminal); Shift+drag still selects log text. Coloured log, progress, timer, Stop / Clear / Save log, history, **Tab completion** for commands, `-options`, case files and folders, and automatic focus return after a command completes; since v3.0 Stop is sent over worker stdin (no UI block) and large output is batched at 16 ms / up to 1,000 lines (60k-line log in 4 KB chunks 26.2 s → 6.6 s) |
| **New Case** | v2606 templates: Lid-driven cavity (icoFoam, from the bundled v2606 tutorial), Plane channel (simpleFoam steady laminar), Blank skeleton. A pre-meshed sample case is included |
| **WSL runtime** | Windows executes commands directly through `wsl.exe`. At startup the workbench scans installed WSL distributions and OpenFOAM bashrc locations off the UI thread, verifies `blockMesh`, and saves only a verified environment. **Persistent command worker:** `warmUp()` starts a long-lived `bash --noprofile --norc` inside WSL, sources the bashrc once, and feeds each command as a base64 script over stdin that runs in its own process group and streams back; a warm `echo` median is about 21 ms (15–23 ms across runs; legacy path about 0.7–1.0 s). It falls back to the legacy one-`wsl.exe`-per-command path when the worker is not ready, fails to boot or dies; `OFWB_RUNTIME_DIAGNOSTICS=1` prints `[worker] …` diagnostics and `OFWB_RUNTIME_LEGACY=1` forces legacy. Drive paths map directly to `/mnt/<drive>` without an extra `wslpath` call. **Auto-detect** and **Test & apply** live in the left Runtime tab |
| **Command palette & reference** | `Ctrl+K` over 13 v2606 commands, workspace actions, recent cases and case files. **Reference** (VIEW or RUN ribbon, or the palette) opens a searchable 69-command reference across Mesh, Parallel, Solvers, Post, Utility, Script and Shell categories and inserts the chosen command into the console |
| **Built-in dictionary editing** | The Physics ribbon and Properties page open `turbulenceProperties`, `transportProperties`, `fvSchemes`, `fvSolution`, `0/U`, `0/p` and other files directly in the code editor with OpenFOAM highlighting and find/replace. **Context-aware completion** for the current dictionary uses the bundled vscode-openfoam index and presents a VS Code Light+-style card: coloured key/value/directive tiles, matched-prefix highlighting, right-aligned kind labels and adaptive width. **Press Space after a keyword** to list only that key's selectable settings (59 files / 1,040 keywords / 12,475 candidates from the vscode-openfoam engine), keep typing to filter and accept with Tab/Enter/Space |
| **Calmer editor** | Softer blue / teal / ochre / terracotta syntax palette, medium weights instead of heavy bold, current-line gutter highlight, subtle gutter rule and restyled completion popup |

![Console docked below the central workspace](docs/images/console_dock.png)

*When docked at the bottom the console spans only the central workspace (starting at the Workspace's right edge) and never extends under the full-height Workspace dock; `alpha.water` on `damBreak` is shown as Point Data, the view bar sits above the console and the Boundaries panel is at the bottom-right.*

![Multiple Mesh Scenes](docs/images/mesh_scene_multi.png)

*Two Mesh Scene tabs: `Mesh Scene` and a renamed `Velocity Vectors` (showing `U` in Vectors mode); the console is below the central area and the log shows `Added Mesh Scene` and `Renamed Mesh Scene`. Scene tabs always precede editor tabs and carry a close button when more than one scene exists.*

![Contour](docs/images/mesh_scene_contour.png)

*`alpha.water` at t = 0.5 s in `examples/damBreak` with the **Contour** representation: LEVELS = 4 iso-lines cut through the 2D cell layer, OPACITY = 100%; Contour always uses Point Data interpolation and the DATA selector is disabled; legend `t = 0.5 · Contour ×4 · Cool to Warm`.*

![Vectors](docs/images/mesh_scene_vectors.png)

*The same case showing `U` as **Vectors**: DENSITY = 5 (379 arrows by default), SCALE = 3.0× and OPACITY = 100%; arrows sit at cell centres and follow the local velocity, the base field is dimmed to 40% for legibility; legend `t = 0.5 · Vectors · Cool to Warm`.*

![Time and view locked](docs/images/mesh_scene_locks.png)

*Both **Lock time** (reads `Time locked`; transport, time combo and frame spin disabled) and **Lock view** (reads `Locked`; every view-bar control greyed out). Field, time and representation changes, legend clicks and Plot probe clicks still work.*

![Cell Data comparison](docs/images/field_cell_data.png)

*The same `damBreak` view switched to **DATA → Cell Data**: every cell keeps one flat colour, so the blocky per-cell pattern is visible; legend `t = 0.5 · Cell Data · Cool to Warm`.*

![Choose Preset](docs/images/colormap_presets.png)

*The ParaView-style **Choose Preset** dialog: two-column cards, gradient bars, search filter, **Invert** and a footer preview; 16 presets, with Cool to Warm selected. Open it with **Palette…** or a left-click on the legend.*

![Files tree on the 1,777-entry tutorial case](docs/images/files_tree.png)

*The Files tree on the real tutorial case `OpenFOAM-v2606/.../damBreak/damBreak` (1,777 entries: 1,209 files + 568 directories; 1,002 files under `postProcessing/sampleSets` = 501 time directories × 2 `.vtp`), captured on v3.8.1: `postProcessing → sampleSets` is expanded and scrolled to its tail, `system` is expanded with its 7 files (`blockMeshDict`, `controlDict`, `decomposeParDict`, `fvSchemes`, `fvSolution`, `sampling`, `setFieldsDict`), and the root `Allclean`, `Allrun`, `f.foam`, `log.blockMesh`, `log.interFoam` and `log.setFields` are all visible; the vertical scrollbar on the right shows the large tree can scroll. Status bar `Workbench 3.8.1`, title bar `OpenFOAM Workbench`.*

![Editor completion](docs/images/editor_completion.png)

*The VS Code-style completion card in `controlDict`: typed `write` is highlighted, K/= tiles mark keys and values, and the right-hand label shows the suggestion kind. Tab / Enter accepts, Esc closes, Ctrl+Space re-opens.*

![Keyword settings completion](docs/images/editor_settings.png)

*Typing `writeControl` then Space in `controlDict` opens that keyword's selectable settings — `timeStep / runTime / adjustableRunTime / clockTime / cpuTime / adjustable / writeTime / onEnd` — with type labels (`write control` / `Value`). The candidate table comes from the bundled vscode-openfoam completion engine.*

![Boundary condition settings](docs/images/editor_bc_settings.png)

*In `0/U`, `type fixed` narrows the 269 boundary-condition candidates for that file to `fixedEnergy / fixedFace / fixedFluxPressure / …`, each labelled `boundary condition`. Keep typing or accept with Tab / Enter / Space.*

![Physics and U field editor](docs/images/physics_editor.png)

*`0/U` open in the full-height editor with the soft syntax colours, the ribbon collapsed and the console hidden.*

---

## Quick start

### 1. Launch

On Windows you can use the **installed build** (Start menu **OpenFOAMworkbench**, or `OpenFOAMworkbench.exe` in the installation folder) or the **portable build** `release/OpenFOAMworkbench.exe` (Qt runtime DLLs and plugins are included). The first launch opens the welcome workspace.

- **Windows installer:** run `OpenFOAMworkbench-Setup-3.0.exe` (about 46 MB; Inno Setup 6.7.1, 64-bit Windows 10 1809+ / 11). It installs to Program Files by default (administrator required; a current-user install can be selected in the wizard, or pass `/CURRENTUSER` silently). It creates the Start-menu folder **OpenFOAMworkbench** (OpenFOAMworkbench, Documentation (English), Documentation (Chinese), Installation Notes, Sample Cases, Uninstall OpenFOAMworkbench) and an optional desktop shortcut. Installed content: `OpenFOAMworkbench.exe`, the Qt6 runtime/plugins, `examples/` (lidDrivenCavity, damBreak), `README.html` / `README_CN.html` rendered from the READMEs, the original `README.md` / `README_CN.md` / `CHANGELOG.md`, `INSTALL.txt`, `THIRD-PARTY-NOTICES.txt` and the complete `docs/` tree (with screenshots). Uninstall from Settings → Apps or the **Uninstall OpenFOAMworkbench** Start-menu entry; it removes the installation directory, shortcuts and uninstall entry while **keeping user INI**. The installer is **not code-signed** (SmartScreen may warn about an unknown publisher); the wizard is English-only (the docs are provided in both languages); **no OpenFOAM solver is bundled** — solving still needs WSL2 with OpenFOAM installed.

- **Open Case** — pick a case directory. If a tutorial parent folder is selected, one level of nested cases is discovered automatically.
- **New Case** — choose a template, a name and a parent folder; the full case tree is created locally. Kept as a secondary action.
- **Sample Case / Explore lid-driven cavity** — opens `examples/lidDrivenCavity` (882 points, 400 cells, 1,640 faces, 3 patches) for an immediate 3D preview.
- **Field demo** — open `examples/damBreak` (or use **Open Case** on it) to inspect `alpha.water`, `p_rgh`, `U` and other fields from real `interFoam` results at t = 0 … 0.5 s.

![New Case](docs/images/new_case_dialog.png)

*New Case: create and open a case from a bundled v2606 template.*

### 2. OpenFOAM in WSL — automatic

No configuration is required on first launch. The runtime chip at the right of the top strip shows **Checking WSL…**, then turns green when an OpenFOAM environment is verified. The startup scan:

1. lists the installed WSL distributions (`wsl.exe -l -q`);
2. looks for a bashrc in `/opt/openfoam2606`, `/usr/lib/openfoam/openfoam2606`, `/opt/openfoam*`, `/usr/lib/openfoam/*`, `~/OpenFOAM/OpenFOAM-v2606`, `~/OpenFOAM/openfoam2606` and then `~/OpenFOAM/OpenFOAM-v*` inside each distribution — v2606 is preferred, but any installed OpenFOAM with the classic solvers is accepted;
3. sources the bashrc and checks for `blockMesh` on the worker thread, then saves the verified configuration.

Click the runtime chip, **File › Runtime**, or **Configure** in Run Setup to open the left **Runtime** tab at any time. There you can review or edit the WSL distribution, bashrc and display name, then use **Auto-detect** or **Test & apply**. A failed test never replaces a working connection.

On Linux the same tab edits the local shell and bashrc. No OpenFOAM solver is bundled.

![Runtime panel](docs/images/runtime_panel.png)

*Left Runtime tab connected to the real WSL OpenFOAM v2206 installation; settings no longer open a modal dialog.*

> **Verification note:** the test machine has **OpenFOAM v2206** installed in WSL (only the v2606 source tree is present, not v2606 binaries). Startup auto-detection found the v2206 bashrc, and the workbench ran real `blockMesh`, `checkMesh` and an `icoFoam` workflow through WSL to completion. The `tests/mock-openfoam` shim remains available for deterministic UI tests. When v2606 is installed in WSL, its paths are preferred and the v2606 catalogue is used.

### 3. Run a case

1. Open or create a case. A case without a mesh shows a “Mesh not generated” card with a direct **Generate mesh with blockMesh** action;
2. Open **Run › Run Setup** (it appears in the Workspace dock) and select the application, parallel mode, time controls and workflow steps; click **Apply to dictionaries** to persist changes (workflow checks and unapplied edits survive Apply, refresh and run end; the status bar reads `Settings applied. Review the command preview, then start.`);
3. Click **Run Solver** or **Run Workflow** from the RUN ribbon or the left Setup page. If Run Setup has unapplied edits, the workbench asks whether to apply them first;
4. The console opens automatically (restoring its last dock area or floating geometry) and streams commands, logs and progress; docked at the bottom it spans only the central workspace, from the Workspace's right edge. Close it with the status-bar **Console** toggle, **Ctrl+\`** or its title-bar ×, drag the title bar to another dock area or tear it off as a floating window, and use **Reset layout** to put it back at the bottom hidden. Stop is available during a run (sent over worker stdin, no UI block; `stop → finished` about 10–29 ms). Successful read-only Console commands (`echo`, `pwd`, `ls`, `foamListTimes`, …) do not reload the case or scenes; successful non-mesh solver/post-processing runs (e.g. `icoFoam`, `postProcess`) use quiet refresh — fields/time are re-read, while camera, locks, Contour/Vectors, Slice/Clip and hidden boundaries stay; workflows ending in `blockMesh`/`snappyHexMesh`/`renumberMesh`, F5, failures and stops still fully reload and reset the view;
5. Review in **Results**: ParaView, Write VTK, Post-process, Save Log, Open Case Folder.

![Run Setup](docs/images/run_setup.png)

![No mesh state](docs/images/no_mesh.png)

### 4. Boundaries, completion and the command reference

**Mesh boundary visibility.** In the Mesh scene click **Boundaries** to open the list at the bottom-right. Each row has the patch colour, a checkbox, the patch name, type and face count. **Click anywhere on a row except the colour dot** — name, type/count or blank space — to toggle that patch; the checkbox remains a real keyboard/accessibility toggle. **The colour dot is now a button**: clicking it opens a colour dialog (`Boundary colour — <patch>`) and recolours the swatch, the legend and that patch's boundary faces; the panel-header **Reset** restores the default colours. Overrides survive field changes (None and back) and F5 mesh reloads; a new or reopened case (including the post-run refresh) clears them. Hidden patches disappear from the shaded mesh, wireframe, Shape-only and field views; **All** / **None** act on every patch and the HUD switches to “2 of 3 patches” while any are hidden. Closing the list leaves the compact colour legend, also filtered to visible patches. **Dimensions** toggles the `Domain size … · Volume …` HUD line computed from the mesh bounding box; values are unitless because OpenFOAM geometry is unitless, and they describe the domain extent rather than a cell size.

**Console Tab completion.** In the console command line press **Tab**:

- at the command position, complete from 69 commands (utilities, classic solvers, Allrun helpers and shell built-ins);
- after a command, type `-` to list its flags plus common OpenFOAM flags with short descriptions;
- after `-case`, `-dict`, `-time`, `cd` or a normal argument, complete case files and folders (`0/`, `constant/`, `system/`, `0/U`, …); relative paths such as `constant/` work;
- after `mpirun` / `runApplication` / `runParallel` / `foamJob`, commands are offered as the next argument.

A unique match fills immediately with a trailing space. Several matches open the popup: Tab / Shift+Tab / ↑ / ↓ cycle, Enter accepts and runs, Esc closes. **Clicking anywhere in the console** — the log area, header, input bar or background — focuses the command line so you can start typing like in Windows Terminal; Shift+drag still selects log text, and toolbar buttons no longer steal focus. After a command finishes the prompt regains focus, so consecutive commands can be typed without clicking. Commands run in a persistent worker inside WSL: on startup (or when the runtime configuration takes effect) `warmUp()` starts `bash --noprofile --norc` and sources the OpenFOAM bashrc once; each command then travels as a base64 script over stdin, executes in its own process group and streams back. A warm `echo hello` median is about 21 ms on this machine (15–23 ms across runs; 22 / 19 / 23 ms in a lead re-run) versus about 0.7–1.0 s on the legacy path. On a cold WSL the worker takes about 15.9 s to become ready (30 s boot timeout); commands issued before READY fall back to the legacy path (about 6 s in one cold-start scenario). To see which path a command took, set `OFWB_RUNTIME_DIAGNOSTICS=1` in the environment before launching the workbench and watch the console for `[worker] ready pid=… after … ms` and `[worker] dispatch via=worker|legacy …`; `OFWB_RUNTIME_LEGACY=1` forces the legacy path. Stop terminates the command's whole process group (including background children) while the worker survives, so the next command runs immediately; the worker and its children are cleaned up when the application exits. Since v3.0 Stop writes one `OFWB_STOP`/`OFWB_KILL` line to the worker stdin (no `wsl.exe` launch): the `stop()` call takes about 0 ms and `stop → finished` about 10–29 ms. Successful read-only Console commands (`echo`, `pwd`, `ls`, `cat`, `head`, `tail`, `grep`, `foamListTimes`, … composable with `; | &`) skip case/scene reloads; redirects, command substitution, `env <cmd>`, `foamListTimes -rm` and similar conservatively keep the full refresh. Large Console output is batched at 16 ms / up to 1,000 lines (60k-line solver log in 4 KB chunks 26.2 s → 6.6 s; one big synchronous append 11.3 s → 16 ms; block cap 5,500).

**Editor intellisense.** In any case dictionary, start typing a key or value; after one character on OpenFOAM files the VS Code-style card offers words for the current file first, then the shared vocabulary. Keys, values, directives and variables carry different coloured tiles and a right-hand kind label (Key / Value / Directive / Variable / C++ / OpenFOAM), and the typed prefix is highlighted. `controlDict` suggests `writeControl`, `writeInterval`, `startFrom`, …; `U` suggests its boundary entries; `fvSchemes`, `fvSolution`, `blockMeshDict`, `snappyHexMeshDict`, `transportProperties`, `turbulenceProperties`, `decomposeParDict` and 50 other dictionaries have their own lists. Tab or Enter accepts, Esc closes, and `Ctrl+Space` re-opens suggestions for the current word. Popups are suppressed inside `//` comments. New or empty files under `0/`, numeric time folders, `constant/` or `system/` are treated as OpenFOAM dictionaries so completion and highlighting are available immediately. The data comes from `../vscode-openfoam` (v2606 tutorial/source keyword index and completion engine) through `tools/generate_openfoam_intellisense.py`; 59 file keys and 713 shared words are embedded in the binary, so nothing extra needs to be installed.

**Keyword settings after Space.** Type a key in a dictionary and press **Space** to list the selectable settings known for that key in that file (not the whole-file vocabulary): `writeControl ` → `timeStep / runTime / adjustableRunTime / clockTime / cpuTime …`; `application ` → solvers and utilities; `startFrom ` → `startTime / firstTime / latestTime`; `stopAt ` → `endTime / writeNow / noWriteNow / nextWrite`; `type ` in `0/U` → 269 boundary conditions (`fixedValue`, `zeroGradient`, `noSlip`, `movingWallVelocity`, `inletOutlet`, …); `value ` → `uniform 0 / uniform (0 0 0) / nonuniform List<scalar>`; `default ` in `fvSchemes` and keys such as `div(phi,U)` → ddt/grad/div/laplacian/interpolation/snGrad schemes; `solver / preconditioner / smoother` in `fvSolution`; `method` in `decomposeParDict`; `transportModel` in `transportProperties`; `type` in `blockMeshDict` (patch/wall/empty/symmetry/cyclic/…). Each row shows the candidate and its type on the right (`solver · incompressible`, `boundary condition`, `write control`, `boolean`, `ddt scheme`, …). Keep typing to filter (`type fixed`, `writeControl a`); **Tab / Enter / Space** accepts, Esc closes; multi-word values such as `uniform (0 0 0)` or `bounded Gauss upwind` are inserted whole. Numeric keys (`endTime`, `deltaT`, `writeInterval`, `tolerance`, …) have no candidates and stay quiet. The table is harvested by the bundled vscode-openfoam completion engine (`out/core/completions.js`) from real v2606 tutorial files and synthetic dictionary contexts, merged with the observed values in the keyword index: 949,689 bytes of JSON with **1,040 keywords / 12,475 candidates across 59 files** plus 542 global keywords / 3,875 candidates. `python tools/generate_openfoam_intellisense.py` rebuilds it deterministically; `tests/validate_intellisense_settings.py` checks it.

**Files explorer.** The **Files** sidebar uses a compact VS Code-style tree: thin chevrons, 23 px rows, rounded hover/selection and OpenFOAM-specific coloured icons for fields, dictionaries, polyMesh data, Allrun scripts, `.foam` markers and text/logs. `0/`, `constant/` and `system/` open with the case (their direct children such as `constant/polyMesh` are created up front); numeric result folders, `0.orig`, `postProcessing` and `sampleSets` start collapsed and are **lazily loaded** — their children are read the first time the folder is expanded, and empty or hidden-only folders show no expander; file/folder tooltips show the relative path. **No small caps:** the old 1,500-entry / depth-6 limits are gone; the safety limits are 100,000 entries / depth 32, so real cases such as the tutorial `damBreak/damBreak` (1,777 entries: 1,209 files + 568 directories, with `postProcessing/sampleSets` holding 501 time directories × 2 `.vtp` = 1,002 files) are shown completely. The tree scrolls per pixel (`ScrollPerPixel`) and shows a vertical scrollbar when content overflows; columns follow the panel width and there is no horizontal scroll. Double-click a file or select it and press **Enter** to open it in the editor. **Filtering:** typing a term in the Files search box first calls `ensureAllFilesLoaded()` to load every unexpanded directory on demand (without changing expansion state) and then filters recursively, so files inside collapsed folders are found (`gauge_2` matches 501 `postProcessing/sampleSets/<time>/gauge_2.vtp` files, about 27 rows visible at once, and auto-expands the ancestors); clearing restores the tree. **Live refresh:** `fileTreeSignature()` compares paths only (not contents, sizes or modification times; hidden entries and a root `processor0` skipped; safety limits 100,000 entries / depth 32) and rebuilds only when files or directories are added or removed, restoring expansion state, selection and scroll position (with lazy loading, expanded folders, ancestor chains and the selected path are loaded on demand before restoring). Appended log contents do not trigger a rebuild. Polling adapts: 500 ms for small cases, 1500 ms for large trees (>700 entries); on the 1,777-entry case, external additions appeared within about 2–3 s with expansion, selection and scroll preserved. Since v3.0: polling runs only while the Files page is visible and the window is not minimised (switching back catches up immediately); `setCase` skips rebuilding when the case and signature are unchanged (expansion/selection/scroll kept); clearing a filter restores the pre-filter expansion and load-all runs once per filter session; the signature enumerates each directory once (1,777-entry tutorial case about 93–108 ms → 56–66 ms, ≈ -40%); double-click/Enter toggles expansion once, and restore no longer auto-expands the direct children of a user-expanded top folder.

**Command reference.** Open **VIEW › Reference**, **RUN › Reference**, or choose **OpenFOAM Command Reference…** in `Ctrl+K`. The dialog groups 69 commands into Mesh, Parallel, Solvers, Post, Utility, Script and Shell, with usage and description columns. Search accepts several terms (`mesh check`, `-case`, `parallel`, `decompose`); matching rows are shown with live category counts. Double-click a row, or select it and press **Insert into console**; the console opens with the command and a trailing space ready to run. The same catalogue feeds Tab completion.

![Command Reference](docs/images/command_reference.png)

*OpenFOAM Command Reference: 69 commands across seven categories, live search and Insert into console. VIEW › Reference, RUN › Reference and the command palette open the same dialog.*

### 5. Physical fields and post-processing — ParaView-style review of the damBreak case

The Mesh Scene colours the mesh from OpenFOAM field files and adds Point/Cell Data switching, Field/Contour/Vectors representations, time transport and locking, view locking, perspective/orthographic projection, parallel reconstruction, Slice/Clip, Plot over Time and animation export:

1. Open a case with result time directories (or at least a populated `0/`). The bundled sample **`examples/damBreak`** is prepared for this: it is based on `OpenFOAM-v2606/tutorials/multiphase/interFoam/RAS/damBreak/damBreak`, run in WSL with OpenFOAM v2206 from t = 0 to 0.5 s (writeInterval 0.05, ASCII), and ships `0/`, `0.05 … 0.5` and logs. The original tutorial path keeps only `0.orig`; run its `Allrun` (or copy `0.orig` to `0/` and run `blockMesh`, `setFields`, `interFoam`) to generate results there, and the workbench will then offer the same fields.
2. In **Mesh Scene** pick a field in the **FIELD** selector. `alpha.water`, `p_rgh`, `p`, `U`, `k`, `epsilon`, `nut`, `nuTilda` and other scalar/vector fields found in the case are listed; `None — patch colours` returns to the boundary palette. For vector fields such as `U`, choose **Magnitude**, **X**, **Y** or **Z** in **COMP**.
3. **TIME row and Lock time.** The second overlay row holds the time controls: `|◀` (first), `◀` (previous), `▶/⏸` (play/pause, stepping every 450 ms and looping), `▶` (next), `▶|` (last); a time combo; and a 0-based frame spin box (`0 … max is N`, where N = time count − 1). The latest directory containing the field is selected first. **Lock time** freezes the current time (the button reads `Time locked`): the time combo, transport buttons, playback and frame spin are disabled and playback stops; live refresh keeps the current time while `max is` updates, and if the current time directory is deleted the selection falls back to the latest available; switching fields keeps the same time when that field has it, otherwise the latest. Verified: `◀` took 0.5 → 0.45 with frame 9 and `max is 10`; while locked a new `0.55` directory kept the time at 0.5 with `max is 11`; after unlocking `▶|` moved to 0.55, and deleting 0.55 returned to 0.5.
4. **DATA: Point Data / Cell Data.** The **DATA** selector in the first overlay row defaults to **Point Data**: vertex values are averaged from adjacent cell values (each face contributes its owner/neighbour value to its vertices) and interpolated across each face (Gouraud), producing a smooth field; switching to **Cell Data** keeps one flat colour per cell (the v3.6 behaviour), with legend subtitle `t = 0.5 · Cell Data · Cool to Warm`. The legend shows field, component, time, min/max and ticks; **Wireframe** still uses Cell Data colours. For 2D one-cell-thick meshes the camera first switches to a +Z front view; drag / wheel / Fit view still work. **Shape only** produces a smooth heat map (no cell edges or floor grid) and **Boundaries** lets you hide individual walls or the front/back plane.
5. **DISPLAY: Field / Contour / Vectors.** The third row chooses the representation; the controls after it change with it:
   - **Field**: the Point/Cell boundary colouring; Slice/Clip/Plot are available only here.
   - **Contour**: `LEVELS` (1–10, default 4) builds iso-lines / iso-surfaces at `min + range×(i+1)/(levels+1)` (four levels → 0.2/0.4/0.6/0.8); when `LEVELS=1` an `ISO` slider appears (0–1000 → [min,max], actual value shown, midpoint by default); `OPACITY` is 0–100%. Each level takes its iso value's colour on the active ramp (Invert included); 3D shows iso-surfaces and thin 2D layers read as iso-lines (`mesh_scene_contour.png` / `mesh_scene_contour_3d.png`). Contour always uses Point Data vertex interpolation, so **DATA is disabled**; legend `t = 0.5 · Contour ×4 · Cool to Warm`.
   - **Vectors**: vector fields only (`U` etc.); `DENSITY` 1–10 (default 5; target `80+60×density` = 140–680 arrows, 379 on damBreak by default), `SCALE` 0.2×–5.0× (default 3.0×) and `OPACITY` 0–100%. Arrows sit at cell centres along the cell vector, with lengths compressed by `sqrt(|U|/max|U|)`; the base field is dimmed to 40% brightness and arrows take the active scalar's colour (|U| by default, or X/Y/Z) with a lifted dark end; legend `t = 0.5 · Vectors · Cool to Warm`. Scalar fields are rejected with a toast. Vectors can overlay Wireframe/Shape only.
   Switching to Contour/Vectors closes Slice/Clip and Plot and disables their buttons; the Field representation is what those tools and the probe use.
6. **Colour presets and label colour.** Press **Palette…** (or left-click the legend) to open **Choose Preset**: 16 ParaView-style presets (Fast, Turbo, Cool to Warm, Cool to Warm (Extended), Black-Body Radiation, X Ray, Inferno (matplotlib), Black, Blue and White, Blue Orange (divergent), Viridis (matplotlib), Cold and Hot, Linear Green (Gr4L), Rainbow Desaturated, Blue - Green - Orange, Rainbow Uniform, Yellow - Gray - Blue), shown as two-column cards with a search filter, **Invert** and a footer preview; double-click or **OK** applies. **Labels…** (or right-click the legend) picks the colour of the legend title, subtitle and ticks (default `#E8F2FF`). Field colours, legend ramp and labels update immediately; both buttons also work with no field selected. Preset, Invert and label colour survive across cases within the session but are not written to INI and reset on restart.
7. **View bar, perspective and orthographic.** The bottom bar reads `+X −X +Y −Y +Z −Z | ISO Fit ↺ ↻ | Persp/Ortho | Lock/Locked` (shown when the scene is at least 760×360 px; it shifts left for the Boundaries panel and sits above a bottom-docked console): axis views reset roll/zoom/pan; ISO isometric (yaw −32°, pitch 24°); Fit resets zoom/pan/roll; ↺/↻ roll the view ±90° around the view axis (accumulated and wrapped to [−180°, 180°]); **Persp/Ortho** switches between perspective (default, camera FOV 32°, near objects larger) and orthographic (the z term removed). The projection applies to the mesh, boundaries, Slice/Clip, Contour, Vectors and probe picking; the view cube and axes keep their orientation. Left-drag orbit, right/middle-drag pan and wheel zoom are unchanged; compare `field_point_3d.png` (Persp) with `field_point_3d_ortho.png` (Ortho).
8. **Lock view.** Pressing **Lock** (it becomes `Locked`) disables drag orbit/pan, wheel zoom, double-click Fit, the axis/ISO/Fit/roll buttons and Persp/Ortho (controls grey out and the cursor becomes an arrow); legend colour clicks and Plot probe clicks still work, and changing field/time/display/Contour/Vectors is not blocked. It is independent of Lock time, resets on a new/cleared case, is stored per scene, is not written to INI, and does not block snapshot or animation.
9. **Live refresh.** Mesh Scene checks the field catalogue every 900 ms: serial cases list file names in each time directory of `timeRoot`, parallel cases include all `processor*` time directories; the signature also includes each file's **size + mtime**, so in-place rewrites and files completed after a partial write trigger a reload; **hidden or minimised scenes are not polled**, and a failed read clears the signature so the next tick retries. Reloading happens only when the field/time list or file state changed. The selected field and component are kept; a user on the latest time follows the new latest, an older selected time is kept (with Lock time the current time is always kept unless it disappears, then the latest is used); camera, Slice/Clip, Contour/Vectors parameters and Plot are not reset. Verified on damBreak (t = 0.5 as latest): copying `0.5`→`0.55` with `alpha.water` moved TIME to 0.55 and the legend to `t = 0.55` in about 2.6 s (with Lock time on, TIME stayed at 0.5 and `max is` became 11). On very long cases (e.g. 4 processors × 500 time directories) a poll can still take about 0.7–1.1 s; the Files tree signature still compares paths only, so appended logs do not rebuild it.
10. **Slice / Clip.** Press **Slice** or **Clip** in the toolbar to open the fourth overlay row (only while active) — **AXIS** (X/Y/Z), a **POS** slider with the actual coordinate, **Invert** for Clip and **Close**. Slice draws only the planar cross-section; Clip keeps one side and draws clipped original boundary faces plus the cut surface. Both require the **Field** representation, colour cut polygons from the active field/component, respect hidden Boundaries, and close with **Close**. When the plane coincides with a mesh face only one side is emitted, avoiding duplicate cross-sections. In **Point Data** the cut and clipped boundary polygons interpolate vertex values with the same lighting (legend `SLICE Z = 0.0073 · Point`; Clip also reads `· Point` and adds `· inverted` when Invert is ticked); in **Cell Data** they keep the owning cell's flat colour. The legend moves down with the data bar and never overlaps the controls.
11. **Plot over Time.** Press **Plot** (Field representation only). The dialog computes **Min / Mean / Max** at every time directory of the active field/component and draws them; **click the mesh** to place a probe (the owner cell of the nearest visible boundary face), which adds a **Probe (cell N)** curve, updates the subtitle and shows a crosshair with a `probe · cell N` label in the scene. **Export CSV…** writes commented columns (`time,Min,Mean,Max,Probe (cell N)`). The dialog is non-modal and resizable; switching to Contour/Vectors or changing field/component closes it, and closing clears the probe. Probe clicks remain available under Lock view.
12. **Animation…:** press **Animation…** at the end of the DISPLAY row (disabled without a field; locks do not block export), choose **Animated GIF** (delay, default 250 ms per frame; width, default 960 px, never upscaled; optional looping) or **PNG frame sequence**, pick an output path and export the whole time series. The data bar and boundary list are hidden while capturing; HUD, legend, toolbar and camera stay in every frame, while the temporary Plot probe and toast are excluded. A progress dialog can cancel, and the original time and UI are restored afterwards. GIFs are encoded in-process by `OFGifWriter` (GIF89a, per-frame 256-colour median-cut palette, LZW, NETSCAPE looping) with no ffmpeg or Pillow dependency; PNG frames are named `<name>_0001.png …`. Field-catalogue polling is skipped during export.
13. **Parallel cases:** open a case that was decomposed and run with `mpirun … -parallel` and not reconstructed. When processor results are newer than the root (or the root has no results), the workbench reads `processor0…N` meshes and time directories, merges cells/faces/boundaries (dropping internal processor patches) and concatenates each processor's field. The HUD/status bar reports `parallel ×N`, and the simulation tree's Fields and Latest time follow the processor results. Once `reconstructPar` makes the root results at least as new as the processors, the serial layout is used again. Parallel cases support multiple scenes, Contour and Vectors as well.

How it works: `OFFieldReader` scans time directories and reads ASCII `internalField` values (`uniform` and `nonuniform List<scalar|vector>`); `OFMeshReader` reads full `owner` and `neighbour` lists so boundary faces take the value of their adjacent cell and Slice/Clip have cell topology; `OFCaseSource` decides between the serial and parallel layout; `OFPostGeometry` derives cell→face, cell bounds/centres, plane–cell cross-sections (convex-cell approximation) and plane-clipped boundary polygons, recording each polygon vertex's source cell edge (`OFPostSample{a,b,t}`); `OFSurfaceRaster` (`ofsurfaceraster.*`, a self-contained CPU software triangle rasteriser with a z-buffer and Gouraud interpolation, QtGui/QtCore only, no OpenGL) rasterises Point Data boundary faces, Slice/Clip, Contour and Vectors triangles (2x supersampling for ≤ 14,000 visible faces in Point Data and ≤ 14,000 Slice/Clip polygons, and ≤ 16,000 triangles in Contour); `OFColorMaps` / `OFColorMapDialog` provide the 16 presets and Choose Preset; new `src/offielddisplay.*` adds `ofIsoSurfaces()` (per-cell tetrahedral decomposition + marching tetrahedra), `ofGlyphCells()` (spatial-bin selection) and `ofVectorGlyphs()` (arrow geometry); `OFGifWriter` encodes animations. With a field active, `viewOrigin()` / `viewAutoFit()` frame the mesh in the usable canvas between the data bar and the view bar and shrink it when the console is docked; `projectCameraPoint()` switches between perspective (FOV 32°, `distance − z`) and orthographic (z dropped). For a 2D mesh the empty front/back faces cover the whole domain, matching ParaView's default surface view. Binary fields/meshes are skipped (fields hint at `foamFormatConvert -ascii`). **Not provided:** streamlines, volume rendering, arbitrary plane orientation, multiple simultaneous cut planes, or `boundaryField` sampling; Slice/Clip are axis-aligned only; Contour is a cell-level tetrahedral iso-surface (faceted/stepped, not an adaptive smooth iso-surface) and produces nothing when the iso equals the global min/max; semi-transparent Contour/Vectors are not sorted by the z-buffer; Vectors needs a vector field, compresses lengths by `sqrt(|U|/max)` and dims the base field to 40% by design; Point Data vertex values are an **approximation** (averaged from adjacent cell values by face incidence; OpenFOAM's `boundaryField` or interpolation library is not read, and processor-interface vertices are not merged across processors); the legend, Plot and exported Min/Max still come from cell values.

*The `field_view`, `field_parallel`, `field_slice`, `field_clip`, `plot_over_time` and `field_animation_frame` images below were captured on v3.6/v3.7 (older layout) and are kept to illustrate parallel reading, Slice/Clip, Plot and animation export; the current v3.8 shell and data bar are shown in the hero image and the v3.8 screenshots above.*

![Field visualisation](docs/images/field_view.png)

*`alpha.water` at t = 0.5 s in `examples/damBreak`; boundaries were all visible and the field partly fills the tank. The colour bar uses Cool to Warm with the real data range.*

![Parallel field](docs/images/field_parallel.png)

*Merged `alpha.water` of the 4-processor `damBreak-parallel` case at t = 0.05 (results only in `processor*`). The HUD shows `parallel ×4`; the status bar reports the reconstructed 2,268 cells · 9,266 faces · 5 patches.*

![3D Slice](docs/images/field_slice.png)

*`SLICE Z = 0.05` on the 3D `cavity3D` case, coloured by `U` magnitude; the legend subtitle identifies the plane and the cut cells carry their own values.*

![3D Clip](docs/images/field_clip.png)

*`CLIP X = 0.05`: kept X ≤ 0.05 half with clipped wall faces and the cut surface. With **Invert** the other side is kept and the legend reads `CLIP X = 0.05 · inverted` ([image](docs/images/field_clip_invert.png)).*

![Slice with Point Data](docs/images/field_point_slice.png)

*2D `damBreak` at t = 0.5 s with **Point Data**: Slice Z interpolates vertex values across the cut plane with lighting, and the legend subtitle reads `t = 0.5 · SLICE Z = 0.0073 · Point`; the DATA/TIME/DISPLAY bar shows **DATA: Point Data** and the SLICE row.*

![3D Point Data](docs/images/field_point_3d.png)

*3D `cavity3D` (1,000 cells) coloured by `U` magnitude at t = 0.1 in **Point Data** (ISO, with the bottom view bar): vertex interpolation smooths the field across 3D boundary faces; legend `t = 0.1 · Point Data · Cool to Warm`.*

![3D Point Data slice](docs/images/field_point_3d_slice.png)

*`SLICE Z = 0.05` on the same 3D case with Point Data: cut vertices interpolate between the vertex values at the ends of their source cell edge (legend `t = 0.1 · SLICE Z = 0.05 · Point`), with the same lighting as Cell Data.*

![3D Point Data clip](docs/images/field_point_3d_clip.png)

*`CLIP X = 0.05` with Point Data: the X ≤ 0.05 side remains and its clipped walls and cut surface interpolate vertex values. With **Invert** the X ≥ 0.05 side is kept and the legend reads `CLIP X = 0.05 · Point · inverted` ([image](docs/images/field_point_3d_clip_inverted.png)).*

![3D orthographic projection](docs/images/field_point_3d_ortho.png)

*The same 3D `cavity3D` case with `U` magnitude (Point Data) switched to **Ortho**: the view-bar button reads `Ortho`, cube edges stay parallel and there is no near/far size difference; compare the perspective (`Persp`, FOV 32°) `field_point_3d.png` above.*

![3D Contour iso-surfaces](docs/images/mesh_scene_contour_3d.png)

*3D `cavity3D` with `U` magnitude at t = 0.1 in **Contour** (LEVELS = 4, OPACITY = 100%): four iso-surfaces coloured by their own iso values (legend `t = 0.1 · Contour ×4 · Cool to Warm`); the cell-level tetrahedral decomposition gives a faceted/stepped look rather than a smooth iso-surface.*

![3D Vectors](docs/images/mesh_scene_vectors_3d.png)

*The same 3D case showing `U` as **Vectors** (DENSITY = 5, SCALE = 3.0×, OPACITY = 100%, legend `t = 0.1 · Vectors · Cool to Warm`): arrows sit at cell centres and follow the local velocity, the base field is dimmed to 40%, and the lid-driven recirculation is clearly visible.*


![Plot over Time](docs/images/plot_over_time.png)

*Plot over Time for `U` magnitude on `cavity3D`: Min / Mean / Max over six times plus `Probe (cell 61)` added by clicking the lid; **Export CSV…** writes the same series.*

![GIF animation frame](docs/images/field_animation_frame.png)

*A middle frame of the exported GIF (`damBreak-parallel`, `alpha.water`, t = 0.05; 960×558, 250 ms per frame, looping).*

### 6. Multiple Mesh Scenes, Contour/Vectors and locks

**Multiple Mesh Scenes.** The **+** button on the tab bar, `Ctrl+Shift+N`, VIEW → Scenes → **New Mesh Scene**, the command palette or the scene-tab context menu all add a scene for the current case (defaults `Mesh Scene`, `Mesh Scene 2`, …). `F2`, a double-click on the tab or **Rename Scene…** renames it (dialog `Rename Mesh Scene`, prompt `Mesh Scene name:`; trimmed, non-empty, ≤60 characters; cancel leaves it unchanged). Each scene keeps its own field, time, Point/Cell mode, palette, representation and parameters, camera, Slice/Clip, lock states, boundary visibility and colours; a new scene loads the current case with `None — patch colours`, not the other scene's field or camera. Scene tabs always precede editor tabs; with more than one scene a close button appears on each scene tab (the last scene cannot be closed), and closing the current scene switches to its left neighbour, else the right. Closing the case clears all scenes but keeps the tabs. Scene names and the scene list live only in this session (not written to INI); a restart returns to a single `Mesh Scene`. Opening, refreshing and finishing a run apply the case to every scene, so large meshes or many scenes load more slowly. **There is no cross-scene lock linking**: Lock time / Lock view are independent per scene.

**Contour and Vectors.** With a field selected, pick the representation in the **DISPLAY** row:

- **Contour**: adjust `LEVELS` (1–10, default 4); with `LEVELS=1` the `ISO` slider selects one value; `OPACITY` changes transparency. Iso-lines/surfaces take their own iso value's colour on the ramp and the legend shows `Contour ×N`; Contour always uses Point Data vertex interpolation (DATA disabled).
- **Vectors**: needs a vector field (`U` etc.); `DENSITY` 1–10, `SCALE` 0.2×–5.0× and `OPACITY`. Arrow lengths are compressed by `sqrt(|U|/max)` and the base field is dimmed to 40%; scalar fields are rejected with a toast. Vectors can overlay Wireframe / Shape only.

Both representations close Slice/Clip/Plot (their buttons are disabled); switch back to **Field** to use slicing, curves and probes.

**Locks and projection.** **Lock time** in the time row freezes the current time (button becomes `Time locked`); **Lock** on the view bar freezes the view (becomes `Locked`; drag, zoom, axis views and Persp/Ortho are disabled). The two locks are independent, per scene, not written to INI, reset on a new or cleared case, and do not block snapshot or animation. **Persp/Ortho** on the view bar switches perspective (default, FOV 32°) and orthographic projection; the switch is also disabled while `Lock view` is on.

**Quiet refresh and locks.** After a successful non-mesh solver/post-processing run, each scene re-reads only the field catalogue and current field values; camera, Lock time/Lock view, Field/Contour/Vectors, Slice/Clip, hidden boundaries and boundary colours stay. Workflows ending in a mesh step, F5, failures and stops still fully reload and reset the view.

**Older screenshots.** `docs/images/` still keeps `mesh_workspace.png`, `field_view.png`, `field_slice.png`, `field_clip*.png`, `plot_over_time.png`, `field_animation_frame.png`, `run_workflow.png` and similar v3.5/3.6 captures for feature reference; they do not show the v3.8 shell. The current shell appears in the hero image and in `mesh_scene_*.png` / `console_dock.png`.

---

## OpenFOAM v2606 specifics

The command catalogue and templates were checked against the bundled `OpenFOAM-v2606` source (ESI / OpenCFD):

- Classic solver executables available in this distribution include `icoFoam`, `pisoFoam`, `pimpleFoam`, `simpleFoam`, `nonNewtonianIcoFoam`, `rhoSimpleFoam`, `rhoPimpleFoam`, `rhoCentralFoam`, `interFoam`, `interIsoFoam`, `multiphaseInterFoam`, `buoyantSimpleFoam`, `buoyantPimpleFoam`, `chtMultiRegionFoam`, `scalarTransportFoam`, `potentialFoam` and more;
- **`foamRun` is not part of this distribution** and is therefore not offered;
- Catalogue commands: `blockMesh`, `snappyHexMesh -overwrite`, `checkMesh`, `renumberMesh -overwrite`, `decomposePar`, `reconstructPar`, `surfaceFeatureExtract`, `topoSet`, `setFields`, `createPatch -overwrite`, `postProcess -latestTime`, `foamToVTK -latestTime`, `paraFoam`;
- Parallel runs use `mpirun -np <N> <solver> -parallel`; **Apply to dictionaries** updates `numberOfSubdomains` in `decomposeParDict` (adding `method scotch` if needed);
- `controlDict` is changed only by explicit **Apply to dictionaries**, with numeric validation — never silently in the background.

### Templates and samples

| Path | Description |
|------|-------------|
| `src/templates/cavity/` | 20×20×1 icoFoam transient laminar case derived from the v2606 `tutorials/incompressible/icoFoam/cavity/cavity` tutorial (only `decomposeParDict` adapted to 4 subdomains) |
| `src/templates/channel/` | simpleFoam steady laminar plane channel, 24×12×1, with laminar `turbulenceProperties`; statically validated against v2606 syntax, not yet run with a real solver |
| `src/templates/blank/` | Minimal editable icoFoam starter skeleton with TODO notes |
| `examples/lidDrivenCavity/` | Cavity template with a pre-generated ASCII polyMesh and `.foam` marker: points 882, cells 400, faces 1,640 (760 internal; movingWall 20 / fixedWalls 60 / frontAndBack 800) |
| `examples/damBreak/` | Demonstration case based on the v2606 `tutorials/multiphase/interFoam/RAS/damBreak/damBreak`; run in WSL with OpenFOAM v2206 (`blockMesh → setFields → interFoam`) to t = 0.5 s (writeInterval 0.05, ASCII), shipping `0`, `0.05 … 0.5` and logs for field display, playback, Slice/Clip, Plot and animation demos |

Templates are embedded as Qt resources, so **New Case** writes a local editable case directory. `release/examples/` ships the sample case. Static validation:

```powershell
python tools/validate_case_templates.py
python tools/generate_polymesh.py --check-only --out examples/lidDrivenCavity
```

---

## Shortcuts

| Key | Action |
|-----|--------|
| `Ctrl+N` / `Ctrl+O` | New case / Open case |
| `Ctrl+S` / `Ctrl+Shift+S` | Save current tab / Save all modified files |
| `Ctrl+W` / `Ctrl+Shift+W` | Close the active editor tab (or the current scene when a scene tab is active and more than one scene exists) / Close case |
| `Ctrl+K` or `Ctrl+Shift+P` | Command palette |
| `Ctrl+Shift+N` | New Mesh Scene |
| `F2` | Rename the current Mesh Scene (while a scene tab is active) |
| **Ctrl+\`** | Toggle the Console (dock or floating window) |
| `F5` | Refresh case (mesh, dictionaries, run controls) |
| `F6` / `Shift+F6` | Run solver / Stop the running command |
| Scene: drag / wheel / right- or middle-drag / double-click | Orbit / Zoom / Pan / Fit view (all disabled while Lock view is on) |
| Scene view bar: `+X −X +Y −Y +Z −Z` / `ISO` / `Fit` / `↺` `↻` / `Persp` `Ortho` / `Lock` `Locked` | Axis view / isometric / fit / roll ±90° / perspective or orthographic projection / lock or unlock the view |
| Scene tabs: double-click / right-click / close button × | Rename / menu (Rename Scene…, New Mesh Scene, Fit view, Save scene snapshot…, Close Scene) / close the current scene (with >1 scene) |
| Time row: first / previous / play-pause / next / last, frame index, `Lock time` | Jump to first/last, step, play (450 ms loop), type a 0-based frame number, freeze the current time |
| Console: drag title bar / double-click title bar / title-bar × | Dock left/right/top/bottom or tear off as a floating window / float or re-dock / close (status-bar toggle stays in sync); a bottom-docked console spans only the central workspace |
| Boundaries: click the colour dot / **Reset** | Recolour that patch / restore the default colours |
| Console: `Tab` / `Shift+Tab` / `↑` `↓` / `Enter` / `Esc` | Complete or cycle commands, options and paths / run the highlighted candidate / dismiss the list |
| Editor: `Tab` / `Enter` / `Space` (popup open) / `Ctrl+Space` / `Esc` | Accept a suggestion / show suggestions on demand / close the popup |
| Editor: `Space` after a keyword | Open that file/keyword's selectable settings (`writeControl `, `type `, `solver `, …) |
| Mesh Scene: `DISPLAY` / `DATA` / `Palette…` / `Labels…` / `Slice` / `Clip` / `Plot` / `Animation…` / `▶` | Field·Contour·Vectors / Point or Cell Data / colour preset / legend label colour / plane cut / clip / time chart / GIF or PNG export / play the time series; Contour `LEVELS` `ISO` `OPACITY` and Vectors `DENSITY` `SCALE` `OPACITY` live in the DISPLAY row |
| Mesh Scene: click the mesh while the Plot dialog is open | Place a probe cell for the Plot over Time curve |

More details: [docs/workbench.md](docs/workbench.md) and [docs/verification.md](docs/verification.md).

---

## Build from source

Requirements: Qt 6.10.3 (MinGW 64-bit), MinGW-w64 GCC 13+, C++17; modules Core / Gui / Widgets / Svg / SvgWidgets.

```powershell
# Windows / PowerShell (adjust to your Qt and MinGW locations)
$env:PATH = "D:\3.Wpsandother\Qt\setting\6.10.3\mingw_64\bin;D:\3.Wpsandother\Qt\setting\Tools\mingw1310_64\bin;$env:PATH"
Set-Location OpenFOAMGUI
qmake OpenFOAMGUI.pro -spec win32-g++ CONFIG+=release
mingw32-make -f Makefile.Release -j4
# Output: release\OpenFOAMworkbench.exe (TARGET = OpenFOAMworkbench)
```

The v3.0 release build (renumbered from 3.9.0; features and audit changes are unchanged): `release/OpenFOAMworkbench.exe` **2,659,328 bytes** (2027-01-02 00:28:17, FileVersion/ProductVersion **3.0.0.0**, SHA-256 `8F3CBAFAFCF782BF57917A5215DA0109D48E801A557FCE6BE5A604A1FB411C12`); clean full build **83.4 s**, **0 errors / 0 warnings**, **54 `object_script` entries / 55 objects (36 source + 17 moc + qrc_resources + Win32 resource)**, `windeployqt` exit 0. This build supersedes the earlier 3.9.0 builds; qmake generates `OpenFOAMworkbench_resource.rc` (3.0.0.0). For the Windows installer build see [docs/build.md](docs/build.md) (Inno Setup 6.7.1, `packaging/OpenFOAMworkbench/`). v3.0 tests: `field_display_check` **317/317**, `surface_raster_check` **236 checks / 0 failures**, `runtime_worker_check` bench **13/13** (echo 17 / pwd 17 / ls 23 ms, ready 15.4 s) and functional **122/122**; all static checks pass (IntelliSense SHA-256 unchanged at `F34B8F62…D9CB`, 949,689 bytes). Screenshots were not retaken; the UI appearance is unchanged and old screenshots still show older status-bar version text.

```bash
# Linux (local bash backend is implemented; Linux build was not verified on this machine)
qmake6 OpenFOAMGUI.pro CONFIG+=release
make -f Makefile.Release -j$(nproc)
```

`OpenFOAMGUI.pro` defines `OFWB_SOURCE_DIR` to help locate `examples/lidDrivenCavity` during development. When relocating the executable, keep `examples/` next to it (already provided in `release/`). The define is only a sample-case lookup fallback and plays no role in solver execution.

All legacy UI sources, resources and data have been removed from the project and build. `src/` contains only the new workbench (`workbench*.cpp`, `wb*.cpp`) and shared core components: the code editor, polyMesh reader and boundary-sync utility.

### Test and preview utilities

- `tools/validate_case_templates.py` — static validation of templates and sample;
- `tools/generate_polymesh.py` — generate/check the structured ASCII cavity polyMesh;
- `tools/generate_openfoam_intellisense.py` — rebuild `src/data/openfoam_intellisense.json` from the bundled `vscode-openfoam` keyword index and completion engine (59 file keys, 713 shared words + 1,040 keyword-setting tables with 12,475 candidates and 542 global keywords / 3,875 candidates; 949,689 bytes, deterministic);
- `tests/validate_intellisense_settings.py` — checks the settings structure, required candidates, detail labels and cross-file fallback rules;
- `tests/mock-openfoam/` — **WSL mock runtime for UI testing only** (emits mock markers, writes no fake results; blockMesh only recognises the 20×20×1 cavity seed);
- `tests/ui_preview/` — offscreen command-palette renderer used for documentation screenshots.
- `tests/icon_preview/` — renders `src/icons/openfoam-workbench.svg` at each PNG size (used for the `.ico` and docs);
- `tests/editor_preview/` — offscreen renderer for the completion card and keyword-settings card (accepts a typed snippet such as `write`, `writeControl ` or `type fixed`);
- `tests/gif_writer_check/` — standalone `OFGifWriter` test project plus Pillow verification (frame count, duration, looping, pixel error);
- `tests/plot_preview/` — offscreen `OFPlotDialog` preview and 42-check self-test (curves, CSV, close/probe refresh).
- `tests/colormap_preview/` — offscreen preview and self-test for the 16 colour presets and the **Choose Preset** dialog (`selftest.log`: 194 checks; 9 screenshots in `screenshots/` plus 17 swatch strips in `swatches/`);
- `tests/surface_raster_check/` — `OFSurfaceRaster` self-test (`selftest.log`: 236 checks; 20 images in `images/`; includes a 1080p 40k-triangle benchmark);
- `tests/runtime_worker_check/` — QCoreApplication harness and benchmarks for the persistent worker, legacy fallback, stop and destructor cleanup (`main.cpp`, `runtime_worker_check.pro`, `runtime_legacy_check.pro`, `README.md`, frozen `legacy/`, `results/` logs; worker 122 PASS, forced legacy 88 PASS; build directories are not kept — the harness creates `build/` and `build-legacy/` itself; v3.0 bench 13/13: echo 17 / pwd 17 / ls 23 ms, ready 15.4 s);
- `tests/field_display_check/` — standalone self-test, benchmarks and offscreen previews for the Contour/Vectors geometry module (`offielddisplay.*`): `selftest.log` reports **317 checks / 0 failed**; 3 preview images in `images/`; on real damBreak (2,268 cells) 5-level iso 5.88 ms, glyph 399 arrows / 9,576 tris 3.90 ms, `ofGlyphCells` 0.17 ms;
- `tools/make_app_icon.py` — packs the rendered icon PNGs into `src/bychen.ico` and the docs preview (Pillow).

---

## New source layout

```
OpenFOAMGUI/
├── src/
│   ├── main.cpp                     # launches OpenFOAM Workbench (supports --case <dir>)
│   ├── workbenchwindow.*            # shell: QMainWindow; full-width ribbon (setMenuWidget), left Workspace dock, central scene/editor tabs, multiple Mesh Scenes, dockable console, fixed title OpenFOAM Workbench
│   ├── workbenchcommands.cpp        # command dispatch, dialogs, palette and tree actions
│   ├── workbenchinspector.cpp       # context property sheet content
│   ├── workbenchrun.cpp             # Run Setup writes, solver/workflow queues, stop, progress
│   ├── wbtheme.*                    # palette, icons, scoped QSS
│   ├── wbribbon.*                   # collapsible ribbon: tab strip + on-demand command area
│   ├── wbsimulationtree.*           # Workspace dock: Simulation / Files / Runtime / Setup / Properties; Files tree lazy loading, load-all filter with expansion restore, skip-unchanged-case rebuilds, polling only while Files is visible (500/1500 ms)
│   ├── wbmeshscene.*                # Mesh Scene: grouped toolbar, DATA/TIME/DISPLAY rows, Field/Contour/Vectors, Slice/Clip/Plot, time/view locks, perspective/orthographic, auto-fit, view bar, 900 ms field-catalogue refresh (size+mtime signature), reusable per-scene raster buffer
│   ├── offfieldreader.*             # ASCII field discovery + uniform/nonuniform internalField reader (parallel merge, uniform expansion)
│   ├── ofcasesource.*               # serial vs parallel processor0…N layout detection and time directories
│   ├── ofpostgeom.*                 # cell topology cache, Slice cross-sections and Clip geometry
│   ├── ofgifwriter.*                # built-in GIF89a animation encoder (median-cut palette, LZW, looping)
│   ├── ofplotdialog.*               # Plot over Time chart dialog, probe series and CSV export
│   ├── ofcolormap.*                 # 16 ParaView-style colour-map presets (OFColorMaps)
│   ├── ofcolormapdialog.*           # Choose Preset dialog (search, Invert, preview)
│   ├── ofsurfaceraster.*            # CPU software triangle rasteriser (Gouraud, z-buffer, 2x supersampling; no OpenGL)
│   ├── offielddisplay.*             # Contour (marching-tetrahedra iso-surfaces) and Vectors (arrow glyphs, spatial binning)
│   ├── wbcase.*                     # case scanner, owner/patch/field parsing, explicit writers
│   ├── wbruntime.*                  # WSL/local bash execution, discovery, probing, persistent command worker + legacy fallback; Stop over worker stdin (OFWB_STOP/OFWB_KILL)
│   ├── wbruntimepanel.*             # left Runtime tab: background auto-detect, Test & apply, status card
│   ├── wbcatalog.*                  # v2606 command & solver catalogue, pipeline builder
│   ├── wbrunpanel.*                 # Run Setup page (hosted in the Workspace dock)
│   ├── wbinspector.*                # Properties page (hosted in the Workspace dock)
│   ├── wbconsole.*                  # output + command console (16 ms / 1,000-line raw batching, undo off for read-only logs)
│   ├── wbcommandref.*               # searchable command catalogue (utilities, solvers, helpers, shell)
│   ├── wbcommandreferencedialog.*   # OpenFOAM Command Reference dialog
│   ├── wbnewcasedialog.*            # New Case template dialog
│   ├── wbcommandpalette.*           # Ctrl+K command palette
│   ├── ofintellisense.*             # per-dictionary + shared vocabulary and keyword → setting values
│   ├── data/openfoam_intellisense.json  # generated from the vscode-openfoam index and engine (949,689 bytes)
│   ├── templates/                   # v2606 templates (cavity / channel / blank)
│   ├── icons/                       # tab-close and other SVG assets
│   ├── codeeditor.* / ofhighlighter.* / languagedetector.* / linenumberarea.*  # built-in code editor
│   ├── ofmeshreader.*               # ASCII polyMesh reader for the 3D scene
│   ├── syncboundaries.*             # blockMeshDict → 0/ field patch sync
│   └── bychen.ico                   # application icon
├── examples/lidDrivenCavity/        # sample case with ASCII polyMesh
├── examples/damBreak/               # damBreak tutorial copy with real 0…0.5 s fields (v2206 run)
├── tests/mock-openfoam/             # mock test runtime (not shipped as a solver)
├── tests/ui_preview/                # offscreen palette preview
├── tests/icon_preview/              # SVG → PNG icon renderer
├── tests/editor_preview/            # offscreen completion / keyword-settings card preview
├── tests/gif_writer_check/          # GIF encoder tests and Pillow verification
├── tests/plot_preview/              # Plot over Time preview and self-test
├── tests/colormap_preview/          # colour presets and Choose Preset preview/self-test (194 checks, 9 screenshots + 17 swatches)
├── tests/surface_raster_check/      # software rasteriser self-test (236 checks, 20 images, 40k-triangle benchmarks)
├── tests/runtime_worker_check/      # persistent worker / legacy tests and benchmarks (README, results/, legacy/)
├── tests/field_display_check/       # Contour/Vectors geometry self-test, benchmarks and previews (317 checks, 3 images)
├── tools/                           # mesh generator, template validator and intellisense generator
├── packaging/OpenFOAMworkbench/     # Windows installer (Inno Setup 6.7.1; scripts, staging, output; git-ignored)
└── docs/images/                     # README screenshots (15 new/retaken from the 3.8 release build; older 3.5/3.6 images kept for reference)
```

---

## Legacy interface removal

The v3.1 cleanup remains in force in v3.2, v3.3, v3.4, v3.5, v3.6, v3.7 and v3.8; it was a full removal rather than a hidden entry point:

- the v2.0.5 main window, Classic IDE menu and code path are deleted;
- the old case browser, file viewer, BC Studio, turbulence model panel, fvSchemes/fvSolution panel, snappyHexMesh panel, dictionary wizards and their JSON data resources are deleted;
- every Physics / Regions ribbon button and Properties action that opened a legacy wizard has been replaced by a direct editor action for the corresponding dictionary or field;
- the old Y+ / turbulence calculators, Run Python, Run C++ and dark theme are removed together with the legacy UI;
- the build no longer compiles or links any legacy UI object; no Classic IDE window or hidden fallback exists at runtime.

Useful low-level capabilities from the old codebase — the multi-tab code editor, OpenFOAM syntax highlighting/completion, ASCII polyMesh reader and boundary-name sync — are retained as shared components used only by the new workbench.

---

## Known limitations

- Real end-to-end execution was verified with OpenFOAM v2206 in WSL, not with v2606 binaries (the machine only has the v2606 source tree). The command catalogue targets v2606; install v2606 in WSL to use that exact distribution. Starting with v3.2 the workbench prefers v2606 paths and otherwise accepts an installed classic OpenFOAM.
- Editor completion is vocabulary/knowledge-based (per-file and shared keys/values from v2606 tutorials and source plus setting candidates from the vscode-openfoam completion engine). It is not a semantic type checker and never validates whether a BC combination or case is solvable. Numeric keys (`endTime`, `deltaT`, `tolerance`, …) have no candidates; `fvSchemes`' `default` list aggregates ddt/grad/div/laplacian/interpolation/snGrad blocks and relies on the right-hand type label.
- The boundary list affects only the preview rendering: hiding a patch never edits `polyMesh` or field files. The dimension line reports the unitless bounding-box extent and volume, not cell size or physical units. Boundary colour overrides are preview-only; they survive field changes and F5 mesh reloads, are cleared by a new or reopened case (including the post-run refresh), and **Reset** restores the defaults.
- The console's dock area and floating geometry are written to user INI and restored (hidden) at the next start; a floating console is a separate top-level window. **Reset layout** returns it to the bottom and hides it. Docked at the bottom it spans only the central workspace: Workspace is a fixed left dock (full height, no title bar, not draggable or closable); `outerSizes` stores only the Workspace width (old two-value entries use the first). The window title bar is fixed to `OpenFOAM Workbench`; the case name appears only in the ribbon chip, scene-tab tooltips and logs. Colour preset, Invert and legend-label colour are kept across cases only within the session and are not written to INI (restart restores Cool to Warm / `#E8F2FF`); boundary overrides are not written to INI either.
- Multiple Mesh Scenes: the scene list and custom names are not persisted (a restart returns to a single `Mesh Scene`); each scene holds its own copy of mesh/field data, and open/refresh/post-run load every scene, so large cases or many scenes are slower; there is no cross-scene Lock time / Lock view linking and no drag-reorder of scene tabs; closing a scene while a command runs is visual only; closing the case clears all scenes but keeps the tabs; the last scene cannot be closed.
- Quiet refresh is deliberately narrow: only successful solver/post-processing runs whose last step is not `blockMesh`/`snappyHexMesh`/`renumberMesh` (solver alone, solver + postProcess/reconstruct workflow, single `checkMesh`) keep the display state; F5, Clean time dirs, workflows ending in mesh steps, failures/stops and non-whitelisted Console commands still fully reload and reset the view.
- Live refresh: the Files tree signature compares paths only (no contents, sizes or mtime), so appended logs do not rebuild it; polling runs only while the Files page is visible and the window is not minimised (switching back catches up; no background walk on other pages); 500 ms for small trees and 1500 ms for large trees (>700 entries). The first filter loads all unexpanded folders (may pause briefly on a large case); clearing restores the pre-filter expansion; safety limits remain 100,000 entries / depth 32, skipping hidden entries and a root `processor0`. The field catalogue polls every 900 ms with a signature that includes file names and each file's **size + mtime** (in-place rewrites and completed partial writes are detected), does not poll hidden/minimised scenes and retries after a failed read; on very long cases (e.g. 4 processors × 500 time directories) a poll can still take about 0.7–1.1 s; `discoverFields` resolves once more, field parsing is regex-based (a 1M-cell vector takes about 1.2–1.8 s), and Plot/probe still read every time synchronously.
- Commands in WSL run in a persistent worker: `warmUp()` starts `bash --noprofile --norc`, sources the bashrc once and never runs a solver; the worker and its children are cleaned up at application exit. The worker falls back to the legacy one-`wsl.exe`-per-command path when it is not ready (cold WSL, command too early), fails to boot, is cooling down, dies mid-command or misses the 6 s BEGIN acknowledgement. Cold-WSL READY was measured at 15.9 s (30 s boot timeout), so the first command may still take the legacy path. A Windows Git Bash "local shell" does not host a worker. On the worker path `$$` is the worker bash PID (`$BASHPID` is the command subshell); background children left in the command's process group are terminated when the subshell exits, while the legacy path leaves them detached as before. Since v3.0 Stop writes `OFWB_STOP`/`OFWB_KILL` to the worker stdin: the `stop()` call takes about 0 ms and `stop → finished` about 10–29 ms; a SIGTERM-ignoring command still gets the 1.5 s grace before SIGKILL, the pidfile helper remains only as a fallback for a wedged worker, and the legacy fallback path is unchanged. Timings are from this test machine in a warm WSL.
- Field visualisation reads **ASCII** `volScalarField` / `volVectorField` internal values. Cell Data paints one flat colour per cell; Point Data averages adjacent cell values at mesh vertices by face incidence and interpolates them across faces — an **approximation** that does not read OpenFOAM's `boundaryField` or interpolation library and does not merge processor-interface vertices, so fields may be discontinuous across processor boundaries. A vertex with no contributing cell is NaN: a boundary face with such a vertex is skipped, while Slice/Clip polygons fall back to the owning cell value. **Wireframe** still uses Cell Data colours, and legend/Plot/export Min/Max always come from cell values. Point Data/Contour/Vectors are rasterised on the CPU (Point Data 2x supersampling up to 14,000 visible faces; Contour 2x up to 16,000 triangles), so very large meshes or heavy overdraw redraw more slowly than flat Cell Data and animation export re-rasterises every frame. Streamlines, volume rendering, arbitrary/multiple planes and `boundaryField` sampling are not provided; binary fields are skipped until converted with `foamFormatConvert -ascii`.
- **Contour**: iso-surfaces come from cell-level tetrahedral decomposition plus marching tetrahedra (`ofIsoSurfaces()`); 3D surfaces are faceted/stepped rather than smooth or adaptively refined; an iso equal to the global min/max yields no triangles (`ISO` slider ends are empty as expected); Contour always uses Point Data vertex averages (DATA disabled, no `boundaryField`); OPACITY goes through the z-buffer, so overlapping semi-transparent iso-surfaces are not composited; only LEVELS=1 offers a single hand-picked value; colours follow each iso value's position on the ramp (Invert included).
- **Vectors**: vector fields only (`U` etc.; scalar fields are rejected with a toast); `ofGlyphCells()` spatial binning only targets `80+60×DENSITY` (140–680) arrows — the actual count depends on the mesh and occupied bins (379 on damBreak by default); arrow lengths are compressed by `sqrt(|U|/max|U|)` rather than linear, and the 40%-dimmed base field with a lifted dark end (`0.92×c+30`) is a deliberate legibility choice; arrows draw over the field and the z-buffer sorts arrows only; semi-transparent arrows are not sorted. Switching to Vectors closes Slice/Clip/Plot.
- **Time/view locks and projection**: Lock time freezes the current time (a new time directory while locked keeps the current time and updates `max is`; a deleted current time falls back to the latest); Lock view disables mouse and view-bar interaction (legend colour clicks and Plot probe clicks still work); both are per scene, not written to INI, reset on a new or cleared case, do not block snapshot/animation, and are not linked across scenes. Persp (default, FOV 32°) / Ortho changes only the projection, not the view cube/axes, and cannot be switched while the view is locked.
- **Auto-framing**: with a field active, `viewOrigin()` / `viewAutoFit()` frame the mesh between the data bar and view bar (2D ≈0.53·min, 3D ≈0.66·min, 0.94 of the usable height, clamped 0.32–1.15); wheel zoom remains a relative `m_zoom`. Non-field views keep the old 0.535 height origin. A bottom-docked console shrinks the scene and the mesh scales down; very narrow windows (<~900 px) may crowd the data-bar controls.
- Parallel reading supports ASCII `polyMesh` and ASCII fields only; every selected `processorN` must contain the field at that time. Processor-internal patches are not drawn. All-uniform processor fields collapse to a single value; mixed uniform/non-uniform fields expand uniform parts using each processor's owner cell count. Missing or binary processor data fails with a clear message. Layout detection compares the newest field time in the root and processor0: newer reconstructed root results win (serial), otherwise the merged processor view is used.
- Slice/Clip cross-sections come from cell-edge/plane intersections under a convex-cell assumption: Cell Data uses the owning cell's value; Point Data interpolates between vertex values along each vertex's source cell edge (`OFPostSample{a,b,t}`), falling back to the cell value for NaN vertices. When the plane coincides with a mesh face only one side is emitted. Clip shows the kept side's original boundary faces plus the cut surface, not the interior of cut cells.
- Plot over Time is a snapshot of Min/Mean/Max per time directory for the active field/component (single linear Y axis); the probe is the owner cell of the nearest visible boundary face. Changing field/component closes the dialog; time playback does not recompute the curves. It is not a validated quantitative post-processor.
- Animation export captures the current camera and field/component only. GIFs use a per-frame 256-colour local palette with no dithering or transparency and delays rounded to GIF centiseconds; PNG frames keep the viewport size. Solver runs are not recorded live, and field-catalogue polling is skipped during export; export frames exclude the temporary Plot probe and toast but keep the HUD, legend and toolbar as documented (the field bar and boundary list are hidden).
- The view bar offers ±X/±Y/±Z, ISO, Fit, ±90° roll, Persp/Ortho and Lock/Locked; there is no free roll input or camera save/bookmark, and the bar is hidden below a 760×360 px scene. With Lock view on, axis views, ISO, Fit, roll and the projection switch are all disabled; free orbit/pan/zoom behave as in v3.7.
- Refresh policy: successful read-only Console commands skip reloads; a successful non-mesh solver/post-processing run uses quiet refresh (camera, Lock time/Lock view, Field/Contour/Vectors, Slice/Clip and hidden boundaries preserved, fields/time re-read); F5, Clean time dirs, workflows ending in `blockMesh`/`snappyHexMesh`/`renumberMesh`, other single commands, non-read-only Console commands, failures and stops still fully `setCase` and reset the view. Run Setup workflow checks and unapplied edits survive Apply/refresh/run end (`dirty` clears on case open/close).
- v3.0 CUA regression covered: version bar 3.0, read-only Console (`echo`/`foamListTimes`) keeping Contour and time, redirect commands fully reloading, Apply keeping the workflow, an `icoFoam` + `postProcess` workflow (about 9.6 s) quietly refreshing with Contour and time 0.5, Files filter/clear restoring expansion, and Enter toggling directories. A full Run Workflow including `blockMesh` and other mesh steps was not re-run end to end. No new unit tests were added for `workbenchrun` or the Files tree — verification relies on the existing tests, benchmarks and the CUA run; the reverse-Clip ownership case when the plane coincides with a mesh face was only statically checked and is unchanged. Screenshots were not retaken (old screenshots still show v3.8.x status-bar text; UI appearance is unchanged); on the 3D case only −Y/+Z were clicked individually and probe picking under roll was not re-tested. Details are in `docs/verification.md`.
- Windows installer: `OpenFOAMworkbench-Setup-3.0.exe` is about 46 MB and **not code-signed** (SmartScreen may warn about an unknown publisher); the wizard is English-only (the app and HTML docs are bilingual); no OpenFOAM solver is bundled, solving still needs WSL2 with OpenFOAM installed; there is no auto-update; uninstalling keeps user INI (`%APPDATA%\OpenFOAMGUI\`). The executable is now `OpenFOAMworkbench.exe`, while the project file remains `OpenFOAMGUI.pro`, the window title remains `OpenFOAM Workbench`, and the user-settings directory plus the Debian package/command names (`openfoamgui`, `/usr/bin/openfoamgui`) are unchanged. The installer's final byte size/time/SHA-256 (and the release exe checksum) are written to `packaging/OpenFOAMworkbench/output/SHA256SUMS.txt`.
- The bundled `examples/damBreak` was run with WSL **OpenFOAM v2206**, not v2606 binaries; it is a demonstration case, not a validated reference solution.
- The mesh preview reads **ASCII** polyMesh; binary polyMesh is rejected with a clear hint (`foamFormatConvert`).
- Very large meshes are capped for the interactive boundary preview and report the cap in the HUD; the scene is not a quantitative post-processor.
- Only the classic solver set of OpenFOAM v2606 is offered; `foamRun` is not part of this distribution.
- The `channel` template is original and statically validated; run checkMesh / simpleFoam in your real environment before production use.
- ParaView is searched on PATH; otherwise the workbench tries `paraFoam` through the runtime (requires WSLg/display forwarding) or suggests Write VTK.

---

## Links

- Online docs: [openfoamgui.readthedocs.io](https://openfoamgui.readthedocs.io/)
- GitHub: [github.com/byChen47/OpenFOAMGUI](https://github.com/byChen47/OpenFOAMGUI)
- OpenFOAM: [openfoam.com](https://www.openfoam.com/)
- ParaView: [paraview.org/download](https://www.paraview.org/download/)

## License

Educational and research use in CFD workflows. OpenFOAM is a registered trademark of its respective owners; this workbench is an independent front end and bundles no solver.
