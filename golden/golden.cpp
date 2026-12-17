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

int main(int argc, char **argv) {
  if (argc != 3) {
    std::cout << "use me properlyy, first arg is scene file, 2nd arg is path "
                 "to output dir\n";
    return 1;
  }
  try { // the main logic loop
    // read scene
    Scene s = read_scene(argv[1]);
    std::cout << s.tris.size() << " triangles read\n";

    // transform
    std::string dir = argv[2];
    std::filesystem::create_directories(dir);

    std::ofstream f1(dir + "/01_clip.csv");
    f1 << "tri,vtx,xc,yc,zc,wc,r,g,b\n";

    for (size_t t = 0; t < s.tris.size(); t++) {
      for (size_t k = 0; k < 3; k++) {
        Clip c = transform(s, s.tris[t].v[k]);
        // p sure there shld be a better way to do this
        f1 << t << ',' << k << ',' << c.x << ',' << c.y << ',' << c.z << ','
           << c.w << ',' << c.c[0] << ',' << c.c[1] << ',' << c.c[2] << '\n';
      }
    }
    if (overflow)
      std::cout << "OVERFLOW OH NO\nYAMETE NII SAN\n";

  } catch (const std::exception &e) {
    std::cerr << "u messed up: " << e.what() << "\n";
    return 1;
  }
  return 0;
}
