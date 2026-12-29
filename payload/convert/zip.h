#pragma once
#include <string>
#include <vector>

namespace convert {
struct Zipped { std::string name; uint32_t method, stored, size, header; };
std::vector<Zipped> zip_list(const std::string& path);
bool zip_read(const std::string& path, const Zipped& file, std::string* out);
}
