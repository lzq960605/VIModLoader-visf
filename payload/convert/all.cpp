#include "all.h"

#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <exception>
#include <thread>

#include "body.h"
#include "find.h"

namespace convert {
namespace {

using Clock = std::chrono::steady_clock;
constexpr uint32_t kMagic = 0x38435352, kPlain = 0x1F62;
constexpr size_t kWrite = 8 << 20, kHead = 16, kSmall = 8 << 20;
constexpr char kEnd[] = ".pft";

bool write_whole(int fd, const void* from, size_t n) {
    for (const uint8_t* p = static_cast<const uint8_t*>(from); n;) {
        const ssize_t put = write(fd, p, std::min(n, kWrite));
        if (put <= 0) return false;
        p += put, n -= static_cast<size_t>(put);
    }
    return true;
}
Why save(const std::string& path, uint32_t sysinfo, uint32_t gfxinfo, const Bytes& body) {
    const std::string tmp = path + ".new";
    const uint32_t head[4] = {kMagic, kPlain, sysinfo, gfxinfo};
    const int fd = open(tmp.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0666);
    if (fd < 0) return "a file could not be created";
    const bool whole = write_whole(fd, head, sizeof head) && write_whole(fd, body.data(), body.size());
    if (close(fd) || !whole || rename(tmp.c_str(), path.c_str())) return unlink(tmp.c_str()), "a file could not be written";
    return nullptr;
}

Why load_file(const std::string& path, uint32_t head[4], Bytes* body) {
    const int fd = open(path.c_str(), O_RDONLY);
    bool good = fd >= 0 && read(fd, head, kHead) == static_cast<ssize_t>(kHead) && head[0] == kMagic;
    if (good) body->resize(size_t{head[2] & kSize} + (head[3] & kSize));
    for (size_t at = 0; good && at < body->size();) {
        const ssize_t got = read(fd, body->data() + at, std::min(body->size() - at, kWrite));
        good = got > 0, at += good ? static_cast<size_t>(got) : 0;
    }
    if (fd >= 0) close(fd);
    return good ? nullptr : "a file could not be read";
}

class Gate {
public:
    explicit Gate(size_t budget) : budget_(budget) {}
    void enter(size_t cost) {
        std::unique_lock<std::mutex> lock(turn_);
        room_.wait(lock, [&] { return !used_ || used_ + cost <= budget_; });
        used_ += cost;
    }
    void leave(size_t cost) {
        { const std::lock_guard<std::mutex> lock(turn_); used_ -= cost; }
        room_.notify_all();
    }
private:
    std::mutex turn_;
    std::condition_variable room_;
    size_t budget_, used_ = 0;
};
struct Worker {
    const Job& job;
    Bytes scratch, body;
    std::string name;
    double spent[3] = {};
    uint64_t written = 0;
    Did did = Did::Failed;
    Why one(const Item& item) {
        const auto start = Clock::now();
        uint32_t head[4] = {kMagic, kPlain, 0, 0};
        name.clear(), written = 0, did = Did::Failed;
        if (item.pack) {
            head[2] = item.entry->sysinfo, head[3] = item.entry->gfxinfo;
            if (Why why = body_of(*item.pack, *item.entry, &scratch, &body)) return why;
            name = name_of(body);
            if (name.empty()) return "it does not say its name";
        } else {
            name = base_name(item.path), name.resize(name.size() - std::min(name.size(), sizeof kEnd - 1));
            if (Why why = load_file(item.path, head, &body)) return did = Did::Broken, why;
        }
        Bytes().swap(scratch);
        const auto opened = Clock::now();
        spent[0] += std::chrono::duration<double>(opened - start).count();
        Changed done;
        if (Why why = model(body, head[2], head[3], &done)) return why;
        const auto mended = Clock::now();
        spent[1] += std::chrono::duration<double>(mended - opened).count();
        if (!item.pack && !done.meshes && !done.vertices && done.gfxinfo == head[3] && !item.path.compare(0, job.home.size(), job.home)) return did = Did::Same, nullptr;
        const Why why = job.folder.empty() ? nullptr : save(job.folder + "/" + name + kEnd, head[2], done.gfxinfo, body);
        spent[2] += std::chrono::duration<double>(Clock::now() - mended).count();
        if (why) return did = Did::Broken, why;
        return did = Did::Written, written = kHead + body.size(), nullptr;
    }
    void forget() { Bytes().swap(scratch), Bytes().swap(body); }
};

}

size_t cost_of(const Item& item) { return static_cast<size_t>(item.size) * 2 + kSmall; }

std::vector<Item> models_of(const Pack& pack) {
    std::vector<Item> out;
    for (const Entry& e : pack.entries) if (e.type == kModel) out.push_back({&pack, &e, {}, uint64_t{e.sysinfo & kSize} + (e.gfxinfo & kSize)});
    return out;
}

Outcome convert_all(const std::vector<Item>& items, const Job& job) {
    const auto start = Clock::now();
    std::atomic<size_t> next{0};
    std::mutex turn;
    Gate gate(job.budget);
    Outcome out = {items.size(), 0, 0, 0, 0, 0, 0};
    const auto work = [&] {
        Worker w = {job, {}, {}, {}, {}, 0, Did::Failed};
        for (size_t i; (i = next++) < items.size();) {
            const size_t cost = cost_of(items[i]);
            Why why;
            gate.enter(cost);
            try {
                why = w.one(items[i]);
            } catch (const std::exception&) {
                why = "out of memory", w.did = Did::Broken;
            }
            const double bytes = static_cast<double>(w.body.size());
            w.forget(), gate.leave(cost);
            const std::lock_guard<std::mutex> lock(turn);
            out.bytes += bytes, out.failed += !!why;
            if (job.told) job.told(job.who, items[i], w.name, w.did, w.written, why);
        }
        const std::lock_guard<std::mutex> lock(turn);
        out.inflating += w.spent[0], out.mending += w.spent[1], out.writing += w.spent[2];
    };
    std::vector<std::thread> threads;
    try {
        for (int t = 1; t < job.threads; t++) threads.emplace_back(work);
    } catch (const std::exception&) {}
    work();
    for (auto& t : threads) t.join();
    out.seconds = std::chrono::duration<double>(Clock::now() - start).count();
    return out;
}

}
