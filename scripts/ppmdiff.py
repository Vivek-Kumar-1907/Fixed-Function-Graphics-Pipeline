#!/usr/bin/env python3
"""Compare two PPM images: count differing pixels and write a diff image.

usage: python3 tools/ppmdiff.py a.ppm b.ppm [-o diff.ppm] [--tol N] [--rgb565] [--show]

  --tol N     pixels whose channels all differ by <= N count as equal (default 0)
  --rgb565    reduce both images to RGB565 and expand back to 8 bits first, the way
              the framebuffer does (keep top 5/6/5 bits, refill low bits from the top
              bits). Use this when comparing the golden model's 8-bit output with an
              image read back from the RTL framebuffer.

Diff image (.ppm plus a .png copy; --show opens it): differing pixels in bright red, matching pixels as a dimmed grey copy of a.ppm.
Exit code: 0 if the images match, 1 if they differ, 2 on error (e.g. size mismatch).
"""

import argparse
import sys

from scenelib import open_image, read_ppm, write_ppm


def to565(p):
    r, g, b = p
    r5, g6, b5 = r >> 3, g >> 2, b >> 3
    return ((r5 << 3) | (r5 >> 2), (g6 << 2) | (g6 >> 4), (b5 << 3) | (b5 >> 2))


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("a")
    ap.add_argument("b")
    ap.add_argument("-o", "--out", help="write a diff image here")
    ap.add_argument("--tol", type=int, default=0)
    ap.add_argument("--rgb565", action="store_true")
    ap.add_argument("--show", action="store_true", help="open the diff image when done")
    args = ap.parse_args()

    try:
        wa, ha, pa = read_ppm(args.a)
        wb, hb, pb = read_ppm(args.b)
    except (OSError, ValueError) as e:
        print(f"ERROR: {e}")
        return 2
    if (wa, ha) != (wb, hb):
        print(f"ERROR: size mismatch: {args.a} is {wa}x{ha}, {args.b} is {wb}x{hb}")
        return 2
    if args.rgb565:
        pa, pb = [to565(p) for p in pa], [to565(p) for p in pb]

    diff_img, ndiff, maxd = [], 0, 0
    x0, y0, x1, y1 = wa, ha, -1, -1
    first = []
    for k, (p, q) in enumerate(zip(pa, pb)):
        d = max(abs(p[c] - q[c]) for c in range(3))
        maxd = max(maxd, d)
        if d > args.tol:
            ndiff += 1
            x, y = k % wa, k // wa
            x0, y0, x1, y1 = min(x0, x), min(y0, y), max(x1, x), max(y1, y)
            if len(first) < 5:
                first.append(f"  ({x},{y}): {p} vs {q}")
            diff_img.append((255, 0, 0))
        else:
            grey = (p[0] + p[1] + p[2]) // 3 // 3
            diff_img.append((grey, grey, grey))

    total = wa * ha
    print(f"{ndiff} of {total} pixels differ ({100 * ndiff / total:.3f}%), "
          f"max channel difference {maxd}, tolerance {args.tol}" + (", compared as RGB565" if args.rgb565 else ""))
    if ndiff:
        print(f"differences inside x {x0}..{x1}, y {y0}..{y1}; first few:")
        print("\n".join(first))
    if args.out:
        png = write_ppm(args.out, wa, ha, diff_img)
        print(f"diff image: {args.out} and {png}")
        if args.show:
            open_image(png)
    return 1 if ndiff else 0


if __name__ == "__main__":
    sys.exit(main())
