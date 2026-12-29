#include <math.h>
#include <stdlib.h>

#include "win.h"

namespace vp {
namespace pe {
namespace {

using Fn = MsFn<void>;
using FnInt = MsFn<int>;
void run_all(Fn* first, Fn* last) {
    for (; first < last; first++)
        if (*first) (*first)();
}
int run_all_checked(FnInt* first, FnInt* last) {
    for (; first < last; first++)
        if (const int e = *first ? (*first)() : 0) return e;
    return 0;
}
int zero() { return 0; }
int zero1(void*) { return 0; }
int zero2(void*, void*) { return 0; }

float ceil_f(float v) { __asm__("roundss $2, %0, %0" : "+x"(v)); return v; }
float floor_f(float v) { __asm__("roundss $1, %0, %0" : "+x"(v)); return v; }
float trunc_f(float v) { __asm__("roundss $3, %0, %0" : "+x"(v)); return v; }
float round_f(float v) {
    const float t = trunc_f(v), d = v - t;
    return d >= 0.5f ? t + 1.f : d <= -0.5f ? t - 1.f : t;
}
double ceil_d(double v) { __asm__("roundsd $2, %0, %0" : "+x"(v)); return v; }
double floor_d(double v) { __asm__("roundsd $1, %0, %0" : "+x"(v)); return v; }
double trunc_d(double v) { __asm__("roundsd $3, %0, %0" : "+x"(v)); return v; }
double round_d(double v) {
    const double t = trunc_d(v), d = v - t;
    return d >= 0.5 ? t + 1. : d <= -0.5 ? t - 1. : t;
}
double sin_d(double v) { return ::sin(v); }
double cos_d(double v) { return ::cos(v); }
double tan_d(double v) { return ::tan(v); }
double exp_d(double v) { return ::exp(v); }
double log_d(double v) { return ::log(v); }
double atan2_d(double a, double b) { return ::atan2(a, b); }
double fmod_d(double a, double b) { return ::fmod(a, b); }
double pow_d(double a, double b) { return ::pow(a, b); }
float hypot_f(float a, float b) { return ::hypotf(a, b); }
double hypot_d(double a, double b) { return ::hypot(a, b); }
float exp2_f(float v) { return static_cast<float>(::exp(static_cast<double>(v) * 0.6931471805599453)); }
float log2_f(float v) { return static_cast<float>(::log(static_cast<double>(v)) * 1.4426950408889634); }
void type_info_destroy_list(void*) {}

const Row kRows[] = {
    VP_ROW(memcpy), VP_ROW(memmove), VP_ROW(memset), VP_ROW(memcmp),
    VP_ROW_AS("strlen", strlen), VP_ROW_AS("strcmp", strcmp), VP_ROW_AS("strncmp", strncmp),
    VP_ROW_AS("_initterm", run_all), VP_ROW_AS("_initterm_e", run_all_checked),
    VP_ROW_AS("_initialize_narrow_environment", zero), VP_ROW_AS("_configure_narrow_argv", zero1),
    VP_ROW_AS("_initialize_onexit_table", zero1), VP_ROW_AS("_register_onexit_function", zero2),
    VP_ROW_AS("_execute_onexit_table", zero1), VP_ROW_AS("_crt_atexit", zero1), VP_ROW_AS("_cexit", zero),
    VP_ROW_AS("_seh_filter_dll", zero2), VP_ROW_AS("__std_type_info_destroy_list", type_info_destroy_list),
    VP_ROW_AS("sinf", sinf), VP_ROW_AS("cosf", cosf), VP_ROW_AS("tanf", tanf), VP_ROW_AS("asinf", asinf),
    VP_ROW_AS("acosf", acosf), VP_ROW_AS("atanf", atanf), VP_ROW_AS("atan2f", atan2f), VP_ROW_AS("fmodf", fmodf),
    VP_ROW_AS("_hypotf", hypot_f), VP_ROW_AS("hypotf", hypot_f), VP_ROW_AS("_hypot", hypot_d), VP_ROW_AS("hypot", hypot_d),
    VP_ROW_AS("expf", expf), VP_ROW_AS("logf", ::logf), VP_ROW_AS("powf", powf), VP_ROW_AS("exp2f", exp2_f), VP_ROW_AS("log2f", log2_f), VP_ROW_AS("sin", sin_d), VP_ROW_AS("cos", cos_d),
    VP_ROW_AS("tan", tan_d), VP_ROW_AS("atan2", atan2_d), VP_ROW_AS("fmod", fmod_d), VP_ROW_AS("exp", exp_d), VP_ROW_AS("log", log_d),
    VP_ROW_AS("pow", pow_d), VP_ROW_AS("ceilf", ceil_f), VP_ROW_AS("floorf", floor_f), VP_ROW_AS("truncf", trunc_f),
    VP_ROW_AS("roundf", round_f), VP_ROW_AS("ceil", ceil_d), VP_ROW_AS("floor", floor_d), VP_ROW_AS("trunc", trunc_d),
    VP_ROW_AS("round", round_d),
};
const Table kTable = table_of(kRows);

}

const Table* crt_table() { return &kTable; }

}
}
