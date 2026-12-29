#pragma once
#include <float.h>
#include <math.h>
#include <string.h>

namespace convert {

constexpr int kEight = 8;
constexpr double kFlat = 1e-12;
struct Row { double v[kEight]; };

struct Least {
    double r[kEight][kEight] = {}, b[kEight][3] = {};
    int rows = 0;
    void add(const double factors[kEight], const double result[3]) {
        double a[kEight], y[3];
        memcpy(a, factors, sizeof a), memcpy(y, result, sizeof y), rows++;
        for (int k = 0; k < kEight; k++) {
            if (a[k] == 0) continue;
            const double h = sqrt(r[k][k] * r[k][k] + a[k] * a[k]), c = r[k][k] / h, s = a[k] / h;
            for (int j = k; j < kEight; j++) { const double u = r[k][j], v = a[j]; r[k][j] = c * u + s * v, a[j] = c * v - s * u; }
            for (int j = 0; j < 3; j++) { const double u = b[k][j], v = y[j]; b[k][j] = c * u + s * v, y[j] = c * v - s * u; }
        }
    }
    bool solve(double out[kEight][3]) const {
        double u[kEight][kEight], v[kEight][kEight] = {};
        for (int i = 0; i < kEight; i++) for (int j = 0; j < kEight; j++) u[j][i] = r[i][j];
        for (int i = 0; i < kEight; i++) v[i][i] = 1;
        for (int sweep = 0, moved = 1; sweep < 40 && moved; sweep++) {
            moved = 0;
            for (int p = 0; p < kEight; p++)
                for (int q = p + 1; q < kEight; q++) {
                    double pp = 0, qq = 0, pq = 0;
                    for (int i = 0; i < kEight; i++) pp += u[p][i] * u[p][i], qq += u[q][i] * u[q][i], pq += u[p][i] * u[q][i];
                    if (fabs(pq) <= DBL_EPSILON * sqrt(pp * qq) || pq == 0) continue;
                    moved = 1;
                    const double t = (qq - pp) / (2 * pq), w = (t < 0 ? -1 : 1) / (fabs(t) + sqrt(1 + t * t)), c = 1 / sqrt(1 + w * w), s = c * w;
                    for (int i = 0; i < kEight; i++) {
                        const double a = u[p][i], b2 = u[q][i], d = v[p][i], e = v[q][i];
                        u[p][i] = c * a - s * b2, u[q][i] = s * a + c * b2, v[p][i] = c * d - s * e, v[q][i] = s * d + c * e;
                    }
                }
        }
        double size[kEight], most = 0;
        for (int k = 0; k < kEight; k++) {
            double sum = 0;
            for (int i = 0; i < kEight; i++) sum += u[k][i] * u[k][i];
            size[k] = sqrt(sum), most = fmax(most, size[k]);
        }
        memset(out, 0, sizeof(double[kEight][3]));
        bool enough = true;
        for (int k = 0; k < kEight; k++) {
            if (!(size[k] > kFlat * most)) { enough = false; continue; }
            for (int j = 0; j < 3; j++) {
                double dot = 0;
                for (int i = 0; i < kEight; i++) dot += u[k][i] * b[i][j];
                for (int i = 0; i < kEight; i++) out[i][j] += v[k][i] * dot / (size[k] * size[k]);
            }
        }
        return enough;
    }
};

inline void solve3(const double m[3][3], const double y[3], double x[3]) {
    const double a = m[1][1] * m[2][2] - m[1][2] * m[1][2], b = m[0][2] * m[1][2] - m[0][1] * m[2][2], c = m[0][1] * m[1][2] - m[0][2] * m[1][1];
    const double d = m[0][0] * m[2][2] - m[0][2] * m[0][2], e = m[0][1] * m[0][2] - m[0][0] * m[1][2], f = m[0][0] * m[1][1] - m[0][1] * m[0][1];
    const double whole = 1 / (m[0][0] * a + m[0][1] * b + m[0][2] * c);
    x[0] = (a * y[0] + b * y[1] + c * y[2]) * whole, x[1] = (b * y[0] + d * y[1] + e * y[2]) * whole, x[2] = (c * y[0] + e * y[1] + f * y[2]) * whole;
}

}
