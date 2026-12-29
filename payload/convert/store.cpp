#include "store.h"

#include <dirent.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/param.h>
#include <sys/mount.h>
#include <unistd.h>

#include <algorithm>

#include "find.h"

namespace convert {
namespace {

constexpr char kNote[] = ".hecho.txt", kHeadLine[] = "viceport convertidos 1";
constexpr size_t kPrintLetters = 16;

std::vector<std::string> names_in(const std::string& folder) {
    std::vector<std::string> out;
    DIR* const d = opendir(folder.c_str());
    while (const dirent* const e = d ? readdir(d) : nullptr) if (strcmp(e->d_name, ".") && strcmp(e->d_name, "..")) out.emplace_back(e->d_name);
    if (d) closedir(d);
    return out;
}
bool ours(const std::string& name) { return ends_with(name, ".pft") || ends_with(name, ".new") || name == kNote; }
bool is_print(const std::string& name) { return name.size() == kPrintLetters && name.find_first_not_of("0123456789abcdef") == std::string::npos; }
void empty(const std::string& folder) {
    unlink((folder + "/" + kNote).c_str());
    for (const std::string& name : names_in(folder)) if (ours(name)) unlink((folder + "/" + name).c_str());
}
bool make_folder(const std::string& path) {
    for (size_t at = 1; at != std::string::npos;) {
        at = path.find('/', at + 1);
        mkdir(path.substr(0, at).c_str(), 0777);
    }
    struct stat st;
    return !stat(path.c_str(), &st) && S_ISDIR(st.st_mode);
}

}

bool store_ready(const std::string& store) { return make_folder(store); }
std::string store_folder(const std::string& store, uint64_t print) {
    char name[kPrintLetters + 1];
    snprintf(name, sizeof name, "%016llx", static_cast<unsigned long long>(print));
    return store + "/" + name;
}

bool note_read(const std::string& folder, Note* out) {
    *out = {};
    FILE* const f = fopen((folder + "/" + kNote).c_str(), "r");
    char line[1024];
    bool good = f && fgets(line, sizeof line, f) && !strncmp(line, kHeadLine, sizeof kHeadLine - 1), ended = false;
    while (good && !ended && fgets(line, sizeof line, f)) {
        line[strcspn(line, "\r\n")] = 0;
        unsigned long long size = 0;
        int at = 0;
        char* tab;
        if (!strcmp(line, "fin")) ended = true;
        else if (!strncmp(line, "mal\t", 4) && (tab = strchr(line + 4, '\t'))) *tab = 0, out->refused.push_back({line + 4, tab + 1});
        else if (sscanf(line, "%llu\t%n", &size, &at) == 1 && at) out->files.push_back({line + at, size});
        else good = false;
    }
    if (f) fclose(f);
    return good && ended && std::all_of(out->files.begin(), out->files.end(), [&](const Kept& k) {
        struct stat st;
        return !stat((folder + "/" + k.name).c_str(), &st) && static_cast<uint64_t>(st.st_size) == k.size;
    });
}

bool note_write(const std::string& folder, const Note& note) {
    sync();
    const std::string path = folder + "/" + kNote, tmp = path + ".new";
    FILE* const f = fopen(tmp.c_str(), "w");
    if (!f) return false;
    fprintf(f, "%s\n", kHeadLine);
    for (const Kept& k : note.files) fprintf(f, "%llu\t%s\n", static_cast<unsigned long long>(k.size), k.name.c_str());
    for (const Refused& r : note.refused) fprintf(f, "mal\t%s\t%s\n", r.name.c_str(), r.why.c_str());
    fprintf(f, "fin\n");
    const bool bad = ferror(f);
    return !fclose(f) && !bad && !rename(tmp.c_str(), path.c_str());
}

bool folder_empty(const std::string& folder) { return make_folder(folder) && (empty(folder), true); }

void store_clean(const std::string& store, const std::vector<uint64_t>& prints) {
    for (const std::string& name : names_in(store)) {
        const std::string path = store + "/" + name;
        if (!is_print(name) || std::any_of(prints.begin(), prints.end(), [&](uint64_t p) { return store_folder(store, p) == path; })) continue;
        empty(path), rmdir(path.c_str());
    }
}

uint64_t free_bytes(const std::string& path) {
    struct statfs s;
    return statfs(path.c_str(), &s) ? 0 : static_cast<uint64_t>(s.f_bavail) * s.f_bsize;
}

}
