#pragma once
#include "base.h"

namespace web {

struct Copy {
    int w, h;
    std::vector<uint32_t> px;
    uint32_t used;
};
struct Picture {
    enum State : uint8_t { Idle, Wanted, Ready, Failed };
    mutable int refs = 0;
    std::string path, file;
    State state = Idle;
    int w = 0, h = 0;
    std::vector<Copy> copies;
    int want_w = 0, want_h = 0;
};

Ref<Picture> picture(const std::string& path);
void picture_want(Picture* p);
const Copy* picture_at(Picture* p, int w, int h);
Picture* pictures_step(bool* changed);
bool pictures_busy();
void pictures_drop();

bool picture_size(const std::string& file, int* w, int* h);
uint32_t* picture_decode(const std::string& file, int* w, int* h, void (*rest)());

bool inflate(const void* from, size_t n, void* to, size_t size);

}
