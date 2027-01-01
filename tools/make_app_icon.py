#!/usr/bin/env python3
"""Pack the rendered openfoam-workbench icon into the Windows .ico used by
OpenFOAM Workbench.

First render the master SVG with tests/icon_preview:

  tests/icon_preview/release/icon_preview.exe src/icons/openfoam-workbench.svg <png-dir> 16 24 32 48 64 128 256

Then run from the project root (requires Pillow):

  python tools/make_app_icon.py --png-dir <png-dir> --out src/bychen.ico
  python tools/make_app_icon.py --png-dir <png-dir> --out src/bychen.ico \
      --preview docs/images/app_icon.png
"""
from __future__ import annotations

import argparse
import os
import sys


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--png-dir", required=True,
                        help="directory containing openfoam-workbench-256.png (and other sizes)")
    parser.add_argument("--out", default="src/bychen.ico", help="output .ico path")
    parser.add_argument("--preview", default="", help="optional 256 px PNG preview path")
    args = parser.parse_args()

    try:
        from PIL import Image
    except ImportError:
        print("Pillow is required: python -m pip install Pillow", file=sys.stderr)
        return 2

    source = os.path.join(args.png_dir, "openfoam-workbench-256.png")
    if not os.path.isfile(source):
        print(f"Missing 256 px render: {source}", file=sys.stderr)
        return 1

    icon = Image.open(source).convert("RGBA")
    os.makedirs(os.path.dirname(os.path.abspath(args.out)), exist_ok=True)
    sizes = [(16, 16), (24, 24), (32, 32), (48, 48), (64, 64), (128, 128), (256, 256)]
    icon.save(args.out, format="ICO", sizes=sizes)
    print(f"Wrote {args.out} ({os.path.getsize(args.out)} bytes, {len(sizes)} sizes)")

    if args.preview:
        os.makedirs(os.path.dirname(os.path.abspath(args.preview)), exist_ok=True)
        icon.save(args.preview, "PNG", optimize=True)
        print(f"Wrote {args.preview} ({os.path.getsize(args.preview)} bytes)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
