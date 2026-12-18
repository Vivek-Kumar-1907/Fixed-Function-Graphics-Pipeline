#include <cstdint>
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <fstream> // file stuff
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

static bool sfits(int64_t v, int bits) {
  // whether a signed number fits within a number of bits
  const int64_t lim = (int64_t)1 << (bits - 1);
  return v >= -lim && v < lim;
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
}; // S16.16; colours U8.8

static bool overflow = false;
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
  }
  {
    std::istringstream in(lines.at(i++));
    in >> cmd;
    if (cmd != "MVP")
      throw std::runtime_error("expected MVP");
  }
  for (int r = 0; r < 4; r++) {
    std::istringstream in(lines.at(i++));
    for (int c = 0; c < 4; c++)
      if (!(in >> s.m[r][c])) // each entry in 4x4 matrix shld be there
        throw std::runtime_error("bad MVP row");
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
static int64_t mvp_row(const int64_t row[4], const Vtx &p) {
  i128 acc = (i128)row[0] * p.x + (i128)row[1] * p.y + (i128)row[2] * p.z +
             (i128)row[3] * 65536; // here 65536 = 1.0 = w_init
  int64_t r = R(acc, 16);
  // clamp it. now onwards, everything fits in the sizes defined in the doc
  if (r > INT32_MAX) {
    r = INT32_MAX;
    overflow = true;
  }
  if (r < INT32_MIN) {
    r = INT32_MIN;
    overflow = true;
  }
  return r;
}
static Clip transform(const Scene &s, const Vtx &v) {
  Clip c{};
  // basically js M.v, where v is just x,y,z,1
  c.x = mvp_row(s.m[0], v);
  c.y = mvp_row(s.m[1], v);
  c.z = mvp_row(s.m[2], v);
  c.w = mvp_row(s.m[3], v);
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
    f1 << "tri,vtx,xc,yc,zc,wc,r,g,b\n";

    std::ofstream f2(dir + "/02_screen.csv");
    f2 << "tri,vtx,inv_w,x_ndc,y_ndc,z_ndc,xs,ys\n";

    for (size_t t = 0; t < s.tris.size(); t++) {
      // at per-triangle level now
      TriSetup T{};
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
           << T.clip[k].c[1] << ',' << T.clip[k].c[2] << '\n';
        T.cc[k] = clipcode(T.clip[k], guard_l);
        guard |= guard_l;
        std::cout << "(" << T.cc[k] << "," << guard_l << ") ";
      }

      // now checking clipcodes
      if (T.cc[0] & T.cc[1] & T.cc[2]) {
        T.status = REJECTED;
        std::cout << "-> " << T.status << "\n";
        cnt.dropped++;
        continue;
      }
      if (((T.cc[0] | T.cc[1] | T.cc[2]) & 3) | guard) {
        T.status = DROPPED;
        std::cout << "-> " << T.status << "\n";
        cnt.dropped++;
        continue;
      }
      std::cout << "-> " << T.status << "\n";

      for (size_t k = 0; k < 3; k++) {
        T.scr[k] = divide_viewport(T.clip[k]);
        f2 << t << ',' << k << ',' << T.scr[k].inv_w << ',' << T.scr[k].xn
           << ',' << T.scr[k].yn << ',' << T.scr[k].zn << ',' << T.scr[k].xs
           << ',' << T.scr[k].ys << '\n';
      }
    }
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
