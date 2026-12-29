#pragma once
#include <string>
#include <vector>

#include "convert.h"

namespace convert {

struct File { std::string path, top; uint64_t size; int64_t time; };

struct Source {
    std::string name;
    std::string index;
    std::vector<std::vector<std::string>> tails;
    std::vector<File> tail_files, loose;
    std::string zip;
};

std::vector<File> look(const std::vector<std::string>& roots);
uint64_t stamp_of(const std::vector<File>& files);
std::vector<Source> sources_of(const std::vector<File>& files);
uint64_t print_of(const Source& s, uint32_t rules);
bool ends_with(const std::string& s, const char* end);
std::string base_name(const std::string& path);

}
