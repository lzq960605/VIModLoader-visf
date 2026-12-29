#pragma once
#include <stddef.h>
#include <string.h>

#ifdef VP_STACKS_OUTSIDE
extern "C" void* malloc(size_t);
#endif

namespace vp {

inline bool g_outside_failed;

template <class T> class Outside {
    static_assert(__is_trivially_copyable(T), "se pone a cero y no se destruye");
public:
#ifdef VP_STACKS_OUTSIDE
    Outside() : at_(static_cast<T*>(malloc(sizeof(T)))) {
        if (at_) memset(static_cast<void*>(at_), 0, sizeof(T));
        else g_outside_failed = true;
    }
    T& operator*() { return *at_; }
    T* operator->() { return at_; }
private:
    T* at_;
#else
    T& operator*() { return in_; }
    T* operator->() { return &in_; }
private:
    T in_;
#endif
};

}
