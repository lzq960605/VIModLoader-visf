#include "plan.h"

#include <strings.h>

#include <algorithm>
#include <set>

#include "rules.h"

namespace manage {
namespace {

constexpr size_t kMostLetters = 80;

int depth_of(const std::string& folder) { return folder.empty() ? 0 : 1 + static_cast<int>(std::count(folder.begin(), folder.end(), '/')); }
bool below(const std::string& name, const std::string& folder) {
    return folder.empty() || (name.size() > folder.size() && !name.compare(0, folder.size(), folder) && name[folder.size()] == '/');
}
bool is_junk(const std::string& name) {
    const std::string base = base_of(name);
    return base[0] == '.' || name.find("/.") != std::string::npos || !name.compare(0, 9, "__MACOSX/") || !strcasecmp(base.c_str(), "thumbs.db") || !strcasecmp(base.c_str(), "desktop.ini");
}

std::string common_folder(const std::vector<Leaf>& leaves) {
    std::string common;
    bool first = true;
    for (const Leaf& l : leaves) {
        if (l.folder || is_junk(l.name)) continue;
        std::string folder = folder_of(l.name);
        if (first) { common = folder, first = false; continue; }
        while (!common.empty() && folder != common && !below(folder, common)) common = folder_of(common);
    }
    return common;
}

bool is_mods(const std::string& name) { return !strcasecmp(name.c_str(), "mods") || !strcasecmp(name.c_str(), "asi"); }
bool script_home(const std::string& name, std::string* home) {
    std::string folder = folder_of(name);
    if (!strcasecmp(base_of(name).c_str(), "main.lua")) folder = folder_of(folder);
    else if (!rules_ends(name.c_str(), ".luau")) return false;
    if (strcasecmp(base_of(folder).c_str(), "scripts")) return false;
    *home = folder_of(folder);
    if (!strcasecmp(base_of(folder_of(*home)).c_str(), "packages")) *home = folder_of(folder_of(*home));
    return true;
}

struct Anchor { std::string folder; bool inside; Why why; };
Anchor find_anchor(const std::vector<Leaf>& leaves) {
    std::set<std::string> inside, loose, scripts;
    std::string home;
    for (const Leaf& l : leaves) {
        if (l.folder || is_junk(l.name)) continue;
        if (script_home(l.name, &home)) scripts.insert(home);
        if (!rules_is_code(l.name.c_str())) continue;
        const std::string folder = folder_of(l.name);
        if (is_mods(base_of(folder))) inside.insert(folder_of(folder));
        else loose.insert(folder);
    }
    if (inside.empty() && loose.empty()) inside = scripts;
    const std::set<std::string>& from = inside.empty() ? loose : inside;
    if (from.empty()) return {{}, false, "none"};
    const auto least = std::min_element(from.begin(), from.end(), [](const std::string& a, const std::string& b) { return depth_of(a) < depth_of(b); });
    const auto same = std::count_if(from.begin(), from.end(), [&](const std::string& f) { return depth_of(f) == depth_of(*least); });
    return {*least, !inside.empty(), same > 1 ? "many" : nullptr};
}

void count_up(const std::vector<Leaf>& leaves, Plan* p) {
    std::string to;
    for (const Leaf& l : leaves) if (!l.folder && plan_place(*p, l.name, &to)) p->size += l.size, p->files++;
}
std::string best_name(const Plan& p, const std::vector<Leaf>& leaves, const std::string& code, const std::string& fallback) {
    std::string only;
    size_t asi = 0, all = 0;
    for (const Leaf& l : leaves) {
        if (l.folder || folder_of(l.name) != code || !rules_is_code(l.name.c_str())) continue;
        const bool is_asi = rules_ends(l.name.c_str(), ".asi");
        if (is_asi || !asi) only = stem_of(base_of(l.name));
        asi += is_asi, all++;
    }
    if (asi == 1 || all == 1) return safe_folder(only);
    return safe_folder(p.strip.empty() ? fallback : base_of(p.strip));
}

}

std::string lower(std::string s) { for (char& c : s) if (c >= 'A' && c <= 'Z') c += 'a' - 'A'; return s; }
std::string base_of(const std::string& path) { return path.substr(path.rfind('/') + 1); }
std::string folder_of(const std::string& path) { const size_t at = path.rfind('/'); return at == std::string::npos ? std::string() : path.substr(0, at); }
std::string stem_of(const std::string& name) { const size_t at = name.rfind('.'); return at == std::string::npos || !at ? name : name.substr(0, at); }

std::string safe_folder(const std::string& name) {
    std::string out;
    for (const char c : name) out += static_cast<unsigned char>(c) < ' ' || c == '/' || c == 0x7f ? '_' : c;
    out.erase(0, out.find_first_not_of(". "));
    while (out.size() > kMostLetters || (!out.empty() && (out.back() == ' ' || out.back() == '.'))) out.pop_back();
    while (!out.empty() && out.size() + 4 > kMostLetters && (static_cast<unsigned char>(out.back()) & 0x80)) out.pop_back();
    if (out.empty()) out = "mod";
    return rules_is_root(out.c_str()) ? out + "-mod" : out;
}

bool plan_place(const Plan& p, const std::string& name, std::string* to) {
    if (is_junk(name) || !below(name, p.strip)) return false;
    *to = p.strip.empty() ? name : name.substr(p.strip.size() + 1);
    const size_t first = to->find('/');
    if (p.put.empty() && first != std::string::npos && is_mods(to->substr(0, first))) *to = "mods" + to->substr(first);
    *to = p.put + *to;
    return true;
}

Plan plan_of(const std::vector<Leaf>& leaves, const std::string& fallback) {
    Plan p;
    const Anchor a = find_anchor(leaves);
    const bool models = std::any_of(leaves.begin(), leaves.end(), [](const Leaf& l) { return !l.folder && !is_junk(l.name) && rules_is_model(l.name.c_str()); });
    if (a.why && !models) { p.why = a.why; return p; }
    if (a.why) {
        const std::string common = common_folder(leaves);
        p.models = true, p.strip = common.substr(0, common.find('/'));
        p.name = safe_folder(p.strip.empty() ? fallback : base_of(p.strip));
        count_up(leaves, &p);
        return p;
    }
    p.strip = a.folder, p.put = a.inside ? "" : "mods/";
    std::string real = a.folder;
    for (const Leaf& l : leaves) {
        const std::string folder = folder_of(l.name);
        if (l.folder || is_junk(l.name) || !rules_is_code(l.name.c_str())) continue;
        const bool mine = a.inside ? folder_of(folder) == a.folder && is_mods(base_of(folder)) : folder == a.folder;
        if (mine) real = folder, p.modules.push_back(lower(base_of(l.name)));
    }
    p.name = best_name(p, leaves, real, fallback);
    count_up(leaves, &p);
    return p;
}

}
