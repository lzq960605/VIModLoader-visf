#include "win.h"

namespace vp {
namespace pe {
namespace {

constexpr uint32_t kUtf8 = 65001;
uint32_t GetACP() { return kUtf8; }
int IsValidCodePage(uint32_t page) { return page == kUtf8; }
struct CpInfo { uint32_t longest; uint8_t fallback[2], lead[12]; };
int GetCPInfo(uint32_t page, CpInfo* out) {
    if (page > 1 && page != kUtf8) return answer(false, kErrBadParameter);
    *out = {4, {'?', 0}, {}};
    return 1;
}

bool is_upper(uint32_t c) { return (c >= 'A' && c <= 'Z') || (c >= 0xc0 && c <= 0xde && c != 0xd7); }
bool is_lower(uint32_t c) { return (c >= 'a' && c <= 'z') || (c >= 0xdf && c <= 0xff && c != 0xf7); }
uint16_t class_of(uint32_t c) {
    enum { kUpper = 1, kLower = 2, kDigit = 4, kSpace = 8, kPunct = 0x10, kControl = 0x20, kBlank = 0x40, kHex = 0x80, kAlpha = 0x100, kDefined = 0x200 };
    const uint32_t low = c | 0x20;
    int out = kDefined;
    if (is_upper(c)) out |= kUpper | kAlpha;
    else if (is_lower(c) || c > 0xff) out |= is_lower(c) ? kLower | kAlpha : kAlpha;
    else if (c >= '0' && c <= '9') out |= kDigit;
    else if (c == ' ' || c == 0xa0) out |= kSpace | kBlank;
    else if (c < 0x20 || (c >= 0x7f && c < 0xa0)) out |= kControl | (c >= 9 && c <= 13 ? kSpace : 0) | (c == 9 ? kBlank : 0);
    else out |= kPunct;
    if (out & kDigit || (low >= 'a' && low <= 'f' && c < 0x80)) out |= kHex;
    return static_cast<uint16_t>(out);
}
int length_of(const wchar_t* s, int n) {
    if (n >= 0) return n;
    for (n = 0; s[n]; n++) {}
    return n + 1;
}
int GetStringTypeW(uint32_t what, const wchar_t* s, int n, uint16_t* out) {
    constexpr uint32_t kClasses = 1;
    n = length_of(s, n);
    for (int i = 0; i < n; i++) out[i] = what == kClasses ? class_of(static_cast<uint16_t>(s[i])) : 0;
    return 1;
}
int map_case(uint32_t how, const wchar_t* s, int n, wchar_t* out, int cap) {
    constexpr uint32_t kLowerCase = 0x100, kUpperCase = 0x200, kSortKey = 0x400;
    if (how & kSortKey) return answer(false, kErrNotSupported);
    n = length_of(s, n);
    if (cap == 0) return n;
    if (n > cap) return answer(false, kErrTooSmall);
    for (int i = 0; i < n; i++) {
        const uint32_t c = static_cast<uint16_t>(s[i]);
        const int move = how & kLowerCase && is_upper(c) ? 32 : how & kUpperCase && is_lower(c) && c != 0xdf && c != 0xff ? -32 : 0;
        out[i] = static_cast<wchar_t>(static_cast<int>(c) + move);
    }
    return n;
}
int LCMapStringEx(const wchar_t*, uint32_t how, const wchar_t* s, int n, wchar_t* out, int cap, void*, void*, int64_t) {
    return map_case(how, s, n, out, cap);
}
int LCMapStringW(uint32_t, uint32_t how, const wchar_t* s, int n, wchar_t* out, int cap) { return map_case(how, s, n, out, cap); }

constexpr uint32_t kEnglish = 0x409;
uint32_t GetUserDefaultLCID() { return kEnglish; }
int IsValidLocale(uint32_t id, uint32_t) { return id == kEnglish; }

const Row kRows[] = {
    VP_ROW(GetACP), VP_ROW_AS("GetOEMCP", GetACP), VP_ROW(IsValidCodePage), VP_ROW(GetCPInfo), VP_ROW(GetStringTypeW),
    VP_ROW(LCMapStringEx), VP_ROW(LCMapStringW), VP_ROW(GetUserDefaultLCID), VP_ROW(IsValidLocale),
};
const Table kTable = table_of(kRows);

}

const Table* text_table() { return &kTable; }

}
}
