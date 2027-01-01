# Mock OpenFOAM v2606 runtime (UI test shim only)

> **Warning — not a CFD solver.** These scripts exist only to exercise the
> OpenFOAM Workbench command runner, log console, progress bar, stop button
> and mesh-refresh flow on a machine that has no compiled OpenFOAM
> installation. They print plausible OpenFOAM-like logs and copy a fixed demo
> mesh, but perform **no numerical computation** and write **no physical
> results**. Never use them to produce engineering data.

## Layout

```
tests/mock-openfoam/
├── etc/bashrc              # exports PATH, WM_PROJECT_VERSION=v2606-mock
├── bin/_mock_common.sh     # banner/controlDict/sleep helpers
├── bin/blockMesh           # copies seed/polyMesh into the current case
├── bin/checkMesh           # prints Mesh stats + Mesh OK
├── bin/icoFoam             # transient PISO-like output, 24 steps default
├── bin/simpleFoam          # steady SIMPLE-like output, 30 iterations
├── bin/decomposePar        # creates processor0..N-1 directories
├── bin/reconstructPar      # prints completion
├── bin/mpirun              # strips "-np N", sets OFWB_MOCK_NPROCS, execs
├── bin/snappyHexMesh, postProcess, foamToVTK, paraFoam, renumberMesh
└── seed/polyMesh/          # 20x20x1 cavity mesh (400 cells / 1640 faces)
```

## Configure the Workbench

Click the runtime chip in the Workbench header (or **File > Runtime**) to open
the left **Runtime** tab, then set:

* Backend: **WSL**
* Distribution: `Ubuntu`
* OpenFOAM bashrc:
  `/mnt/d/7.Harness/OpenFOAMGUI/OpenFOAMGUI/tests/mock-openfoam/etc/bashrc`
* Display name: e.g. `OpenFOAM v2606 (mock)`

Press **Test & apply**. Note that startup auto-detection will normally find a
real OpenFOAM installation first; setting the mock bashrc explicitly and
pressing **Test & apply** overrides it for the test session without changing
your real installation.

The Workbench detects `WM_PROJECT_VERSION=v2606-mock` (display name stays
`OpenFOAM v2606 (mock)` if you enter it). Commands still go through the real
WSL path (a temporary runner script executed by `bash`, sourcing the bashrc),
so quoting, path translation, output streaming and stop handling are exercised
for real.

## Manual WSL check

```bash
wsl.exe -d Ubuntu -- bash -lc '
  source /mnt/d/7.Harness/OpenFOAMGUI/OpenFOAMGUI/tests/mock-openfoam/etc/bashrc
  rm -rf /tmp/ofwb_mock_demo && mkdir -p /tmp/ofwb_mock_demo
  cp -a /mnt/d/7.Harness/OpenFOAMGUI/OpenFOAMGUI/src/templates/cavity/. /tmp/ofwb_mock_demo/
  cd /tmp/ofwb_mock_demo
  command -v blockMesh
  blockMesh
  checkMesh
  OFWB_MOCK_STEPS=3 OFWB_MOCK_DELAY=0.01 icoFoam
  OFWB_MOCK_STEPS=3 OFWB_MOCK_DELAY=0.01 mpirun -np 4 simpleFoam -parallel
'
```

Environment knobs for fast automated tests:

| Variable | Default | Effect |
|---|---|---|
| `OFWB_MOCK_DELAY` | `0.08` | seconds slept per solver iteration |
| `OFWB_MOCK_STEPS` | `24` (`icoFoam`), `30` (`simpleFoam`) | number of reported time steps |
| `OFWB_MOCK_PROCS` | `4` | fallback processor count if `decomposeParDict` is absent |

`bin/blockMesh` overwrites `constant/polyMesh` in the current directory with
`seed/polyMesh`; it is intended for the cavity template or demo copy. It
refuses any `blockMeshDict` that is not a `20 20 1` cavity block, so it will
not silently attach the wrong mesh to the channel or blank template. Run it
only on the throw-away test copy under `/tmp`, not on a real simulation case.

The solver shims read `endTime` from `system/controlDict`, print `Time = ...`
lines up to that value, and install a TERM/INT trap so the Workbench **Stop**
button can terminate them. They intentionally do **not** write field/time
directories: a finished mock run still shows the initial state in the tree.
