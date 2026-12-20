#!/usr/bin/env python3
"""Convert any PPM (e.g. the golden model's output) to PNG and open it.

usage: python3 tools/view.py image.ppm [--no-open]
Writes image.png next to image.ppm (2x size).
"""

import argparse
import os
import sys

from scenelib import open_image, read_ppm, write_png


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("image")
    ap.add_argument("--no-open", action="store_true", help="only write the .png")
    args = ap.parse_args()
    try:
        w, h, px = read_ppm(args.image)
    except (OSError, ValueError) as e:
        print(f"ERROR: {e}")
        return 1
    png = os.path.splitext(args.image)[0] + ".png"
    write_png(png, w, h, px, scale=2 if w <= 640 else 1)
    print(f"wrote {png}")
    if not args.no_open:
        open_image(png)
    return 0


if __name__ == "__main__":
    sys.exit(main())
