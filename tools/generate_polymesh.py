#!/usr/bin/env python3
"""Generate a valid OpenFOAM ASCII polyMesh for the lid-driven cavity demo.

The generated grid is a structured hexahedral mesh for the blockMeshDict in
``src/templates/cavity/system/blockMeshDict`` (scale 0.1, 20 x 20 x 1 cells,
patches movingWall / fixedWalls / frontAndBack).

Usage (from the project root or anywhere):

    python tools/generate_polymesh.py --out examples/lidDrivenCavity
    python tools/generate_polymesh.py --out examples/lidDrivenCavity --check-only

The script writes points, faces, owner, neighbour and boundary in ASCII format.
OpenFOAM stores only internal faces in the neighbour file; boundary faces are
implicitly owned by ``owner[f]`` with neighbour -1.  ``--check`` validates that
layout, face orientation, cell/face counts and patch start faces.
"""

from __future__ import annotations

import argparse
import math
import sys
from pathlib import Path
from typing import Dict, List, Sequence, Tuple

NX, NY, NZ = 20, 20, 1
LX, LY, LZ = 0.1, 0.1, 0.01


def foam_header(cls: str, obj: str, location: str = "constant/polyMesh") -> str:
    return f"""/*--------------------------------*- C++ -*----------------------------------*\\
| =========                 |                                                 |
| \\\\      /  F ield         | OpenFOAM: The Open Source CFD Toolbox           |
|  \\\\    /   O peration     | Version:  v2606                                 |
|   \\\\  /    A nd           | Website:  www.openfoam.com                      |
|    \\\\/     M anipulation  |                                                 |
\\*---------------------------------------------------------------------------*/
FoamFile
{{
    version     2.0;
    format      ascii;
    class       {cls};
    location    "{location}";
    object      {obj};
}}
// * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * //

"""


def fmt(value: float) -> str:
    """Stable decimal formatting that matches the blockMeshDict coordinates."""
    if abs(value) < 1e-12:
        return "0"
    text = f"{value:.10f}".rstrip("0").rstrip(".")
    return text


def plane_name(
    pts: Sequence[Tuple[float, float, float]], lx: float, ly: float, lz: float
) -> str:
    """Classify a boundary face by the coordinate plane it lies on."""
    xs = [p[0] for p in pts]
    ys = [p[1] for p in pts]
    zs = [p[2] for p in pts]
    eps = 1e-9
    if all(abs(y - ly) < eps for y in ys):
        return "movingWall"
    if all(abs(x) < eps for x in xs) or all(abs(x - lx) < eps for x in xs):
        return "fixedWalls"
    if all(abs(y) < eps for y in ys):
        return "fixedWalls"
    if all(abs(z) < eps for z in zs) or all(abs(z - lz) < eps for z in zs):
        return "frontAndBack"
    raise ValueError(f"Unclassified boundary face: {pts}")


def build_mesh(nx: int, ny: int, nz: int, lx: float, ly: float, lz: float):
    """Return points, faces, owner, neighbour and per-patch face lists."""
    dx, dy, dz = lx / nx, ly / ny, lz / nz

    def node(i: int, j: int, k: int) -> int:
        return i + (nx + 1) * (j + (ny + 1) * k)

    points: List[Tuple[float, float, float]] = []
    for k in range(nz + 1):
        for j in range(ny + 1):
            for i in range(nx + 1):
                points.append((i * dx, j * dy, k * dz))

    def face_point_ids(i: int, j: int, k: int, side: str) -> List[int]:
        """Vertices in outward-normal order for cell (i, j, k)."""
        p000 = node(i, j, k)
        p100 = node(i + 1, j, k)
        p010 = node(i, j + 1, k)
        p110 = node(i + 1, j + 1, k)
        p001 = node(i, j, k + 1)
        p101 = node(i + 1, j, k + 1)
        p011 = node(i, j + 1, k + 1)
        p111 = node(i + 1, j + 1, k + 1)
        return {
            "xmin": [p000, p001, p011, p010],
            "xmax": [p110, p111, p101, p100],
            "ymin": [p100, p101, p001, p000],
            "ymax": [p010, p011, p111, p110],
            "zmin": [p000, p010, p110, p100],
            "zmax": [p001, p101, p111, p011],
        }[side]

    sides = ("xmin", "xmax", "ymin", "ymax", "zmin", "zmax")
    internal_faces: List[List[int]] = []
    internal_owner: List[int] = []
    internal_neighbour: List[int] = []
    boundary_faces: Dict[str, List[List[int]]] = {
        "movingWall": [],
        "fixedWalls": [],
        "frontAndBack": [],
    }
    boundary_owner: Dict[str, List[int]] = {
        "movingWall": [],
        "fixedWalls": [],
        "frontAndBack": [],
    }
    first_seen: Dict[Tuple[int, ...], int] = {}
    first_verts: Dict[Tuple[int, ...], List[int]] = {}

    total_cells = nx * ny * nz
    for k in range(nz):
        for j in range(ny):
            for i in range(nx):
                cell = i + nx * (j + ny * k)
                assert 0 <= cell < total_cells
                for side in sides:
                    verts = face_point_ids(i, j, k, side)
                    key = tuple(sorted(verts))
                    if key in first_seen:
                        # Second cell that sees the face: it becomes neighbour.
                        # Keep the orientation recorded from the owner side so
                        # the normal points from owner to neighbour.
                        internal_faces.append(first_verts[key])
                        internal_owner.append(first_seen[key])
                        internal_neighbour.append(cell)
                    else:
                        first_seen[key] = cell
                        first_verts[key] = verts
                        # Is this face on the outer boundary of the domain?
                        on_boundary = (
                            (side == "xmin" and i == 0)
                            or (side == "xmax" and i == nx - 1)
                            or (side == "ymin" and j == 0)
                            or (side == "ymax" and j == ny - 1)
                            or (side == "zmin" and k == 0)
                            or (side == "zmax" and k == nz - 1)
                        )
                        if on_boundary:
                            face_pts = [points[v] for v in verts]
                            patch = plane_name(face_pts, lx, ly, lz)
                            boundary_faces[patch].append(verts)
                            boundary_owner[patch].append(cell)

    # OpenFOAM face order: internal faces first, then boundary patches in the
    # same order as blockMeshDict's boundary section.
    faces = list(internal_faces)
    owner = list(internal_owner)
    neighbour = list(internal_neighbour)
    starts: Dict[str, int] = {}
    counts: Dict[str, int] = {}
    for name in ("movingWall", "fixedWalls", "frontAndBack"):
        starts[name] = len(faces)
        counts[name] = len(boundary_faces[name])
        faces.extend(boundary_faces[name])
        owner.extend(boundary_owner[name])

    return points, faces, owner, neighbour, starts, counts


def write_list_file(path: Path, cls: str, obj: str, count: int, body: str) -> None:
    text = foam_header(cls, obj) + f"{count}\n(\n{body})\n\n// ************************************************************************* //\n"
    path.write_text(text, encoding="utf-8", newline="\n")


def write_mesh(out_dir: Path, nx: int = NX, ny: int = NY, nz: int = NZ) -> None:
    points, faces, owner, neighbour, starts, counts = build_mesh(nx, ny, nz, LX, LY, LZ)
    pm = out_dir / "constant" / "polyMesh"
    pm.mkdir(parents=True, exist_ok=True)

    point_body = "".join(
        f"({fmt(x)} {fmt(y)} {fmt(z)})\n" for x, y, z in points
    )
    write_list_file(pm / "points", "vectorField", "points", len(points), point_body)

    face_body = "".join(
        f"4({' '.join(str(v) for v in face)})\n" for face in faces
    )
    write_list_file(pm / "faces", "faceList", "faces", len(faces), face_body)

    owner_body = "".join(f"{v}\n" for v in owner)
    write_list_file(pm / "owner", "labelList", "owner", len(owner), owner_body)

    neighbour_body = "".join(f"{v}\n" for v in neighbour)
    write_list_file(
        pm / "neighbour", "labelList", "neighbour", len(neighbour), neighbour_body
    )

    # v2606 writes only type/nFaces/startFace for each patch by default;
    # "inGroups" is optional and omitted here to match that layout.
    patches = [
        ("movingWall", "wall"),
        ("fixedWalls", "wall"),
        ("frontAndBack", "empty"),
    ]
    boundary_body = ""
    for name, ptype in patches:
        boundary_body += (
            f"    {name}\n"
            "    {\n"
            f"        type            {ptype};\n"
            f"        nFaces          {counts[name]};\n"
            f"        startFace       {starts[name]};\n"
            "    }\n"
        )
    write_list_file(
        pm / "boundary", "polyBoundaryMesh", "boundary", len(patches), boundary_body
    )


def parse_list_file(path: Path) -> List[str]:
    text = path.read_text(encoding="utf-8")
    # Drop the header block and comments, then return the parenthesised entries.
    marker = "// * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * //"
    body = text.split(marker, 1)[1].strip()
    first_newline = body.index("\n")
    # body starts with the count, then "("
    start = body.index("(")
    end = body.rindex(")")
    return body[start + 1 : end].strip().splitlines()


def validate_mesh(out_dir: Path, nx: int = NX, ny: int = NY, nz: int = NZ) -> bool:
    pm = out_dir / "constant" / "polyMesh"
    errors: List[str] = []

    expected_points = (nx + 1) * (ny + 1) * (nz + 1)
    expected_cells = nx * ny * nz
    expected_internal = (
        (nx - 1) * ny * nz + nx * (ny - 1) * nz + nx * ny * (nz - 1)
    )
    expected_counts = {
        "movingWall": nx * nz,
        "fixedWalls": 2 * ny * nz + nx * nz,
        "frontAndBack": 2 * nx * ny,
    }
    expected_boundary = sum(expected_counts.values())
    expected_faces = expected_internal + expected_boundary

    points_raw = parse_list_file(pm / "points")
    points: List[Tuple[float, float, float]] = []
    for line in points_raw:
        if not line.strip():
            continue
        nums = line.strip().strip("()").split()
        if len(nums) != 3:
            errors.append(f"bad point line: {line!r}")
            continue
        points.append(tuple(float(v) for v in nums))  # type: ignore[arg-type]
    if len(points) != expected_points:
        errors.append(f"points: {len(points)} != {expected_points}")

    faces: List[List[int]] = []
    for line in parse_list_file(pm / "faces"):
        if not line.strip():
            continue
        line = line.strip()
        if not (line[0].isdigit() and "(" in line and line.endswith(")")):
            errors.append(f"bad face line: {line!r}")
            continue
        n = int(line[: line.index("(")])
        verts = [int(v) for v in line[line.index("(") + 1 : -1].split()]
        if len(verts) != n or n != 4:
            errors.append(f"face {len(faces)} has {len(verts)} vertices, expected 4")
        if any(v < 0 or v >= len(points) for v in verts):
            errors.append(f"face {len(faces)} has out-of-range vertex")
        faces.append(verts)
    if len(faces) != expected_faces:
        errors.append(f"faces: {len(faces)} != {expected_faces}")

    owner = [int(s) for s in parse_list_file(pm / "owner") if s.strip()]
    neighbour = [int(s) for s in parse_list_file(pm / "neighbour") if s.strip()]
    if len(owner) != expected_faces:
        errors.append(f"owner entries: {len(owner)} != {expected_faces}")
    if len(neighbour) != expected_internal:
        errors.append(f"neighbour entries: {len(neighbour)} != {expected_internal}")
    if owner and (min(owner) < 0 or max(owner) >= expected_cells):
        errors.append(f"owner range invalid: {min(owner)}..{max(owner)}")
    if neighbour and (min(neighbour) < 0 or max(neighbour) >= expected_cells):
        errors.append(f"neighbour range invalid: {min(neighbour)}..{max(neighbour)}")
    if max(owner, default=-1) != expected_cells - 1:
        errors.append(f"owner max {max(owner, default=-1)} != {expected_cells - 1}")

    for f in range(expected_internal):
        if f >= len(owner) or f >= len(neighbour):
            break
        if nz == 1 and not (owner[f] < neighbour[f]):
            errors.append(f"internal face {f}: owner {owner[f]} >= neighbour {neighbour[f]}")
            break
        # Every internal face is shared by exactly the two listed cells.
        if owner[f] == neighbour[f]:
            errors.append(f"internal face {f} shared by the same cell twice")
            break
    # Internal boundary layout.
    boundary_lines = parse_list_file(pm / "boundary")
    boundary_text = (pm / "boundary").read_text(encoding="utf-8")
    patch_counts: Dict[str, int] = {}
    patch_starts: Dict[str, int] = {}
    for name in ("movingWall", "fixedWalls", "frontAndBack"):
        import re

        m = re.search(
            rf"\b{name}\s*\{{(.*?)\n\s*\}}", boundary_text, re.DOTALL
        )
        if not m:
            errors.append(f"boundary patch {name} missing")
            continue
        body = m.group(1)
        nf = re.search(r"nFaces\s+(\d+)\s*;", body)
        sf = re.search(r"startFace\s+(\d+)\s*;", body)
        if not nf or not sf:
            errors.append(f"boundary patch {name} missing nFaces/startFace")
            continue
        patch_counts[name] = int(nf.group(1))
        patch_starts[name] = int(sf.group(1))
        if patch_counts[name] != expected_counts[name]:
            errors.append(
                f"patch {name}: nFaces {patch_counts[name]} != {expected_counts[name]}"
            )
    cursor = expected_internal
    for name in ("movingWall", "fixedWalls", "frontAndBack"):
        if name in patch_starts:
            if patch_starts[name] != cursor:
                errors.append(
                    f"patch {name}: startFace {patch_starts[name]} != {cursor}"
                )
            cursor += patch_counts.get(name, 0)
    if cursor != expected_faces:
        errors.append(f"patch face sum {cursor} != {expected_faces}")

    # Geometry / winding checks using owner cell centres.
    dx, dy, dz = LX / nx, LY / ny, LZ / nz

    def cell_center(c: int) -> Tuple[float, float, float]:
        i = c % nx
        j = (c // nx) % ny
        k = c // (nx * ny)
        return ((i + 0.5) * dx, (j + 0.5) * dy, (k + 0.5) * dz)

    def face_normal(verts: Sequence[int]) -> Tuple[float, float, float]:
        p0, p1, p2 = points[verts[0]], points[verts[1]], points[verts[2]]
        ax, ay, az = p1[0] - p0[0], p1[1] - p0[1], p1[2] - p0[2]
        bx, by, bz = p2[0] - p0[0], p2[1] - p0[1], p2[2] - p0[2]
        return (
            ay * bz - az * by,
            az * bx - ax * bz,
            ax * by - ay * bx,
        )

    def face_center(verts: Sequence[int]) -> Tuple[float, float, float]:
        n = len(verts)
        return (
            sum(points[v][0] for v in verts) / n,
            sum(points[v][1] for v in verts) / n,
            sum(points[v][2] for v in verts) / n,
        )

    def dot(
        a: Tuple[float, float, float], b: Tuple[float, float, float]
    ) -> float:
        return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]

    for f in range(expected_faces):
        if f >= len(faces) or f >= len(owner):
            break
        c = cell_center(owner[f])
        fc = face_center(faces[f])
        n = face_normal(faces[f])
        if f < expected_internal and f < len(neighbour):
            nc = cell_center(neighbour[f])
            # Face normal must point from owner towards neighbour.
            if dot(n, (nc[0] - c[0], nc[1] - c[1], nc[2] - c[2])) <= 0:
                errors.append(f"internal face {f} winding is not owner->neighbour")
                break
        else:
            # Boundary face normal must point out of the owner cell.
            if dot(n, (fc[0] - c[0], fc[1] - c[1], fc[2] - c[2])) <= 0:
                errors.append(f"boundary face {f} winding is not outward")
                break

    # Per-cell face incidence: each cell has 6 faces (internal are shared).
    incidence = [0] * expected_cells
    for f in range(expected_faces):
        if f < len(owner):
            incidence[owner[f]] += 1
        if f < len(neighbour):
            incidence[neighbour[f]] += 1
    bad_cells = [c for c, n in enumerate(incidence) if n != 6]
    if bad_cells:
        errors.append(f"{len(bad_cells)} cells do not have 6 incident faces")

    # Patch face counts and boundary start faces are printed for the caller.
    ok = not errors
    print(f"polyMesh validation: {'PASS' if ok else 'FAIL'}")
    print(f"  points        : {len(points)} (expected {expected_points})")
    print(f"  cells         : {expected_cells}")
    print(f"  faces         : {len(faces)} (expected {expected_faces})")
    print(f"  internal faces: {expected_internal}")
    print(f"  owner entries : {len(owner)} (internal + boundary)")
    print(
        "  neighbour     : "
        f"{len(neighbour)} entries (internal only; boundary faces are implicit -1)"
    )
    print(
        "  patches       : "
        + ", ".join(
            f"{name} nFaces={patch_counts.get(name, '?')} startFace={patch_starts.get(name, '?')}"
            for name in ("movingWall", "fixedWalls", "frontAndBack")
        )
    )
    if errors:
        for err in errors[:30]:
            print(f"  ERROR: {err}")
        if len(errors) > 30:
            print(f"  ... and {len(errors) - 30} more errors")
    return ok


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--out",
        type=Path,
        default=Path("examples/lidDrivenCavity"),
        help="Case directory that receives constant/polyMesh",
    )
    parser.add_argument("--nx", type=int, default=NX)
    parser.add_argument("--ny", type=int, default=NY)
    parser.add_argument("--nz", type=int, default=NZ)
    parser.add_argument(
        "--check-only",
        action="store_true",
        help="Only validate an existing constant/polyMesh",
    )
    args = parser.parse_args()
    if args.check_only:
        return 0 if validate_mesh(args.out, args.nx, args.ny, args.nz) else 1
    write_mesh(args.out, args.nx, args.ny, args.nz)
    print(f"Wrote {args.out / 'constant' / 'polyMesh'}")
    return 0 if validate_mesh(args.out, args.nx, args.ny, args.nz) else 1


if __name__ == "__main__":
    sys.exit(main())
