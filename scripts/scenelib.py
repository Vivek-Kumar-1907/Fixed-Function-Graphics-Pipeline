"""Shared helpers for the test-scene tools: .scene parsing and PPM read/write.

.scene format (see project doc, Interfaces -> Scene file):
    RES w h
    CLEAR r g b
    MVP            followed by 4 lines of 4 Q16.16 integers (row by row)
    TRIS N         followed by 3N lines: x y z u v r g b
x y z u v are Q16.16 integers (65536 = 1.0), r g b are 0..255.
Lines starting with '#' and blank lines are ignored.
"""

import os
import struct
import subprocess
import sys
import zlib
from dataclasses import dataclass
from fractions import Fraction

Q = 65536  # Q16.16 scale
Q_MIN, Q_MAX = -(1 << 31), (1 << 31) - 1


class SceneError(Exception):
    pass


@dataclass
class Vertex:
    x: int
    y: int
    z: int
    u: int
    v: int
    r: int
    g: int
    b: int
    line: int  # source line number, for error messages


@dataclass
class Scene:
    width: int
    height: int
    clear: tuple
    mvp: list       # 4x4 list of Q16.16 ints
    tris: list      # list of (Vertex, Vertex, Vertex)


def _ints(tokens, lineno, what):
    try:
        return [int(t) for t in tokens]
    except ValueError:
        raise SceneError(f"line {lineno}: {what}: expected integers, got {' '.join(tokens)!r}")


def parse_scene(path):
    """Parse a .scene file strictly. Raises SceneError with a line number on any problem."""
    lines = []
    with open(path) as f:
        for n, raw in enumerate(f, 1):
            s = raw.strip()
            if not s or s.startswith("#"):
                continue
            lines.append((n, s.split()))
    it = iter(lines)

    def expect(keyword, nargs):
        try:
            n, tok = next(it)
        except StopIteration:
            raise SceneError(f"unexpected end of file, expected {keyword}")
        if tok[0] != keyword:
            raise SceneError(f"line {n}: expected {keyword}, got {tok[0]!r}")
        if len(tok) != 1 + nargs:
            raise SceneError(f"line {n}: {keyword} takes {nargs} values, got {len(tok) - 1}")
        return n, _ints(tok[1:], n, keyword)

    _, (w, h) = expect("RES", 2)
    n, clear = expect("CLEAR", 3)
    for c in clear:
        if not 0 <= c <= 255:
            raise SceneError(f"line {n}: CLEAR colour {c} not in 0..255")
    expect("MVP", 0)
    mvp = []
    for _ in range(4):
        try:
            n, tok = next(it)
        except StopIteration:
            raise SceneError("unexpected end of file inside MVP")
        if len(tok) != 4:
            raise SceneError(f"line {n}: MVP row needs 4 values, got {len(tok)}")
        row = _ints(tok, n, "MVP row")
        for val in row:
            if not Q_MIN <= val <= Q_MAX:
                raise SceneError(f"line {n}: MVP value {val} does not fit in 32 bits")
        mvp.append(row)
    _, (ntris,) = expect("TRIS", 1)

    verts = []
    for n, tok in it:
        if len(tok) != 8:
            raise SceneError(f"line {n}: vertex needs 8 values (x y z u v r g b), got {len(tok)}")
        vals = _ints(tok, n, "vertex")
        for val in vals[:5]:
            if not Q_MIN <= val <= Q_MAX:
                raise SceneError(f"line {n}: value {val} does not fit in 32-bit Q16.16")
        for c in vals[5:]:
            if not 0 <= c <= 255:
                raise SceneError(f"line {n}: colour {c} not in 0..255")
        verts.append(Vertex(*vals, line=n))

    if len(verts) != 3 * ntris:
        raise SceneError(f"TRIS {ntris} needs {3 * ntris} vertex lines, found {len(verts)}")
    tris = [tuple(verts[i:i + 3]) for i in range(0, len(verts), 3)]
    return Scene(w, h, tuple(clear), mvp, tris)


def transform(scene, v):
    """Apply MVP and the perspective divide exactly. Returns NDC (x, y, z, w) as Fractions."""
    p = [Fraction(v.x, Q), Fraction(v.y, Q), Fraction(v.z, Q), Fraction(1)]
    m = [[Fraction(c, Q) for c in row] for row in scene.mvp]
    cx, cy, cz, cw = (sum(m[i][k] * p[k] for k in range(4)) for i in range(4))
    if cw == 0:
        return None
    return cx / cw, cy / cw, cz / cw, cw


def to_screen(scene, ndc_x, ndc_y):
    """Viewport: x=-1 -> left edge, x=+1 -> right edge, y=+1 -> top, y=-1 -> bottom.
    Pixel (i, j) covers [i, i+1) x [j, j+1); its centre is (i + 1/2, j + 1/2)."""
    sx = (ndc_x + 1) / 2 * scene.width
    sy = (1 - ndc_y) / 2 * scene.height
    return sx, sy


def read_ppm(path):
    """Read a P6 (binary) or P3 (ASCII) PPM. Returns (width, height, list of (r,g,b))."""
    with open(path, "rb") as f:
        data = f.read()
    tokens, pos = [], 0
    while len(tokens) < 4:
        while pos < len(data) and data[pos:pos + 1].isspace():
            pos += 1
        if data[pos:pos + 1] == b"#":
            while pos < len(data) and data[pos:pos + 1] not in (b"\n", b"\r"):
                pos += 1
            continue
        start = pos
        while pos < len(data) and not data[pos:pos + 1].isspace():
            pos += 1
        tokens.append(data[start:pos])
    magic, w, h, maxval = tokens[0], int(tokens[1]), int(tokens[2]), int(tokens[3])
    if maxval != 255:
        raise ValueError(f"{path}: only maxval 255 supported, got {maxval}")
    if magic == b"P6":
        raw = data[pos + 1:pos + 1 + 3 * w * h]
        if len(raw) != 3 * w * h:
            raise ValueError(f"{path}: truncated pixel data")
        px = [tuple(raw[i:i + 3]) for i in range(0, len(raw), 3)]
    elif magic == b"P3":
        vals = [int(t) for t in data[pos:].split()]
        if len(vals) < 3 * w * h:
            raise ValueError(f"{path}: truncated pixel data")
        px = [tuple(vals[i:i + 3]) for i in range(0, 3 * w * h, 3)]
    else:
        raise ValueError(f"{path}: not a P6/P3 PPM (magic {magic!r})")
    return w, h, px


def write_ppm(path, w, h, px):
    """Write a P6 PPM, and a .png copy next to it (Windows can't open .ppm by default).
    Returns the path of the .png."""
    folder = os.path.dirname(path)
    if folder:
        os.makedirs(folder, exist_ok=True)  # create out/ etc. if missing
    with open(path, "wb") as f:
        f.write(f"P6\n{w} {h}\n255\n".encode())
        f.write(bytes(c for p in px for c in p))
    png = os.path.splitext(path)[0] + ".png"
    write_png(png, w, h, px)
    return png


def write_png(path, w, h, px, scale=2):
    """Write an RGB PNG using only the standard library. Each pixel is drawn as a
    scale x scale block so the small 320x240 images are easier to look at."""
    rows = []
    for y in range(h):
        line = bytes(c for x in range(w) for c in px[y * w + x] * scale)
        rows.extend([b"\x00" + line] * scale)   # filter byte 0, then the row
    raw = b"".join(rows)

    def chunk(kind, data):
        return (struct.pack(">I", len(data)) + kind + data +
                struct.pack(">I", zlib.crc32(kind + data) & 0xFFFFFFFF))
    with open(path, "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n")
        f.write(chunk(b"IHDR", struct.pack(">IIBBBBB", w * scale, h * scale, 8, 2, 0, 0, 0)))
        f.write(chunk(b"IDAT", zlib.compress(raw, 9)))
        f.write(chunk(b"IEND", b""))


def open_image(path):
    """Open a file in the system's default image viewer."""
    if sys.platform.startswith("win"):
        os.startfile(path)  # noqa: only exists on Windows
    elif sys.platform == "darwin":
        subprocess.run(["open", path])
    else:
        subprocess.run(["xdg-open", path])
