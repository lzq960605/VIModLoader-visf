#include "win_cursor.h"

namespace vp {
namespace pe {
namespace {

struct Part { const float (*at)[2]; int n; float r; };
struct Design {
    const Part* parts;
    int count;
    float hot_x, hot_y;
    float border;
    float ring;
    const float (*lines)[4];
    int line_count;
    bool stripes = false;
};

#define VP_PART(points, r) {points, static_cast<int>(sizeof points / sizeof points[0]), r}
#define VP_ONE(parts, hx, hy, border) {parts, static_cast<int>(sizeof parts / sizeof parts[0]), hx, hy, border, 0, nullptr, 0}

constexpr float kClassic[][2] = {{0, 0}, {0, 27}, {6.5f, 21.3f}, {10.6f, 30.4f}, {15.4f, 28.4f}, {11.4f, 19.8f}, {19.8f, 19.8f}};
constexpr Part kClassicParts[] = {VP_PART(kClassic, 1.3f)};
constexpr float kThick[][2] = {{0, 0}, {3, 26}, {10, 18}, {22.5f, 15}};
constexpr Part kThickParts[] = {VP_PART(kThick, 2.3f)};
constexpr float kPointed[][2] = {{0, 0}, {26.5f, 21.9f}, {10.3f, 22.1f}, {0, 34.5f}};
constexpr Part kPointedParts[] = {VP_PART(kPointed, 0.5f)};
constexpr float kSlant = 0.91f;
constexpr float kBands[4] = {13.8f, 15.9f, 24.6f, 26.9f};
constexpr float kLilac[3] = {204, 153, 250}, kSky[3] = {130, 206, 245}, kWhite[3] = {255, 255, 255};

constexpr float kCentre[][2] = {{0, 0}};
constexpr Part kRingParts[] = {VP_PART(kCentre, 2.7f), VP_PART(kCentre, 3.0f)};

constexpr float kStem[][2] = {{0, -11}, {0, 11}}, kTop[][2] = {{-4.5f, -11.5f}, {4.5f, -11.5f}}, kFoot[][2] = {{-4.5f, 11.5f}, {4.5f, 11.5f}};
constexpr Part kBeamParts[] = {VP_PART(kStem, 2.1f), VP_PART(kTop, 2.1f), VP_PART(kFoot, 2.1f)};

constexpr float kIndex[][2] = {{0, 0}, {0, 15}}, kMiddle[][2] = {{5.2f, 10}, {5.2f, 17}}, kThird[][2] = {{10.2f, 11.5f}, {10.2f, 18}};
constexpr float kLittle[][2] = {{14.8f, 13.5f}, {14.8f, 19}}, kThumb[][2] = {{-6, 15}, {0, 21.5f}};
constexpr float kPalm[][2] = {{0, 14}, {14.8f, 15}, {14.3f, 22}, {11.5f, 26}, {3, 26}, {-1, 21}};
constexpr Part kHandParts[] = {VP_PART(kIndex, 2.8f), VP_PART(kMiddle, 2.6f), VP_PART(kThird, 2.6f), VP_PART(kLittle, 2.4f), VP_PART(kThumb, 2.7f), VP_PART(kPalm, 2.5f)};
constexpr float kGaps[][4] = {{2.7f, 11, 2.7f, 17}, {7.7f, 12, 7.7f, 18}, {12.6f, 14, 12.6f, 19}};

constexpr float kBoth[][2] = {{-12.5f, 0}, {-6.5f, -6}, {-6.5f, -1.8f}, {6.5f, -1.8f}, {6.5f, -6}, {12.5f, 0}, {6.5f, 6}, {6.5f, 1.8f}, {-6.5f, 1.8f}, {-6.5f, 6}};
constexpr float kCross[][2] = {{-14.5f, 0}, {-9.5f, -4.5f}, {-9.5f, -1.4f}, {9.5f, -1.4f}, {9.5f, -4.5f}, {14.5f, 0}, {9.5f, 4.5f}, {9.5f, 1.4f}, {-9.5f, 1.4f}, {-9.5f, 4.5f}};
constexpr int kBothPoints = sizeof kBoth / sizeof kBoth[0];
constexpr float kHalf = 0.70710678f;
float g_turned[2][kBothPoints][2];

float root(float v) {
    if (v <= 0) return 0;
    float r = v > 1 ? v : 1;
    for (int i = 0; i < 16; i++) r = (r + v / r) / 2;
    return r;
}
float squared_to_segment(float x, float y, float ax, float ay, float bx, float by) {
    const float dx = bx - ax, dy = by - ay, long2 = dx * dx + dy * dy;
    float t = long2 > 0 ? ((x - ax) * dx + (y - ay) * dy) / long2 : 0;
    t = t < 0 ? 0 : t > 1 ? 1 : t;
    const float ex = x - ax - t * dx, ey = y - ay - t * dy;
    return ex * ex + ey * ey;
}
float to_part(const Part& p, float x, float y) {
    float best = 1e9f;
    bool inside = false;
    for (int a = 0, b = p.n - 1; a < p.n; b = a++) {
        const float ax = p.at[a][0], ay = p.at[a][1], bx = p.at[b][0], by = p.at[b][1];
        const float d = squared_to_segment(x, y, ax, ay, bx, by);
        best = d < best ? d : best;
        if (p.n > 2 && (ay > y) != (by > y) && x < ax + (bx - ax) * (y - ay) / (by - ay)) inside = !inside;
    }
    return (inside ? -root(best) : root(best)) - p.r;
}
float to_shape(const Design& s, float x, float y) {
    float best = 1e9f;
    for (int i = 0; i < s.count; i++) {
        float d;
        if (s.ring > 0 && i == 0) {
            const float cx = x - s.parts[0].at[0][0], cy = y - s.parts[0].at[0][1], off = root(cx * cx + cy * cy) - s.ring;
            d = (off < 0 ? -off : off) - s.parts[0].r;
        } else {
            d = to_part(s.parts[i], x, y);
        }
        best = d < best ? d : best;
    }
    return best;
}

void sample(const Design& s, float x, float y, float rgba[4]) {
    constexpr float kDark[3] = {24, 22, 30}, kShadow = 0.42f, kDrop = 2.0f, kShift = 1.0f, kBlur = 2.5f;
    const float d = to_shape(s, x, y);
    if (d <= 0) {
        bool dark = d > -s.border;
        for (int i = 0; !dark && i < s.line_count; i++)
            dark = squared_to_segment(x, y, s.lines[i][0], s.lines[i][1], s.lines[i][2], s.lines[i][3]) < 0.4f;
        const float* fill = kWhite;
        if (s.stripes) {
            const float u = y + kSlant * x;
            fill = u < kBands[0] || u >= kBands[3] ? kLilac : u >= kBands[1] && u < kBands[2] ? kSky : kWhite;
        }
        for (int c = 0; c < 3; c++) rgba[c] += dark ? kDark[c] : fill[c];
        rgba[3] += 255;
        return;
    }
    float soft = (kBlur - to_shape(s, x - kShift, y - kDrop)) / (2 * kBlur);
    soft = soft < 0 ? 0 : soft > 1 ? 1 : soft;
    rgba[3] += 255 * kShadow * soft;
}

CursorImage paint(const Design& s, uint32_t* px) {
    constexpr float kBefore = 2, kAfter = 5;
    constexpr int kEach = 4;
    float left = 1e9f, top = 1e9f, right = -1e9f, bottom = -1e9f;
    for (int i = 0; i < s.count; i++) {
        const Part& p = s.parts[i];
        const float more = p.r + (s.ring > 0 && i == 0 ? s.ring : 0);
        for (int k = 0; k < p.n; k++) {
            left = p.at[k][0] - more < left ? p.at[k][0] - more : left, right = p.at[k][0] + more > right ? p.at[k][0] + more : right;
            top = p.at[k][1] - more < top ? p.at[k][1] - more : top, bottom = p.at[k][1] + more > bottom ? p.at[k][1] + more : bottom;
        }
    }
    const float x0 = left - kBefore, y0 = top - kBefore;
    int w = static_cast<int>(right + kAfter - x0) + 1, h = static_cast<int>(bottom + kAfter - y0) + 1;
    w = w > kCursorSide ? kCursorSide : w, h = h > kCursorSide ? kCursorSide : h;
    for (int y = 0; y < h; y++) {
        for (int x = 0; x < w; x++) {
            float sum[4] = {0, 0, 0, 0};
            for (int j = 0; j < kEach; j++)
                for (int i = 0; i < kEach; i++)
                    sample(s, x0 + static_cast<float>(x) + (static_cast<float>(i) + 0.5f) / kEach, y0 + static_cast<float>(y) + (static_cast<float>(j) + 0.5f) / kEach, sum);
            uint32_t out[4];
            for (int c = 0; c < 4; c++) out[c] = static_cast<uint32_t>(sum[c] / (kEach * kEach) + 0.5f);
            px[y * w + x] = out[3] << 24 | out[0] << 16 | out[1] << 8 | out[2];
        }
    }
    return {w, h, s.hot_x - x0, s.hot_y - y0, px};
}

CursorImage draw(int shape, int design, uint32_t* px) {
    if (shape == kIBeam) return paint(VP_ONE(kBeamParts, 0, 0, 1.3f), px);
    if (shape == kHand) {
        const Design hand{kHandParts, 6, 0, -2.3f, 1.4f, 0, kGaps, 3};
        return paint(hand, px);
    }
    if (shape >= kSizeNWSE && shape <= kSizeAll) {
        const float turns[][2][2] = {{{kHalf, kHalf}}, {{kHalf, -kHalf}}, {{1, 0}}, {{0, 1}}, {{1, 0}, {0, 1}}};
        const int n = shape == kSizeAll ? 2 : 1;
        Part parts[2];
        for (int k = 0; k < n; k++) {
            const float c = turns[shape - kSizeNWSE][k][0], s = turns[shape - kSizeNWSE][k][1];
            const float (*const base)[2] = n == 2 ? kCross : kBoth;
            for (int i = 0; i < kBothPoints; i++)
                g_turned[k][i][0] = base[i][0] * c - base[i][1] * s, g_turned[k][i][1] = base[i][0] * s + base[i][1] * c;
            parts[k] = {g_turned[k], kBothPoints, 1.3f};
        }
        const Design both{parts, n, 0, 0, 1.3f, 0, nullptr, 0};
        return paint(both, px);
    }
    if (design == kDesignStripes) {
        const Design pointed{kPointedParts, 1, -0.2f, -0.45f, 2.3f, 0, nullptr, 0, true};
        return paint(pointed, px);
    }
    if (design == kDesignThick) return paint(VP_ONE(kThickParts, -1.2f, -1.9f, 2.2f), px);
    if (design == kDesignRing) {
        const Design ring{kRingParts, 2, 0, 0, 1.4f, 11, nullptr, 0};
        return paint(ring, px);
    }
    return paint(VP_ONE(kClassicParts, -0.5f, -1.2f, 1.6f), px);
}

}

CursorImage cursor_image(int shape, int design) {
    static uint32_t px[kCursorShapes][kCursorSide * kCursorSide];
    static CursorImage made[kCursorShapes];
    static int with[kCursorShapes];
    if (shape < 0 || shape >= kCursorShapes) shape = kArrow;
    if (!made[shape].px || with[shape] != design) made[shape] = draw(shape, design, px[shape]), with[shape] = design;
    return made[shape];
}

int cursor_shape_of(uint64_t id) {
    switch (id) {
    case 32513: return kIBeam;
    case 32642: return kSizeNWSE;
    case 32643: return kSizeNESW;
    case 32644: return kSizeWE;
    case 32645: return kSizeNS;
    case 32646: return kSizeAll;
    case 32649: return kHand;
    default: return kArrow;
    }
}

}
}
