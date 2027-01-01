# field_display_check — Contour / Vectors geometry self-test

Self-test, benchmark and preview generator for the UI-independent field-display
geometry module of the Mesh Scene:

- `src/offielddisplay.h` / `src/offielddisplay.cpp` — marching-tetrahedra
  iso-surfaces (Contour) and arrow glyphs (Vectors), ParaView style.
- `tests/field_display_check/` — this project. Pure computation plus offscreen
  `QImage` previews; it never opens a window and needs no WSL, OpenFOAM or GPU.

The module depends only on QtCore / QtGui (`QVector`, `QVector3D`) and
`OFMeshData` from `ofmeshreader.h`.  It does not touch Widgets, OpenGL or any
other project module.  `wbmeshscene.*`, `OpenFOAMGUI.pro`, docs and the main
`release/` build are owned by the lead and were **not** modified by this work.

---

## 1. Final API (`src/offielddisplay.h`)

Signatures are exactly as specified; no parameter was added, removed or
renamed.  Since the lead's first integration the only change is internal arrow
**radius tuning** (see §5); the header documentation was updated to match.

```cpp
struct OFIsoTriangle { QVector3D a, b, c; };
struct OFIsoSurface  { double value = 0.0; QVector<OFIsoTriangle> triangles; };

QVector<QVector3D> ofCellCenters(const OFMeshData &mesh);

QVector<OFIsoSurface> ofIsoSurfaces(const OFMeshData &mesh,
                                    const QVector<float> &vertexValues,
                                    const QVector<double> &cellValues,
                                    const QVector<double> &isoValues);

QVector<int> ofGlyphCells(const OFMeshData &mesh,
                          const QVector<QVector3D> &cellVectors,
                          const QVector<QVector3D> &centers,
                          int targetCount);

struct OFGlyphArrow    { int cell = -1; QVector3D center; QVector3D tip; double magnitude = 0.0; };
struct OFGlyphTriangle { QVector3D a, b, c; int arrow = -1; };
struct OFGlyphMesh     { QVector<OFGlyphArrow> arrows; QVector<OFGlyphTriangle> triangles; };

OFGlyphMesh ofVectorGlyphs(const OFMeshData &mesh,
                           const QVector<QVector3D> &cellVectors,
                           int targetCount,
                           double lengthScale = 1.0,
                           const QVector<int> &cellIndices = {});

double ofTypicalSpacing(const OFMeshData &mesh);
double ofBoundsDiagonal(const OFMeshData &mesh);
```

### 1.1 Conventions every function follows

- A cell is the set of faces referencing it via `owner` / `neighbour`
  (`neighbour` may be shorter than `faces`; missing values mean boundary).
- A mesh is **valid** when `cellCount > 0`, `vertices` and `faces` are
  non-empty and `owner.size() >= faces.size()`.  Invalid meshes produce empty
  geometry (`ofCellCenters` → empty vector; `ofIsoSurfaces` → one empty
  `OFIsoSurface` per requested value; glyph routines → empty).
- Cells may be arbitrary polyhedra with any number of faces and any vertex
  order.  **No hexahedral vertex ordering is assumed.**
- Output coordinates are world coordinates (same frame as `mesh.vertices`).
  Triangle winding and normals are unspecified — the scene draws both sides.
  The module does not de-duplicate triangles.
- `vertexValues` is indexed like `mesh.vertices`; a shorter array is treated as
  "missing" for the tail.
- Vector inputs: `cellVectors` is per-cell; a **single-element array is a
  uniform vector field**; entries missing from a short array mean "no vector".
  This holds for `ofGlyphCells` and `ofVectorGlyphs`.

### 1.2 `ofCellCenters`

Mean of the **unique** vertices of each cell (deduplicated across all of its
faces).  This is the geometric centre for hexahedra / tetrahedra / wedges and
the vertex average for arbitrary polyhedra.  Returns size `mesh.cellCount`;
non-finite vertex positions are ignored; a cell with no usable vertex gets
`(0,0,0)`.  Empty for an invalid mesh.

### 1.3 `ofIsoSurfaces`

| Input | Meaning |
|---|---|
| `vertexValues` | scalar at each vertex; finite values are used as-is. Missing / non-finite (NaN/Inf) entries fall back to the owning cell value. |
| `cellValues` | size `cellCount` → per cell; size `1` → uniform field. Any other size is treated as "no cell values". The finite value at `cell` is the value of the cell-centroid node. If it is NaN/missing (or the array has an unusable size), the centroid value falls back to the mean of the cell's finite vertex values; if that is also unavailable the cell is skipped. |
| `isoValues` | one surface per requested value, returned in the same order; `OFIsoSurface::value` equals the request (including NaN/Inf requests, which have no triangles). Empty list → empty result. |

**Important for cell-centred fields:** if `vertexValues` is empty / all NaN,
every vertex falls back to its cell value, so each cell becomes a constant
field and **no iso-surface crosses it** (empty triangles).  This is the
specified fallback behaviour.  `WbMeshScene` already passes `m_pointValues`
(vertex average of incident cell values), which is exactly what contours need.
`ofIsoSurfaces` does not derive vertex values from `cellValues` itself.

Behaviour at special values:

- A tet is cut only when `tetMin <= iso <= tetMax` and `tetMax > tetMin`
  (constant tets are skipped).
- A node is **inside** when `value >= iso`; an inside node whose value equals
  `iso` puts the cut point exactly on that node.  Cut interpolation is always
  done from the lower node key to the higher, with a snap within `1e-7` of an
  endpoint, so the same mesh edge yields the bit-identical cut point in every
  cell/tet that uses it → the surface is watertight across shared faces.
- `iso` strictly outside the open data range `(min, max)` of all finite vertex
  and cell inputs — **including `iso == global min` and `iso == global max`** —
  returns no triangles (no boundary shell at the slider ends).  A constant
  field therefore always gives empty triangles.
- An iso plane that coincides with a grid face (e.g. `f = x`, `iso = 0.5` on a
  `2^n` grid, or `f = z`, `iso = mid-plane` on a 1-cell-thick layer) is
  extracted correctly: tets with three iso-valued face nodes and a centroid on
  the lower side cut exactly into the face triangle, giving a full tiling of
  the plane.  (Covered by tests; area is exact to ~1e-6.)
- NaN/Inf vertex values, NaN/Inf cell values, NaN/Inf iso values, invalid
  vertex indices, faces with fewer than 3 vertices, collinear/degenerate cells
  and zero-volume tets are skipped safely.  A cut is only ever attempted
  between an inside node (`>= iso`) and an outside node (`< iso`), so the
  interpolation denominator is never zero.
- Every emitted triangle is validated in **float** output coordinates and
  dropped if its area is `<= 1e-12 * diag²` (or any coordinate is non-finite).
  No zero-area / NaN triangle can be returned.
- Returns one `OFIsoSurface` per requested value, including when the mesh is
  invalid or nothing crosses.

### 1.4 `ofGlyphCells`

- Returns **sorted ascending, unique** cell indices selected by spatial
  binning.  Empty for `targetCount <= 0`, no cells, no non-zero finite vector,
  or unusable data.  Deterministic.
- 2D vs 3D: the mesh bounding box (from `vertices`, falling back to
  `mesh.bounds` / the supplied centres) is *thin* when
  `min extent < 0.08 * max extent`.  Thin meshes are binned in the plane of the
  two largest extents — the thin axis is not binned.  damBreak
  (`0.0146 / 0.584 = 0.025`) is 2D.
- Bin counts on the active axes are proportional to the extents, with a single
  bin count product tuned to `targetCount` (axes whose proportional share would
  be below one bin are pinned to 1 and the remaining axes absorb the product;
  then single-axis ±1 moves minimise `|log(product / targetCount)|`).  Examples
  on a 10×10×10 uniform cube: target 50 → 48, 100 → 100 (4×5×5), 200 → 216,
  600 → 576.  20×10×1 thin layer: target 100 → 98 (14×7),
  damBreak target 400 → 399 arrows (20×20 bins, one bin's best vector is
  skipped as too small to draw).
- One cell per occupied bin, preferring the largest `|v|`; equal magnitudes
  keep the lowest cell index (cells are scanned in ascending order).
- `centers` may be empty or wrongly sized → `ofCellCenters(mesh)` is used.
  Non-finite centres/vectors are skipped.
- `targetCount` is capped at 20 000 for bin planning (safety only).

### 1.5 `ofVectorGlyphs`

- Selection: `cellIndices` non-empty → exactly those cells (invalid indices
  ignored, duplicates removed keeping first occurrence, **`targetCount`
  ignored**); otherwise `ofGlyphCells(mesh, cellVectors, ofCellCenters(mesh),
  targetCount)`.
- `maxMagnitude` is the largest `|v|` over **all** cells of the mesh (finite
  vectors).  It normalises every arrow, so arrow lengths are independent of
  `targetCount` and of an explicit `cellIndices` subset.
- Length (total, base → tip):

  ```
  L = typicalSpacing * 1.6 * lengthScale * (|v| / maxMagnitude)
  typicalSpacing = sqrt(area / cellCount)      for thin (2D) meshes
                   cbrt(volume / cellCount)     otherwise (bbox)
  area = product of the two largest bbox extents; volume = dx*dy*dz
  ```

  Arrows are **centred** on the cell centre:
  `tip = center + dir * L/2`, `base = center - dir * L/2`,
  so `|tip - center| = L/2`.  For the longest arrows (`|v| = maxMagnitude`)
  `L = 1.6 * spacing * lengthScale` and `|tip - center| = 0.8 * spacing *
  lengthScale`.
- Skipped (no arrow): invalid cell, non-finite vector/centre, `|v| == 0`,
  `|v| < 1e-9 * maxMagnitude`, non-positive/non-finite `lengthScale`, and an
  additional float-precision guard `L < 1e-5 * max(|center|, spacing)` (such an
  arrow is far below one pixel and would collapse to zero-area float
  triangles).  On damBreak this second guard corresponds to roughly
  `|v|/max < 2e-4`; it does not affect visible arrows.
- Geometry per arrow — **always 24 triangles**, indices match
  `OFGlyphMesh::arrows`:

  | Part | Triangles |
  |---|---|
  | Shaft: 3-sided prism — 3 quad sides (6) + base cap + neck cap (2) | 8 |
  | Cone head: 8 side triangles + 8-triangle base fan from the neck centre | 16 |

  Radii (tuned for visibility, v3.8):

  ```
  headRadius  = min(0.26 * spacing, 0.55 * L)
  shaftRadius = min(0.085 * spacing, 0.45 * headRadius)
  headLen     = 0.35  * L            (0.35 < 1, so never longer than L)
  ```

  For a longest arrow (`L = 1.6 * spacing`): head radius `0.26 * spacing`,
  shaft radius `0.085 * spacing`, head length `0.35 * L` (i.e. 56 % of the
  length is head, shaft 35 % + caps overlap).  Shorter arrows shrink both radii
  with L (0.55 L / 0.45 of head) so they stay arrow-shaped instead of turning
  into blobs or sub-pixel spikes.  Radii depend only on `spacing`, not on
  `lengthScale`, so scaling arrows longer makes them more slender.
- All triangle vertices are finite and non-degenerate for the tested ranges
  (24 triangles/arrow invariant); the arrow axis passes exactly through the
  cell centre.  Winding is unspecified.
- Determinism: repeated calls produce identical arrows and triangles.

### 1.6 `ofBoundsDiagonal` / `ofTypicalSpacing`

- `ofBoundsDiagonal`: diagonal of the `mesh.vertices` bbox (falls back to
  `mesh.bounds` when there are no vertices); 0 for an empty/degenerate mesh.
- `ofTypicalSpacing`: 2D-aware spacing as defined above; 0 for
  `cellCount <= 0`, no bbox or a degenerate bbox.  Examples:
  - single unit-ish hex `2 × 1 × 0.5`: 3D → `cbrt(1.0/1) = 1.0`;
  - 10×10×10 unit cube: `0.1`;
  - 20×10×1 layer `1 × 0.5 × 0.01`: thin → `sqrt(0.5/200) = 0.05`;
  - damBreak (2,268 cells, `0.584 × 0.584 × 0.0146`):
    `sqrt(0.584² / 2268) = 0.012262847 m` (2D, not `cbrt(volume/cells)`).

---

## 2. Algorithms

### 2.1 Iso-surfaces (marching tetrahedra on centroid + face-fan tets)

1. Build `cell → faces` **once** from `owner` / `neighbour` (also reused by
   `ofCellCenters` and `ofGlyphCells`).
2. Per cell: collect unique finite vertices; centroid = mean of their
   positions; centroid value as described in §1.3.  A cheap cell-range reject
   skips cells that no iso value can cut.
3. Decompose the cell into tetrahedra: cell centroid + every cell face
   triangulated as a fan from the face's first vertex.  A face shared by two
   cells uses the same stored face vertex list (possibly reversed orientation,
   irrelevant here) and the same vertex values → the **same face triangles and
   the same diagonal** in both cells; the centroid node is private per cell.
   Adjacent cells therefore share conforming tetrahedral faces.
4. For each tet: reject non-finite or degenerate tets (`|6·V| <= 6e-13·diag³`),
   compute `[min, max]`, cut only when `min <= iso <= max` and `max > min`.
   Classify nodes inside (`v >= iso`) / outside (`v < iso`), compute the cut
   point on each crossing edge:
   - cut point uses canonical key order (vertex id; centroid key =
     `nVertices + cell`) and snaps within `1e-7` of an endpoint → identical
     float coordinates on every shared edge/tet;
   - 1-vs-3 nodes → one triangle; 2-vs-2 → quad split along the
     `(i0,o0)–(i1,o1)` diagonal into two triangles;
   - validate each triangle in float output coordinates and drop if
     `area <= 1e-12·diag²` or non-finite.
5. One pass over the tets feeds all requested iso levels (no repeated
   topology build, no O(N²) step).  Triangle counts are not de-duplicated.

Watertightness evidence: for a smooth interior field (`f = |p-0.5|²`,
`iso = 0.06`, 6×6×6 grid) the test checks that **every edge of the extracted
surface is shared by exactly 2 triangles**, no open edges exist and
`V − E + F = 2` (sphere topology).  For the 30×26×22 wavy preview field the
interior of the surface has 0 open edges (edges on the domain boundary are
open by construction).

### 2.2 Glyph cell selection (spatial binning)

1. Resolve centres, bbox, extents; sort axes by extent; choose 2D or 3D.
2. Compute bin counts as described in §1.4.
3. Scan cells ascending; map centre to bin indices (thin axis ignored, bin = 0
   when its count is 1); keep the cell with the strictly largest `|v|` per bin
   in a `QHash<quint64, BinBest>`; collect and sort ascending.

No random numbers, no hash-iteration order leaks into the output.

### 2.3 Arrow construction

For each selected cell: unit direction `d`; orthonormal basis `(u, w)`
perpendicular to `d` (`u` stays in the x-y plane for in-plane directions, `w`
along ±z); ring points `basePoint + r(cosθ·u + sinθ·w)`.  Shaft rings use 3
segments (θ = 0, 120°, 240°), head rings 8 segments (45°).  Head = tip at
`center + d·L/2`, base ring at `neck = tip − d·0.35L`; shaft from
`center − d·L/2` to `neck`.  Triangles are appended in a fixed order per arrow
(8 shaft + 16 head), giving exactly 24 per arrow.  Regions are merged: the
shaft's neck cap and the cone's base fan are internal coincident faces; the
scene's two-sided z-buffer renders them without artifacts (they are hidden
inside the solid).

For 2D (z = 0) vectors the arrow **axis** lies in the x-y plane
(`tip.z == center.z`); the 3D cross-section extends ±radius in z, which for
damBreak is ±3.19 mm around the slab mid-plane (slab thickness 14.6 mm) — the
arrows stay inside the slab.  They are not flattened to 2D billboards.

---

## 3. Build & run

Requirements: Qt 6.10.3 MinGW 64-bit (`D:\3.Wpsandother\Qt\setting\6.10.3\mingw_64`)
and its MinGW toolchain (`...\Tools\mingw1310_64\bin`).  The test links
`offielddisplay.cpp` + `ofmeshreader.cpp` + `ofcasesource.cpp` (Core/Gui only).

```powershell
$env:Path = 'D:\3.Wpsandother\Qt\setting\6.10.3\mingw_64\bin;D:\3.Wpsandother\Qt\setting\Tools\mingw1310_64\bin;' + $env:Path
$build = Join-Path $env:TEMP 'ofwb-geom-build'         # shadow dir, NOT the main release/
New-Item -ItemType Directory -Force -Path $build | Out-Null
Push-Location $build
qmake 'D:\7.Harness\OpenFOAMGUI\OpenFOAMGUI\tests\field_display_check\field_display_check.pro'
mingw32-make -f Makefile.Release -j4
Pop-Location
& "$build\release\field_display_check.exe" --selftest *> 'D:\7.Harness\OpenFOAMGUI\OpenFOAMGUI\tests\field_display_check\selftest.log'
```

The `.pro` builds **release** (`-O2`, `QT_NO_DEBUG`), adds
`-Wall -Wextra -Wpedantic` and `QMAKE_CXXFLAGS_RELEASE += -O2`.  The measured
run below was built in `%TEMP%\ofwb-geom-build`; the main `release/` folder was
not touched.

CLI options (all optional; default = full self-test + previews + real case):

| Option | Effect |
|---|---|
| `--selftest` | Accepted; same as default |
| `--case DIR` | Override `examples/damBreak` (default: project root from `OFWB_GEOM_SOURCE_DIR`) |
| `--out DIR` | Preview output folder (default: `tests/field_display_check/images`) |
| `--no-real` | Skip the real damBreak benchmark (reported as skipped, not failed) |
| `--no-preview` | Skip PNG generation |

The application sets `QT_QPA_PLATFORM=offscreen` (unless already set) and uses
`QGuiApplication`; no window is shown.  Text in the preview PNGs uses a system
TTF registered via `QFontDatabase` (`C:/Windows/Fonts/segoeui.ttf`, falling
back to Arial / DejaVu); font-scan noise from the offscreen plugin is filtered
out of the log.

---

## 4. Self-test coverage (`main.cpp`)

Synthetic meshes are built in code: a single hex (non-symmetric origin/size),
a triangular prism (non-hex polyhedron), structured hex grids with correct
face / owner / neighbour topology (all boundary + internal faces listed once),
a degenerate neighbouring cell, and malformed meshes.  The real
`examples/damBreak` case is read through `OFMeshReader::readMesh` for the
benchmark and the real-data preview.

| Section | What is checked |
|---|---|
| 1. Cell centres / scaling | single hex centre `(1.25, 0, 1.25)`; triangular prism vertex-average centre `(1/3, 1/3, 0.5)`; 3×2×4 cuboid (24 cells, 98 faces) all centres vs expected, 24 distinct; `ofBoundsDiagonal`; `ofTypicalSpacing` (3D); empty / missing faces / short owner → empty centres and zero scaling values. |
| 2. Linear-field iso-surfaces | `f=x`, 4×4×4, `iso=0.5` on a grid plane → exactly 32 triangles, area `Ly·Lz = 1.0`, all vertices/centroids on `x=0.5`, normals ∥ x; 2×2×2 → 8 triangles, area 1.0; `iso=0.4` cutting cell interiors → area 1.0, ≥100 tris, all vertices on plane; `f=x+y+z`, `iso=1.5` → area = regular hexagon `3√3/4 = 1.29904`, plane equation and normals; `iso=0.75` → equilateral corner triangle `9√3/32 = 0.48714`; coarse 2×2×2 with the plane through grid vertices → area ≈ 1.299; closed sphere-like interior iso-surface (6×6×6, `iso=0.06`) → **all edges used exactly twice, 0 open edges, Euler characteristic 2**, vertices strictly interior. All: bbox containment, no NaN, no zero-area triangles. |
| 3. Multi-level / robustness | order + `value` preserved for `{0.75, 0.25, 0.5, 1.25, -0.1, NaN, +Inf, 0.0, 1.0}`; in-range levels area 1.0, out-of-range / NaN / Inf / global min / global max → empty; constant field → empty; empty iso list → empty; uniform size-1 `cellValues` ≡ expanded per-cell array (identical triangles); NaN vertex values fall back to cell value (iso 0.5 & 0.4 areas 1.0); NaN cell values fall back to vertex-mean (areas 1.0); cell-only data (empty vertexValues) → empty; wrong-sized/empty `cellValues` with valid vertices → fallback areas 1.0; invalid meshes → empty; corrupt connectivity (out-of-range indices, 2-vertex face, NaN/Inf cell values) → no non-finite / zero-area output, intact cells still yield geometry; degenerate collinear neighbouring cell → skipped, intact hex yields area 1.0 plane. |
| 4. 2D thin layer (20×10×1, 1×0.5×0.01) | spacing `0.05`, diagonal; `f=x+0.4y`, `iso=0.45` → ribbon area ≈ line length × thickness (`0.005385`), 150 tris, all vertices satisfy `f=iso` (≤2e-5), x/y/z ranges, x-z projection ≈ 0.002, y-z ≈ 0.005, x-y ≈ 0, spans z 0…0.01; `f=x`, `iso=0.5` grid plane → 20 tris, area 0.005; `f=z`, `iso=0.005` (centroid == iso) → mid-plane sheet, 0.5 m², all z = 0.005. No NaN/degenerate. |
| 5a. Glyph selection | 10×10×10 cube, uniform `(1,0,0)`: target 50/100/200/600 → **48 / 100 / 216 / 576** (each within ±40 %, strictly increasing), valid unique sorted indices, deterministic; target 0/-7 → empty; target 1 → cell 0; zero field (array and size-1) → empty; NaN vector skipped; empty mesh / empty vectors → empty; uniform size-1 ≡ expanded; empty/wrong-sized centres → auto centres; short vector array (5 entries, target 100 → 4×5×5 bins) → `{0,2}`; target 8 (2×2×2 bins) with one `|v|=10` cell at `(7,3,6)` → exactly `{0,5,50,55,500,550,555,637}` (largest wins its octant, ties pick lowest index). |
| 5b. Glyph geometry (3D) | uniform: 100 arrows / 2400 tris; each arrow 24 tris, `|tip-center| = 0.08 = 0.5·spacing·1.6`, `+x` direction, `center == ofCellCenters[cell]`, magnitude 1.0; max lateral = 0.026 (= 0.26·spacing), axial extent within ±L/2, max vertex offset ≤ 0.5L+0.026; min triangle area > 0; `lengthScale=2` doubles half-length (0.08→0.16), same cells and counts; non-uniform clustered magnitudes (1.0/2.5) → each arrow half-length matches `0.032…0.08` formula, longest 0.08, shortest 0.032, selection mixes both; target 200/600 → 216/576 arrows, longest still 0.08; threshold (`1e-10·max` skipped; `1e-3`, `0.5`, `1.0` kept → cells `{5,10,37}` with half-lengths `2e-4`, `0.1`, `0.2`); zero / NaN / empty vectors, lengthScale 0/-1/NaN, empty mesh → no arrows; explicit cellIndices `{0,5,500,999}` with targetCount 0 → exactly those 4 arrows / 96 tris; duplicates / out-of-range / only-invalid handled; explicit non-uniform subset uses global max 2.5 (half-lengths 0.032, 0.08, 0.072, 0.032); explicit subset with zero vector skips only the zero cell; determinism; uniform size-1 input → 100 arrows / 2400 tris; `triangle.arrow` valid. |
| 5c. Glyph 2D thin layer | spacing 0.05; rotational in-plane field, target 100 → 98 arrows (14×7 bins); 24 tris each; half-length error ≤1e-5 using 2D spacing; max half-length 0.04 (= 0.5·0.05·1.6, and clearly larger than the cbrt-volume alternative); `|tip.z − center.z| < 1e-7`; vertex z offset ≤ 0.013 and lateral ≤ 0.013; uniform `(1,0,0)` → 98 arrows, +x in x-y plane, half-length 0.04; explicit `{0,99,199}` → 3 arrows / 72 tris pointing +y, half-length 0.04. |
| 6a. Synthetic performance | 63×36×1 = 2,268 cells, 6,903 faces, damBreak-like bounds; smooth tanh field, 4 iso levels (0.2/0.4/0.6/0.8) + in-plane vortex, target 400 arrows. Geometry validated: 4 non-empty surfaces (2452 tris, 608/608/608/628), analytic field deviation at vertices ≤ 0.0039, no NaN/degenerate; 400 arrows / 9600 tris; 24 per arrow; lengths 2D; `|tip.z-center.z| = 0`. |
| 6b. Real damBreak | `OFMeshReader::readMesh`: 2,268 cells, 9,176 faces, 4,746 vertices; bounds `x,y ∈ [0,0.584]`, `z ∈ [0,0.0146]`; spacing 0.012262847 m; alpha.water at t=0.3 parsed locally (range ≈ 0…1), point values via the scene's face-incidence averaging; 5 levels `{0.1,0.3,0.5,0.7,0.9}` → all non-empty (1132/842/812/724/686 tris = 4196), inside bounds, no NaN/degenerate; U at t=0.3 (`|U|max ≈ 2.205`): 399 arrows / 9576 tris, 24 each, valid; half-length 0.0098103 m = 0.5·spacing·1.6; `tip.z == center.z`; vertex z offset ≤ 0.00319 = 0.26·spacing; all vertices within the domain. |
| 7. Previews | three PNGs written and checked (`iso_surface_preview.png`, `contour_glyphs_preview.png` (real damBreak), `glyphs_3d_preview.png`). |

### 4.1 Final result (this run)

Log: [`selftest.log`](selftest.log) (56 KB, full PASS list + timing).

```
Checks: 317 total, 317 passed, 0 failed, 0 skipped
RESULT: PASS
```

- Build: `-O2 -Wall -Wextra -Wpedantic`, Qt 6.10.3 MinGW 64-bit, **0 errors,
  0 warnings** (module, test, and the linked reader/case-source files).
- Both runs below are **best of 5** timed repetitions after one warm-up, at
  `-O2`, in `%TEMP%\ofwb-geom-build`:

| Benchmark | Operation | Time |
|---|---|---|
| Synthetic 2,268-cell layer (6,903 faces) | `ofIsoSurfaces`, 4 levels (2,452 tris) | **4.83 ms** |
| | `ofVectorGlyphs`, target 400 (400 arrows, 9,600 tris) | **5.40 ms** |
| |   ↳ includes `ofCellCenters` (3.30 ms) | |
| | `ofGlyphCells`, target 400 | **0.17 ms** |
| | combined iso + glyphs | **10.24 ms** |
| Real damBreak (2,268 cells, 9,176 faces) | `OFMeshReader::readMesh` (includes file I/O) | 88.1 ms |
| | `ofIsoSurfaces`, 5 alpha levels (4,196 tris) | **5.88 ms** |
| | `ofVectorGlyphs`, target 400 (399 arrows, 9,576 tris) | **3.90 ms** |
| | combined iso + glyphs | **9.78 ms** |

Timings vary between runs (observed ranges over the various final runs:
synthetic iso 3.6–8.8 ms, synthetic glyphs 3.2–7.3 ms, real iso 3.9–5.9 ms,
real glyphs 3.4–5.2 ms; real combined 7.3–10.0 ms); the test only asserts a
very loose < 1000 ms sanity bound and prints the measured values.

Arrow sizes (both synthetic layer and real damBreak have the same spacing):

| Quantity | Value (`lengthScale = 1.0`) |
|---|---|
| typicalSpacing (2D) | 0.012262847 m |
| longest arrow length `L` | 0.019621 m (3.36 % of the 0.584 m domain; ≈ 26.9 px in an 800 px view of the full domain) |
| longest `|tip − center|` | 0.0098103 m |
| head radius (longest) | **0.0031883 m** = 0.26·spacing (≈ 4.4 px diameter at 800 px) |
| shaft radius (longest) | **0.0010423 m** = 0.085·spacing (≈ 2.9 px diameter at 800 px) |
| head length (longest) | 0.006867 m = 0.35·L |

With the lead's planned per-vector sqrt compression
(`|v| → sqrt(|v|/max)·max`), the many low-|U| cells get much closer to the
longest-arrow size instead of collapsing; combined with the 0.26/0.085·spacing
radii the damBreak arrows are visible at default `lengthScale = 1.0`-ish and
clearly so at `lengthScale ≈ 1.2–1.5` (the preview uses 1.5, raw U, no sqrt
compression).  `lengthScale` only scales length, not radius: larger scale →
longer, more slender arrows.

---

## 5. Changes since the first drop (lead feedback)

1. **Arrow radii** (the only change in `offielddisplay.cpp` / `.h` semantics):
   - old: `headRadius = min(0.18·spacing, 0.32·L)`, `shaftRadius = min(0.06·spacing, 0.4·headRadius)`
   - new: `headRadius = min(0.26·spacing, 0.55·L)`, `shaftRadius = min(0.085·spacing, 0.45·headRadius)`
   - unchanged: 24 triangles per arrow, `headLen = 0.35·L`, length/centering
     formula, signature, selection, thresholds.  Tests and header docs updated
     (max lateral/z-offset assertions now 0.26·spacing; added a check that the
     lateral maximum is actually ≈ 0.026 m on the cube).
2. **Iso robustness** (found and fixed during testing, already in the version
   the lead integrated after the radius sync):
   - nodes inside = `value >= iso`, closed tet range + constant-tet skip, with
     a global data-range guard so `iso == min/max` returns empty (clean at
     slider ends) while grid-plane-aligned interior levels produce exact plane
     tilings;
   - cut points snapped within `1e-7` of an endpoint;
   - emitted triangles validated after narrowing to float (`area > 1e-12·diag²`)
     so no zero-area sliver can reach the scene even when `iso` equals a
     centroid value to float rounding.
3. No interface/parameter change; no `magnitudeExponent` parameter was added —
   the module keeps `L = spacing·1.6·lengthScale·(|v|/max)` and the lead
   applies sqrt compression in the scene.

### Finding for the lead (outside this module's write scope)

`OFMeshReader::readField` (in `src/ofmeshreader.cpp`) does not parse the
sample scalar fields: its regex
`nonuniform\s+List\w*\s+(\d+)\s*\(([^)]*)\)` expects word characters after
`List`, so it fails on the actual `nonuniform List<scalar>` header in
`examples/damBreak/0.3/alpha.water` (no match at all → `readField` returns
false/empty).  `List<scalar>` is the standard OpenFOAM header.  I did **not**
modify `ofmeshreader.cpp` (lead-owned); the self-test parses alpha locally in
`main.cpp` (`parseScalarField`).  If `WbMeshScene` uses its own field reader
this is harmless, otherwise the regex likely wants `List\S*` or
`List(?:<[^>]*>)?`.

---

## 6. Preview images

Rendered by a small software z-buffer inside `main.cpp` (2× supersampling,
flat two-sided shading, depth-tested triangles) plus QPainter labels/legends;
they are illustrations of the **geometry** only — the real scene uses its own
camera, colour map and rasteriser.

### 6.1 `images/iso_surface_preview.png` — five wavy iso-surfaces

![iso surface preview](images/iso_surface_preview.png)

30×26×22 hex grid on `[0,1]³`, `f = z + 0.16 sin(2.4πx) cos(2.4πy)`, levels
0.10/0.30/0.50/0.70/0.90 (61,351 triangles).  Each level is a closed wavy
sheet stacked in z; the flat-shaded marching-tetrahedra facets are visible.
(Individual dark single pixels are just tiny steep facets facing away from the
light, not holes — the interior of the surface has zero open edges.)

### 6.2 `images/contour_glyphs_preview.png` — real damBreak contours + U arrows

![contour + glyphs preview](images/contour_glyphs_preview.png)

Real `examples/damBreak` at t = 0.3: `alpha.water` levels 0.1…0.9 as thin
vertical iso-ribbons through the 14.6 mm slab, plus 399 U arrows (target 400,
`lengthScale = 1.5`, raw |U|, 24 tris each, coloured by |U|).  z is exaggerated
×5 and the camera is tilted (yaw −64°, pitch 40°) purely for visibility; the
geometry is unmodified in the module.  This is rendered with the new radius
constants; arrows remain clearly visible even for the raw, highly skewed U
magnitudes.

### 6.3 `images/glyphs_3d_preview.png` — 3D glyph field

![3D glyph preview](images/glyphs_3d_preview.png)

10×10×10 grid, swirl + vertical component field, target 180 → 180 arrows
(4,320 triangles), `lengthScale = 1.15`.  Shows the 3-sided prism shaft,
8-segment cone head and magnitude colouring.

---

## 7. Known limitations / notes

- **Cell-only contours**: no internal vertex-value reconstruction.  Pass
  `vertexValues` (the scene's `m_pointValues`) for contours on cell-centred
  fields; empty/NaN vertex values fall back to the cell value per spec and
  give empty triangles on cell-constant data.
- **Iso at the field extremes**: `iso == global min` or `global max` returns
  nothing by design (the single-level slider at 0 or 1000 shows no contour).
  Iso values strictly inside the global range that coincide with local plateaus
  can emit the plateau's boundary-face triangles; they are valid, non-degenerate
  triangles.
- **Non-convex cells**: decomposition is centroid + face fans, which is exact
  for convex polyhedra.  Strongly non-convex / self-intersecting cells are not
  specially handled (OpenFOAM cells are normally convex or near-convex).
- **Winding / normals**: not produced; the scene is expected to light both
  sides.  No triangle de-duplication.
- **2D meshes** are treated as thin 3D slabs: contours are thin closed ribbons,
  not marching-squares contour lines; glyph spacing uses `sqrt(area/cells)`
  and the thin axis is not binned.  Arrow cross-sections extend ±radius along
  the thin axis (inside the slab for damBreak).
- **Glyph counts** are approximate by design: uniform-grid counts were 48 / 100
  / 216 / 576 for targets 50/100/200/600 (+21.5 % at most in these tests), and
  can fall below target when there are fewer occupied bins than requested or
  when cells have zero/negligible vectors.  One cell per occupied bin only;
  the number of bins never adapts to the number of cells.
- **Tiny arrows**: besides `|v| < 1e-9·max`, arrows shorter than
  `1e-5·max(|center|, spacing)` are skipped so float world coordinates cannot
  collapse their cross-sections into zero-area triangles (sub-pixel anyway).
- **Radius constants are compile-time** (`0.26 / 0.085 / 0.55 / 0.45 / 0.35`);
  if the scene needs thicker/thinner arrows later, change them in
  `offielddisplay.cpp` (no API change needed).  `lengthScale` changes length
  only.
- `targetCount` is capped at 20,000 for bin planning; bins per axis capped at
  512.
- Selection/geometry prefer low cell indices on magnitude ties; output arrow
  order follows the selection order (ascending cells for auto-selection, input
  order for explicit `cellIndices`).
- Real-case numbers (alpha range, |U| max, counts, timing) depend on the
  sample case at `examples/damBreak`; if the case files change, the checks
  adapt except the fixed mesh counts (2,268 cells / 9,176 faces / 4,746
  vertices).
- Preview font rendering is best-effort (system TTF); if no font is found the
  geometry still renders, only labels become boxes.
- `selftest.log` is the literal stdout/stderr of the final run on this
  machine; timings are machine/load dependent.

---

## 8. File map

```
src/offielddisplay.h                       public API + semantics documentation
src/offielddisplay.cpp                     implementation (QtCore/QtGui only)
tests/field_display_check/
    field_display_check.pro                release -O2 self-test project
    main.cpp                               mesh builders, 317 checks, benchmarks, preview renderer
    README.md                              this file
    selftest.log                           final run: 317/317 PASS + timings
    images/iso_surface_preview.png
    images/contour_glyphs_preview.png
    images/glyphs_3d_preview.png
```
