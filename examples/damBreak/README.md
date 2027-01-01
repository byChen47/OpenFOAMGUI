# damBreak — physical field viewing sample

This sample is based on the OpenFOAM-v2606 tutorial
`tutorials/multiphase/interFoam/RAS/damBreak/damBreak` and is included to
demonstrate the Mesh Scene field display.

It was prepared and run in WSL with the locally installed OpenFOAM v2206
(`blockMesh` → `setFields` → `interFoam`), with `endTime 0.5` and
`writeInterval 0.05`; all result files are ASCII.  It is a demonstration case,
not a validated reference solution.

Contents:

- `0/` — initial conditions after `setFields` (water column set by `setFieldsDict`);
- `0.05 … 0.5` — ten result time directories containing `alpha.water`, `U`,
  `p_rgh`, `p` (from 0.05), `k`, `epsilon`, `nut`, `nuTilda` and flux fields;
- `0.05/log.setFields`, `log.blockMesh`, `log.interFoam` — preparation/run logs
  (the solver log is also present at the case root as `log.interFoam`);
- `0.1` … `0.5` also contain the run-time `uniform/` directories written by
  OpenFOAM; they are ignored by the field reader.

## Viewing the fields

Open the `damBreak` case in OpenFOAM Workbench.  In **Mesh Scene**, use the
**FIELD** selector to pick a field (for example `alpha.water`, `p_rgh` or `U`),
then choose a time in **TIME**.  `U` offers **Magnitude**, **X**, **Y** and
**Z** in the **COMP** selector.  The 2D mesh automatically switches to a
front (XY) view when a field is first selected; the default camera remains
available via **Fit view** and dragging.  Colours use ParaView's
**Cool to Warm** map with the current range shown on the left.

The same case can also be opened directly from the tutorial tree
`D:\7.Harness\OpenFOAMGUI\OpenFOAM-v2606\tutorials\multiphase\interFoam\RAS\damBreak\damBreak`:
that folder ships with `0.orig` only, so run its `Allrun` (or copy `0.orig` to
`0/` and run `blockMesh`, `setFields`, `interFoam`) to generate the result
times before selecting a field.
