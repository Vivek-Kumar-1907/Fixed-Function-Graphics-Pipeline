#!/usr/bin/env python3
"""Check a .scene file and print what it actually describes, without rendering it.

Answers "does the file say what I meant?": parses the file strictly, then shows
every vertex in NDC and in screen pixels, and every triangle's area, winding,
bounding box and anything unusual (zero area, back-facing, off-screen, z outside 0..1).

usage: python3 tools/scene_check.py scenes/01_rgb_triangle.scene [--front ccw|cw]
Exit code 0 if the file parses, 1 if it doesn't.
"""

import argparse
import math
import sys
from fractions import Fraction

from scenelib import Q, SceneError, parse_scene, to_screen, transform


HALF = Fraction(1, 2)


def fmt(fr):
    """Fraction -> short decimal string, exact when it terminates within 6 places."""
    f = float(fr)
    s = f"{f:.6f}".rstrip("0").rstrip(".")
    return s if s not in ("-0", "") else "0"


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("scene")
    ap.add_argument("--front", choices=["ccw", "cw"], default="ccw",
                    help="winding (in NDC, y up) that counts as front-facing (default ccw)")
    args = ap.parse_args()

    try:
        sc = parse_scene(args.scene)
    except (SceneError, OSError) as e:
        print(f"ERROR: {e}")
        return 1

    print(f"{args.scene}: {sc.width}x{sc.height}, clear {sc.clear}, {len(sc.tris)} triangle(s)")
    ident = all(sc.mvp[i][j] == (Q if i == j else 0) for i in range(4) for j in range(4))
    print("MVP: identity" if ident else "MVP: NOT identity:\n  " +
          "\n  ".join(" ".join(fmt(c / Q) for c in row) for row in sc.mvp))

    warnings = 0
    for t, tri in enumerate(sc.tris):
        print(f"\ntriangle {t}")
        scr = []
        for k, v in enumerate(tri):
            ndc = transform(sc, v)
            if ndc is None:
                print(f"  v{k} (line {v.line}): w = 0 after MVP, cannot project")
                warnings += 1
                scr = None
                continue
            nx, ny, nz, _ = ndc
            sx, sy = to_screen(sc, nx, ny)
            on_centre = (sx - HALF).denominator == 1 and (sy - HALF).denominator == 1
            pix = f"pixel ({math.floor(sx)}, {math.floor(sy)})"
            pos = f"screen ({fmt(sx)}, {fmt(sy)})"
            note = "on pixel centre" if on_centre else "NOT on a pixel centre"
            print(f"  v{k} (line {v.line}): ndc ({fmt(nx)}, {fmt(ny)}, z={fmt(nz)})  {pos} = {pix}, {note}"
                  f"  rgb ({v.r},{v.g},{v.b})")
            if not 0 <= nz <= 1:
                print(f"     WARNING: z={fmt(nz)} outside 0..1, will be dropped by near/far clipping")
                warnings += 1
            if scr is not None:
                scr.append((sx, sy))
        if not scr or len(scr) != 3:
            continue

        (ax, ay), (bx, by), (cx, cy) = scr
        # signed area in NDC orientation (y up): flip the sign of the screen-space cross product
        area2 = -((bx - ax) * (cy - ay) - (by - ay) * (cx - ax))
        area = area2 / 2
        if area2 == 0:
            facing = "ZERO AREA (should be dropped)"
        else:
            ccw = area2 > 0
            front = ccw == (args.front == "ccw")
            facing = f"{'CCW' if ccw else 'CW'} in NDC -> {'front-facing' if front else 'BACK-FACING (should be culled)'}"
        print(f"  area {fmt(abs(area))} px^2, {facing}")

        xs, ys = [p[0] for p in scr], [p[1] for p in scr]
        print(f"  bounding box x {fmt(min(xs))}..{fmt(max(xs))}, y {fmt(min(ys))}..{fmt(max(ys))}")
        if min(xs) < 0 or min(ys) < 0 or max(xs) > sc.width or max(ys) > sc.height:
            print("  note: extends beyond the screen, must be clamped")
        if max(xs) <= 0 or max(ys) <= 0 or min(xs) >= sc.width or min(ys) >= sc.height:
            print("  note: entirely off-screen")

    print(f"\n{warnings} warning(s)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
