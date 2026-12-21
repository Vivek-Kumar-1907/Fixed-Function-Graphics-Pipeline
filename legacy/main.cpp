#include <iostream>
#include <fstream>
#include <string>
#include <cstdint>
#include "triangle.cpp"
#include "write_ppm.cpp"
using namespace std;

const int width = 1280;
const int height = 720;

uint8_t r[width*height];
uint8_t g[width*height];
uint8_t b[width*height];
int32_t z_buffer[width*height];

int32_t toint32(float a){
    return (int32_t)(a * 65536.0f);
}

void fill_matrix(int rows, int cols, int32_t matrix[][4], ifstream &Stream){
    string line;
    for(int i = 0; i<rows; i++){
        int str_idx = 0;
        string x;
        getline(Stream, line);
        for(int j = 0; j<cols; j++){
            while(line[str_idx] != ' ')
                x += line[str_idx++];
            str_idx++;
            int32_t p = toint32(stof(x));
            matrix[i][j] = p;
            x = "";
        }
    }
}

void fill_matrix(int rows, int cols1, int cols2, int32_t matrix[][4], uint8_t rgb[][3], ifstream &Stream){
    string line;
    for(int i = 0; i<rows; i++){
        int str_idx = 0;
        string x;
        getline(Stream, line);
        for(int j = 0; j<cols1; j++){
            while(line[str_idx] != ' ')
                x += line[str_idx++];
            str_idx++;
            int32_t p = toint32(stof(x));
            matrix[i][j] = p;
            x = "";
        }
        for(int j = cols1; j<cols1+cols2; j++){
            while(line[str_idx] != ' ')
                x += line[str_idx++];
            str_idx++;
            uint8_t p = stoi(x);
            rgb[i][j-cols1] = p;
            x = "";
        }
    }
}

int32_t int32mul(int32_t a, int32_t b){
    return (int32_t)(((int64_t)a * (int64_t)b) >> 16);
}

int32_t int32div(int32_t a, int32_t b){
    return (int32_t)(((int64_t)a << 16) / b);
}

void matmul(int32_t a[][4], int32_t b[][4], int32_t c[][4], int p, int q, int r){
    for(int i = 0; i<p; i++){
        for(int j = 0; j<r; j++)
            c[i][j] = 0;
    }
    for(int i = 0; i<p; i++){
        for(int j = 0; j<q; j++){
            for(int k = 0; k<r; k++)
                c[i][k] += int32mul(a[i][j], b[j][k]);
        }
    }
}

void T(int32_t a[][4], int32_t b[][4], int p, int q){
    for(int i = 0; i<p; i++){
        for(int j = 0; j<q; j++)
            b[j][i] = a[i][j];
    }
}

void perspective_divide(int32_t input[4][4], int32_t output[3][3]){
    for(int i = 0; i<3; i++){
        for(int j = 0; j<3; j++)
            output[i][j] = int32div(input[i][j], input[3][j]); 
    }
}

void viewport_transform(int32_t input[3][3], int32_t output[3][3], int w, int h){
    for(int i = 0; i<3; i++){
        int32_t viewport_width = toint32((float)(w/2));
        int32_t viewport_height = toint32((float)(h/2));
        output[0][i] = int32mul((int32_t)(1<<16)+input[0][i],viewport_width);
        output[1][i] = int32mul((int32_t)(1<<16)-input[1][i],viewport_height);
        output[2][i] = input[2][i];
    }
}

Triangle gen_triangle_vertices(ifstream &Stream, int32_t mvp[4][4]){
    int32_t triangle[3][4];
    uint8_t rgb[3][3];
    fill_matrix(3, 4, 3, triangle, rgb, Stream);
    int32_t triangleT[4][4];
    T(triangle, triangleT, 3, 4);
    int32_t mvpt[4][4];
    matmul(mvp, triangleT, mvpt, 4, 4, 3);
    int32_t persp[3][3];
    perspective_divide(mvpt, persp);
    int32_t viewport_transformed[3][3];
    viewport_transform(persp, viewport_transformed, width, height);
    return Triangle(viewport_transformed, rgb);
}

int64_t edge(Vertex A, Vertex B, Vertex P){
    int64_t xy = (int64_t)(B.x - A.x) * (int64_t)(P.y-A.y);
    int64_t yx = (int64_t)(B.y - A.y) * (int64_t)(P.x-A.x);
    return xy-yx;
}

void rasterize(Triangle t){
    Vertex A = t.v[0];
    Vertex B = t.v[1];
    Vertex C = t.v[2];
    int32_t minx = width << 16, maxx = 0;
    int32_t miny = height << 16, maxy = 0;
    for(int i = 0; i<3; i++){
        if(t.v[i].x < minx)
            minx = t.v[i].x;
        else if(t.v[i].x > maxx)
            maxx = t.v[i].x;

        if(t.v[i].y < miny)
            miny = t.v[i].y;
        else if(t.v[i].y > maxy)
            maxy = t.v[i].y;
        cout << (float)t.v[i].x / 65536.0f << " " << (float)t.v[i].y / 65536.0f << endl;
    }
    if(minx < 0)
        minx = 0;
    if(maxx >= (width << 16))
        maxx = (width-1) << 16;
    if(miny < 0)
        miny = 0;
    if(maxy >= (height << 16))
        maxy = (height-1) << 16;
    int64_t area = edge(A, B, C);
    for(int32_t j = miny; j<= maxy; j+=(1<<16)){
        for(int32_t i = minx; i<=maxx; i+=(1<<16)){
            Vertex P(i, j, 0);
            int64_t e0 = edge(A, B, P);
            int64_t e1 = edge(B, C, P);
            int64_t e2 = edge(C, A, P); 
            int32_t w0 = (((__int128_t)e1 << 16) / area);
            int32_t w1 = (((__int128_t)e2 << 16) / area);
            int32_t w2 = (((__int128_t)e0 << 16) / area);
            P.z = int32mul(w0, A.z) + int32mul(w1, B.z) + int32mul(w2, C.z);
            bool inside = ((e0 >> 63) == (e1 >> 63)) && ((e1 >> 63) == (e2 >> 63)) && ((e2 >> 63) == (e0 >> 63));
            if(inside){
                if(P.z < z_buffer[(i>>16) + (j>>16)*width]){
                    z_buffer[(i>>16) + (j>>16)*width] = P.z;
                    r[(i>>16) + (j>>16)*width] = (int32mul((int32_t)t.v[0].r << 16, w0) >> 16) + (int32mul((int32_t)t.v[1].r << 16, w1) >> 16) + (int32mul((int32_t)t.v[2].r << 16, w2) >> 16); 
                    g[(i>>16) + (j>>16)*width] = (int32mul((int32_t)t.v[0].g << 16, w0) >> 16) + (int32mul((int32_t)t.v[1].g << 16, w1) >> 16) + (int32mul((int32_t)t.v[2].g << 16, w2) >> 16); 
                    b[(i>>16) + (j>>16)*width] = (int32mul((int32_t)t.v[0].b << 16, w0) >> 16) + (int32mul((int32_t)t.v[1].b << 16, w1) >> 16) + (int32mul((int32_t)t.v[2].b << 16, w2) >> 16); 
                }
            }
        }
    }
}

void draw_triangle(ifstream &Stream, int32_t mvp[4][4]){
    Triangle t = gen_triangle_vertices(Stream, mvp);
    rasterize(t);
}

int main(){
    string line;
    ifstream Stream("input.txt");
    int32_t proj[4][4];
    int32_t view[4][4];
    int32_t model[4][4];
    int32_t pv[4][4];
    int32_t pvm[4][4];

    for(int i = 0; i<width*height; i++){
        r[i] = 10;
        g[i] = 10;
        b[i] = 10;
        z_buffer[i] = ~(1 << 31);
    }
    while(getline(Stream, line)){
        switch(line[0]){
            case 'P': fill_matrix(4, 4, proj, Stream);
            break;
            case 'V': fill_matrix(4, 4, view, Stream);
            break;
            case 'O': fill_matrix(4, 4, model, Stream);
            break;
            case 'T': draw_triangle(Stream, pvm);
        }
        matmul(proj, view, pv, 4, 4, 4);
        matmul(pv, model, pvm, 4, 4, 4);
    }

    write_ppm("test.ppm", r, g, b, width, height);
    Stream.close();
}