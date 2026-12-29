#pragma once
#include "files.h"

namespace manage {

struct Plan {
    Why why = nullptr;
    std::string name;
    bool models = false;
    std::vector<std::string> modules;
    uint64_t size = 0;
    size_t files = 0;
    std::string strip, put;
};

Plan plan_of(const std::vector<Leaf>& leaves, const std::string& fallback);
bool plan_place(const Plan& plan, const std::string& name, std::string* to);

std::string lower(std::string s);
std::string base_of(const std::string& path);
std::string folder_of(const std::string& path);
std::string stem_of(const std::string& name);
std::string safe_folder(const std::string& name);

}
