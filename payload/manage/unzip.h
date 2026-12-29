#pragma once
#include "files.h"

namespace manage {

struct Zipped {
    std::string name;
    bool folder;
    uint64_t size, stored, header, data;
    uint32_t crc;
    uint16_t method;
    std::string raw;
};
struct Zip { std::string path; uint64_t directory = 0; std::vector<Zipped> files; };

Why zip_look(const std::string& path, Zip* out);
Why zip_check(Zip* zip);
Why zip_take(const Zip& zip, const Zipped& file, const std::string& to, Meter* meter);

bool clean_name(const std::string& raw, std::string* out);

}
