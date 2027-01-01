#!/usr/bin/env python3
"""Pillow-based verification of the GIFs written by gif_writer_check.

Reads manifest.json (written by the C++ driver), opens every produced GIF with
Pillow and checks:
  * frame count and canvas size,
  * GIF89a header / trailer and NETSCAPE2.0 presence (loop flag),
  * per-frame duration reported by Pillow,
  * decoded RGB pixels against the reference PNGs of the same frames
    (mean absolute error, maximum error, share of pixels off by > 16),
  * that a fully transparent source frame decodes to #0A1626 everywhere.

Decoded frames are saved as PNG under <out>/decoded for visual inspection.

Usage: python verify_gif.py [--out DIR]
"""

import argparse
import json
import sys
from pathlib import Path

import numpy as np
from PIL import Image

BG = (0x0A, 0x16, 0x26)

# Generous thresholds: the encoder is lossy (256-colour palette), so some error
# is expected; anything above these would indicate a palette or LZW problem.
MAX_MAE = 10.0
MAX_OUTLIER_PCT = 5.0  # pixels whose worst channel is off by more than 16


def ref_name(pattern: str, index: int) -> str:
    return pattern.replace("%1", f"{index:02d}")


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--out", default=None, help="output directory of gif_writer_check")
    parser.add_argument("--report", default=None, help="path of the JSON report to write")
    args = parser.parse_args()

    if args.out:
        out_dir = Path(args.out)
    else:
        import tempfile

        out_dir = Path(tempfile.gettempdir()) / "ofgifwriter_check"
    manifest_path = out_dir / "manifest.json"
    if not manifest_path.is_file():
        print(f"FATAL: manifest not found: {manifest_path}")
        return 2
    manifest = json.loads(manifest_path.read_text(encoding="utf-8"))

    decoded_dir = out_dir / "decoded"
    decoded_dir.mkdir(parents=True, exist_ok=True)

    failures = 0
    checks = 0
    report_cases = []

    def check(ok: bool, message: str) -> None:
        nonlocal failures, checks
        checks += 1
        if not ok:
            failures += 1
        print(f"  [{'PASS' if ok else 'FAIL'}] {message}")

    print(f"manifest: {manifest_path}")
    print(f"source image: {manifest.get('sourceImage')} "
          f"({manifest.get('sourceWidth')}x{manifest.get('sourceHeight')})")
    print(f"background: {manifest.get('background')}")
    print()

    for case in manifest["cases"]:
        name = case["name"]
        gif_path = out_dir / case["file"]
        expected_frames = case["frames"]
        expected_size = (case["width"], case["height"])
        expected_durations = case["durationsMs"]
        print(f"== {name}: {case['file']}  ({case['notes']})")

        entry = {"name": name, "file": case["file"]}
        if not gif_path.is_file():
            check(False, f"file exists: {gif_path}")
            continue

        raw = gif_path.read_bytes()
        entry["bytes"] = len(raw)
        entry["elapsedMs"] = case.get("elapsedMs")
        check(raw[:6] == b"GIF89a", f"header is GIF89a (got {raw[:6]!r})")
        check(raw[-1:] == b"\x3b", "last byte is the GIF trailer 0x3B")
        has_netscape = b"NETSCAPE2.0" in raw
        check(has_netscape == bool(case["loop"]),
              f"NETSCAPE2.0 extension {'present' if case['loop'] else 'absent'} "
              f"(loop={case['loop']})")

        with Image.open(gif_path) as im:
            check(im.format == "GIF", f"Pillow recognises format GIF (got {im.format})")
            entry["n_frames"] = im.n_frames
            entry["size"] = list(im.size)
            check(im.n_frames == expected_frames,
                  f"n_frames = {im.n_frames} (expected {expected_frames})")
            check(im.size == expected_size,
                  f"size = {im.size[0]}x{im.size[1]} (expected {expected_size[0]}x{expected_size[1]})")

            info_loop = im.info.get("loop")
            expected_loop = 0 if case["loop"] else None
            entry["loop"] = info_loop
            check(info_loop == expected_loop,
                  f"info['loop'] = {info_loop!r} (expected {expected_loop!r})")
            print(f"  info: version={im.info.get('version')!r} background={im.info.get('background')!r} "
                  f"duration(first)={im.info.get('duration')!r}")

            durations = []
            maes = []
            max_errors = []
            outlier_pcts = []
            samples = []
            solid_ok = None
            for i in range(im.n_frames):
                im.seek(i)
                durations.append(im.info.get("duration"))
                frame = im.convert("RGB")
                decoded_path = decoded_dir / f"{name}_{i:02d}.png"
                frame.save(decoded_path)

                ref_path = out_dir / ref_name(case["reference"], i)
                if not ref_path.is_file():
                    check(False, f"reference PNG missing: {ref_path}")
                    continue
                ref = Image.open(ref_path).convert("RGB")
                if ref.size != frame.size:
                    check(False, f"reference size {ref.size} != decoded size {frame.size} (frame {i})")
                    continue

                a = np.asarray(frame, dtype=np.int16)
                b = np.asarray(ref, dtype=np.int16)
                diff = np.abs(a - b)
                mae = float(diff.mean())
                maes.append(mae)
                max_errors.append(int(diff.max()))
                outlier_pcts.append(float((diff.max(axis=2) > 16).mean() * 100.0))

                # Fixed sample points: left/top, centre, right/bottom.
                w, h = frame.size
                for (sx, sy) in ((w // 8, h // 8), (w // 2, h // 2), (w * 3 // 4, h * 3 // 4)):
                    samples.append({
                        "frame": i, "x": sx, "y": sy,
                        "reference": list(ref.getpixel((sx, sy))),
                        "decoded": list(frame.getpixel((sx, sy))),
                    })

                if "solidFrame0" in case and i == 0:
                    expected = tuple(case["solidFrame0"])
                    solid_ok = frame.getextrema() == ((expected[0], expected[0]),
                                                      (expected[1], expected[1]),
                                                      (expected[2], expected[2]))
                    entry["solidFrame0"] = {"expected": list(expected),
                                            "actual_extrema": frame.getextrema(),
                                            "exact": solid_ok}

            entry["durationsMs"] = durations
            check(durations == expected_durations,
                  f"durations = {durations} (expected {expected_durations})")

            if "solidFrame0" in case:
                check(solid_ok is True,
                      f"frame 0 is entirely #{case['solidFrame0'][0]:02X}"
                      f"{case['solidFrame0'][1]:02X}{case['solidFrame0'][2]:02X} "
                      f"(transparent frame flattened to background; got extrema {entry.get('solidFrame0', {}).get('actual_extrema')})")

            if maes:
                entry["mae"] = {
                    "per_frame": [round(v, 4) for v in maes],
                    "mean": round(float(np.mean(maes)), 4),
                    "max": round(float(np.max(maes)), 4),
                }
                entry["maxAbsError"] = {"per_frame": max_errors, "worst": int(max(max_errors))}
                entry["pixelsOffByMoreThan16Pct"] = {
                    "per_frame": [round(v, 4) for v in outlier_pcts],
                    "worst": round(float(max(outlier_pcts)), 4),
                }
                entry["samples"] = samples
                check(float(np.mean(maes)) <= MAX_MAE,
                      f"mean absolute error vs reference = {np.mean(maes):.3f} "
                      f"(worst frame {np.max(maes):.3f}, limit {MAX_MAE})")
                check(max(outlier_pcts) <= MAX_OUTLIER_PCT,
                      f"pixels off by >16: worst frame {max(outlier_pcts):.3f}% "
                      f"(limit {MAX_OUTLIER_PCT}%)")
                check(int(max(max_errors)) <= 96,
                      f"worst single-channel error {max(max_errors)} (limit 96; isolated AA pixels)")
                print(f"  MAE per frame: {[round(v, 3) for v in maes]}")
                print(f"  max channel error per frame: {max_errors}")
                print(f"  pixels off >16 per frame (%): {[round(v, 3) for v in outlier_pcts]}")
                mid = len(samples) // 2
                print(f"  samples (frame {samples[mid]['frame']} at {samples[mid]['x']},{samples[mid]['y']}): "
                      f"ref={tuple(samples[mid]['reference'])} decoded={tuple(samples[mid]['decoded'])}")
            print(f"  file: {len(raw)} bytes ({len(raw) / 1024.0:.1f} KB), "
                  f"encode time: {case.get('elapsedMs')} ms")
        report_cases.append(entry)
        print()

    report = {
        "cases": report_cases,
        "pillowVersion": __import__("PIL").__version__,
        "checks": checks,
        "failures": failures,
    }
    report_path = Path(args.report) if args.report else out_dir / "report.json"
    report_path.write_text(json.dumps(report, indent=2), encoding="utf-8")

    print(f"Pillow checks: {checks - failures}/{checks} passed, {failures} failed")
    print(f"report: {report_path}")
    print("RESULT: " + ("PASS" if failures == 0 else "FAIL"))
    return 0 if failures == 0 else 1


if __name__ == "__main__":
    sys.exit(main())
