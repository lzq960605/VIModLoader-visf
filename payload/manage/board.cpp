#include "board.h"

#include <string.h>

#include "../screen/screen_text.h"
#include "rules.h"

namespace manage {
namespace {

constexpr struct { const char* word; Verb verb; bool replace; } kWords[] = {
    {"look", Verb::Look, false}, {"on", Verb::On, false}, {"off", Verb::Off, false}, {"install", Verb::Install, false},
    {"replace", Verb::Install, true}, {"delete", Verb::Delete, false}, {"reset", Verb::Reset, false}, {"stop", Verb::Stop, false}};

const char* kind_name(Kind k) { return k == Kind::Code ? "code" : k == Kind::Models ? "models" : k == Kind::Archive ? "zip" : "other"; }

std::string row_json(const Row& r) {
    const Unit& u = r.unit;
    const std::string file = u.kind == Kind::Archive ? u.pieces[0] : "";
    return "{\"id\":" + std::to_string(u.id) + ",\"name\":" + quoted(u.name) + ",\"kind\":\"" + kind_name(u.kind) + "\",\"size\":" + std::to_string(u.size) + ",\"version\":" + quoted(u.version) +
           ",\"on\":" + (u.on ? "1" : "0") + ",\"live\":" + (u.live ? "1" : "0") + ",\"unzip\":" + (u.zip.empty() ? "0" : "1") + ",\"saved\":" + (u.saved ? "1" : "0") +
           ",\"have\":" + quoted(r.have) + ",\"target\":" + quoted(u.target) + ",\"why\":" + quoted(u.why ? u.why : "") + ",\"what\":" + quoted(u.what) + "}";
}
std::string rows_json(const std::vector<Row>& rows) {
    std::string out = "[";
    for (const Row& r : rows) out += (out.size() > 1 ? "," : "") + row_json(r);
    return out + "]";
}

}

const char* verb_name(Verb v) {
    for (const auto& w : kWords) if (w.verb == v) return w.word;
    return "";
}

bool read_order(const char* text, size_t size, Order* out) {
    const char* const gap = static_cast<const char*>(memchr(text, ' ', size));
    if (!gap) return false;
    const std::string word(text, static_cast<size_t>(gap - text)), digits(gap + 1, size - word.size() - 1);
    if (digits.empty() || digits.size() > 9 || digits.find_first_not_of("0123456789") != std::string::npos) return false;
    for (const auto& w : kWords) if (word == w.word) return *out = {w.verb, static_cast<uint32_t>(std::stoul(digits)), w.replace}, true;
    return false;
}

std::string quoted(const std::string& s) {
    std::string room(s.size() * JSON_WORST + 2, 0);
    Text t = {&room[0], 0, room.size()};
    put_text(&t, s.c_str(), s.size());
    room.resize(t.used);
    return room;
}

bool rules_is_log(const std::string& name) { return rules_ends(name.c_str(), ".log"); }

const Row* Board::find(uint32_t id) const {
    for (const std::vector<Row>* const list : {&mods, &usb}) for (const Row& r : *list) if (r.unit.id == id) return &r;
    return nullptr;
}

std::string Board::json(const char* busy, const Meter& meter, unsigned long long changes) const {
    return "{\"rev\":" + std::to_string(changes) + ",\"ready\":" + (ready ? "1" : "0") + ",\"busy\":" + quoted(busy ? busy : "") + ",\"free\":" + std::to_string(free) +
           ",\"drives\":" + std::to_string(drives) + ",\"mods\":" + rows_json(mods) + ",\"usb\":" + rows_json(usb) + ",\"op\":{\"n\":" + std::to_string(op.number) +
           ",\"verb\":" + quoted(op.verb) + ",\"name\":" + quoted(op.name) + ",\"id\":" + std::to_string(op.id) + ",\"stage\":" + quoted(op.stage) +
           ",\"done\":" + std::to_string(meter.done.load()) + ",\"total\":" + std::to_string(meter.total.load()) + ",\"why\":" + quoted(op.why) + ",\"what\":" + quoted(op.what) + "}}";
}

}
