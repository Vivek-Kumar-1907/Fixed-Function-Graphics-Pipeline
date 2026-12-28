"""Convert an image to a 320x240 RGB565 hex file for fb_bram ($readmemh).

usage: python3 scripts/img2hex.py INPUT_IMAGE OUTPUT_HEX
Writes 76,800 lines (one 4-digit hex pixel each), row by row: address = y*320 + x.
"""
from PIL import Image
import argparse
import sys

def main():
    ap = argparse.ArgumentParser(description=__doc__,formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("input", help="path to input file")
    ap.add_argument("output", help="path to output file")
    args = ap.parse_args()
    try:
        img= Image.open(args.input).convert("RGB").resize((320, 240))
        with open(args.output, "w") as f:
            for y in range(240):            #320*y+x
                for x in range(320):
                    r, g, b = img.getpixel((x, y))     
                    word = ((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3)
                    f.write(f"{word:04x}\n")     
        
    except OSError as e:                
        print(f"ERROR: {e}")
        return 1
    print(f"wrote {args.output} (76800 pixels)")
    return 0
if __name__ == "__main__":
    sys.exit(main())   