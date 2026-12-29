#include "install.h"

#include <dirent.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>

#include "unzip.h"

namespace manage {
namespace {

constexpr char kStaging[] = ".instalando-", kOld[] = ".cambio-", kTrash[] = ".borrando-";
constexpr const char* kPlaces[] = {"on", "on-mods", "off", "off-mods"};

std::string hidden(const Folders& f, const char* kind, unsigned n) { return f.off + "/" + kind + std::to_string(n); }
std::string real_place(const Folders& f, const std::string& place) {
    const std::string root = place[1] == 'n' ? f.mods : f.off;
    return place.find('-') == std::string::npos ? root : root + "/mods";
}
std::string place_name(const Unit& u) { return std::string(u.on ? "on" : "off") + (u.inner.empty() ? "" : "-mods"); }

std::vector<std::string> hidden_names(const std::string& folder, const char* kind) {
    std::vector<std::string> out;
    DIR* const d = opendir(folder.c_str());
    while (const dirent* const e = d ? readdir(d) : nullptr) if (!strncmp(e->d_name, kind, strlen(kind))) out.emplace_back(e->d_name);
    if (d) closedir(d);
    return out;
}

Why move_pieces(std::vector<std::string> pieces, const std::string& from, const std::string& to, bool code_last) {
    if (code_last) std::reverse(pieces.begin(), pieces.end());
    for (const std::string& p : pieces) if (is_there(join(to, p))) return "exists";
    if (!make_folders(to)) return "write";
    for (size_t i = 0; i < pieces.size(); i++) {
        const Why why = move_to(join(from, pieces[i]), join(to, pieces[i]));
        if (!why) continue;
        while (i--) move_to(join(to, pieces[i]), join(from, pieces[i]));
        return why;
    }
    return nullptr;
}

Why make_folder_for(const std::string& path) { return make_folders(folder_of(path)) ? nullptr : "write"; }

void join_halves(const Folders& f) {
    const std::vector<Unit> on = units_in(f.mods), off = units_in(f.off);
    const auto join_to = [](const std::vector<Unit>& codes, const std::vector<Unit>& rests, const std::string& root) {
        for (const Unit& c : codes) for (const Unit& r : rests) {
            const bool mine = r.key == c.key || lower(stem_of(r.pieces[0])) == c.key;
            if (c.kind == Kind::Code && r.kind == Kind::Other && r.pieces.size() == 1 && mine && c.inner == r.inner) move_pieces(r.pieces, r.folder, join(root, r.inner), true);
        }
    };
    join_to(on, off, f.mods);
    join_to(off, on, f.off);
}

}

unsigned free_number(const Folders& f) {
    unsigned n = 1;
    while (is_there(hidden(f, kStaging, n)) || is_there(hidden(f, kOld, n)) || is_there(hidden(f, kTrash, n))) n++;
    return n;
}
std::string staging(const Folders& f, unsigned n) { return hidden(f, kStaging, n); }

Why switch_unit(const Unit& u, const Folders& f) {
    return move_pieces(u.pieces, u.folder, join(u.on ? f.off : f.mods, u.inner), !u.on);
}

Why throw_away(const std::vector<Unit>& units, const Folders& f, unsigned n) {
    for (const Unit& u : units) if (Why why = move_pieces(u.pieces, u.folder, join(hidden(f, kTrash, n), place_name(u)), false)) return why;
    return nullptr;
}

Why plan_unit(const Unit& u, Plan* plan) {
    std::vector<Leaf> leaves;
    Why why = nullptr;
    if (!u.zip.empty()) {
        Zip zip;
        why = zip_look(u.zip, &zip);
        for (const Zipped& z : zip.files) leaves.push_back({z.name, z.size, z.folder});
    } else leaves = leaves_of(u, &why);
    if (why) return why;
    if (u.kind != Kind::Archive && !u.zip.empty()) {
        plan->name = safe_folder(stem_of(base_of(u.zip))), plan->models = true;
        for (const Leaf& l : leaves) plan->size += l.size, plan->files += !l.folder;
        return nullptr;
    }
    *plan = plan_of(leaves, u.kind == Kind::Archive ? stem_of(u.pieces[0]) : u.name.empty() ? "Modelos" : u.name);
    return plan->why;
}

Why stage(const Unit& u, const Plan& plan, const Folders& f, unsigned n, Meter* meter) {
    const std::string to = staging(f, n);
    if (!make_folders(to)) return "write";
    std::string name, made;
    const auto place_for = [&](const std::string& path) -> Why {
        if (folder_of(path) == made) return nullptr;
        made = folder_of(path);
        return make_folder_for(path);
    };
    if (u.zip.empty()) {
        Why why = nullptr;
        for (const Leaf& l : leaves_of(u, &why)) {
            if (why) return why;
            if (l.folder || !plan_place(plan, l.name, &name)) continue;
            if ((why = place_for(join(to, name))) || (why = copy_file(join(u.folder, l.name), l.size, join(to, name), meter))) return why;
        }
        return why;
    }
    Zip zip;
    if (Why why = zip_look(u.zip, &zip)) return why;
    if (Why why = zip_check(&zip)) return why;
    for (const Zipped& z : zip.files) {
        if (z.folder || !plan_place(plan, z.name, &name)) continue;
        if (Why why = place_for(join(to, name))) return why;
        if (Why why = zip_take(zip, z, join(to, name), meter)) return why;
    }
    return nullptr;
}

Why place(const Plan& plan, const std::string& inside, const std::vector<Unit>& olds, const Folders& f, unsigned n) {
    const std::string to = join(inside.empty() ? f.mods : inside, plan.name), old = hidden(f, kOld, n);
    Why why = nullptr;
    if (!make_folders(folder_of(to))) return "write";
    for (const Unit& u : olds) if (!why) why = move_pieces(u.pieces, u.folder, join(old, place_name(u)), false);
    if (!why) why = move_to(staging(f, n), to);
    if (why) {
        tidy(f);
        return why;
    }
    if (!olds.empty()) rename(old.c_str(), hidden(f, kTrash, n).c_str());
    return nullptr;
}

void tidy(const Folders& f) {
    for (const std::string& name : hidden_names(f.off, kOld)) {
        const std::string n = name.substr(sizeof kOld - 1), old = f.off + "/" + name;
        bool settled = true;
        if (is_there(f.off + "/" + kStaging + n)) {
            for (const char* const place : kPlaces) {
                const std::string from = old + "/" + place;
                const std::vector<std::string> pieces = names_in(from);
                if (!pieces.empty() && move_pieces(pieces, from, real_place(f, place), true)) settled = false;
            }
        }
        if (settled) rename(old.c_str(), (f.off + "/" + kTrash + n).c_str());
    }
    join_halves(f);
}

void sweep(const Folders& f, const std::atomic<bool>& stop) {
    for (const std::string& name : hidden_names(f.off, kTrash)) remove_all(f.off + "/" + name, stop);
    for (const std::string& name : hidden_names(f.off, kStaging))
        if (!is_there(f.off + "/" + kOld + name.substr(sizeof kStaging - 1))) remove_all(f.off + "/" + name, stop);
}

}
