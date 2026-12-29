#pragma once
#include <stdint.h>

namespace vp {

constexpr int kPhoneApps = 14;
constexpr uint32_t kPhoneVisible = 24;
constexpr int kPhoneHomeMax = 64;
constexpr uint32_t kPhoneQuiet = 20;
constexpr uint32_t kPhoneExit = 10;

struct PhoneGame {
    uint64_t new_object;
    uint64_t young, old, cards;
    uint64_t array_type;
    uint64_t new_array;
    uint64_t label_text;
};
void phone_install(const PhoneGame& game, void (*log)(const char*));

bool phone_app_add(uint32_t id, uint64_t icon);
bool phone_app_remove(uint32_t id);
int phone_app_shown(uint32_t id);

int phone_home(uint32_t* ids, uint32_t* flags, int cap);
int phone_home_generation();
uint32_t phone_focused();
uint32_t phone_last_focus();
bool phone_open();
uint32_t phone_home_focus();
bool phone_tile_name(uint32_t id, char* out, int cap);

void phone_frame();

struct PhoneStats {
    uint64_t notices;
    uint64_t lists;
    uint64_t added;
    uint64_t messages;
    const char* problem;
};
PhoneStats phone_stats();
void phone_reset();

}
