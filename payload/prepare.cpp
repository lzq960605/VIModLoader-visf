#include "prepare.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include <algorithm>
#include <chrono>
#include <exception>
#include <list>
#include <set>
#include <string>
#include <vector>

#include "convert/all.h"
#include "convert/find.h"
#include "convert/store.h"

#ifndef CONVERT_RULES
#define CONVERT_RULES 0
#endif

namespace {
using namespace convert;
using Clock = std::chrono::steady_clock;

constexpr int kThreads = 4;
#ifdef __PROSPERO__
constexpr char kHome[] = "/data/";
#else
constexpr char kHome[] = "";
#endif
constexpr uint64_t kSpare = uint64_t{1} << 30;
constexpr double kGuessAfter = 0.03;
constexpr int kNotices = 4;

struct Ready { std::string folder; bool over; };
struct State {
    PrepareHooks hooks = {};
    std::string store;
    uint64_t last = 0, done = 0;
    bool looked = false, finished = false;
    std::vector<Ready> ready;
    std::set<std::string> refused;
} g;

__attribute__((format(printf, 1, 2))) void say(const char* format, ...) {
    char text[700];
    va_list args;
    va_start(args, format), vsnprintf(text, sizeof text, format, args), va_end(args);
    g.hooks.say(text);
}

struct Task {
    Source source;
    std::string folder;
    Pack pack;
    std::vector<Item> items;
    Note note;
    int broken = 0;
    const char* why = nullptr;
    ~Task() { for (Tail& t : pack.tails) t.close(); }
};

struct Show {
    ScreenState now = {};
    bool screen = false;
    int told = 0;
    double bytes = 0, all = 0;
    Clock::time_point start = Clock::now();

    void set() { if (screen) g.hooks.set(&now); }
    void mod(const std::string& name) { snprintf(now.mod, sizeof now.mod, "%s", name.c_str()); }
    void step(const Item& item, const std::string& name, bool failed, uint64_t written) {
        now.done++, now.failed += failed, now.bytes_done += written, bytes += static_cast<double>(item.size);
        now.seconds = std::chrono::duration<double>(Clock::now() - start).count();
        now.seconds_left = bytes > all * kGuessAfter ? now.seconds * (all - bytes) / bytes : -1;
        snprintf(now.item, sizeof now.item, "%s", name.c_str());
        set();
        const int quarter = static_cast<int>(now.done * kNotices / std::max(now.total, 1u));
        if (screen || quarter <= told || quarter == kNotices) return;
        char text[160];
        told = quarter, snprintf(text, sizeof text, "Preparing mods: %u of %u.\nDo not open the game yet.", now.done, now.total);
        g.hooks.notice(text);
    }
    void end(bool good, const std::string& text) {
        now.phase = good ? SCREEN_DONE : SCREEN_FAILED, now.seconds_left = 0;
        snprintf(now.message, sizeof now.message, "%s", text.c_str());
        set();
        g.hooks.notice(text.c_str());
    }
};
struct Teller { Task* task; Show* show; };

void told(void* who, const Item& item, const std::string& name, Did did, uint64_t bytes, Why why) {
    Teller& t = *static_cast<Teller*>(who);
    if (did == Did::Written) t.task->note.files.push_back({name + ".pft", bytes});
    if (did == Did::Broken) t.task->broken++, t.task->why = why;
    if (did == Did::Failed) t.task->note.refused.push_back({item.pack ? name : item.path, why});
    if (why) say("preparar: %s se queda fuera: %s", name.empty() ? "un modelo" : name.c_str(), why);
    t.show->step(item, name, why, bytes);
}

std::string open_task(Task* t) {
    const Source& s = t->source;
    for (const File& f : s.loose) t->items.push_back({nullptr, nullptr, f.path, f.size});
    if (s.index.empty()) return {};
    const std::string hint = s.zip.empty() ? "Check that it was copied completely." : "Extract " + s.zip + " in that folder.";
    if (s.tails.empty()) return s.name + " is missing the file with the models (.o6tail). " + hint;
    if (Why why = open_pack(s.index, s.tails, &t->pack)) return "Could not read the mod " + s.name + ": " + why + ". " + hint;
    t->items = models_of(t->pack);
    const bool none = std::none_of(t->pack.entries.begin(), t->pack.entries.end(), [](const Entry& e) { return e.type == kModel && e.tail >= 0; });
    return none && !t->items.empty() ? s.name + " is missing its models. " + hint : std::string();
}

std::string run_task(Task* t, Show* show) {
    Teller teller = {t, show};
    Job job;
    job.folder = t->folder, job.home = kHome, job.threads = kThreads, job.told = told, job.who = &teller;
    if (!folder_empty(t->folder)) return "Could not write to " + t->folder;
    const Outcome o = convert_all(t->items, job);
    say("preparar: %s, %zu modelos en %.1f s, %zu fuera, %.2f GB", t->source.name.c_str(), o.models, o.seconds, o.failed, o.bytes / 1e9);
    if (t->broken) return std::to_string(t->broken) + " models could not be prepared: " + t->why + ". Launch VIModLoader again.";
    return note_write(t->folder, t->note) ? std::string() : "Could not write to " + t->folder;
}

void accept(const Source& s, const std::string& folder, const Note& note) {
    const bool loose = s.index.empty();
    for (const Refused& r : note.refused) if (loose) g.refused.insert(r.name);
    if (!note.files.empty()) g.ready.push_back({folder, loose});
}
void refuse(const Source& s) { for (const File& f : s.loose) g.refused.insert(f.path); }

bool work(std::list<Task>* tasks) {
    Show show;
    std::string trouble;
    show.screen = !g.hooks.open(), show.now.phase = SCREEN_READING, show.now.seconds_left = -1;
    if (!show.screen) g.hooks.notice("Preparing mods. Do not open the game yet.");
    for (auto t = tasks->begin(); t != tasks->end();) {
        show.mod(t->source.name), show.set();
        const std::string why = open_task(&*t);
        for (const Item& i : t->items) show.all += static_cast<double>(i.size);
        if (why.empty()) { show.now.total += static_cast<unsigned>(t->items.size()), ++t; continue; }
        say("preparar: %s", why.c_str());
        trouble = why, refuse(t->source), t = tasks->erase(t);
    }
    const uint64_t room = free_bytes(g.store), need = static_cast<uint64_t>(show.all) + kSpare;
    if (!tasks->empty() && room < need) {
        char text[200];
        snprintf(text, sizeof text, "Not enough space on the console: %.0f GB free are needed and there are %.0f. Free up some space and launch VIModLoader again.", static_cast<double>(need) / 1e9, static_cast<double>(room) / 1e9);
        trouble = text;
        for (const Task& t : *tasks) refuse(t.source);
        tasks->clear();
    }
    show.now.phase = SCREEN_CONVERTING, show.start = Clock::now();
    for (Task& t : *tasks) {
        show.mod(t.source.name), show.set();
        const std::string why = run_task(&t, &show);
        if (why.empty()) accept(t.source, t.folder, t.note);
        else say("preparar: %s", why.c_str()), trouble = why, refuse(t.source);
    }
    show.end(trouble.empty(), trouble.empty() ? "Mods ready. You can open the game now." : trouble);
    if (show.screen) g.hooks.close();
    return trouble.empty();
}

PrepareState look_at(const std::vector<File>& files, bool may_work) {
    std::vector<uint64_t> prints;
    std::list<Task> tasks;
    g.ready.clear(), g.refused.clear();
    for (Source& s : sources_of(files)) {
        const uint64_t print = print_of(s, CONVERT_RULES);
        const std::string folder = store_folder(g.store, print);
        Note note;
        prints.push_back(print);
        if (note_read(folder, &note)) { accept(s, folder, note); continue; }
        tasks.emplace_back();
        tasks.back().source = std::move(s), tasks.back().folder = folder;
    }
    if (!may_work) {
        for (const Task& t : tasks) refuse(t.source);
        return tasks.empty() ? PREPARE_READY : PREPARE_MISSING;
    }
    if (std::find(prints.begin(), prints.end(), 0) == prints.end()) store_clean(g.store, prints);
    if (tasks.empty()) return PREPARE_READY;
    if (!store_ready(g.store)) return g.hooks.notice(("Could not write to " + g.store).c_str()), PREPARE_BAD;
    return work(&tasks) ? PREPARE_READY : PREPARE_BAD;
}

}

void prepare_begin(const PrepareHooks* hooks, const char* store) {
    g = {};
    g.hooks = *hooks, g.store = store;
}

PrepareState prepare_look(const char* const* roots, int count, int may_work) {
    try {
        const std::vector<File> files = look(std::vector<std::string>(roots, roots + count));
        const uint64_t stamp = stamp_of(files);
        if (g.finished && stamp == g.done) return PREPARE_SAME;
        const bool quiet = g.looked && stamp == g.last;
        g.looked = true, g.last = stamp;
        if (may_work && !quiet && !files.empty()) return PREPARE_WAIT;
        const PrepareState state = look_at(files, may_work);
        g.finished = state != PREPARE_MISSING, g.done = stamp;
        return state;
    } catch (const std::exception& e) {
        g.hooks.say(e.what());
        return PREPARE_BAD;
    }
}

const char* prepare_folder(int i, int* over) {
    if (i < 0 || static_cast<size_t>(i) >= g.ready.size()) return nullptr;
    return *over = g.ready[static_cast<size_t>(i)].over, g.ready[static_cast<size_t>(i)].folder.c_str();
}
int prepare_refused(const char* path) { return g.refused.count(path) > 0; }
