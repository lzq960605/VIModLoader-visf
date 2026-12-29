#include "win.h"

namespace vp {
namespace pe {
namespace {

constexpr int kVars = 32, kNameMax = 64, kValueMax = 512;
struct Var { wchar_t name[kNameMax], value[kValueMax]; };
Var g_vars[kVars];

wchar_t low(wchar_t c) { return c >= 'A' && c <= 'Z' ? static_cast<wchar_t>(c + 32) : c; }
bool same(const wchar_t* a, const wchar_t* b) {
    while (*a && low(*a) == low(*b)) a++, b++;
    return low(*a) == low(*b);
}
uint32_t length(const wchar_t* s) { uint32_t n = 0; while (s[n]) n++; return n; }
Var* var_of(const wchar_t* name) {
    if (!name || !*name) return nullptr;
    for (Var& v : g_vars) if (same(v.name, name)) return &v;
    return nullptr;
}

int SetEnvironmentVariableW(const wchar_t* name, const wchar_t* value) {
    if (!name || !*name || length(name) >= kNameMax) return answer(false, kErrBadParameter);
    Var* v = var_of(name);
    if (!value) return answer(v != nullptr, kErrEnvNotFound) && (*v = {}, true);
    if (length(value) >= kValueMax) return answer(false, kErrNoMemory);
    for (Var& one : g_vars) if (!v && !one.name[0]) v = &one;
    if (!v) return answer(false, kErrNoMemory);
    memcpy(v->name, name, (length(name) + 1) * sizeof *name), memcpy(v->value, value, (length(value) + 1) * sizeof *value);
    return 1;
}
uint32_t GetEnvironmentVariableW(const wchar_t* name, wchar_t* out, uint32_t cap) {
    const Var* const v = var_of(name);
    if (!v) return set_error(kErrEnvNotFound), 0;
    const uint32_t n = length(v->value);
    set_error(kErrNone);
    if (n >= cap || !out) return n + 1;
    return memcpy(out, v->value, (n + 1) * sizeof *out), n;
}
int SetEnvironmentVariableA(const char* name, const char* value) {
    wchar_t wide[kNameMax], what[kValueMax];
    if (!name || MultiByteToWideChar(CP_UTF8, 0, name, -1, wide, kNameMax) <= 0) return answer(false, kErrBadParameter);
    if (value && MultiByteToWideChar(CP_UTF8, 0, value, -1, what, kValueMax) <= 0) return answer(false, kErrNoMemory);
    return SetEnvironmentVariableW(wide, value ? what : nullptr);
}
uint32_t GetEnvironmentVariableA(const char* name, char* out, uint32_t cap) {
    wchar_t wide[kNameMax];
    const Var* const v = name && MultiByteToWideChar(CP_UTF8, 0, name, -1, wide, kNameMax) > 0 ? var_of(wide) : nullptr;
    if (!v) return set_error(kErrEnvNotFound), 0;
    const uint32_t whole = static_cast<uint32_t>(WideCharToMultiByte(CP_UTF8, 0, v->value, -1, nullptr, 0, nullptr, nullptr));
    set_error(kErrNone);
    if (whole > cap || !out) return whole;
    return WideCharToMultiByte(CP_UTF8, 0, v->value, -1, out, static_cast<int>(cap), nullptr, nullptr), whole - 1;
}

uint32_t put(const char* text, uint32_t whole, wchar_t* out) {
    for (uint32_t i = 0; i < whole; i++) out[i] = static_cast<wchar_t>(text[i]);
    return whole;
}
uint32_t GetLogicalDriveStringsW(uint32_t cap, wchar_t* out) {
    constexpr char kAll[] = "C:\\\0";
    return cap >= sizeof kAll && out ? put(kAll, sizeof kAll, out) - 1 : static_cast<uint32_t>(sizeof kAll);
}
uint32_t QueryDosDeviceW(const wchar_t* name, wchar_t* out, uint32_t cap) {
    constexpr char kDevice[] = "\\Device\\HarddiskVolume1\0";
    if (!name || !same(name, L"C:")) return set_error(kErrFileNotFound), 0;
    return cap >= sizeof kDevice && out ? put(kDevice, sizeof kDevice, out) : (set_error(kErrTooSmall), 0);
}

const Row kRows[] = {
    VP_ROW(SetEnvironmentVariableW), VP_ROW(SetEnvironmentVariableA), VP_ROW(GetEnvironmentVariableW), VP_ROW(GetEnvironmentVariableA),
    VP_ROW(GetLogicalDriveStringsW), VP_ROW(QueryDosDeviceW),
};
const Table kTable = table_of(kRows);

}

const Table* env_table() { return &kTable; }

}
}
