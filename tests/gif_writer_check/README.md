# gif_writer_check — built-in GIF encoder check

Standalone verification for `src/ofgifwriter.h` / `src/ofgifwriter.cpp`
(`OFGifWriter`, the dependency-free animated GIF89a encoder used by the Mesh
Scene field-animation export).

## Files

| File | Purpose |
| --- | --- |
| `gif_writer_check.pro` | qmake project (`QT += core gui`, C++17), builds `main.cpp` + `../../src/ofgifwriter.cpp` |
| `main.cpp` | Generates the test animations, writes them through `OFGifWriter`, stores reference PNGs and `manifest.json`, runs the error-handling and Qt-readback checks |
| `verify_gif.py` | Pillow verifier: frame count, size, duration, loop, GIF structure, pixel error vs the reference PNGs, transparency result |

Nothing here is part of the application build and no build artifacts are kept
in this directory.

## Build and run (Qt 6.10.3 MinGW, Windows)

```powershell
$env:PATH='D:\3.Wpsandother\Qt\setting\6.10.3\mingw_64\bin;D:\3.Wpsandother\Qt\setting\Tools\mingw1310_64\bin;'+$env:PATH
$build = Join-Path $env:TEMP 'ofgif_build'
New-Item -ItemType Directory -Force -Path $build | Out-Null
Set-Location $build
qmake 'D:\7.Harness\OpenFOAMGUI\OpenFOAMGUI\tests\gif_writer_check\gif_writer_check.pro' CONFIG+=release
mingw32-make -f Makefile.Release -j4

$env:QT_QPA_PLATFORM='offscreen'
$env:QT_QPA_FONTDIR='C:\Windows\Fonts'
& "$build\release\gif_writer_check.exe" --out (Join-Path $env:TEMP 'ofgifwriter_check')
```

`--out DIR` selects the output directory (default `%TEMP%\ofgifwriter_check`),
`--images FILE` overrides the screenshot (default `docs/images/field_view.png`)
and `--perf-frames N` changes the size of the 1080p performance run (default
24, `0` disables it).  The driver is a console app; it sets the offscreen
platform and `QT_QPA_FONTDIR` itself when those variables are missing.  The
font loader prints one harmless `FT_New_Face failed ...` warning under the
offscreen plugin; text renders correctly in the decoded frames.

Exit code 0 means all C++ checks passed.  Then run the Pillow check:

```powershell
$py='C:\Users\15745\.dsh\dsh-runtimes\dsh-primary-runtime\dependencies\python\python.exe'
& $py 'D:\7.Harness\OpenFOAMGUI\OpenFOAMGUI\tests\gif_writer_check\verify_gif.py' --out (Join-Path $env:TEMP 'ofgifwriter_check')
```

It prints per-case metrics, writes `decoded/*.png` (decoded frames for visual
inspection) and `report.json`, and exits 0 only if every check passes.
The test directory can be deleted afterwards (`%TEMP%\ofgif_build` and
`%TEMP%\ofgifwriter_check` hold all generated files).

## What is covered

The driver writes 29 GIFs plus a handful of error cases:

* `field_anim` — 11 frames built from `docs/images/field_view.png`
  (1806×959) with a moving translucent scan band, a probe marker and a time
  badge; `delayMs=250`, `loop=true`, `maxWidth=960` → 960×510.  This is the
  main "field animation" scenario.
* `field_once` — the same kind of animation with `loop=false` (no NETSCAPE
  extension), `delayMs=120`.
* `perf_24x1080p` — 24 frames of 1920×1080, `maxWidth=960` → 960×540, 80 ms.
* `scale_960_2f` (1806×959 → 960×510), `scale_100` (→ 100×53),
  `scale_odd` (321×181 → 100×56), `scale_exact`, `scale_max0`,
  `scale_4000`, `scale_neg5` (no upscale; `maxWidth<=0` = no downscale).
* `mixed_sizes` — frames 640×360, 300×300, 500×150, 640×360 with
  `maxWidth=400`: output geometry from the first frame (400×225), later
  frames stretched to it.
* `alpha_bg` — fully transparent, semi-transparent and opaque ARGB frames:
  the transparent frame must decode to `#0A1626` everywhere, the
  semi-transparent frame is checked against an independent QPainter composite.
* `input_formats` — RGB888, Indexed8, Grayscale8 and premultiplied ARGB32
  source frames.
* `tiny_1x1`, `two_color`, `five_color` — 1-colour, 2-colour and 5-colour
  palettes (LCT sizes 2, 2, 8; LZW minimum code sizes 2, 2, 3).
* `gradient` — 480×270 jet-colormap gradient with anti-aliased text.
* `delay_<n>` — 12 two-frame GIFs for `delayMs` = -500, 0, 5, 24, 25, 26,
  100, 249, 250, 254, 255, 700000.
* Error checks in `main.cpp`: empty frame list, null frame, zero-size frame,
  non-existent target directory, target is a directory, `error == nullptr`
  on failure, target wider than 65535 px, and "success clears a stale error
  string".  Every failure must return `false` and leave no file behind.
* Qt readback: `QImageReader` is used as a second, independent GIF decoder
  for `field_anim.gif` (11 frames, 960×510, pixel-compared to the references).

## Latest measured results

Environment: Qt 6.10.3 (MinGW 64-bit, GCC 13.1.0), Windows; Pillow 12.3.0,
Python 3.12.14, numpy 2.1.3.  C++ checks 129/129, Pillow checks 320/320.

| Case | Frames | Output | Loop | Duration/frame | File size | Encode time | MAE mean (worst frame) | Worst channel error | Pixels off >16 |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| `field_anim` | 11 | 960×510 | 0 (infinite) | 250 ms | 1,252,729 B (1.19 MiB) | 0.34–0.43 s (31–39 ms/frame) | 0.858 (0.916) | 68 | ≤ 0.172 % |
| `field_once` | 5 | 960×510 | absent | 120 ms | 568,919 B (556 KiB) | 0.16–0.20 s | 0.837 (0.902) | 58 | ≤ 0.162 % |
| `perf_24x1080p` | 24 | 960×540 | 0 | 80 ms | 2,906,284 B (2.77 MiB) | 0.79–1.04 s (33–43 ms/frame) | 0.857 (0.910) | 61 | ≤ 0.175 % |
| `gradient` | 3 | 480×270 | 0 | 150 ms | 145,316 B (142 KiB) | 34 ms | 0.764 (0.793) | 55 | ≤ 0.242 % |
| `alpha_bg` | 3 | 320×180 | 0 | 100 ms | 4,701 B | 22 ms | 0.004 (0.011) | 3 | 0 % |
| `mixed_sizes` | 4 | 400×225 | 0 | 100 ms | 14,280 B | 39 ms | 0.005 (0.008) | 3 | 0 % |
| `input_formats` | 4 | 160×90 | 0 | 100 ms | 6,699 B | 15 ms | 0.245 (0.957) | 3 | 0 % |
| `tiny_1x1` | 2 | 1×1 | 0 | 100 ms | 91 B | 8 ms | 0.000 | 0 | 0 % |

* `alpha_bg` frame 0 (fully transparent input) decodes in Pillow to RGB
  `(10, 22, 38)` for every pixel (flattened to `#0A1626`).
* Pillow reports `info['duration'] = 250` for `delayMs=250` (not 260) and
  `info['loop'] = 0` for `loop=true`; for `loop=false`, `info['loop']` is
  `None` and the bytes contain no `NETSCAPE2.0` marker.
* Delay rounding/clamping (Pillow-reported duration): -500→20, 0→20, 5→20,
  24→20, 25→30, 26→30, 100→100, 249→250, 250→250, 254→250, 255→260,
  700000→655350 ms.
* Qt `QImageReader` decoded `field_anim.gif` as 11 frames, canvas 960×510,
  worst per-frame MAE 0.916 vs the reference PNGs (same as Pillow).
* Encode time varies with machine load; the two runs observed are shown as
  a range.  "Pixels off >16" is the share of pixels whose worst channel
  differs by more than 16 levels; the errors are concentrated on
  anti-aliased text edges.  The gradient frames were inspected visually and
  show smooth, clearly distinguishable colours.

## Notes / limitations

* Per-frame local colour tables (no global table), 256 colours maximum,
  median cut over a 6-bit/channel histogram, nearest-palette mapping.  No
  dithering and no transparency in the output: every frame is a full-canvas
  opaque image, so decoders do not need to composite frames.
* Frames are flattened onto `#0A1626` with a manual straight-alpha
  source-over blend (rounded); output is written with `QSaveFile`.
* The LZW encoder emits a clear code and restarts its dictionary whenever the
  4096-entry table fills.  This is essential for size: without it the
  dictionary freezes early and the same `field_anim` grows from 1.25 MB to
  5.86 MB while still decoding correctly.
* `maxWidth <= 0` means "do not downscale"; width is never upscaled.
  Output dimensions come from the first frame; other frames are stretched
  to them.  `delayMs` is rounded half away from zero to 10 ms and clamped to
  [20 ms, 655350 ms].
