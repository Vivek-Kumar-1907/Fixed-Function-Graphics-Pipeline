# Golden model

`golden.cpp` is currently the C++ reference for the Boolean board v1 milestone of this project. It does exactly the integer maths the RTL does, and it writes out what every stage produced, so each RTL block can be tested on its own against the same numbers. The rules it follows (formats, rounding, drop rule, fill rule, depth test) are the ones in the Google Doc "GPUFPGA Docs". If anyone reviewing the code ever finds a discrepancy between what it does and the doc says, raise an issue, and discuss it there immediately.

Any change here changes every dump, so announce it in the group before pushing.

## Build and run

Needs g++ with C++17 (for `std::filesystem`) and `__int128` (any 64-bit g++ or clang).

```sh
g++ -std=c++17 -O2 -Wall -Wextra -o build/golden golden/golden.cpp
./build/golden scenes/<name>.scene build/dumps/<name>
```

Ideally we won't be running it ourselves manually, it'll run automatically in CI/CD or with the scripts in `tools/` if doing manual testing.

Input: one `.scene` file (format in the Google Doc, Scene file section). Output: a folder of dump files (it creates the folder). It also prints one debug line per triangle to stdout, and `OVERFLOW OH NO` if any transformed value had to be clamped (that's expected for `scenes/smoke/xform.scene` and nothing else). Note that the csv files also record the clamping and it does not only print to stdout.

## What it writes

| File | What's in it |
| --- | --- |
| `01_clip.csv` | Every vertex after the transform: clip-space x, y, z, W (S16.16), colours (U8.8), ovf (bool). All triangles, dropped ones included. |
| `02_screen.csv` | Every vertex of every triangle that wasn't dropped: inv_w, x_ndc, y_ndc, z_ndc, xs, ys. |
| `03_tri.csv` | One row per triangle: status, area, k, M, bounding box, the 3 edges (start, stepx, stepy, bias), the 4 planes (a0, gx, gy). |
| `04_frag.csv` | Every pixel that passes the inside test, in the order the hardware makes them, with its depth, colour, and whether it won the depth test. |
| `05_fb.hex` | The final framebuffer: one RGB565 value per line, address y × 320 + x. The RTL's framebuffer must match it exactly. |
| `05_fb.ppm` | The same image, stretched back to 8-bit colour, to look at. |
| `counters.csv` | tris_in, dropped, culled, pixels_written, depth_fails, overflow. |

The exact column meanings, row order and the status codes (0 kept, 1 all outside one side, 2 dropped, 3 facing away, 4 zero area, 5 too steep) are in the Google Doc's Test dumps section.

## Code Layout

| Function | Pipeline stage |
| --- | --- |
| `read_scene()` | Parses and checks the `.scene` file (RES 320 240, at most 1000 triangles, colours 0–255). Range checks also exist, and throws runtime error if any value exceeds range|
| `transform()`, `mvp_row()` | MVP × (x, y, z, 1): exact sum of 4 products, one R(16), clamp to 32 bits. |
| `clipcode()` | 6-bit outcode and the guard bit (W < 4096, \|x\| or \|y\| ≥ 8W) for the drop rule. |
| `divide_viewport()` | inv_w = 2^48 / W, then x_ndc, y_ndc, z_ndc and screen xs, ys. |
| `main()`, triangle loop | Reject / drop, area and culling, edges, bounding box, k and M, planes, steep cull. |
| `make_plane()` | One plane (z, r, g or b): numerator first, one rounding R(k + F − 2), a0 wrapped to 52 bits, gx/gy is 128 bits for the steep check. |
| `main()`, tile loop | 20 tiles of 64×64: clear, inside test with the top-left bias, depth test, write-back as RGB565. |

Helpers: `R(x, s)` is round half up (add 2^(s−1), arithmetic shift right by s), `R128(x, s)` is the same as `R(x, s)` but returns a 128-bit integer, `E()` is the edge function, `wrap52()` keeps the low 52 bits as a signed number, the way a 52-bit register does, `to565()` packs a colour into RGB565.
