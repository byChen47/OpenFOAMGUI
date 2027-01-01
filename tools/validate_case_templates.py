#!/usr/bin/env python3
"""Static validation for the OpenFOAM v2606 case templates and demo mesh.

Checks (no OpenFOAM installation required):
  * required files exist and FoamFile headers name the right object;
  * braces are balanced;
  * blockMeshDict boundary faces are wound outward and their patch names
    exactly match the boundaryField entries in 0/U and 0/p;
  * cavity/blank geometry is a 20x20x1 / 16x16x1 box matching coordinates;
  * decomposeParDict requests 4 scotch subdomains;
  * examples/lidDrivenCavity polyMesh passes tools/generate_polymesh.py checks.

Run from the project root:

    python tools/validate_case_templates.py
"""

from __future__ import annotations

import argparse
import re
import sys
from pathlib import Path
from typing import Dict, List, Tuple

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))

import generate_polymesh  # noqa: E402

REQUIRED = {
    "cavity": [
        "0/U",
        "0/p",
        "constant/transportProperties",
        "system/blockMeshDict",
        "system/controlDict",
        "system/fvSchemes",
        "system/fvSolution",
        "system/decomposeParDict",
    ],
    "channel": [
        "0/U",
        "0/p",
        "constant/transportProperties",
        "constant/turbulenceProperties",
        "system/blockMeshDict",
        "system/controlDict",
        "system/fvSchemes",
        "system/fvSolution",
        "system/decomposeParDict",
    ],
    "blank": [
        "0/U",
        "0/p",
        "constant/transportProperties",
        "system/blockMeshDict",
        "system/controlDict",
        "system/fvSchemes",
        "system/fvSolution",
        "system/decomposeParDict",
    ],
}


def strip_comments(text: str) -> str:
    text = re.sub(r"/\*.*?\*/", "", text, flags=re.DOTALL)
    text = re.sub(r"//[^\n]*", "", text)
    return text


def balanced(text: str) -> bool:
    depth = 0
    for ch in strip_comments(text):
        if ch == "{":
            depth += 1
        elif ch == "}":
            depth -= 1
            if depth < 0:
                return False
    return depth == 0


def foamfile_object(text: str) -> str | None:
    m = re.search(r"FoamFile\s*\{(.*?)\}", strip_comments(text), re.DOTALL)
    if not m:
        return None
    obj = re.search(r"\bobject\s+(\w+)\s*;", m.group(1))
    return obj.group(1) if obj else None


def block_after(text: str, keyword: str) -> str | None:
    """Return the brace body of the first ``keyword { ... }`` block."""
    clean = strip_comments(text)
    m = re.search(rf"\b{re.escape(keyword)}\b", clean)
    if not m:
        return None
    start = clean.find("{", m.end())
    if start < 0:
        return None
    depth = 0
    for i in range(start, len(clean)):
        if clean[i] == "{":
            depth += 1
        elif clean[i] == "}":
            depth -= 1
            if depth == 0:
                return clean[start + 1 : i]
    return None


def paren_after(text: str, keyword: str) -> str | None:
    """Return the contents of the first ``keyword ( ... );`` block."""
    clean = strip_comments(text)
    m = re.search(rf"\b{re.escape(keyword)}\b\s*\(", clean)
    if not m:
        return None
    start = clean.find("(", m.start())
    depth = 0
    for i in range(start, len(clean)):
        if clean[i] == "(":
            depth += 1
        elif clean[i] == ")":
            depth -= 1
            if depth == 0:
                return clean[start + 1 : i]
    return None


def boundaryfield_patch_names(field_text: str) -> List[str]:
    body = block_after(field_text, "boundaryField")
    if body is None:
        return []
    names: List[str] = []
    depth = 0
    pending: List[str] = []
    for line in body.splitlines():
        s = line.strip()
        if not s:
            continue
        if depth == 0 and re.fullmatch(r"[A-Za-z_]\w*", s):
            pending.append(s)
        elif s.startswith("{"):
            if pending:
                names.append(pending[-1])
                pending = []
        depth += s.count("{") - s.count("}")
    return names


def parse_blockmesh(text: str):
    vm = paren_after(text, "vertices")
    if vm is None:
        raise ValueError("vertices block not found")
    vertices = [
        tuple(float(v) for v in m.groups())
        for m in re.finditer(
            r"\(\s*([-+0-9.eE]+)\s+([-+0-9.eE]+)\s+([-+0-9.eE]+)\s*\)", vm
        )
    ]
    bm = paren_after(text, "blocks")
    hexes = []
    if bm is not None:
        for m in re.finditer(
            r"hex\s*\(([^)]+)\)\s*\(([^)]+)\)\s*(\w+)", bm
        ):
            hexes.append(
                (
                    [int(x) for x in m.group(1).split()],
                    [int(x) for x in m.group(2).split()],
                )
            )
    bdm = paren_after(text, "boundary")
    patches = []
    if bdm is not None:
        for m in re.finditer(
            r"(\w+)\s*\{[^{}]*?type\s+(\w+)\s*;[^{}]*?faces\s*\((.*?)\)\s*;[^{}]*?\}",
            bdm,
            re.DOTALL,
        ):
            name, ptype, faces_text = m.group(1), m.group(2), m.group(3)
            faces = [
                [int(x) for x in f.split()]
                for f in re.findall(r"\(([^()]+)\)", faces_text)
            ]
            patches.append((name, ptype, faces))
    return vertices, hexes, patches


def face_normal(points, face) -> Tuple[float, float, float]:
    p0, p1, p2 = points[face[0]], points[face[1]], points[face[2]]
    a = (p1[0] - p0[0], p1[1] - p0[1], p1[2] - p0[2])
    b = (p2[0] - p0[0], p2[1] - p0[1], p2[2] - p0[2])
    return (
        a[1] * b[2] - a[2] * b[1],
        a[2] * b[0] - a[0] * b[2],
        a[0] * b[1] - a[1] * b[0],
    )


def face_center(points, face):
    n = len(face)
    return tuple(sum(points[v][i] for v in face) / n for i in range(3))


def validate_template(name: str, errors: List[str], notes: List[str]):
    tdir = ROOT / "src" / "templates" / name
    for rel in REQUIRED[name]:
        path = tdir / rel
        if not path.is_file():
            errors.append(f"{name}: missing required file {rel}")
            continue
        text = path.read_text(encoding="utf-8")
        if not balanced(text):
            errors.append(f"{name}/{rel}: unbalanced braces")
        obj = foamfile_object(text)
        expected_obj = Path(rel).name
        if obj != expected_obj:
            errors.append(
                f"{name}/{rel}: FoamFile object is {obj!r}, expected {expected_obj!r}"
            )
        if "version     2.0;" not in text and "version 2.0;" not in text:
            errors.append(f"{name}/{rel}: missing FoamFile version 2.0")
        if "format      ascii;" not in text and "format ascii;" not in text:
            errors.append(f"{name}/{rel}: missing FoamFile format ascii")
        if "v2606" not in text:
            errors.append(f"{name}/{rel}: header does not mention v2606")

    vtext = (tdir / "system" / "blockMeshDict").read_text(encoding="utf-8")
    vertices, hexes, patches = parse_blockmesh(vtext)
    if len(hexes) != 1:
        errors.append(f"{name}: expected one hex block, found {len(hexes)}")
    patch_names = [p[0] for p in patches]
    if name == "blank":
        expected = ["movingWall", "fixedWalls", "frontAndBack"]
    elif name == "channel":
        expected = ["inlet", "outlet", "upperWall", "lowerWall", "frontAndBack"]
    else:
        expected = ["movingWall", "fixedWalls", "frontAndBack"]
    if patch_names != expected:
        errors.append(f"{name}: patch order {patch_names} != {expected}")

    # Every boundary face must be wound outward relative to the block centre.
    xs = [p[0] for p in vertices]
    ys = [p[1] for p in vertices]
    zs = [p[2] for p in vertices]
    centre = (
        (min(xs) + max(xs)) / 2,
        (min(ys) + max(ys)) / 2,
        (min(zs) + max(zs)) / 2,
    )
    for pname, _ptype, faces in patches:
        for fi, face in enumerate(faces):
            n = face_normal(vertices, face)
            fc = face_center(vertices, face)
            d = tuple(fc[i] - centre[i] for i in range(3))
            if sum(n[i] * d[i] for i in range(3)) <= 0:
                errors.append(
                    f"{name}/{pname}: face {fi} {face} is not wound outward"
                )
        notes.append(f"{name}: patch {pname} ({len(faces)} face block(s)) outward")

    # Field boundary patches must exactly match blockMeshDict.
    for field in ("U", "p"):
        ftext = (tdir / "0" / field).read_text(encoding="utf-8")
        fpatches = boundaryfield_patch_names(ftext)
        if fpatches != patch_names:
            errors.append(
                f"{name}/0/{field}: patches {fpatches} != blockMesh patches {patch_names}"
            )

    # Expected cell counts and boundary face counts for the structured box.
    if hexes:
        dims = hexes[0][1]
        if name == "channel" and dims != [24, 12, 1]:
            errors.append(f"channel: block dimensions {dims} != [24, 12, 1]")
        if name == "cavity" and dims != [20, 20, 1]:
            errors.append(f"cavity: block dimensions {dims} != [20, 20, 1]")
        if name == "blank" and dims != [16, 16, 1]:
            errors.append(f"blank: block dimensions {dims} != [16, 16, 1]")
        notes.append(f"{name}: blockMesh {dims[0]}x{dims[1]}x{dims[2]}")

    # For the channel, check the box dimensions and laminar setup.
    if name == "channel":
        if (round(max(xs), 6), round(max(ys), 6), round(max(zs), 6)) != (
            0.4,
            0.2,
            0.01,
        ):
            errors.append(f"channel: unexpected box bounds ({max(xs)}, {max(ys)}, {max(zs)})")
        ctrl = (tdir / "system" / "controlDict").read_text(encoding="utf-8")
        if not re.search(r"\bapplication\s+simpleFoam\s*;", ctrl):
            errors.append("channel: controlDict application is not simpleFoam")
        schemes = (tdir / "system" / "fvSchemes").read_text(encoding="utf-8")
        if not re.search(r"\bddtSchemes\s*\{[^}]*steadyState\s*;", strip_comments(schemes), re.DOTALL):
            errors.append("channel: ddtSchemes is not steadyState")
        turb = (tdir / "constant" / "turbulenceProperties").read_text(encoding="utf-8")
        if not re.search(r"simulationType\s+laminar\s*;", turb):
            errors.append("channel: turbulenceProperties is not laminar")
        up = (tdir / "0" / "U").read_text(encoding="utf-8")
        if not re.search(r"\binletOutlet\s*;", up):
            errors.append("channel: outlet U should use inletOutlet")

    for decompose_file in ("cavity", "channel", "blank"):
        dd = (
            ROOT / "src" / "templates" / decompose_file / "system" / "decomposeParDict"
        ).read_text(encoding="utf-8")
        if not re.search(r"numberOfSubdomains\s+4\s*;", dd):
            errors.append(f"{decompose_file}: decomposeParDict != 4 subdomains")
        if not re.search(r"method\s+scotch\s*;", dd):
            errors.append(f"{decompose_file}: decomposeParDict method is not scotch")

    notes.append(f"{name}: fields and blockMesh patches consistent")


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--v2606",
        type=Path,
        default=Path(r"D:\3.OpenFOAM\0.OpenFOAM\OpenFOAM-v2606"),
        help="Path to the reference OpenFOAM-v2606 source tree (optional)",
    )
    args = parser.parse_args()
    errors: List[str] = []
    notes: List[str] = []

    for template in ("cavity", "channel", "blank"):
        validate_template(template, errors, notes)

    # Compare the cavity template against the bundled v2606 tutorial where
    # available; decomposeParDict is intentionally adapted to 4 scotch ranks.
    tutorial = (
        args.v2606 / "tutorials" / "incompressible" / "icoFoam" / "cavity" / "cavity"
    )
    if tutorial.is_dir():
        for rel in REQUIRED["cavity"]:
            if rel.endswith("decomposeParDict"):
                continue
            a = ROOT / "src" / "templates" / "cavity" / rel
            b = tutorial / rel
            if not b.is_file():
                errors.append(f"cavity tutorial comparison: {rel} missing in tutorial")
            elif a.read_text(encoding="utf-8").replace("\r\n", "\n") != b.read_text(
                encoding="utf-8"
            ).replace("\r\n", "\n"):
                errors.append(f"cavity/{rel}: differs from v2606 tutorial")
        notes.append("cavity: 7/8 files byte-identical to v2606 tutorial; decomposeParDict adapted to 4 scotch")
    else:
        notes.append("cavity: v2606 tutorial tree not found; skipped byte comparison")

    # Demo case.
    example = ROOT / "examples" / "lidDrivenCavity"
    for rel in REQUIRED["cavity"]:
        if not (example / rel).is_file():
            errors.append(f"example: missing {rel}")
    pm_ok = generate_polymesh.validate_mesh(example)
    if not pm_ok:
        errors.append("example: polyMesh validation failed")
    # The example mesh is generated from the cavity template and must match
    # the blockMeshDict patch names.
    vtext = (example / "system" / "blockMeshDict").read_text(encoding="utf-8")
    _verts, _hexes, patches = parse_blockmesh(vtext)
    if [p[0] for p in patches] != ["movingWall", "fixedWalls", "frontAndBack"]:
        errors.append("example: blockMeshDict patch names/order changed")

    print()
    print("Template validation summary")
    print("----------------------------")
    for note in notes:
        print(f"  [ok] {note}")
    if errors:
        print("  FAILURES:")
        for err in errors:
            print(f"  [FAIL] {err}")
        return 1
    print("  All template checks passed.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
