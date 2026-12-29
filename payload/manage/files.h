#pragma once
#include <stdint.h>

#include <atomic>
#include <string>
#include <vector>

namespace manage {

using Why = const char*;

struct Leaf { std::string name; uint64_t size; bool folder; };
struct Meter {
    std::atomic<uint64_t> done{0}, total{0};
    std::atomic<bool> stop{false};
};

constexpr size_t kMostFiles = 60000;
constexpr int kDeepest = 12;

std::string join(const std::string& folder, const std::string& name);
std::vector<std::string> names_in(const std::string& folder);
bool is_real_folder(const std::string& path);
bool is_there(const std::string& path);
uint64_t change_time(const std::string& path);
Why walk(const std::string& folder, std::vector<Leaf>* out);
bool make_folders(const std::string& path);
Why move_to(const std::string& from, const std::string& to);
Why copy_file(const std::string& from, uint64_t size, const std::string& to, Meter* meter);
Why remove_all(const std::string& path, const std::atomic<bool>& stop);

class Output {
public:
    Why open(const std::string& path);
    Why write(const void* from, size_t n);
    Why close();
    ~Output();
private:
    int fd_ = -1;
};

}
