#include <algorithm> // min max
#include <cstdint>
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <fstream> // file stuff
#include <iomanip> // setw, setfill, hex
#include <iostream>
#include <sstream>   // istringstream
#include <stdexcept> //runtime_error
#include <string>
#include <vector>

__extension__ typedef __int128 i128;
__extension__ typedef unsigned __int128 u128;

static inline int64_t R(i128 x, int s) {
  // Rounding fn,
  // instead of dropping last s bits, add half of the dropped bits' value
  // to the original value before dropping
  return (int64_t)((x + ((i128)1 << (s - 1))) >> s);
}

static inline i128 R128(i128 x, int s) {
  //128 bit version of the normal R function
  return (i128)((x + ((i128)1 << (s - 1))) >> s);
}

static bool sfits(int64_t v, int bits) {
  // whether a signed number fits within a number of bits
  const int64_t lim = (int64_t)1 << (bits - 1);
  return v >= -lim && v < lim;
}

static int64_t E(int64_t ax, int64_t ay, int64_t bx, int64_t by, int64_t px,
                 int64_t py) {
  return (px - ax) * (by - ay) - (py - ay) * (bx - ax);
  // prolly shld add comments showing fixed pt sizes at each place or smtg
  // im lowk losing track
}

// 0x00RRGGBB -> RGB565 = {r[7:3], g[7:2], b[7:3]}
static uint16_t to565(uint32_t c) {
  const uint32_t r = (c >> 16) & 0xFF, g = (c >> 8) & 0xFF, b = c & 0xFF;
  return (uint16_t)(((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3));
}

// keeps lower 52 bits as signed num
// similar to register
static int64_t wrap52(i128 v) {
  const i128 m = (i128)1 << 52;
  i128 r = v & (m - 1);
  if (r >= m / 2)
    r -= m;
  return (int64_t)r;
}

struct Vtx {             // vertex
  int64_t x, y, z, u, v; // Q16.16
  int r, g, b;           // 0-255
};
struct Tri { // triangle
  Vtx v[3];
};
struct Scene {
  int cr, cg, cb;  // bg clr
  int64_t m[4][4]; // mvp
  std::vector<Tri> tris;
};
struct Clip {
  int64_t x, y, z, w;
  int64_t c[3];
  bool ovf;
}; // S16.16; colours U8.8

struct Edge {
  int64_t start, stepx, stepy, bias;
};

struct Plane {
  int64_t a0;
  i128 gx, gy;
};

static bool overflow = false;
static bool overflow2 = false;
enum Status {
  KEPT = 0,
  REJECTED = 1,
  DROPPED = 2,
  CULL_BACK = 3,
  CULL_ZERO = 4,
  CULL_STEEP = 5
};

struct Counters {
  int64_t tris_in = 0, dropped = 0, culled = 0; // geometry part from setup
  int64_t pixels_written = 0, depth_fails = 0;  // from raster
};

struct ScreenVtx {
  int64_t inv_w, xn, yn, zn, xs, ys;
  int64_t c[3];
};

// triangle after setup with all its data
struct TriSetup {
  Status status;
  Clip clip[3];
  int cc[3]; // clipcode
  ScreenVtx scr[3];
  int64_t area2;
  int k;                      // bit length of area2
  uint64_t M;                 // basically 1/area2
  int64_t px0, px1, py0, py1; // bounding box
  Edge e[3];
  Plane p[4];
  size_t tri; // scene file index
};

Scene read_scene(const std::string &path) {
  std::ifstream f(path);
  if (!f)
    throw std::runtime_error("could not open scene at " + path);
  std::vector<std::string> lines;
  std::string line;
  while (std::getline(f, line)) {
    if (line.find_first_not_of(" \t\r") == std::string::npos)
      continue; // find the first non space tab or newline, if not found (empty
                // line) continue
    if (line[0] == '#')
      continue; // comment
    lines.push_back(line);
  }

  Scene s{};
  size_t i = 0;
  std::string cmd;
  int w = 0, h = 0, n = 0;
  { // putting inside bracket makes it its own scope, so we can reuse variables
    // like we r reusing in
    std::istringstream in(lines.at(i++));
    in >> cmd >> w >> h;
    if (cmd != "RES" || w != 320 || h != 240)
      throw std::runtime_error("RES must be 320 240");
  }
  {
    std::istringstream in(lines.at(i++));
    in >> cmd >> s.cr >> s.cg >> s.cb;
    if (cmd != "CLEAR")
      throw std::runtime_error("expected CLEAR");
    if (s.cr != (uint8_t)s.cr || s.cg != (uint8_t)s.cg || s.cb != (uint8_t)s.cb)
      throw std::runtime_error("CLEAR values must lie between 0 and 255");
  }
  {
    std::istringstream in(lines.at(i++));
    in >> cmd;
    if (cmd != "MVP")
      throw std::runtime_error("expected MVP");
  }
  for (int r = 0; r < 4; r++) {
    std::istringstream in(lines.at(i++));
    for (int c = 0; c < 4; c++){
      if ((!(in >> s.m[r][c]))) // each entry in 4x4 matrix shld be there
        throw std::runtime_error("bad MVP row");
      if(s.m[r][c] != (int32_t)s.m[r][c])
        throw std::runtime_error("MVP values not int32");
    }
  }
  {
    std::istringstream in(lines.at(i++));
    in >> cmd >> n;
    if (cmd != "TRIS" || n < 0)
      throw std::runtime_error("expected TRIS N, with non-negative N");
  }
  for (int t = 0; t < n; t++) {
    Tri T{};
    for (int k = 0; k < 3; k++) {
      std::istringstream in(lines.at(i++));
      Vtx &v = T.v[k]; // equivalent to Vtx *v = &T.v[k]
      if (!(in >> v.x >> v.y >> v.z >> v.u >> v.v >> v.r >> v.g >> v.b))
        throw std::runtime_error("bad vertex line in triangle " +
                                 std::to_string(t));
      if(v.x != (int32_t)v.x || v.y != (int32_t)v.y || v.z != (int32_t)v.z || v.u != (int32_t)v.u || v.v != (int32_t)v.v)
        throw std::runtime_error("Vertex x/y/z/u/v values not int32");
      if (v.r < 0 || v.r > 255 || v.g < 0 || v.g > 255 || v.b < 0 || v.b > 255)
        throw std::runtime_error("colour out of 0-255 in triangle " +
                                 std::to_string(t));
    }
    s.tris.push_back(T);
  }
  if (i != lines.size())
    throw std::runtime_error("extra lines after the last triangle");
  if (s.tris.size() > 1000)
    throw std::runtime_error("more than 1000 triangles (Boolean limit)");
  return s;
}

// some row into some vertex
static int64_t mvp_row(const int64_t row[4], const Vtx &p, bool &ovf) {
  i128 acc = (i128)row[0] * p.x + (i128)row[1] * p.y + (i128)row[2] * p.z +
             (i128)row[3] * 65536; // here 65536 = 1.0 = w_init
  int64_t r = R(acc, 16);
  // clamp it. now onwards, everything fits in the sizes defined in the doc
  if (r > INT32_MAX) {
    r = INT32_MAX;
    ovf = true;
  }
  if (r < INT32_MIN) {
    r = INT32_MIN;
    ovf = true;
  }
  overflow2 |= ovf;
  return r;
}
static Clip transform(const Scene &s, const Vtx &v) {
  Clip c{};
  bool ovf = false;
  // basically js M.v, where v is just x,y,z,1
  c.x = mvp_row(s.m[0], v, ovf);
  c.y = mvp_row(s.m[1], v, ovf);
  c.z = mvp_row(s.m[2], v, ovf);
  c.w = mvp_row(s.m[3], v, ovf);
  c.ovf = ovf;
  overflow |= overflow2;
  // clrs js x256
  c.c[0] = (int64_t)v.r * 256;
  c.c[1] = (int64_t)v.g * 256;
  c.c[2] = (int64_t)v.b * 256;
  return c;
}

int clipcode(const Clip &c, bool &guard) {
  int cc = 0;
  if (c.z < 0)
    cc |= 1;
  if (c.z > c.w)
    cc |= 2;
  if (c.x < -c.w)
    cc |= 4;
  if (c.x > c.w)
    cc |= 8;
  if (c.y < -c.w)
    cc |= 16;
  if (c.y > c.w)
    cc |= 32;

  // first check needed so 8W isnt negative
  guard = (c.w < 4096) || std::abs(c.x) >= 8 * c.w || std::abs(c.y) >= 8 * c.w;
  return cc;
}

static ScreenVtx divide_viewport(const Clip &c) {
  ScreenVtx s{};
  // math regarding the following will be in doc, pls remind if not there
  // basically changing fractional bits to fit the defiend formats
  s.inv_w = (int64_t)(((uint64_t)1 << 48) / (uint64_t)c.w);
  s.xn = R((i128)c.x * s.inv_w, 24);
  s.yn = R((i128)c.y * s.inv_w, 24);
  s.zn = R((i128)c.z * s.inv_w, 20);
  s.xs = R((i128)(s.xn + ((int64_t)1 << 24)) * 160, 16);
  s.ys = R((i128)(((int64_t)1 << 24) - s.yn) * 120, 16);
  s.c[0] = c.c[0];
  s.c[1] = c.c[1];
  s.c[2] = c.c[2];
  if (!(sfits(s.xn, 29) && sfits(s.yn, 29) && sfits(s.xs, 21) &&
        sfits(s.ys, 21)))
    overflow = true;
  return s;
}

// ai gen. i dont get it, the math hasn't hit me yet
static Plane make_plane(int64_t vA, int64_t vB, int64_t vC, int F,
                        const TriSetup &T) {
  const ScreenVtx &A = T.scr[0], &B = T.scr[1], &C = T.scr[2];
  const int64_t dyBC = C.ys - B.ys, dyCA = A.ys - C.ys, dyAB = B.ys - A.ys;
  const int64_t dxBC = C.xs - B.xs, dxCA = A.xs - C.xs, dxAB = B.xs - A.xs;
  // e[0] = AB, e[1] = BC, e[2] = CA, each evaluated at pixel (0,0)'s centre
  const i128 Ngx =
      (i128)256 * ((i128)vA * dyBC + (i128)vB * dyCA + (i128)vC * dyAB);
  const i128 Ngy =
      -(i128)256 * ((i128)vA * dxBC + (i128)vB * dxCA + (i128)vC * dxAB);
  const i128 Na0 = (i128)vA * T.e[1].start + (i128)vB * T.e[2].start +
                   (i128)vC * T.e[0].start;
  const int sh = T.k + F - 2;
  Plane pl{};
  pl.gx = R128(Ngx * (i128)T.M, sh);
  pl.gy = R128(Ngy * (i128)T.M, sh);
  pl.a0 =
      wrap52(R(Na0 * (i128)T.M, sh)); // cuz it may lie far outside the triangle
  return pl;
}

// im tired of writing this again n again
static void write_tri(std::ostream &f, size_t t, const TriSetup &T) {
  f << t << ',' << T.status << ',' << T.area2 << ',' << T.k << ',' << T.M << ','
    << T.px0 << ',' << T.px1 << ',' << T.py0 << ',' << T.py1;
  for (size_t j = 0; j < 3; j++)
    f << ',' << T.e[j].start << ',' << T.e[j].stepx << ',' << T.e[j].stepy
      << ',' << T.e[j].bias;
  if(T.status == CULL_STEEP){
    for (size_t j = 0; j < 4; j++)
      f << ',' << 0 << ',' << 0 << ',' << 0;
  }
  else{
    for (size_t j = 0; j < 4; j++)
      f << ',' << T.p[j].a0 << ',' << (int64_t)T.p[j].gx << ',' << (int64_t)T.p[j].gy;
  }
  f << '\n';
}

int main(int argc, char **argv) {
  if (argc != 3) {
    std::cerr << "use me properlyy, first arg is scene file, 2nd arg is path "
                 "to output dir\n";
    return 1;
  }
  try { // the main logic loop
    // read scene
    Counters cnt;
    Scene s = read_scene(argv[1]);
    std::cout << s.tris.size() << " triangles read\n";

    // transform
    std::string dir = argv[2];
    std::filesystem::create_directories(dir);

    std::ofstream f1(dir + "/01_clip.csv");
    f1 << "tri,vtx,xc,yc,zc,wc,r,g,b,ovf\n";

    std::ofstream f2(dir + "/02_screen.csv");
    f2 << "tri,vtx,inv_w,x_ndc,y_ndc,z_ndc,xs,ys\n";

    std::ofstream f3(dir + "/03_tri.csv");
    f3 << "tri,status,area,k,M,px_min,px_max,py_min,py_max";
    for (const char *en : {"ab", "bc", "ca"})
      f3 << ",e" << en << "_start,e" << en << "_stepx,e" << en << "_stepy,e"
         << en << "_bias";
    for (const char *pn : {"z", "r", "g", "b"})
      f3 << ',' << pn << "_a0," << pn << "_gx," << pn << "_gy";
    f3 << '\n';

    std::vector<TriSetup> kept;

    for (size_t t = 0; t < s.tris.size(); t++) {
      // at per-triangle level now
      TriSetup T{};
      T.px1 = T.py1 = -1; // empty box until set
      cnt.tris_in++;
      std::cout << "Tri " << t << ": (cc,guard): ";
      bool guard = false;
      // Clip c[3];
      for (size_t k = 0; k < 3; k++) {
        bool guard_l = false;
        // this is the only per-vertex level area
        T.clip[k] = transform(s, s.tris[t].v[k]);
        // p sure there shld be a better way to do this
        f1 << t << ',' << k << ',' << T.clip[k].x << ',' << T.clip[k].y << ','
           << T.clip[k].z << ',' << T.clip[k].w << ',' << T.clip[k].c[0] << ','
           << T.clip[k].c[1] << ',' << T.clip[k].c[2] << ',' << (T.clip[k].ovf > 0) << '\n';
        T.cc[k] = clipcode(T.clip[k], guard_l);
        guard |= guard_l;
        std::cout << "(" << T.cc[k] << "," << guard_l << ") ";
      }

      // now checking clipcodes
      if (T.cc[0] & T.cc[1] & T.cc[2]) {
        T.status = REJECTED;
        std::cout << "-> " << T.status << "\n";
        cnt.dropped++;
        write_tri(f3, t, T);
        continue;
      }
      if (((T.cc[0] | T.cc[1] | T.cc[2]) & 3) | guard) {
        T.status = DROPPED;
        std::cout << "-> " << T.status << "\n";
        cnt.dropped++;
        write_tri(f3, t, T);
        continue;
      }
      std::cout << "-> " << T.status << "\n";

      for (size_t k = 0; k < 3; k++) {
        T.scr[k] = divide_viewport(T.clip[k]);
        f2 << t << ',' << k << ',' << T.scr[k].inv_w << ',' << T.scr[k].xn
           << ',' << T.scr[k].yn << ',' << T.scr[k].zn << ',' << T.scr[k].xs
           << ',' << T.scr[k].ys << '\n';
      }

      T.area2 = E(T.scr[0].xs, T.scr[0].ys, T.scr[1].xs, T.scr[1].ys,
                  T.scr[2].xs, T.scr[2].ys);
      std::cout << "  area " << T.area2 << "\n";
      if (T.area2 < 0) {
        T.status = CULL_BACK;
        cnt.culled++;
        std::cout << " -> " << T.status << "\n";
        write_tri(f3, t, T);
        continue;
      }
      if (T.area2 == 0) {
        T.status = CULL_ZERO;
        cnt.culled++;
        std::cout << " -> " << T.status << "\n";
        write_tri(f3, t, T);
        continue;
      }
      for (size_t j = 0; j < 3; j++) { // edges ab, bc, ca
        const ScreenVtx &a = T.scr[j];
        const ScreenVtx &b = T.scr[(j + 1) % 3];
        const int64_t dy = b.ys - a.ys, dx = b.xs - a.xs;
        T.e[j].start = E(a.xs, a.ys, b.xs, b.ys, 128, 128);
        T.e[j].stepx = 256 * dy;
        T.e[j].stepy = -256 * dx;
        T.e[j].bias = ((dy == 0 && dx < 0) || dy > 0) ? 0 : -1;
      }
      // ok this area got formatted weirdly but it works and i dont wanna mess
      // with my nvim settings rn
      T.px0 = std::max<int64_t>(
          (std::min({T.scr[0].xs, T.scr[1].xs, T.scr[2].xs}) + 127) >> 8, 0);
      T.px1 = std::min<int64_t>(
          (std::max({T.scr[0].xs, T.scr[1].xs, T.scr[2].xs}) - 128) >> 8, 319);
      T.py0 = std::max<int64_t>(
          (std::min({T.scr[0].ys, T.scr[1].ys, T.scr[2].ys}) + 127) >> 8, 0);
      T.py1 = std::min<int64_t>(
          (std::max({T.scr[0].ys, T.scr[1].ys, T.scr[2].ys}) - 128) >> 8, 239);
      std::cout << "  bbox x " << T.px0 << ".." << T.px1 << " y " << T.py0
                << ".." << T.py1 << "\n";
      for (size_t j = 0; j < 3; j++)
        std::cout << "   e" << j << ": start " << T.e[j].start << " stepx "
                  << T.e[j].stepx << " stepy " << T.e[j].stepy << " bias "
                  << T.e[j].bias << "\n";
      T.k = 64 - __builtin_clzll((uint64_t)T.area2);
      T.M = (uint64_t)(((u128)1 << (30 + T.k)) / (uint64_t)T.area2);
      const ScreenVtx &A = T.scr[0], &B = T.scr[1], &C = T.scr[2];
      T.p[0] = make_plane(A.zn, B.zn, C.zn, 28, T);
      for (size_t j = 0; j < 3; j++)
        T.p[j + 1] = make_plane(A.c[j], B.c[j], C.c[j], 8, T);
      std::cout << "   k " << T.k << " M " << T.M << "\n";

      const int64_t LIM = (int64_t)1 << 51; // |slope| >= 2^19 real per pixel
      if (T.px0 <= T.px1 &&
          T.py0 <= T.py1) // basically, only check steep if box in tile (details
                          // in Counters section in doc)
        for (size_t j = 0; j < 4; j++)
          if (T.p[j].gx >= LIM || T.p[j].gx <= -LIM || T.p[j].gy >= LIM ||
              T.p[j].gy <= -LIM)
            T.status = CULL_STEEP;
      if (T.status == CULL_STEEP)
        cnt.culled++;
      write_tri(f3, t, T);

      if (T.status == KEPT) {
        T.tri = t;
        kept.push_back(T);
      }
    }

    // tiles and raster wheeee
    std::ofstream f4(dir + "/04_frag.csv");
    f4 << "tile,tri,px,py,depth,r,g,b,written\n";

    std::vector<uint16_t> fb(320 * 240, 0);           // framebuffer in 565
    std::vector<uint32_t> tcol(64 * 64), tz(64 * 64); // tile colour, tile depth

    const uint32_t clear =
        ((uint32_t)s.cr << 16) | ((uint32_t)s.cg << 8) | (uint32_t)s.cb;

    for (int64_t ty = 0; ty < 4; ty++)
      for (int64_t tx = 0; tx < 5; tx++) {
        const int64_t tile = ty * 5 + tx;
        const int64_t X0 = tx * 64, Y0 = ty * 64;
        const int64_t X1 = std::min<int64_t>(X0 + 63, 319);
        const int64_t Y1 =
            std::min<int64_t>(Y0 + 63, 239); // last row'd be 48 tall
        // init colour is bg, depth is max (cuz bg is furthest in back)
        std::fill(tcol.begin(), tcol.end(), clear); // basically memset
        std::fill(tz.begin(), tz.end(), 0xFFFFFFu);

        // scene order: equal depth -> earlier wins
        for (const TriSetup &T : kept) { // = for loop
          // (hardware ke liye optimisation, if bbox not in tile => triangle is
          // not in tile, skip)
          const int64_t x0 = std::max(T.px0, X0), x1 = std::min(T.px1, X1);
          const int64_t y0 = std::max(T.py0, Y0), y1 = std::min(T.py1, Y1);
          if (x0 > x1 || y0 > y1)
            continue;

          // is pixel inside? edge fn is enuf normally, but in case on edge
          // (E=0), top left thru bias applied
          for (int64_t py = y0; py <= y1; py++)
            for (int64_t px = x0; px <= x1; px++) {
              bool inside = true;
              for (size_t j = 0; j < 3; j++) {
                const int64_t e =
                    T.e[j].start + px * T.e[j].stepx + py * T.e[j].stepy;
                if (e + T.e[j].bias < 0)
                  inside = false;
              }
              if (!inside)
                continue;

              int64_t v[4]; // z, r, g, b at this pixel, S20.32
              for (size_t j = 0; j < 4; j++)
                v[j] = wrap52(T.p[j].a0 + px * T.p[j].gx + py * T.p[j].gy);
              // depth is d24, clamped cuz ther might be overshoot (? check the
              // cases)
              const int64_t D = std::clamp<int64_t>(R(v[0], 8), 0, 0xFFFFFF);
              int64_t c8[3];
              for (size_t j = 0; j < 3; j++)
                c8[j] = std::clamp<int64_t>(R(v[j + 1], 32), 0, 255);

              const size_t idx = (size_t)((py - Y0) * 64 + (px - X0));
              // z buffer test
              const bool wr = D < (int64_t)tz[idx]; // strictly less
              if (wr) {
                tz[idx] = (uint32_t)D;
                tcol[idx] = (uint32_t)((c8[0] << 16) | (c8[1] << 8) | c8[2]);
                cnt.pixels_written++;
              } else {
                cnt.depth_fails++;
              }
              f4 << tile << ',' << T.tri << ',' << px << ',' << py << ',' << D
                 << ',' << c8[0] << ',' << c8[1] << ',' << c8[2] << ','
                 << (wr ? 1 : 0) << '\n';
            }
        }

        // tile write-back with RGB565 packing
        for (int64_t py = Y0; py <= Y1; py++)
          for (int64_t px = X0; px <= X1; px++)
            fb[(size_t)(py * 320 + px)] =
                to565(tcol[(size_t)((py - Y0) * 64 + (px - X0))]);
      }

    // one RGB565 value per line, address y*320 + x
    std::ofstream hex(dir + "/05_fb.hex");
    hex << std::hex << std::uppercase << std::setfill('0');
    for (uint16_t c : fb)
      hex << std::setw(4) << c << '\n';

    // stretched to 8 bits again
    std::ofstream ppm(dir + "/05_fb.ppm", std::ios::binary);
    ppm << "P6\n320 240\n255\n"; // ver., size, max val
    for (uint16_t c : fb) {
      const int r5 = c >> 11, g6 = (c >> 5) & 63, b5 = c & 31;
      const char rgb[3] = {(char)((r5 << 3) | (r5 >> 2)),
                           (char)((g6 << 2) | (g6 >> 4)),
                           (char)((b5 << 3) | (b5 >> 2))};
      ppm.write(rgb, 3);
    }

    std::ofstream fc(dir + "/counters.csv");
    fc << "name,value\ntris_in," << cnt.tris_in << "\ndropped," << cnt.dropped
       << "\nculled," << cnt.culled << "\npixels_written," << cnt.pixels_written
       << "\ndepth_fails," << cnt.depth_fails << "\noverflow," << (overflow2 == true) << '\n';

    std::cout << "tris_in " << cnt.tris_in << " dropped " << cnt.dropped
              << " culled " << cnt.culled << "\n";
    if (overflow)
      std::cout << "OVERFLOW OH NO\nYAMETE NII SAN\n";

  } catch (const std::exception &e) {
    std::cerr << "u messed up: " << e.what() << "\n";
    return 1;
  }
  return 0;
}
