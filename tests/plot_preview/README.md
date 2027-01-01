# Plot over Time preview (`OFPlotDialog`)

Developer utility for the "Plot over Time" dialog in `src/ofplotdialog.{h,cpp}`.
It builds the dialog standalone (Qt Widgets + the shared `wbtheme` fonts/colours,
no Qt Charts), renders it offscreen to PNG, and self-tests the live-update and
CSV-export behaviour.

## Build and run

```powershell
$env:PATH = 'D:\3.Wpsandother\Qt\setting\6.10.3\mingw_64\bin;D:\3.Wpsandother\Qt\setting\Tools\mingw1310_64\bin;' + $env:PATH
$env:QT_QPA_PLATFORM = 'offscreen'
$env:QT_QPA_FONTDIR  = 'C:\Windows\Fonts'

cd tests\plot_preview
qmake plot_preview.pro CONFIG+=release
mingw32-make -f Makefile.Release

.\release\plot_preview.exe --selftest
.\release\plot_preview.exe dambreak screenshots\dambreak.png
.\release\plot_preview.exe dambreak screenshots\dambreak.png --size 600x420 --csv screenshots\dambreak.csv
.\release\plot_preview.exe probeupdate screenshots\probe.png
```

`plot_preview [scenario] [output.png] [--size WxH] [--csv out.csv]`

* Default scenario/output: `dambreak` / `plot_preview.png`, `--size` defaults to `760x520`.
* `--csv` calls `OFPlotDialog::exportCsv()` after the first grab and saves a second
  grab named `<output>_exported.png` so the footer status can be reviewed.
* `QT_SCALE_FACTOR=2` produces a 2× (`dpr 2`) grab for crispness checks.
* The offscreen QPA may print one harmless `FT_New_Face failed with index 0 : 2`
  line while scanning `C:\Windows\Fonts`; text renders with Segoe UI.

## Scenarios

| Scenario | What it exercises |
| --- | --- |
| `dambreak` | 4 series (`Max`, `Mean`, `Min`, `Probe (cell 123)`), 11 times 0…0.5, alpha.water |
| `empty` | 0 series → centred "No data" hint, Export CSV… disabled |
| `single` | one series |
| `onepoint` | one series with a single sample → centred band, no polyline, marker only |
| `pressure` | 21 times, 6-digit tick labels around 100 000 Pa |
| `scales` | Max ≈ 90…126, Mean ≈ 2.4…3.6, Min ≈ 0.02…0.08 on one linear Y axis |
| `mixed` | different x grids, one missing probe sample (NaN) → gap in the curve, empty CSV cells |
| `longnames` | 6 long series names → legend wraps onto a second row |
| `dense` | 121 samples → smaller markers, no white halo |
| `negative` | negative tick labels and the darker zero line |
| `scientific` | 1e-6…3e-5 values → consistent e-notation tick labels |
| `longtext` | long title + subtitle wrap; run with `--size 600x420` for the minimum size |
| `probeupdate` | opens with Min/Mean/Max, then `setSeries(…)` adds the probe to the open dialog |

## Self-test (`--selftest`)

42 checks, all passing (`SELFTEST OK`, exit code 0):

* non-modal construction (`isModal() == false`, `windowModality == NonModal`),
  default `760x520`, minimum `600x420`, window title, derived field name and
  `plot_alpha.water.csv` default;
* Close button, Esc and `close()` each hide the dialog and emit
  `QDialog::finished(QDialog::Rejected)`;
* `setSeries(series)` replaces all series without changing the window geometry,
  adds a probe, clears to "No data" (Export disabled) and re-enables Export when
  data returns; all-NaN samples count as no data;
* CSV: `# field:` first line, `# title:` / `# subtitle:` comments, `time,<names>`
  header, sorted union of times across different x grids, empty cells for
  missing/NaN values, RFC 4180 quoting for names with commas/quotes, UTF-8
  without BOM and LF endings, non-ASCII subtitle round-trip, static `writeCsv`
  with an empty field deriving from the title, failure message for an unwritable
  path, overwrite, and the footer success/failure/retry status text.

## Kept screenshots (`screenshots/`)

`dambreak.png` (760×520), `dambreak_2x.png` (1520×1040), `dambreak_min.png`
(600×420), `dambreak_wide.png` (1000×700), `dambreak_exported.png`,
`dambreak.csv`, `empty.png`, `single.png`, `onepoint.png`, `pressure.png`,
`scales.png`, `mixed.png`, `mixed_exported.png`, `mixed.csv`, `longnames.png`,
`dense.png`, `negative.png`, `scientific.png`, `longtext.png`,
`longtext_min.png`, `probe.png` (before probe), `probe_after.png` (after probe).

## Notes

* The Y axis is a single shared linear scale for every series (as specified);
  when magnitudes differ by orders of magnitude the small series stays close to
  the bottom (`scales.png`).
* A non-finite (NaN/Inf) sample breaks the polyline at that point and is written
  as an empty CSV cell; colours fall back to the workbench palette when
  `OFPlotSeries::color` is invalid; blank names become `Series N`.
* The optional hover read-out is not implemented.
* `wbtheme` supplies the workbench accent `#146EF5` (rather than a separate
  `#2B8CFF`) and button styles so the dialog matches the other workbench
  dialogs; the dialog surface is `#F7FAFD`, the chart card is white.
