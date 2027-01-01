# Colour presets & "Choose Preset" dialog (`OFColorMaps`, `OFColorMapDialog`)

ParaView-style colour ramps for the Mesh Scene, plus the "Choose Preset" dialog
that lets the user pick one (with search, Invert, live gradient previews and
double-click to apply).

| Piece | Files |
| --- | --- |
| Preset table + interpolation (QtGui/QtCore only, no Widgets) | `src/ofcolormap.h`, `src/ofcolormap.cpp` |
| "Choose Preset" dialog (Qt Widgets) | `src/ofcolormapdialog.h`, `src/ofcolormapdialog.cpp` |
| This offscreen preview / self-test harness | `tests/colormap_preview/` |

The harness builds the real sources against the shared `src/wbtheme.*` theme,
renders the dialog and reference colour sheets offscreen to PNG, and runs 194
self-test checks through real Qt mouse/key/exec events and pixel sampling.

## Public API

```cpp
// src/ofcolormap.h — no QtWidgets dependency
struct OFColorMapStop { double pos; QColor color; };
struct OFColorMap {
    QString name;
    QVector<OFColorMapStop> stops;
    QColor colorAt(double t, bool inverted = false) const;
};
class OFColorMaps {
public:
    static const QList<OFColorMap> &presets();           // 16 presets, screenshot order
    static const OFColorMap *find(const QString &name);  // exact match, else nullptr
    static QStringList names();
    static QColor colorAt(const QString &name, double t, bool inverted = false); // unknown -> Cool to Warm
    static QString defaultPresetName();                  // "Cool to Warm"
    static bool isKnown(const QString &name);
};
```

* `colorAt(t, inverted)` clamps `t` to `[0, 1]` (NaN counts as 0), replaces `t`
  with `1 - t` when `inverted`, and linearly interpolates the surrounding stops
  in RGB (`qRound` per channel). `colorAt(0, true) == colorAt(1, false)`.
* `find()` is exact and case-sensitive; `isKnown()` follows `find()`.
  `OFColorMaps::colorAt("turbo", …)` therefore falls back to Cool to Warm, and
  so does an empty or unknown name. `find()` returns a pointer into the static
  `presets()` list (stable for the process lifetime; thread-safe construction).
* `presets()` returns 16 entries in the order requested (ParaView's "Choose
  Preset" order): Fast, Turbo, Cool to Warm, Cool to Warm (Extended), Black-Body
  Radiation, X Ray, Inferno (matplotlib), Black, Blue and White, Blue Orange
  (divergent), Viridis (matplotlib), Cold and Hot, Linear Green (Gr4L), Rainbow
  Desaturated, Blue - Green - Orange, Rainbow Uniform, Yellow - Gray - Blue.
  Cool to Warm is third, as in the list; callers that want it first can special
  case it.

```cpp
// src/ofcolormapdialog.h
class OFColorMapDialog : public QDialog {
    Q_OBJECT
public:
    explicit OFColorMapDialog(const QString &currentPreset, bool inverted, QWidget *parent = nullptr);
    QString selectedPreset() const;   // always a known preset name
    bool inverted() const;            // current Invert checkbox state
    // Helpers, also used by tests:
    void setSearchText(const QString &text);
    QStringList visiblePresets() const;          // names currently listed
    QRect presetRect(const QString &presetName) const; // card rect in the list viewport (null if hidden/off-screen)
};
```

### Integrating in the Mesh Scene

```cpp
#include "ofcolormap.h"
#include "ofcolormapdialog.h"

// The lead adds src/ofcolormap.{h,cpp} and src/ofcolormapdialog.{h,cpp} to
// OpenFOAMGUI.pro; the dialog uses wbtheme.h (already in the project).

OFColorMapDialog dialog(m_colorPreset, m_colorInverted, parent);
if (dialog.exec() == QDialog::Accepted) {
    m_colorPreset = dialog.selectedPreset();   // known name, e.g. "Viridis (matplotlib)"
    m_colorInverted = dialog.inverted();
    updateMeshColoursAndLegend();              // repaint using the two values below
}

// Colouring / legend sampling (cheap; the table is static):
const QColor c = OFColorMaps::colorAt(m_colorPreset, t, m_colorInverted);
// or cache the map pointer once:
const OFColorMap *map = OFColorMaps::find(m_colorPreset);
const QColor c2 = map ? map->colorAt(t, m_colorInverted) : QColor(59, 76, 192);
```

* The constructor never calls `exec()` or `show()`; it sets `windowTitle`
  "Choose Preset", `setModal(true)`, 760×560 default and 600×420 minimum.
* `selectedPreset()` reflects the selection currently shown in the dialog: read
  it after `exec()` returns `QDialog::Accepted`. On `Rejected` it may hold the
  in-dialog selection; ignore it then. An unknown `currentPreset` (or empty,
  or wrong case) falls back to "Cool to Warm".
* If the search hides the selection, `selectedPreset()` keeps the last valid
  name and OK is disabled (Enter does nothing) until a card is visible again;
  clearing the search restores that selection and re-enables OK.
* `OFColorMaps::colorAt` also falls back to Cool to Warm, so a stale persisted
  name can never leave the mesh uncoloured.
* Build note: `src/ofcolormapdialog.cpp` contains an internal `Q_OBJECT` class
  (`OFColorMapList`) and ends with `#include "ofcolormapdialog.moc"`. This is
  the standard qmake automoc pattern and was verified with a standalone shadow
  qmake build; the main app's qmake build picks it up the same way.

## Preset table (as delivered)

The colour data was sampled from ParaView's own preset definitions
(`Remoting/Views/ColorMaps.json` on the ParaView master branch, fetched
2026-01-01) with the interpolation space ParaView uses for each preset (RGB, or
CIELAB via VTK's `RGBToLab`/`LabToRGB` for Lab/CIELAB entries). "Viridis
(matplotlib)" and "Inferno (matplotlib)" correspond to the JSON entries
"Viridis" and "Inferno" (the `(matplotlib)` suffix is the label required in the
dialog). The 7–17 RGB stops per preset are fixed tables in `ofcolormap.cpp`.

| # | Preset | Stops | Endpoints (0 → 1) | Stop placement | Max / mean error vs ParaView LUT* |
| --- | --- | ---: | --- | --- | --- |
| 1 | Fast | 17 | `#0E0E78` → `#96141E` | adaptive | 1.9 / 0.68 |
| 2 | Turbo | 17 | `#30123B` → `#7A0403` | uniform (256-point table) | 6.8 / 2.13 |
| 3 | Cool to Warm | 17 | `#3B4CC0` → `#B40426` | 5 legacy stops sampled at 17 uniform positions | see note below |
| 4 | Cool to Warm (Extended) | 17 | `#000059` → `#591236` | adaptive; step at 0.5 preserved | 5.0 / 1.43 |
| 5 | Black-Body Radiation | 11 | `#000000` → `#FFFFFF` | control points 0, 0.4, 0.8, 1 + fillers | 0.9 / 0.36 |
| 6 | X Ray | 9 | `#FFFFFF` → `#000000` | white → black, 9 uniform stops | 1.0 / 0.31 |
| 7 | Inferno (matplotlib) | 17 | `#000004` → `#FCFFA4` | adaptive (256-point table) | 2.8 / 1.23 |
| 8 | Black, Blue and White | 7 | `#000000` → `#FFFFFF` | control points 0, 0.333, 0.666, 1 + midpoints | 1.0 / 0.37 |
| 9 | Blue Orange (divergent) | 17 | `#16014C` → `#300012` | adaptive | 11.8 / 3.65 |
| 10 | Viridis (matplotlib) | 17 | `#440154` → `#FDE725` | adaptive (256-point table) | 2.0 / 0.80 |
| 11 | Cold and Hot | 13 | `#00FFFF` → `#FFFF00` | control points 0, 0.45, 0.5, 0.55, 1 + fillers | 0.8 / 0.28 |
| 12 | Linear Green (Gr4L) | 17 | `#0E1C1F` → `#FFFBE6` | adaptive | 3.3 / 0.70 |
| 13 | Rainbow Desaturated | 8 | `#4747DB` → `#E04D4D` | all 8 official control points | 0.5 / 0.32 |
| 14 | Blue - Green - Orange | 17 | `#D4E8FA` → `#730200` | adaptive | 6.5 / 2.26 |
| 15 | Rainbow Uniform | 17 | `#0561FF` → `#AE0D6A` | adaptive | 2.1 / 0.53 |
| 16 | Yellow - Gray - Blue | 17 | `#4D0C17` → `#E3F4FB` | adaptive; step near 0.328 preserved | 5.5 / 2.19 |

\* Error in 8-bit channel units (0–255), measured at 1001 evenly spaced samples
against the full official LUT (evaluated in its own RGB or CIELAB space), mean
and maximum over the three channels. It includes 8-bit stop quantisation and
the linear-RGB interpolation between stops. "Turbo" uses the 256-point Google
Turbo table; "Rainbow Uniform" has 43 control points, so adaptive placement
matters most for the Lab/CIELAB-interpolated and dense maps.

**Cool to Warm / legacy consistency.** The mesh scene historically used the
five-stop Cool to Warm ramp in `fieldColorAt()` (`wbmeshscene.cpp`: 59,76,192 at
0; 120,148,224 at 0.25; 221,221,221 at 0.5; 245,156,125 at 0.75; 180,4,38 at 1).
The preset keeps exactly those control colours, sampled at 17 uniform positions:
`colorAt()` is **exact** at 0, 0.25, 0.5, 0.75 and 1, and within **1/255** of
`fieldColorAt()` at every other tested point (1001 samples; 825 differ by one
8-bit step from rounding, none by more). It is therefore *not* ParaView's
current Msh-interpolated "Cool to Warm" (the two differ subtly around the
middle); this is deliberate so the Mesh Scene's default look is unchanged.

## Dialog behaviour and look

Light workbench theme (surface `#F7FAFD`, white cards, accent `#146EF5`, fonts
from `WbTheme::uiFont`), self-contained stylesheet (`WbTheme::styleSheet()` +
dialog-specific rules):

* **Header** — "Choose Preset" (21 px demibold), subtitle, and a count on the
  right ("16 presets" → "4 of 16 presets" → "0 of 16 presets" while searching).
* **Search** — `QLineEdit` with the workbench search glyph as leading action,
  placeholder `Search …`, and a themed trailing **clear** action (workbench
  "close" glyph) that appears only when there is text. (The native
  `setClearButtonEnabled(true)` glyph is invisible under the offscreen
  platform, hence the themed action.) Filtering is a case-insensitive substring
  match on the preset name; leading/trailing whitespace is ignored. No fuzzy
  matching or punctuation normalisation.
* **Invert** — a `QCheckBox` in a white pill to the right of the search box.
  Ticking it mirrors every card's gradient bar and the footer preview
  immediately (no layout change); an "Inverted" pill appears in the footer.
* **Preset grid** — custom-painted `QAbstractScrollArea` with exactly two
  columns at every width, 78 px cards, 12 px gaps, vertically scrollable.
  Each card: a 20 px rounded gradient bar sampled at 256 `colorAt()` points,
  the preset name (13 px demibold, elided with "…" if ever needed), and on the
  selected card a 19 px accent check badge.
  * Unselected: white card, `#DDE5EF` 1 px border, 1 px soft shadow.
  * Hover: `#F8FBFF` fill, `#9FC2F3` border.
  * Selected: `#EEF5FF` fill, 2 px `#146EF5` border, dark-blue name, check
    badge; when the grid itself has keyboard focus, a soft accent halo is
    added around the selected card.
  * Edge fades: 16 px bottom / 12 px top `#F7FAFD` fades appear only when more
    rows exist in that direction, so a partly visible row (e.g. at the 600×420
    minimum) fades out instead of being cut abruptly. The scroll-into-view
    margins (14/20 px) keep the selected card clear of both fades.
  * Empty state: search glyph in a soft disc, **"No presets match"** and
    "Try a different search term."
* **Footer** — 148×14 live gradient strip for the selection, preset name,
  "Inverted" pill when applicable, stretch, **Cancel** (white) and **OK**
  (accent primary, default button). OK is disabled on a no-match search.
* **Keyboard** — search box has focus on open. While any control has focus:
  Up/Down = ±1 row (±2 cards), PageUp/PageDown = ±6 rows. On the grid:
  Left/Right = ±1 card, Home/End = first/last. Enter (on the grid or in the
  search box) accepts the current selection; Esc rejects; Space toggles Invert
  when the checkbox has focus. Tab order follows creation (search → invert →
  grid → Cancel → OK).
* **Mouse** — click selects (and gives the grid keyboard focus), double-click
  selects and accepts immediately, hovering highlights, wheel scrolls, clicking
  the gap/empty area does nothing; the scrollbar works as usual.
* **Sizing** — default 760×560, minimum 600×420, freely resizable, no size grip.
  At 760×560 four full rows (8 cards) are visible; at 1000×700 six rows; at
  600×420 two full rows plus a fading third. Opening with the last preset
  ("Yellow - Gray - Blue") scrolls it into view; opening with the default
  leaves the grid at the top.

Object names for `QTest::findChild` / styling are listed in
`src/ofcolormapdialog.h`: `OFColorMapDialog`, `OFColorMapSearch`,
`OFColorMapClear` (QAction), `OFColorMapInvert`, `OFColorMapList`,
`OFColorMapListViewport`, `OFColorMapPreview`, `OFColorMapSelection`,
`OFColorMapInvertTag`, `OFColorMapCount`, `OFColorMapOk`, `OFColorMapCancel`.

## Build and run

```powershell
$env:PATH = 'D:\3.Wpsandother\Qt\setting\6.10.3\mingw_64\bin;D:\3.Wpsandother\Qt\setting\Tools\mingw1310_64\bin;' + $env:PATH
$env:QT_QPA_PLATFORM = 'offscreen'
$env:QT_QPA_FONTDIR  = 'C:\Windows\Fonts'

# Recommended: shadow build in %TEMP% so the test folder stays clean.
$build = Join-Path $env:TEMP 'colormap_preview_build'
New-Item -ItemType Directory -Force -Path $build | Out-Null
Set-Location $build
qmake 'D:\7.Harness\OpenFOAMGUI\OpenFOAMGUI\tests\colormap_preview\colormap_preview.pro' CONFIG+=release
mingw32-make -f Makefile.Release

$exe = Join-Path $build 'release\colormap_preview.exe'
Set-Location 'D:\7.Harness\OpenFOAMGUI\OpenFOAMGUI\tests\colormap_preview'
& $exe --selftest
& $exe --screenshots screenshots
```

An in-source build also works (`qmake colormap_preview.pro CONFIG+=release; mingw32-make -f Makefile.Release`)
but leaves `release/`, Makefiles and `.qmake.stash` in this folder (the shipped
tree has none — build artefacts were removed after verification).

The tool defaults `QT_QPA_PLATFORM` to `offscreen` and `QT_QPA_FONTDIR` to
`C:\Windows\Fonts` when those variables are unset, so it also runs headless
without setting them. Qt 6.10.3 + the MinGW 13.1 toolchain from the workspace
were used.

### CLI

```
colormap_preview --selftest
colormap_preview --screenshots [outdir]          (default outdir: screenshots)
colormap_preview --overview <out.png>
colormap_preview --swatches <outdir>
colormap_preview --dialog <out.png> [--preset NAME] [--invert] [--search TEXT]
                                    [--size WxH] [--hover NAME] [--select NAME]
colormap_preview --help
```

* `--selftest` — run the 194 checks, print `SELFTEST OK (194 checks)` (exit 0)
  or the failing check names (exit 1).
* `--screenshots [outdir]` — write `presets_overview.png`, all dialog states,
  `swatches/*.png` (16 × 256×16) and `swatches/swatches_256x16.png`.
* `--overview <png>` / `--swatches <dir>` — the two reference sheets only.
* `--dialog <png>` — one dialog state; `--preset` sets the current preset,
  `--invert` opens inverted, `--search` filters, `--size WxH` resizes,
  `--select`/`--hover` click/hover a card before the grab.
* Exit code 2 for unknown/malformed arguments.

The offscreen QPA may print one harmless
`FT_New_Face failed with index 0 : 2` line while scanning `C:\Windows\Fonts`;
text renders with Segoe UI. When PowerShell redirects stderr with `*>` it also
prints a `NativeCommandError` for that line; use `2>$null` and check
`$LASTEXITCODE` if a clean log is wanted. (In this workspace the shell runs
Windows PowerShell 5, where writing UTF-8 with `Set-Content` adds a BOM; the
sources here are written without BOM/LF.)

## Self-test (`--selftest`)

**194 checks, all passing** — `SELFTEST OK (194 checks)`, exit code 0. The full
log is kept in [`selftest.log`](selftest.log), produced by the final build
(`Qt 6.10.3, platform offscreen, font family Segoe UI`).

| Section | Checks | What it covers |
| --- | ---: | --- |
| Preset data | 36 | 16 presets/order/uniqueness; each 7–17 stops, 0→1, ascending, opaque; `find()` pointers for every name (exact) and `nullptr` for unknown/wrong case/empty; `isKnown`; comma/spaced-hyphen names; endpoints = first/last stop; known official samples for Cool to Warm, Turbo, Viridis, Inferno, X Ray, Cold and Hot, Black, Blue and White; `colorAt(0.5)` against an expected table for all 16; independent reference interpolation at 5 positions × 16; clamping & NaN; inversion for 7 symmetric positions × 16 and explicit Turbo/X Ray/Cool to Warm cases; fallback for unknown/wrong-case/empty names both normal and inverted; Cool to Warm vs legacy `fieldColorAt()` (exact at 5 key positions, ≤1/255 over 1001 samples). |
| Dialog construction | 34 | title, modal, 760×560 default, 600×420 minimum, no show/exec in ctor, `selectedPreset()` defaults, placeholder `Search …`, themed clear action (hidden while empty), Invert checkbox text/state, OK/Cancel labels, OK default & enabled, Cancel not default, count text, grid/viewport/preview presence, all 16 listed, `show()` non-blocking, initial focus on search, current card visible, Inverted tag hidden, unknown/wrong-case/empty preset → Cool to Warm, inverted=true state & tag, last preset scrolled into view. |
| Search & filtering | 38 | `blue`/`BLUE`/`green`/`warm`/`matplotlib`/`  rainbow  `/`x ray`/`X-Ray`/`zzzz` result sets in preset order; selection moves to first match when hidden, survives case-only change, stays when still listed, is kept while hidden and restored on clear; count label; OK disabled on no match, Enter and disabled click do nothing; Enter/clear action restore; clear action visible with text and clears; Enter in search accepts the first match; `setSearchText` helper. |
| Invert + painted preview | 23 | Pixel sampling of grabbed frames (dpr-aware): Turbo bar left/mid/right vs `colorAt` at t≈0.014/0.5/0.986, selected card fill `#EEF5FF` vs unselected white, footer preview mid pixel; clicking Invert flips state/tag/pixels, leaves midpoint unchanged, footer preview follows; unticking restores pixels; constructor `inverted=true`; X Ray opened inverted paints black→white. |
| Mouse, keyboard, accept/reject | 35 | Hover doesn't select; Down/Up in search; click selects and focuses the grid; Right/Left/Down/Up/Home/End; Enter on grid accepts with highlighted preset; Down/Up with Invert focused; Space toggles Invert; Esc in search and on grid rejects; Cancel rejects; OK accepts clicked preset; double-click accepts double-clicked preset; double-click in the gap does nothing; `exec()` returns Accepted/Rejected and getters survive (QTimer-driven). |
| Layout, resizing, scrolling | 28 | Vertical scrollbar exists and overflows at default; rows/columns geometry (two columns, 78 px cards, halo margin, column gap ≥ 12, inset); wheel scrolls; resize 1000×700, 600×420, clamping below minimum; cards widen/shrink with two columns preserved; default "Yellow - Gray - Blue" scrolled into view in the right column; off-screen cards report null rects; all 16 fit at 760×1200 with range 0 and scroll reset. |

Not covered programmatically: exact glyph rasterisation of "No presets match"
(verified visually in `screenshots/dialog_empty.png`), screen-reader exposure
of individual cards, and real Windows event delivery (all runs use Qt's
offscreen platform; the dialog is a normal Qt Widgets child, so the workbench
input path is the same). The tests do use real `QTest::mouseClick` /
`mouseDClick` / `keyClick`, `QCoreApplication::sendEvent` for the wheel and
hover, and `QDialog::exec()` in two timer-driven cases.

## Screenshots (`screenshots/`)

All rendered offscreen at 1× with Segoe UI.

| File | Size | Shows |
| --- | --- | --- |
| `dialog_default.png` | 760×560 | Default state: Cool to Warm selected in row 2, rows 0–3 visible, search focused, footer preview "Cool to Warm", count "16 presets". |
| `dialog_search.png` | 760×560 | Search `blue`: "4 of 16 presets", four matches in preset order, first match ("Black, Blue and White") selected, clear × visible, footer updated. |
| `dialog_invert.png` | 760×560 | Opened with Turbo + inverted=true: Invert checked, "Inverted" pill, all ramps and the footer preview mirrored. |
| `dialog_empty.png` | 760×560 | Search `zzz`: "No presets match" + hint, count "0 of 16 presets", OK disabled (pale), previous selection ("Cool to Warm") kept in the footer; clear × visible. |
| `dialog_min.png` | 600×420 | Minimum size: two columns, rows 0–1 full, third row fading under the bottom fade, scrollbar present. |
| `dialog_bottom.png` | 760×560 | Current preset "Yellow - Gray - Blue": grid scrolled to the last row, selected card visible in the right column, top fade, scrollbar at the bottom. |
| `dialog_hover.png` | 760×560 | Hover highlight on "Black-Body Radiation" while "Cool to Warm" stays selected. |
| `dialog_wide.png` | 1000×700 | Wide layout: cards grow, still two columns, six rows visible, "Viridis (matplotlib)" selected. |
| `presets_overview.png` | 940×796 | Full preset table reference: 16 names in order, stop count, 0→1 endpoint hex, full-width sampled ramp (sampled through `colorAt`). |
| `swatches/<name>.png` (16 files) | 256×16 each | One 1:1 strip per preset: `fast`, `turbo`, `cool_to_warm`, `cool_to_warm_extended`, `black_body_radiation`, `x_ray`, `inferno_matplotlib`, `black_blue_and_white`, `blue_orange_divergent`, `viridis_matplotlib`, `cold_and_hot`, `linear_green_gr4l`, `rainbow_desaturated`, `blue_green_orange`, `rainbow_uniform`, `yellow_gray_blue`. Each pixel column `x` is `colorAt(x / 255)`. |
| `swatches/swatches_256x16.png` | 604×552 | Montage of the 16 strips at 1:1 (2 columns × 8 rows) with names and stop counts, for quick colour checking. |

`selftest.log` is at the root of this folder (not in `screenshots/`).

## Notes and limitations

* **Accuracy** — see the table above. The biggest deviation is Blue Orange
  (divergent), max 11.8/255 (~4.6%) at isolated points; all others are under
  7/255. The 8-bit stop tables and linear-RGB interpolation cannot reproduce
  Lab-space curvature exactly; raising the 17-stop cap would reduce this
  further. Near duplicated official control points (Cool to Warm (Extended)
  at 0.5, Yellow - Gray - Blue at ~0.328) a step is represented by two
  near-adjacent stops; the dialog's 256-sample bar effectively shows it as a
  crisp transition, and `colorAt()` follows the step closely.
* **Cool to Warm** — intentionally the legacy five-stop Mesh Scene ramp (17
  sampled stops, ≤1/255 difference), not ParaView's current Msh-interpolated
  version; see above.
* **Search** — plain substring, case-insensitive, whitespace-trimmed; names are
  matched as written including punctuation ("Black, Blue and White", "Blue -
  Green - Orange"). Empty results keep the last valid `selectedPreset()`.
* **Search clear button** — themed trailing `QAction` instead of
  `QLineEdit::setClearButtonEnabled(true)`, because the native clear glyph did
  not render under the offscreen platform / the workbench stylesheet. Clicking
  the × clears the text and returns focus to the search box.
* **Accessibility** — search box, Invert checkbox, buttons, footer preview and
  the grid carry accessible names; keyboard navigation and visible selection
  are supported. Individual cards are custom-painted, not separate accessible
  objects, and there is no screen-reader announcement of the selected card
  beyond the footer label.
* **Theme** — light theme only (as specified); no dark palette. Hover/tint
  colours are fixed in the dialog, the workbench accent/ink/fonts come from
  `WbTheme`.
* **Sizing at extremes** — below 600×420 is clamped; above roughly 1000 px wide
  the two columns keep widening (no third column); at very tall sizes all 16
  cards fit without scrolling. At the 600×420 minimum a third row is partially
  visible and faded.
* **Modal** — the dialog sets `setModal(true)`; the intended use is `exec()`.
  `show()` is non-blocking, but while shown modally it blocks the parent window.
* **Platforms** — built and tested on Windows with Qt 6.10.3 (MinGW 13.1),
  offscreen. Code uses only Qt Widgets/Gui/Core APIs; high-DPI painting uses
  logical pixels, `WbTheme::uiFont` pixel sizes and dpr-aware pixmaps, but only
  1× offscreen frames were inspected.
* **No main-app integration here** — this task deliberately touched only
  `src/ofcolormap.{h,cpp}`, `src/ofcolormapdialog.{h,cpp}` and
  `tests/colormap_preview/`. `OpenFOAMGUI.pro`, `wbmeshscene.*`, docs and
  resources were not modified, and the main application was not launched.

## Files in the write scope

```
src/ofcolormap.h        src/ofcolormap.cpp
src/ofcolormapdialog.h  src/ofcolormapdialog.cpp
tests/colormap_preview/colormap_preview.pro
tests/colormap_preview/main.cpp
tests/colormap_preview/README.md
tests/colormap_preview/selftest.log
tests/colormap_preview/screenshots/...            (8 dialog states + overview + 16+1 swatches)
```
