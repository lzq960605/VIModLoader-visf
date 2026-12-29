#include "catalog.h"

#include <string.h>
#include <strings.h>
#include <sys/stat.h>

#include <algorithm>
#include <map>
#include <set>

#include "../convert/find.h"
#include "rules.h"
#include "unzip.h"
#include "version.h"

namespace manage {
namespace {

constexpr char kLooseKey[] = "/modelos";

bool is_archive(const std::string& name) {
    return rules_ends(name.c_str(), ".zip") || rules_ends(name.c_str(), ".rar") || rules_ends(name.c_str(), ".7z");
}

struct Group { std::vector<std::string> code, others; };

std::string owner_of(std::string name, const std::map<std::string, Group>& groups) {
    for (name = lower(name);;) {
        if (groups.count(name)) return name;
        const std::string less = stem_of(name);
        if (less == name) return {};
        name = less;
    }
}

std::string owner_of_folder(const std::string& name, const std::map<std::string, Group>& groups) {
    if (groups.count(lower(name))) return lower(name);
    std::string found;
    for (const auto& [key, g] : groups) {
        if (g.code.empty() || plain_name(key) != plain_name(name)) continue;
        if (!found.empty()) return {};
        found = key;
    }
    return found;
}

Unit make_unit(const std::string& root, const std::string& inner, const std::string& key, Group g) {
    Unit u;
    u.folder = join(root, inner), u.inner = inner, u.key = key;
    u.pieces = std::move(g.code);
    u.kind = u.pieces.empty() ? Kind::Other : Kind::Code;
    u.name = u.pieces.empty() ? g.others[0] : stem_of(u.pieces[0]);
    for (std::string& other : g.others) {
        if (u.kind == Kind::Code && plain_name(other) == plain_name(key)) u.name = other;
        u.pieces.push_back(std::move(other));
    }
    return u;
}

void group(const std::string& root, const std::string& inner, std::vector<Unit>* out) {
    const std::string folder = join(root, inner);
    std::map<std::string, Group> groups;
    const std::vector<std::string> names = names_in(folder);
    std::vector<std::string> left;
    for (const std::string& name : names) {
        const bool is_folder = is_real_folder(join(folder, name));
        struct stat st;
        if (!is_folder && (lstat(join(folder, name).c_str(), &st) || !S_ISREG(st.st_mode))) continue;
        if (!is_folder && rules_is_code(name.c_str())) groups[lower(stem_of(name))].code.push_back(name);
        else left.push_back(name);
    }
    for (const std::string& name : left) {
        const bool is_folder = is_real_folder(join(folder, name));
        if (is_folder && inner.empty() && !strcasecmp(name.c_str(), "mods")) { group(root, name, out); continue; }
        const std::string owner = is_archive(name) ? std::string() : is_folder ? owner_of_folder(name, groups) : owner_of(name, groups);
        if (!owner.empty()) { groups[owner].others.push_back(name); continue; }
        if (!is_folder && rules_is_model(name.c_str())) { groups[kLooseKey].others.push_back(name); continue; }
        if (!is_folder && !is_archive(name) && rules_is_useless(name.c_str())) continue;
        out->push_back(make_unit(root, inner, lower(name), {{}, {name}}));
        if (is_archive(name)) out->back().kind = Kind::Archive, out->back().zip = rules_ends(name.c_str(), ".zip") ? join(folder, name) : "";
    }
    for (auto& [key, g] : groups) out->push_back(make_unit(root, inner, key, std::move(g)));
}

bool in_unit(const Unit& u, const std::string& path) {
    for (const std::string& piece : u.pieces) {
        const std::string whole = join(u.folder, piece);
        if (!path.compare(0, whole.size(), whole) && (path.size() == whole.size() || path[whole.size()] == '/')) return true;
    }
    return false;
}

void look_at_models(Unit* u, const std::vector<convert::File>& all) {
    std::vector<convert::File> mine;
    for (const convert::File& f : all) if (in_unit(*u, f.path)) mine.push_back(f);
    for (const convert::Source& s : convert::sources_of(mine)) {
        if (u->kind == Kind::Other) u->kind = Kind::Models;
        if (s.index.empty() || !s.tails.empty()) continue;
        if (!s.zip.empty()) {
            u->why = "zip_inside", u->what = s.zip;
            for (const convert::File& f : mine) if (convert::base_name(f.path) == s.zip) u->zip = f.path;
        } else u->why = "parts";
    }
}

void add_need(void* who, const char* path, const char* what) {
    for (Unit& u : *static_cast<std::vector<Unit>*>(who))
        if (!u.why && in_unit(u, path)) u.why = "needs", u.what = what;
}

struct Running { std::string path; bool script; };
void add_running(void* who, const char* path, int runs) {
    if (runs) static_cast<std::vector<Running>*>(who)->push_back({path, runs == RULES_SCRIPT});
}

void look_inside(Unit* u) {
    Zip zip;
    if (u->zip.empty()) { u->why = "archive"; return; }
    if ((u->why = zip_look(u->zip, &zip))) return;
    std::vector<Leaf> leaves;
    for (const Zipped& z : zip.files) leaves.push_back({z.name, z.size, z.folder});
    const Plan p = plan_of(leaves, stem_of(u->pieces[0]));
    u->why = p.why ? p.why : "zip", u->modules = p.modules, u->target = p.name;
}

void judge(Unit* u, const std::vector<Running>& running, const std::vector<convert::File>& models) {
    Why lost = nullptr;
    bool any_code = false;
    const std::vector<Leaf> leaves = leaves_of(*u, &lost);
    for (const Leaf& l : leaves) u->size += l.size, any_code |= !l.folder && rules_is_code(l.name.c_str());
    if (lost) u->why = lost;
    if (lost) return;
    if (u->kind == Kind::Archive) { look_inside(u); return; }
    for (const auto& [path, script] : running) {
        if (!in_unit(*u, path)) continue;
        u->kind = Kind::Code;
        if (script) continue;
        u->modules.push_back(lower(base_of(path)));
        if (!rules_runs_here(path.c_str())) u->why = "bits", u->what = base_of(path);
    }
    if (u->key == kLooseKey) u->kind = Kind::Models, u->name.clear();
    look_at_models(u, models);
    u->version = version_of(*u, leaves);
    if (u->kind == Kind::Other && !u->why) u->why = any_code ? "inside" : "nothing";
}

bool by_name(const Unit& a, const Unit& b) { return lower(a.name) != lower(b.name) ? lower(a.name) < lower(b.name) : a.key < b.key; }

bool is_system(const std::string& name) {
    static const char* const kNames[] = {"System Volume Information", "$RECYCLE.BIN", "PS4", "PS5", "FOUND.000"};
    return std::any_of(std::begin(kNames), std::end(kNames), [&](const char* n) { return !strcasecmp(name.c_str(), n); });
}
bool judge_on_drive(Unit* u) {
    std::vector<Leaf> leaves;
    Why why = nullptr;
    struct stat st;
    if (u->kind == Kind::Archive) {
        look_inside(u);
        if (!lstat(join(u->folder, u->pieces[0]).c_str(), &st)) u->size = static_cast<uint64_t>(st.st_size);
        if (u->why && !strcmp(u->why, "zip")) u->why = nullptr;
        return !u->why || strcmp(u->why, "none");
    }
    leaves = leaves_of(*u, &why);
    if (why) return false;
    const Plan p = plan_of(leaves, u->key == kLooseKey ? "Modelos" : u->name);
    if (p.why && !strcmp(p.why, "none")) return false;
    u->why = p.why, u->size = p.size, u->modules = p.modules, u->target = p.name;
    if (!p.why) u->name = p.name, u->kind = p.models ? Kind::Models : Kind::Code;
    u->version = version_of(*u, leaves);
    return true;
}

}

std::vector<Leaf> leaves_of(const Unit& u, Why* why) {
    std::vector<Leaf> out;
    *why = nullptr;
    for (const std::string& piece : u.pieces) {
        const std::string path = join(u.folder, piece);
        struct stat st;
        if (lstat(path.c_str(), &st)) { *why = "lost"; continue; }
        out.push_back({piece, S_ISREG(st.st_mode) ? static_cast<uint64_t>(st.st_size) : 0, S_ISDIR(st.st_mode)});
        if (!S_ISDIR(st.st_mode)) continue;
        std::vector<Leaf> inside;
        if (Why bad = walk(path, &inside)) *why = bad;
        for (Leaf& l : inside) out.push_back({piece + "/" + l.name, l.size, l.folder});
    }
    return out;
}

bool same_mod(const Unit& u, const std::string& key, const std::vector<std::string>& modules) {
    if (u.kind == Kind::Archive) return false;
    if (u.key == key) return true;
    return std::any_of(modules.begin(), modules.end(), [&](const std::string& m) { return std::count(u.modules.begin(), u.modules.end(), m) > 0; });
}

std::vector<Unit> units_in(const std::string& root) {
    std::vector<Unit> out;
    std::vector<Running> running;
    group(root, "", &out);
    rules_look(root.c_str(), &running, add_running);
    const std::vector<convert::File> models = convert::look({root});
    for (Unit& u : out) judge(&u, running, models);
    std::sort(out.begin(), out.end(), by_name);
    return out;
}

void mark_needs(std::vector<Unit>* units, const std::vector<std::string>& folders) {
    std::vector<const char*> list;
    for (const std::string& f : folders) list.push_back(f.c_str());
    rules_needs(list.data(), static_cast<int>(list.size()), units, add_need);
}

std::vector<Unit> units_on_drive(const std::string& home, const std::string& mods) {
    std::vector<Unit> found, out;
    group(home, "", &found);
    const size_t outside = found.size();
    group(join(home, mods), "", &found);
    for (size_t i = 0; i < found.size(); i++) {
        Unit& u = found[i];
        if (i < outside && (is_system(u.pieces[0]) || !strcasecmp(u.pieces[0].c_str(), mods.c_str()))) continue;
        u.home = home, u.live = i >= outside && u.kind != Kind::Archive;
        if (judge_on_drive(&u)) out.push_back(std::move(u));
    }
    std::sort(out.begin(), out.end(), by_name);
    return out;
}

}
