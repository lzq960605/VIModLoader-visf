#pragma once
#include <stddef.h>
#include <stdint.h>

#include <string>
#include <vector>

namespace web {

constexpr float kPageW = 345, kPageH = 603;

enum class Got : uint8_t { Missing, Waiting, Ready };
struct Host {
    void (*breathe)();
    void (*log)(const char* line);
    uint32_t (*ms)();
    Got (*load)(const char* path, std::string* out);
    void (*wait)();
    void (*post)(const char* json);
    std::string (*storage)(const char* name, const std::string* write);
};
extern Host host;

inline void breathe() { host.breathe(); }
void logf(const char* f, ...) __attribute__((format(printf, 1, 2)));

using Atom = uint32_t;
Atom atom(const char* s, size_t n);
Atom atom(const char* s);
inline Atom atom(const std::string& s) { return atom(s.data(), s.size()); }
const std::string& text_of(Atom a);

template <typename T> class Ref {
public:
    Ref() = default;
    Ref(T* p) : p_(p) { if (p_) p_->refs++; }
    Ref(const Ref& o) : Ref(o.p_) {}
    Ref(Ref&& o) noexcept : p_(o.p_) { o.p_ = nullptr; }
    ~Ref() { if (p_ && --p_->refs == 0) delete p_; }
    Ref& operator=(Ref o) noexcept { T* t = p_; p_ = o.p_, o.p_ = t; return *this; }
    T* get() const { return p_; }
    T* operator->() const { return p_; }
    T& operator*() const { return *p_; }
    explicit operator bool() const { return p_ != nullptr; }
    bool operator==(const Ref& o) const { return p_ == o.p_; }
private:
    T* p_ = nullptr;
};

inline bool is_space(char c) { return c == ' ' || c == '\n' || c == '\t' || c == '\r' || c == '\f'; }
inline char lower(char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c + 32) : c; }
std::string lowered(const std::string& s);
std::string trimmed(const std::string& s);
bool starts(const std::string& s, const char* with);
bool has(const std::string& s, const char* what);
bool number(const char** s, float* out);
uint32_t next_char(const char** s, const char* end);
void put_char(std::string* s, uint32_t code);

struct Rect {
    float x = 0, y = 0, w = 0, h = 0;
    bool empty() const { return w <= 0 || h <= 0; }
    float right() const { return x + w; }
    float bottom() const { return y + h; }
};
Rect join(const Rect& a, const Rect& b);
Rect meet(const Rect& a, const Rect& b);

}
