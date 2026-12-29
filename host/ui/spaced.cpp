#include "spaced.h"

#include <stdint.h>
#include <string.h>

#include "screen.h"

namespace vp {
namespace {

constexpr int kMost = 192, kWord = 3;
constexpr float kNear = 1.5f;
constexpr float kShadow = 0.2f;
constexpr float kMoved = 3.f;

struct Letter { uint32_t code; float x, y, size; int left; bool word; };
Letter g_letters[2][kMost];
int g_count[2], g_now;
bool g_last_word;

int length_of(const char* s) {
    const uint8_t c = static_cast<uint8_t>(*s);
    return !c ? 0 : c < 0x80 ? 1 : c < 0xE0 ? 2 : c < 0xF0 ? 3 : 4;
}
uint32_t code_of(const char* s) {
    uint32_t code = 0;
    memcpy(&code, s, static_cast<size_t>(length_of(s)));
    return code;
}
float gap(float a, float b) { return a < b ? b - a : a - b; }

void find_words(Letter* list, int count) {
    for (int i = 0; i < count; i++) {
        Letter& a = list[i];
        a.left = -1, a.word = false;
        for (int j = 0; j < count; j++) {
            const Letter& b = list[j];
            if (b.x >= a.x || gap(a.y, b.y) > a.size * 0.1f || gap(a.size, b.size) > a.size * 0.1f || a.x - b.x > a.size * kNear || a.x - b.x < a.size * kShadow) continue;
            if (a.left < 0 || b.x > list[a.left].x) a.left = j;
        }
    }
    for (int i = 0; i < count; i++) {
        int chain = 1;
        for (int j = list[i].left; j >= 0; j = list[j].left) chain++;
        if (chain < kWord) continue;
        for (int j = i; j >= 0; j = list[j].left) list[j].word = true;
    }
}

}

bool spaced_one(const char* s) {
    if (!s || !*s) return false;
    const int n = length_of(s);
    for (int i = 1; i < n; i++)
        if (!s[i]) return false;
    return !s[n];
}

bool spaced_drawn(const char* s, float x, float y, float size) {
    const ui::ScreenSize screen = ui::screen_size();
    const Letter it = {code_of(s), x * static_cast<float>(screen.w), y * static_cast<float>(screen.h), size * static_cast<float>(screen.h), -1, false};
    if (g_count[g_now] < kMost) g_letters[g_now][g_count[g_now]++] = it;
    const Letter* same = nullptr;
    float least = it.size * kMoved;
    for (int i = 0; i < g_count[!g_now]; i++) {
        const Letter& old = g_letters[!g_now][i];
        const float far = gap(old.x, it.x) + gap(old.y, it.y);
        if (old.code == it.code && far <= least) least = far, same = &old;
    }
    return g_last_word = !same || same->word;
}

bool spaced_measured(const char* s) {
    const uint32_t code = code_of(s);
    bool word = false, alone = false;
    for (int i = 0; i < g_count[!g_now]; i++)
        if (const Letter& old = g_letters[!g_now][i]; old.code == code) (old.word ? word : alone) = true;
    return alone && word ? g_last_word : !alone;
}

void spaced_frame() {
    find_words(g_letters[g_now], g_count[g_now]);
    g_now = !g_now, g_count[g_now] = 0, g_last_word = false;
}

}
