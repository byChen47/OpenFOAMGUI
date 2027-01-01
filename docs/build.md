# Build Instructions

## Requirements

| Tool | Version | Notes |
|------|---------|-------|
| **Qt** | 6.10.3 | MinGW 64-bit; Core / Gui / Widgets / Svg / SvgWidgets |
| **MinGW-w64** | GCC 13+ | Windows build |
| **OpenFOAM** | v2606 (ESI) preferred | Connected at runtime through WSL2 / local bash; other installed versions with the classic solvers are accepted; not needed to compile |
| **Python** | 3.x | Optional: template validation, polyMesh utility, intellisense validation and preview tooling |
| **Node.js** | 18+ | Optional: only for regenerating the intellisense settings by running the bundled vscode-openfoam completion engine |

The project is a Qt Widgets application using qmake and C++17. The legacy v2 interface has been removed; `src/` now contains only the new workbench and the shared editor/mesh/sync core.

## Windows build (MinGW)

```powershell
$env:PATH = "D:\3.Wpsandother\Qt\setting\6.10.3\mingw_64\bin;D:\3.Wpsandother\Qt\setting\Tools\mingw1310_64\bin;$env:PATH"
Set-Location OpenFOAMGUI
qmake OpenFOAMGUI.pro -spec win32-g++ CONFIG+=release
mingw32-make -f Makefile.Release -j4
# Output: release\OpenFOAMworkbench.exe (TARGET = OpenFOAMworkbench)
```

The v3.0 release build (renumbered from 3.9.0; features and audit changes are unchanged) completed with 0 errors / 0 warnings in a clean full build of **83.4 s**, producing **54 `object_script` entries / 55 objects (36 source + 17 moc + qrc_resources + Win32 resource)** and a **2,659,328-byte** `release\OpenFOAMworkbench.exe` (about 2.5 MB; built 2027-01-02 00:28:17, FileVersion/ProductVersion 3.0.0.0, ProductName `OpenFOAMworkbench`, CompanyName `Chen Boyao`, OriginalFilename `OpenFOAMworkbench.exe`, SHA-256 `8F3CBAFAFCF782BF57917A5215DA0109D48E801A557FCE6BE5A604A1FB411C12`), followed by `windeployqt` (exit 0). This build supersedes the earlier 3.9.0 builds; the earlier “56 objects (38 + 18)” figure was a miscount (it included a stale `moc_wbsettingsdialog.o` and miscounted resources).

`OpenFOAMGUI.pro` defines:

- `OFWB_SOURCE_DIR` — development-time fallback for locating `examples/lidDrivenCavity`;
- `TARGET = OpenFOAMworkbench`, `VERSION = 3.0` and Windows target metadata: `QMAKE_TARGET_PRODUCT = OpenFOAMworkbench`, `QMAKE_TARGET_COMPANY = Chen Boyao`, `QMAKE_TARGET_COPYRIGHT = Copyright (C) 2027 Chen Boyao`, Description `STAR-CCM+ inspired workbench for OpenFOAM v2606` — qmake generates `OpenFOAMworkbench_resource.rc` (3.0.0.0; the old `OpenFOAMGUI_resource.rc` was removed);
- a post-link `objcopy` step switching the executable to the Windows GUI subsystem;
- resources: templates, icons (including `openfoam-workbench.svg`, chevrons), the application icon and `data/openfoam_intellisense.json` (generated OpenFOAM key/value vocabulary with kinds, embedded in the executable);
- source list includes `wbcommandref.*`, `wbcommandreferencedialog.*`, `ofintellisense.*`, `offieldreader.*`, `ofcasesource.*`, `ofpostgeom.*`, `ofgifwriter.*`, `ofplotdialog.*`, the v3.7 additions `ofcolormap.*`, `ofcolormapdialog.*`, `ofsurfaceraster.*`, and the v3.8 addition `offielddisplay.*` (Contour/Vectors geometry).

## Linux build

```bash
cd OpenFOAMGUI
qmake6 OpenFOAMGUI.pro CONFIG+=release
make -f Makefile.Release -j$(nproc)
```

The runtime bridge contains a local-bash backend. The Linux build itself was not verified on the development machine; see [Verification](verification.md). Debian packaging (`debian/rules`) reads the renamed `release/OpenFOAMworkbench`; the installed binary and package names remain `/usr/bin/openfoamgui` and `openfoamgui` (unchanged), as do the QSettings organisation `OpenFOAMGUI` and the window title `OpenFOAM Workbench`.

## Deployment

Use `windeployqt` to place the matching Qt DLLs and plugins next to the executable:

```powershell
windeployqt --release --no-translations --no-compiler-runtime release\OpenFOAMworkbench.exe
```

Portable layout expected by the workbench:

```
release/
├── OpenFOAMworkbench.exe
├── Qt6*.dll, platforms/, styles/, imageformats/, ...
└── examples/lidDrivenCavity/    # pre-meshed sample case
```

`examples/` can also live one level above the executable or in the project root; the application searches those locations. `--case <dir>` or a positional directory argument opens a case at startup.

## Windows installer (Inno Setup)

The Windows installer is built from `packaging/OpenFOAMworkbench/` with **Inno Setup 6.7.1** (the `packaging/` tree is git-ignored and holds scripts, staging and output):

- `OpenFOAMworkbench.iss` — installer script; `build-installer.ps1` — build driver (`-InnoSetup <ISCC.exe>` and `-Python <python.exe>` are optional overrides); `render-docs.py` — renders `README.md` / `README_CN.md` to `README.html` / `README_CN.html`; `install-info.txt`, `THIRD-PARTY-NOTICES.txt`; `stage/`, `output/`.
- Prerequisites: a completed release build with `windeployqt` already run (see [Deployment](#deployment)), Inno Setup 6.7.1, and Python 3 with the `markdown` package for the documentation HTML.
- Build and run:

```powershell
Set-Location OpenFOAMGUI
packaging\OpenFOAMworkbench\build-installer.ps1
# or with explicit tools:
# packaging\OpenFOAMworkbench\build-installer.ps1 -InnoSetup "C:\Program Files (x86)\Inno Setup 6\ISCC.exe" -Python "C:\Python310\python.exe"
```

- Output: `packaging\OpenFOAMworkbench\output\OpenFOAMworkbench-Setup-3.0.exe` (about 46 MB; the exact byte size/time and SHA-256 of the installer, together with the release exe checksum, are written to `packaging\OpenFOAMworkbench\output\SHA256SUMS.txt` and are not hard-coded in the READMEs or docs).
- Installer settings: `AppName=OpenFOAMworkbench`, `AppVerName=OpenFOAMworkbench 3.0`, `VersionInfoVersion=3.0.0.0`, `VersionInfoTextVersion=3.0`, Publisher `Chen Boyao`, URLs from the README (GitHub `https://github.com/byChen47/OpenFOAMGUI`, docs `https://openfoamgui.readthedocs.io/`), `AppComments` condensed from the README intro, `InfoBeforeFile` based on README Quick start / Requirements / License, icon `src/bychen.ico`, `WizardStyle=modern dynamic`, `PrivilegesRequired=admin` with `PrivilegesRequiredOverridesAllowed=dialog commandline` (all-users Program Files by default; current-user install selectable), `ArchitecturesAllowed=x64compatible`, `MinVersion=10.0.17763` (64-bit Windows 10 1809+ / 11), LZMA2/max + Solid compression.
- Installed content: `OpenFOAMworkbench.exe`; Qt6 runtime and plugins (platforms, styles, imageformats, iconengines, generic, networkinformation, tls, translations, D3Dcompiler/opengl32sw/MinGW runtime, `qt.conf`); `examples/` (`lidDrivenCavity`, `damBreak`); `README.html` (rendered from `README.md`, registered as `AppReadmeFile`/`isreadme`) and `README_CN.html` (rendered from `README_CN.md`); the original `README.md`, `README_CN.md`, `CHANGELOG.md`; `INSTALL.txt`; `THIRD-PARTY-NOTICES.txt`; and the complete `docs/` tree (including screenshots, so `docs/images/...` links in the HTML resolve).
- Start-menu folder `OpenFOAMworkbench`: OpenFOAMworkbench, Documentation (English), Documentation (Chinese), Installation Notes, Sample Cases, Uninstall OpenFOAMworkbench; the desktop shortcut is optional (checked by default) and the finish page can launch the app.
- Install / uninstall: run the setup wizard (double-click the installer); default destination is Program Files, or choose the current-user mode in the wizard / pass `/CURRENTUSER` for a silent per-user install under `%LOCALAPPDATA%\Programs\OpenFOAMworkbench`. Uninstall from Settings → Apps or the Start-menu **Uninstall OpenFOAMworkbench** entry. The silent per-user check installed under `%LOCALAPPDATA%\Programs\OpenFOAMworkbench`, with `README.html` / `README_CN.html` rendered from the current READMEs (hero image and Quick start present), a HKCU Uninstall entry (`OpenFOAMworkbench 3.0`, publisher `Chen Boyao`), 6 Start-menu shortcuts plus the desktop shortcut, and an installed exe that launches to the welcome page with status-bar version 3.0; uninstall exited 0 and removed the install directory, shortcuts and uninstall entry while keeping user INI.
- Notes: the installer is **not code-signed** (SmartScreen may show an unknown-publisher prompt); the wizard is English-only (the docs are bilingual); **no OpenFOAM solver is bundled** — solving requires WSL2 with OpenFOAM installed; the installer is about 46 MB and has no auto-update.

## Preview and validation utilities

```powershell
# Static template + sample validation
python tools/validate_case_templates.py
python tools/generate_polymesh.py --check-only --out examples/lidDrivenCavity

# Regenerate the embedded OpenFOAM completion index + keyword settings from ../vscode-openfoam
# (keyword index, completion engine and the v2606 tutorial tree; needs Node.js)
python tools/generate_openfoam_intellisense.py
# -> src/data/openfoam_intellisense.json (949,689 bytes: 59 file keys / 713 shared words;
#     1,040 keyword-setting keys / 12,475 candidates; 542 global keys / 3,875 candidates)
python tests/validate_intellisense_settings.py

# GIF encoder test project (then verify the written GIFs with Pillow)
Set-Location tests/gif_writer_check
qmake gif_writer_check.pro -spec win32-g++ CONFIG+=release
mingw32-make -f Makefile.Release
Set-Location ../..

# Plot over Time preview + self-test (offscreen)
Set-Location tests/plot_preview
qmake plot_preview.pro -spec win32-g++ CONFIG+=release
mingw32-make -f Makefile.Release
$env:QT_QPA_PLATFORM = "offscreen"; $env:QT_QPA_FONTDIR = "C:\Windows\Fonts"
.\release\plot_preview.exe --selftest
Set-Location ../..

# Colour presets / Choose Preset preview + 194-check self-test (offscreen; shadow build in %TEMP%)
$repo = (Get-Location).Path
$build = Join-Path $env:TEMP 'colormap_preview_build'
New-Item -ItemType Directory -Force -Path $build | Out-Null
Set-Location $build
qmake "$repo\tests\colormap_preview\colormap_preview.pro" CONFIG+=release
mingw32-make -f Makefile.Release
Set-Location $repo
& "$build\release\colormap_preview.exe" --selftest
# optional screenshots: & "$build\release\colormap_preview.exe" --screenshots tests\colormap_preview\screenshots

# Software triangle rasteriser self-test (236 checks + 1080p 40k-triangle benchmarks)
Set-Location tests/surface_raster_check
qmake surface_raster_check.pro -spec win32-g++ CONFIG+=release
mingw32-make -f Makefile.Release
$env:QT_QPA_PLATFORM = "offscreen"
.\release\surface_raster_check.exe
Set-Location ../..

# Contour / Vectors geometry self-test, benchmarks and previews (317 checks; shadow build in %TEMP%)
$build = Join-Path $env:TEMP 'ofwb-geom-build'
New-Item -ItemType Directory -Force -Path $build | Out-Null
Push-Location $build
qmake "$repo\tests\field_display_check\field_display_check.pro" CONFIG+=release
mingw32-make -f Makefile.Release -j4
Pop-Location
$env:QT_QPA_PLATFORM = "offscreen"
& "$build\release\field_display_check.exe" --selftest

# Persistent command worker / legacy fallback checks and benchmarks (QtCore only)
# Requires WSL with OpenFOAM (the harness copies examples/lidDrivenCavity to %TEMP%); see its README.
Set-Location tests/runtime_worker_check
New-Item -ItemType Directory -Force build | Out-Null
Push-Location build
qmake ..\runtime_worker_check.pro -spec win32-g++ CONFIG+=release
mingw32-make -f Makefile.Release -j4
Pop-Location
New-Item -ItemType Directory -Force build-legacy | Out-Null
Push-Location build-legacy
qmake ..\runtime_legacy_check.pro -spec win32-g++ CONFIG+=release
mingw32-make -f Makefile.Release -j4
Pop-Location
.\build\release\runtime_worker_check.exe --mode=functional     # worker path (122 checks)
.\build\release\runtime_worker_check.exe --mode=bench          # worker latency
.\build\release\runtime_worker_check.exe --mode=bench-legacy   # forced legacy latency
.\build\release\runtime_legacy_check.exe --mode=all            # frozen pre-worker baseline
Set-Location ../..

# Offscreen editor completion / keyword-settings previews
Set-Location tests/editor_preview
qmake editor_preview.pro -spec win32-g++ CONFIG+=release
mingw32-make -f Makefile.Release
$env:QT_QPA_PLATFORM = "offscreen"; $env:QT_QPA_FONTDIR = "C:\Windows\Fonts"
.\release\editor_preview.exe ..\..\examples\damBreak\system\controlDict editor.png "writeControl "
Set-Location ../..

# Rebuild the SVG app icon into src/bychen.ico (16/24/32/48/64/128/256)
Set-Location tests/icon_preview
qmake icon_preview.pro -spec win32-g++ CONFIG+=release
mingw32-make -f Makefile.Release
Set-Location ../..
New-Item -ItemType Directory -Force "$env:TEMP\ofwb-icon" | Out-Null
tests/icon_preview/release/icon_preview.exe src/icons/openfoam-workbench.svg "$env:TEMP\ofwb-icon" 16 24 32 48 64 128 256
python tools/make_app_icon.py --png-dir "$env:TEMP\ofwb-icon" --out src/bychen.ico --preview docs/images/app_icon.png

# Offscreen command-palette preview (documentation screenshot)
qmake tests/ui_preview/ui_preview.pro CONFIG+=release
mingw32-make -f Makefile.Release
set QT_QPA_PLATFORM=offscreen
release\ui_preview.exe command_palette.png
```

## Test runtime

`tests/mock-openfoam` is a WSL test shim used to verify the runtime bridge, streaming output, workflow and Stop without a real OpenFOAM installation. It is not a CFD solver and writes no fake fields. See `tests/mock-openfoam/README.md`.

`tests/runtime_worker_check` is a separate QtCore-only (QCoreApplication) harness for the persistent command worker and the legacy fallback. Its functional mode copies `examples/lidDrivenCavity` to a temporary directory and runs real `blockMesh`, `checkMesh` and `icoFoam` through the worker, plus stop, recovery, bad-bashrc, protocol-timeout and destructor-cleanup scenarios. It assumes the local WSL setup described in its README (`Ubuntu`, `~/OpenFOAM/OpenFOAM-v2206/etc/bashrc`) and writes benchmark/functional logs under `results/`; the `build/` and `build-legacy/` directories are not kept.

## v3.0 audit verification (renumbered from 3.9.0)

Measured on the development machine (Windows 11, WSL2 Ubuntu, OpenFOAM v2206; timings are local):

- **Build:** clean full release build **83.4 s**, 0 errors / 0 warnings, **54 `object_script` entries / 55 objects (36 source + 17 moc + qrc_resources + Win32 resource)**, `windeployqt` exit 0; exe `release/OpenFOAMworkbench.exe`, 2,659,328 bytes, 2027-01-02 00:28:17, 3.0.0.0, SHA-256 `8F3CBAFAFCF782BF57917A5215DA0109D48E801A557FCE6BE5A604A1FB411C12` (renumbered from 3.9.0; the earlier 3.9.0 builds are superseded).
- **Test harnesses:** `tests/field_display_check` (shadow release, offscreen) **317/317 PASS** — synthetic 2,268 cells 4 iso + 400 arrows 4.35 ms; real damBreak `readMesh` 43.6 ms, 5 iso 2.31 ms (4,196 tris), glyphs 2.15 ms (399 arrows / 9,576 tris). `tests/surface_raster_check` **236 checks / 0 failures**. `tests/runtime_worker_check --mode=bench` **13/13 PASS** (median echo 17 / pwd 17 / ls 23 ms, ready 15.4 s); `--mode=functional` **122/122 PASS**. Static checks: `tools/validate_case_templates.py`, `tools/generate_polymesh.py --out examples/lidDrivenCavity --check-only` (760 internal faces etc.) and `tests/validate_intellisense_settings.py` all pass; `tools/generate_openfoam_intellisense.py` reproduces SHA-256 `F34B8F6272AD1B75694AA1016DF7C7091E7EF8C6DDA474F5D4FFFD785F22D9CB` (949,689 bytes).
- **Audit benchmarks (local):** Files signature on the 1,777-entry tutorial case ~93–108 → 56–66 ms; `mapColor()` 9,576 calls 0.49 → 0.018 ms; raster-buffer reuse at 1600×1000: Vectors/PointData 151–157 → 127–134 ms, Field/PointData 110–111 → 88–97 ms, Contour×4 59–67 → 51–57 ms; Console 60k-line / 4.32 MB synthetic log 26.2 → 6.6 s (4 KB chunks) and single synchronous `appendRaw` 11.3 s → 16 ms; `stop()` 171–184 → 0 ms and `stop → finished` 170–194 → 10–29 ms.
- **Installer:** built with Inno Setup 6.7.1 (`packaging/OpenFOAMworkbench/`); silent `/CURRENTUSER` install to `%LOCALAPPDATA%\Programs\OpenFOAMworkbench` with `README.html` / `README_CN.html` rendered from the current READMEs (hero image and Quick start present), the HKCU uninstall entry `OpenFOAMworkbench 3.0` (publisher `Chen Boyao`), 6 Start-menu shortcuts and a desktop shortcut; the installed exe launched through CUA (welcome page, status bar 3.0) and uninstall exited 0, clearing files, shortcuts and the uninstall entry while keeping user INI. The final 3.0 installer byte size/time and SHA-256 are in `packaging/OpenFOAMworkbench/output/SHA256SUMS.txt`; `docs/verification.md` records the build, test procedure and the lead's re-check.
- **CUA regression:** version bar 3.0; read-only Console commands keep Contour/time; a redirected command fully reloads; Apply keeps workflow selections; `icoFoam` + `postProcess` quiet refresh keeps Contour and follows the run to 0.5; Files filter/clear restores expansion; Enter toggles directories. Screenshots were not retaken and details live in `docs/verification.md`.
