#pragma once
#include <string>
#include <vector>

#include "convert.h"

namespace convert {

struct Kept { std::string name; uint64_t size; };
struct Refused { std::string name, why; };
struct Note { std::vector<Kept> files; std::vector<Refused> refused; };

bool store_ready(const std::string& store);
std::string store_folder(const std::string& store, uint64_t print);
bool note_read(const std::string& folder, Note* out);
bool note_write(const std::string& folder, const Note& note);
bool folder_empty(const std::string& folder);
void store_clean(const std::string& store, const std::vector<uint64_t>& prints);
uint64_t free_bytes(const std::string& path);

}
