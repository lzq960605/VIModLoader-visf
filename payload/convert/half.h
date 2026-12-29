#pragma once
#include <math.h>
#include <stdint.h>

namespace convert {

inline double half_to_double(uint16_t h) {
    const int e = h >> 10 & 31, m = h & 0x3FF;
    const double v = e == 31 ? (m ? NAN : INFINITY) : e ? ldexp(1024 + m, e - 25) : ldexp(m, -24);
    return h >> 15 ? -v : v;
}
inline uint16_t double_to_half(double v) {
    if (!(v > 0)) return 0;
    int e;
    frexp(v, &e);
    if (e < -13) e = -13;
    const int m = static_cast<int>(nearbyint(ldexp(v, 11 - e)));
    const int bits = ((e + 13) << 10) + m;
    return static_cast<uint16_t>(bits > 0x7C00 ? 0x7C00 : bits);
}

}
