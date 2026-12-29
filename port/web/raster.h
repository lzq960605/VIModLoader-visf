#pragma once
#include "base.h"

namespace web {

struct Pt { float x, y; };
struct Matrix {
    float a = 1, b = 0, c = 0, d = 1, e = 0, f = 0;
    Pt at(float x, float y) const { return {a * x + c * y + e, b * x + d * y + f}; }
    Matrix then(const Matrix& in) const;
    bool upright() const { return b == 0 && c == 0; }
    float size() const;
};

class Path {
public:
    void move(Pt p);
    void line(Pt p);
    void quad(Pt c, Pt p);
    void cubic(Pt c1, Pt c2, Pt p);
    void close();
    void ellipse(Pt centre, Pt rx, Pt ry);
    void piece(const Pt* p, int n);
    void bounds(Rect* r) const;
    std::vector<Pt> pts;
    std::vector<uint32_t> ends;
    std::vector<bool> closed;
};

struct Mask {
    int x = 0, y = 0, w = 0, h = 0;
    std::vector<uint8_t> cover;
};
void fill(const Path& p, int x0, int y0, int x1, int y1, Mask* out, bool odd = false);
void stroke(const Path& p, float half_x, float half_y, Path* out);
void svg_path(const std::string& d, const Matrix& m, Path* out);

}
