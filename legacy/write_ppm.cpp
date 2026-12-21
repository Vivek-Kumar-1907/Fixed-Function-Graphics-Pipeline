#include <string>
using namespace std;
void write_ppm(string path, const uint8_t* r, const uint8_t* g, const uint8_t* b, int w, int h) {
    ofstream out(path, ios::binary);
    if (!out) return;
    out << "P6\n" << w << " " << h << "\n255\n";
    int total_pixels = w * h;
    for (int i = 0; i < total_pixels; ++i) {
        out.put(r[i]);
        out.put(g[i]);
        out.put(b[i]);
    }
}