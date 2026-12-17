#!/usr/bin/env python3
"""Exact reference renderer for .scene files, independent of the golden model.

Answers "what image does the spec say this scene should give?". It uses exact
rational arithmetic (no Q16.16 rounding inside the pipeline), so its output is
the ideal image; the golden model / RTL should match it up to small, explainable
rounding differences.

Conventions, taken from the project doc (Architecture + Interfaces). Anything
marked ASSUMED is not pinned down in the doc yet and has a command-line switch:
  - MVP applied to (x, y, z, 1), then divide by w.
  - Near/far: a triangle with any vertex z outside [0, 1] (or w <= 0) is DROPPED
    (out of frame, perspective divide stage).
  - Viewport: x=-1 left edge, x=+1 right edge, y=+1 top, y=-1 bottom.
    Pixel (i, j) is sampled at its centre (i + 1/2, j + 1/2).       ASSUMED
  - Zero-area triangles are CULLED (triangle setup).
  - Back faces are CULLED (triangle setup); front = counter-clockwise in NDC.        ASSUMED  --front
  - Pixel exactly on an edge belongs to the triangle only if that edge is a
    top edge (horizontal, interior below) or a left edge (interior to its right).
  - Gouraud: colour = sum of barycentric weight * vertex colour,
    rounded to nearest.                                              ASSUMED  --colour
  - Depth: z interpolated with the same weights; smaller z is closer. ASSUMED --closer
    Equal z: the earlier triangle stays (strict comparison).

usage: python3 tools/ref_render.py scenes/01_rgb_triangle.scene -o out/01_ref.ppm [--show]
Also writes out/01_ref.png (2x size) for viewing; --show opens it.
"""

import argparse
import math
import sys
from fractions import Fraction

from scenelib import SceneError, open_image, parse_scene, to_screen, transform, write_ppm


def lcm_den(*fracs):
    d = 1
    for f in fracs:
        d = d * f.denominator // math.gcd(d, f.denominator)
    return d


def render(sc, front="ccw", colour="round", closer="smaller"):
    W, H = sc.width, sc.height
    fb = [sc.clear] * (W * H)
    zbuf = [None] * (W * H)
    stats = dict(tris_in=len(sc.tris), dropped=0, culled_zero_area=0,
                 culled_back=0, rasterised=0, pixels_written=0)

    for tri in sc.tris:
        ndc = [transform(sc, v) for v in tri]
        if any(p is None or p[3] <= 0 or not 0 <= p[2] <= 1 for p in ndc):
            stats["dropped"] += 1
            continue
        scr = [to_screen(sc, p[0], p[1]) for p in ndc]
        zs = [p[2] for p in ndc]

        # Integer screen coordinates scaled by 2*D, so pixel centres (i+1/2) are integers too.
        D = 2 * lcm_den(*(c for p in scr for c in p))
        P = [(int(x * D), int(y * D)) for x, y in scr]

        def edge(a, b, px, py):
            # cross product (b - a) x (p - a) in screen space (y down)
            return (b[0] - a[0]) * (py - a[1]) - (b[1] - a[1]) * (px - a[0])

        area = edge(P[0], P[1], *P[2])
        if area == 0:
            stats["culled_zero_area"] += 1
            continue
        ccw_ndc = area < 0  # y is flipped between NDC and screen
        if ccw_ndc != (front == "ccw"):
            stats["culled_back"] += 1
            continue
        stats["rasterised"] += 1

        # Order so every edge function is positive inside.
        A, B, C = P
        cols = [(v.r, v.g, v.b) for v in tri]
        if area < 0:
            B, C = C, B
            cols[1], cols[2] = cols[2], cols[1]
            zs[1], zs[2] = zs[2], zs[1]
            area = -area
        edges = [(B, C, A), (C, A, B), (A, B, C)]  # edge, and the vertex opposite it

        def top_left(a, b, opp):
            if a[1] == b[1]:                      # horizontal: top if interior is below
                return opp[1] > a[1]
            # non-horizontal: left if interior (opposite vertex) is to the right of the edge
            # x of the edge at the opposite vertex's y, compared without division
            dy = b[1] - a[1]
            lhs = (opp[0] - a[0]) * dy
            rhs = (opp[1] - a[1]) * (b[0] - a[0])
            return lhs > rhs if dy > 0 else lhs < rhs
        owns_zero = [top_left(a, b, o) for a, b, o in edges]

        xs = [p[0] for p in (A, B, C)]
        ys = [p[1] for p in (A, B, C)]
        # pixel centre (i+1/2)*D' where D' = D/2  ->  (2i+1)*D/2
        i0 = max(0, math.floor(Fraction(min(xs), D) - Fraction(1, 2)))
        i1 = min(W - 1, math.ceil(Fraction(max(xs), D) - Fraction(1, 2)))
        j0 = max(0, math.floor(Fraction(min(ys), D) - Fraction(1, 2)))
        j1 = min(H - 1, math.ceil(Fraction(max(ys), D) - Fraction(1, 2)))
        half = D // 2

        for j in range(j0, j1 + 1):
            py = j * D + half
            for i in range(i0, i1 + 1):
                px = i * D + half
                e = [edge(a, b, px, py) for a, b, _ in edges]
                if any(v < 0 or (v == 0 and not own) for v, own in zip(e, owns_zero)):
                    continue
                # barycentric weights are e[k] / area
                z = (e[0] * zs[0] + e[1] * zs[1] + e[2] * zs[2]) / area
                k = j * W + i
                old = zbuf[k]
                if old is not None and not (z < old if closer == "smaller" else z > old):
                    continue
                rgb = []
                for ch in range(3):
                    num = e[0] * cols[0][ch] + e[1] * cols[1][ch] + e[2] * cols[2][ch]
                    if colour == "round":
                        val = (2 * num + area) // (2 * area)
                    else:
                        val = num // area
                    rgb.append(max(0, min(255, val)))
                zbuf[k] = z
                fb[k] = tuple(rgb)
                stats["pixels_written"] += 1
    return fb, stats


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("scene")
    ap.add_argument("-o", "--out", required=True, help="output .ppm")
    ap.add_argument("--front", choices=["ccw", "cw"], default="ccw")
    ap.add_argument("--colour", choices=["round", "floor"], default="round")
    ap.add_argument("--closer", choices=["smaller", "larger"], default="smaller")
    ap.add_argument("--show", action="store_true", help="open the image when done")
    args = ap.parse_args()
    try:
        sc = parse_scene(args.scene)
    except (SceneError, OSError) as e:
        print(f"ERROR: {e}")
        return 1
    fb, stats = render(sc, args.front, args.colour, args.closer)
    png = write_ppm(args.out, sc.width, sc.height, fb)
    print(f"wrote {args.out} and {png}")
    print("  " + "  ".join(f"{k}={v}" for k, v in stats.items()))
    if args.show:
        open_image(png)
    return 0


if __name__ == "__main__":
    sys.exit(main())
