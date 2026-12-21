struct Vertex{
    int32_t x, y, z;
    uint8_t r,g,b;
    Vertex(){}
    Vertex(int32_t a, int32_t b, int32_t c) : x(a), y(b), z(c){}
};

class Triangle{
    public: 
        Vertex v[3];
        Triangle(int32_t triangle[3][3], uint8_t rgb[3][3]){
            for(int i = 0; i< 3; i++){
                v[i].x = triangle[0][i];
                v[i].y = triangle[1][i];
                v[i].z = triangle[2][i];
                v[i].r = rgb[i][0];
                v[i].g = rgb[i][1];
                v[i].b = rgb[i][2];
            }
        }
};