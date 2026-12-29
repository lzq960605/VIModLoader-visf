#include "saved.h"

namespace manage {
namespace {

constexpr size_t kShort = 5;
constexpr int kMostAside = 1000;

std::string bare(const std::string& name) {
    std::string out;
    for (char c : name.substr(0, name.find('.', 1))) {
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c + 32);
        if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) out += c;
    }
    return out;
}
std::string owner_of(const std::string& saved) {
    size_t at = 0;
    for (size_t end; (end = saved.find('+', at)) != std::string::npos; at = end + 1) {
        const std::string part = saved.substr(at, end - at);
        if (part != "mods" && part != "scripts" && part != "plugins" && part != ".data" && part != "logs") return bare(part);
    }
    return bare(saved.substr(at));
}
bool alike(const std::string& a, const std::string& b) {
    const std::string& small = a.size() < b.size() ? a : b;
    const std::string& large = a.size() < b.size() ? b : a;
    return !small.empty() && (small == large || (small.size() >= kShort && large.compare(0, small.size(), small) == 0));
}

}

std::vector<std::string> saved_by(const Unit& u, const std::vector<std::string>& saved) {
    std::vector<std::string> mine = {bare(u.name), bare(u.key)}, out;
    for (const std::string& m : u.modules) mine.push_back(bare(m));
    for (const std::string& s : saved) {
        const std::string owner = owner_of(s);
        for (const std::string& m : mine) if (alike(owner, m)) { out.push_back(s); break; }
    }
    return out;
}

Why set_aside(const Unit& u, const std::string& saves, const std::string& aside) {
    const std::vector<std::string> files = saved_by(u, names_in(saves));
    if (files.empty()) return nullptr;
    int n = 1;
    while (n < kMostAside && is_there(join(aside, std::to_string(n)))) n++;
    const std::string to = join(aside, std::to_string(n));
    if (n == kMostAside || !make_folders(to)) return "write";
    for (const std::string& f : files) if (Why why = move_to(join(saves, f), join(to, f))) return why;
    return nullptr;
}

}
