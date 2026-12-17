# Test scenes and checking tools

## Navigation

| Folder | Contents |
|---|---|
| `scenes/` | Hand-made `.scene` test files ([Test scenes](#test-scenes)) |
| `tools/` | Python scripts for checking scenes and comparing images ([Test-scene tools](#test-scene-tools)) |
| `out/` | Output images written by the tools (`.ppm` and `.png`) |

---

## Test scenes

Hand-made `.scene` files (format: project doc, Interfaces -> Scene file). All use the
identity MVP, a 320x240 screen and background 40 40 40. Each file's header comments say
what it tests and what the image should look like; `expected/` has the reference image
for each one (from `tools/ref_render.py`).

| Scene | Tests | Expected |
|---|---|---|
| `01_rgb_triangle` | Rasterisation, Gouraud colour | Smooth R/G/B blend, r+g+b = 255 in every pixel |
| `02a_shared_edge_same_colour` | Top-left rule on an edge through pixel centres | One solid orange square, no seam |
| `02b_shared_edge_diff_colour` | Who owns the pixels on the shared edge | Red / blue halves, diagonal pixels red |
| `03a_depth_near_first` | Depth test | Overlap green |
| `03b_depth_far_first` | Depth test independent of order | Identical to 03a |
| `04a_same_depth_A_first` | Equal depth: earlier triangle stays | Overlap green |
| `04b_same_depth_B_first` | Same, order swapped | Overlap magenta |
| `05_back_facing` | Back-face culling | Only the small white control triangle |
| `06a_zero_area` | Zero-area triangles culled | Only the small white control triangle |
| `06b_thin_sliver` | Precision on a tiny-area triangle | Dotted diagonal line, 46 pixels |
| `07_off_left_top` | Clamping at the left/top screen edges | Triangle cut cleanly at the borders |
| `08_near_plane` | Near-plane drop (z < 0) | Only the small white control triangle |

Assumed conventions (not yet fixed in the doc): front-facing = counter-clockwise in NDC,
smaller z = closer, colours rounded to nearest.

---

## Test-scene tools

Tools for checking the hand-made test scenes in `scenes/` and comparing rendered images.

### In brief

| File | What it does |
|---|---|
| `scenelib.py` | Shared library for the other scripts: reads `.scene` files, maps coordinates to the screen, reads and writes images. Not run directly. |
| `scene_check.py` | Reads one `.scene` file and prints what it means: each vertex's pixel, each triangle's area, which way it faces, and warnings. Draws nothing. |
| `ref_render.py` | Draws a `.scene` file into an image using exact arithmetic. This gives the expected output to compare the golden model against. |
| `ppmdiff.py` | Compares two images and reports how many pixels differ and where, plus a diff image. |
| `view.py` | Converts any `.ppm` to `.png` and opens it. |

Every image the tools write also gets a `.png` copy at 2x size, since Windows can't open
`.ppm` files. Add `--show` to `ref_render.py` or `ppmdiff.py` to open it automatically.

### Typical flow for one scene

```
python3 tools/scene_check.py scenes/01_rgb_triangle.scene
python3 tools/ref_render.py  scenes/01_rgb_triangle.scene -o out/01_ref.ppm
python3 tools/view.py        out/01_golden.ppm
python3 tools/ppmdiff.py     out/01_ref.ppm out/01_golden.ppm -o out/01_diff.ppm --tol 1
```

1. `scene_check` confirms the scene file says what you meant.
2. `ref_render` gives the expected image
3. `view` lets you convert any ppm to png, which means it allows us to check the golden model's output.
4. `ppmdiff` compares the two.

**Who's wrong when they disagree:**
- If `scene_check` shows the wrong geometry, the scene file is wrong.
- If the golden model's image differs from the expected one, work the differing pixels out
  by hand. Whichever matches is right.

---

### `scenelib.py`: shared library

You never run this file; the other scripts import it. Every tool reads scenes and places
them on the screen the same way, so a convention change is made here once.

- **`parse_scene(path)`** reads a `.scene` file strictly, following the Interfaces spec:
  - Skips blank lines and lines starting with `#`.
  - Expects `RES w h`, `CLEAR r g b`, `MVP` followed by exactly 4 rows of 4 integers, then
    `TRIS N` and exactly 3N vertex lines of 8 integers (`x y z u v r g b`).
  - Checks ranges: positions and MVP values must fit in 32 bits; colours must be 0..255.
  - Stops on any problem with the line number, e.g.
    `line 23: vertex needs 8 values (x y z u v r g b), got 7` or `TRIS 2 needs 6 vertex lines, found 3`.
- **`transform(scene, vertex)`** turns Q16.16 into exact fractions (`-52224/65536` becomes
  exactly `-51/64`), applies the MVP as fractions and divides by w. Returns NDC x, y, z, w.
- **`to_screen(scene, x, y)`** maps NDC to screen pixels: `sx = (x+1)/2 * width`,
  `sy = (1-y)/2 * height`. x = -1 is the left edge, y = +1 is the top, and pixel (i, j)'s
  centre is (i+1/2, j+1/2). **This is the viewport convention: change it here if the team does.**
- **`read_ppm(path)`** reads binary (P6) and text (P3) PPM, including comment lines.
  It rejects truncated files and anything other than 8-bit colour.
- **`write_ppm(path, ...)`** writes a P6 PPM plus a `.png` copy at 2x size, and creates the
  output folder if it's missing.
- **`write_png(...)`** writes a PNG using only Python's built-in modules.
- **`open_image(path)`** opens an image in the default viewer on Windows, Mac or Linux.

**Role in verification:** none on its own, but every tool depends on it.

---

### `scene_check.py`: is the scene file what I meant?

```
python3 tools/scene_check.py scenes/05_back_facing.scene [--front ccw|cw]
```

What it does:

1. Parses the file. On an error it prints the message with its line number and exits with code 1.
2. Prints the resolution, clear colour, triangle count, and whether the MVP is the identity
   (if not, it prints the matrix).
3. For each vertex, prints its NDC position, screen position, pixel and colour:
   ```
   v0 (line 21): ndc (-0.796875, -0.8125, z=0.5)  screen (32.5, 217.5) = pixel (32, 217), on pixel centre  rgb (255,0,0)
   ```
   - **"on pixel centre" / "NOT on a pixel centre"** is an exact test (the screen position
     must be a whole number + 1/2). It catches typos such as `-1000` instead of `-1024`.
   - Warns if z is outside [0,1).
4. For each triangle, prints:
   - the **area** in square pixels;
   - the **winding** (CCW/CW in NDC), and so `front-facing`, `BACK-FACING (should be culled)`,
     or `ZERO AREA (should be culled)`;
   - the **bounding box** in screen pixels;
   - `extends beyond the screen, must be clamped` or `entirely off-screen` where that applies.

`--front cw` switches which winding counts as front-facing (default: ccw).

**Role in verification:** it checks the scene files themselves, with no renderer involved.
It confirms each scene sets up the test it claims to: 05's big triangle really is
back-facing, both 06a triangles really have zero area, 07 really crosses the screen edges.
If its output isn't what you meant, the `.scene` file is wrong.

**What it can't tell you:** what the image will look like. That's `ref_render.py`.

---

### `ref_render.py`: what should the image be?

```
python3 tools/ref_render.py scenes/03a_depth_near_first.scene -o out/03a.ppm [--show]
        [--front ccw|cw] [--colour round|floor] [--closer smaller|larger]
```

It follows the pipeline in the project doc, using exact fractions and whole numbers throughout:

1. **Start** with every pixel set to the clear colour and every depth empty.
2. **For each triangle, in file order:**
   1. **MVP and divide by w.**
   2. **Near/far:** if any vertex has w <= 0 or z outside [0, 1], drop the triangle (`dropped`: out of frame).
   3. **Viewport:** convert to screen coordinates.
   4. **Scale to whole numbers:** multiply all coordinates by a common factor so vertices and
      pixel centres are integers. From here on there is no rounding.
   5. **Twice the signed area** from the edge function. If it's 0, cull the triangle
      (`culled_zero_area`). If the winding is the back face, cull it (`culled_back`).
   6. **Reorder the vertices** so all three edge values are positive inside, keeping each
      vertex's colour and z with it.
   7. **Mark top/left edges:** a horizontal edge is "top" if the triangle is below it;
      any other edge is "left" if the triangle is to its right.
3. **For each pixel in the triangle's bounding box** (clamped to the screen):
   1. Evaluate the 3 edge functions at the pixel centre.
   2. **Inside test:** every value > 0, or = 0 on a top/left edge.
   3. **Weights** = edge value / area, exactly. They always add up to 1.
   4. **Depth:** interpolate z with the weights; write the pixel only if the new z is
      strictly closer, so on a tie the earlier triangle stays.
   5. **Colour:** sum of weight x vertex colour, rounded to nearest. **This is the only
      rounding in the whole renderer.**
4. **Write** the `.ppm` and `.png`, and print counters matching the hardware counters in the doc:
   ```
   tris_in=2  dropped=0  culled_zero_area=0  culled_back=1  rasterised=1  pixels_written=435
   ```

Options, for rules the doc hasn't settled yet:

| Option | Meaning | Default |
|---|---|---|
| `--front ccw\|cw` | Which winding (in NDC, y up) is the front face | `ccw` |
| `--colour round\|floor` | Round colours to nearest, or round down | `round` |
| `--closer smaller\|larger` | Whether smaller z means closer | `smaller` |
| `--show` | Open the image when done | off |

**Role in verification:** it produces the **expected output**; the images in `expected/` came from it.
- **Independent** of the golden model: written from the doc, with different arithmetic.
- **Exact**, so any pixel can be checked by hand. Pixel (157, 100) of scene 01 has
  weights 52/255, 10/51 and 3/5, giving exactly (52, 50, 153).
- **The counters** check some scenes with one number: 05 gives `culled_back=1`,
  06a gives `culled_zero_area=2`, 08 gives `dropped=2`.

**Limits:**
- It follows one reading of the doc plus the three default assumptions above.
- It is ideal maths. A fixed-point golden model may legitimately differ by +/-1 in colour and
  by the odd pixel along an edge.

---

### `ppmdiff.py`: do two images match?

```
python3 tools/ppmdiff.py a.ppm b.ppm [-o diff.ppm] [--tol N] [--rgb565] [--show]
```

What it does:

1. Reads both images (P6 or P3). If the sizes differ it stops with an error (exit code 2).
2. **`--rgb565`** (optional) reduces both images to the framebuffer's 16-bit colour and back:
   keep the top 5/6/5 bits of red/green/blue, then refill the low bits from the top bits, as
   the HDMI side does. Use it when comparing against images read back from the RTL
   framebuffer; otherwise nearly every pixel would differ.
3. For each pixel, takes the largest difference across R, G and B. If that is more than
   `--tol` (default 0), the pixel counts as different.
4. Prints a summary:
   ```
   21625 of 76800 pixels differ (28.158%), max channel difference 1, tolerance 0
   differences inside x 34..285, y 23..215; first few:
     (157,23): (1, 1, 254) vs (0, 0, 253)
   ```
5. With `-o`, writes a **diff image** (`.ppm` + `.png`): differing pixels in bright red,
   matching pixels as a dimmed grey copy of the first image. `--show` opens it.
6. **Exit code:** 0 if the images match, 1 if they differ, 2 on error, so a script can run it
   over every scene.

**Role in verification:**
- Use it for **expected vs golden model** now, and **golden model vs RTL** later.
- Some scenes are checked by comparing two images directly: 03a vs 03b must report
  **0 differences**; 04a vs 04b must differ **only inside the overlap**.
- The size and location of the differences point to the cause:

| What it reports | Likely cause |
|---|---|
| Max difference 1, spread everywhere | Rounding (truncation vs rounding). Use `--tol 1`. |
| Only along triangle edges | Top-left rule or edge precision |
| Large areas, large differences | A real bug, or a convention mismatch (winding, z direction) |

---

### `view.py`: open any image

```
python3 tools/view.py image.ppm [--no-open]
```

- Reads any `.ppm`.
- Writes a `.png` next to it: 2x size for images up to 640 wide, normal size for larger ones.
- Opens it in the default viewer. `--no-open` only writes the file.

**Role in verification:** it doesn't check anything. It is how you look at images the tools
didn't make, such as the golden model's output.
