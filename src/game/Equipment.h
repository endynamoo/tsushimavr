#pragma once

// Equipment persistence (equipment.txt, docs/EQUIPMENT-PERSISTENCE.md): what Jin had and where,
// recorded per game save, applied when that save is loaded. No game or Windows code here, so it
// is tested on its own (equipment_selftest); the hooks, the files' places and the apply are
// EquipmentGame.cpp.
//
// The owner, 2026-12-09: "the save must read and note what equipment we have at the time, with
// counts and everything, so we don't load with a sword when we didn't have one ... not make stuff
// up, not glitch, not get lost when you quit and come back ... If you threw your tanto somewhere
// in the world, track that position, and whenever Jin comes by, render it where it was. Not
// tanto-specific: weapon-specific".
//
// The key of a record is the save's own bytes (FNV-1a 64 of the file the game wrote, the same
// bytes it reads back), not the slot's name: the autosave is rotated into backup_NN by a move,
// and a save carried from Documents keeps its bytes. A save the mod never wrote has no record:
// nothing is guessed, the game's own gear stands.

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <system_error>
#include <vector>

namespace tsv::equipment {

inline constexpr int kFormat = 1;
inline constexpr char kHeader[] = "tsushimavr-equipment";
inline constexpr wchar_t kSwitchFile[] = L"equipment.txt";
inline constexpr wchar_t kFolderName[] = L"TsushimaVR Equipment";
inline constexpr wchar_t kIndexFile[] = L"slots.index";
inline constexpr wchar_t kLiveFile[] = L"live.equip";
inline constexpr wchar_t kRecordExt[] = L".equip";
inline constexpr size_t kKeepNewest = 200;  // records kept besides those the index names
inline constexpr int kMostCarried = 16;     // pending things carried forward, at most

// --- Hashes ----------------------------------------------------------------------------------

inline constexpr uint64_t kFnv64Start = 0xCBF29CE484222325ull;
inline uint64_t Fnv64(const void* data, size_t size, uint64_t h = kFnv64Start) {
    const auto* p = static_cast<const uint8_t*>(data);
    for (size_t i = 0; i < size; ++i) {
        h ^= p[i];
        h *= 0x100000001B3ull;
    }
    return h;
}

// How many of the `got` bytes a read handed back are the save. The game reads into one 555008-byte
// buffer and reports all of it, zeros after the file's end; the file's own length is its second
// 32-bit word (`lengthWord`). Without this a save's key at the load was never its key at the write
// (bouts to 409: 0 of 113 found, and 78 of 78 differed by exactly those zeros). A length that makes
// no sense: all of it, as before.
inline uint64_t SaveBytes(uint32_t lengthWord, uint64_t got) {
    return lengthWord > 8 && lengthWord <= got ? lengthWord : got;
}

inline uint32_t Fnv32(const std::string& s) {
    uint32_t h = 0x811C9DC5u;
    for (const char c : s) {
        h ^= static_cast<uint8_t>(c);
        h *= 0x01000193u;
    }
    return h;
}

inline std::string KeyText(uint64_t key) {
    char text[17];
    std::snprintf(text, sizeof(text), "%016llx", static_cast<unsigned long long>(key));
    return text;
}

inline bool ParseKey(const std::string& text, uint64_t* out) {
    if (text.size() != 16) return false;
    uint64_t v = 0;
    for (const char c : text) {
        int d = -1;
        if (c >= '0' && c <= '9') d = c - '0';
        else if (c >= 'a' && c <= 'f') d = c - 'a' + 10;
        else if (c >= 'A' && c <= 'F') d = c - 'A' + 10;
        if (d < 0) return false;
        v = v * 16 + static_cast<uint64_t>(d);
    }
    *out = v;
    return true;
}

// --- The switch: equipment.txt ---------------------------------------------------------------

enum class Mode : uint8_t { On, Probe, Off };

inline const char* ModeName(Mode m) {
    switch (m) {
        case Mode::On: return "on";
        case Mode::Probe: return "probe (recorded and logged, nothing applied)";
        case Mode::Off: return "off";
    }
    return "?";
}

struct Config {
    Mode mode = Mode::On;
    float radius = 10000.0f;  // cm: a thing in the world is put back when Jin is this near
    float pickup = 250.0f;    // cm: the katana's interim pick-up by walking to where it lay
    int timer = 30;           // s between live.equip writes (0: none)
    int unknown = 0;          // words not understood
};

inline Config Parse(bool present, const std::string& text) {
    Config c;
    if (!present) return c;
    std::vector<std::string> words;
    std::string w;
    for (size_t i = 0; i <= text.size(); ++i) {
        const char ch = i < text.size() ? text[i] : ' ';
        if (ch == ' ' || ch == '\t' || ch == '\r' || ch == '\n' || ch == ',') {
            if (!w.empty()) words.push_back(w);
            w.clear();
        } else if (ch == '#') {
            while (i < text.size() && text[i] != '\n') ++i;
            if (!w.empty()) words.push_back(w);
            w.clear();
        } else {
            w += static_cast<char>(ch >= 'A' && ch <= 'Z' ? ch - 'A' + 'a' : ch);
        }
    }
    const auto number = [&](size_t i, float lo, float hi, float* out) {
        if (i + 1 >= words.size()) return false;
        char* end = nullptr;
        const float v = std::strtof(words[i + 1].c_str(), &end);
        if (!end || *end || !std::isfinite(v) || v < lo || v > hi) return false;
        *out = v;
        return true;
    };
    for (size_t i = 0; i < words.size(); ++i) {
        const std::string& x = words[i];
        float v = 0.0f;
        if (x == "on") c.mode = Mode::On;
        else if (x == "off") c.mode = Mode::Off;
        else if (x == "probe") c.mode = Mode::Probe;
        else if (x == "radius" && number(i, 5.0f, 2000.0f, &v)) { c.radius = v * 100.0f; ++i; }
        else if (x == "pickup" && number(i, 0.5f, 50.0f, &v)) { c.pickup = v * 100.0f; ++i; }
        else if (x == "timer" && number(i, 0.0f, 3600.0f, &v)) { c.timer = static_cast<int>(v); ++i; }
        else ++c.unknown;
    }
    return c;
}

// --- The kinds (data: a new weapon is a row) -------------------------------------------------

enum class Class : uint8_t { Blade, Holder, Polearm, Fist, Wrist, Heavy };

// How a thing of the kind comes back after a load.
enum class Restore : uint8_t {
    Kit,       // Jin's own (the katana, the tanto): owned or not through the arms kit
    GameGives, // the game gives it back on a load (the scabbard, the sheath): logged only
    Carried,   // not restorable yet (an enemy's weapon: its game object is gone): kept pending
};

enum Mount : uint32_t {
    kHip = 1u,
    kBack = 2u,
    kWristLeft = 4u,
    kWristRight = 8u,
    kHand = 16u,
};

struct KindDef {
    const char* id;
    const char* name;  // for the log
    Class cls;
    Restore restore;
    uint32_t mounts;
    uint64_t ownId;  // a fixed instance id for Jin's own unique ones (0: from the record's next)
};

inline constexpr KindDef kKinds[] = {
    {"katana", "the katana", Class::Blade, Restore::Kit, kHip | kHand, 1},
    {"katana_scabbard", "the katana's scabbard", Class::Holder, Restore::GameGives, kHip | kHand, 2},
    {"tanto", "the tanto", Class::Blade, Restore::Kit, kHip | kHand, 3},
    {"tanto_sheath", "the tanto's sheath", Class::Holder, Restore::GameGives, kHip | kHand, 4},
    {"enemy_sword", "an enemy's sword", Class::Blade, Restore::Carried, kHand | kBack, 0},
    // back_slot.txt (BackSlot.h EquipKind): a mace or an axe on the back, a shield on it too (until
    // 2026-12-17 on the left forearm: an old record's `wrist_left` is read as the back, Read).
    {"enemy_heavy", "an enemy's heavy weapon", Class::Heavy, Restore::Carried, kHand | kBack, 0},
    {"enemy_shield", "an enemy's shield", Class::Holder, Restore::Carried, kHand | kBack, 0},
    {"enemy_spear", "an enemy's spear", Class::Polearm, Restore::Carried, kHand | kBack, 0},
    {"spear", "a spear", Class::Polearm, Restore::Carried, kBack | kHand, 0},
    {"fist_weapon", "a hand-to-hand weapon", Class::Fist, Restore::Carried, kHand, 0},
    {"wrist_ballista", "a wrist-mounted ballista", Class::Wrist, Restore::Carried, kWristLeft | kWristRight, 0},
    {"wrist_blade", "a wrist-mounted blade", Class::Wrist, Restore::Carried, kWristLeft | kWristRight, 0},
    {"great_sword", "a great sword", Class::Heavy, Restore::Carried, kBack | kHand, 0},
};
inline constexpr int kKindCount = static_cast<int>(sizeof(kKinds) / sizeof(kKinds[0]));

inline const KindDef* FindKind(const std::string& id) {
    for (const KindDef& k : kKinds) {
        if (id == k.id) return &k;
    }
    return nullptr;
}

inline const char* KindName(const std::string& id) {
    const KindDef* k = FindKind(id);
    return k ? k->name : "a kind this build does not know";
}

inline const char* MountText(uint32_t m) {
    switch (m) {
        case kHip: return "hip";
        case kBack: return "back";
        case kWristLeft: return "wrist_left";
        case kWristRight: return "wrist_right";
        case kHand: return "hand";
    }
    return "";
}

inline uint32_t MountOf(const std::string& t) {
    for (const uint32_t m : {kHip, kBack, kWristLeft, kWristRight, kHand}) {
        if (t == MountText(m)) return m;
    }
    return 0;
}

// --- An instance and where it is ---------------------------------------------------------------

enum class Place : uint8_t { Unknown, Mounted, Hand, World, Flying, Pending };

inline const char* PlaceText(Place p) {
    switch (p) {
        case Place::Unknown: return "unknown";
        case Place::Mounted: return "mounted";
        case Place::Hand: return "hand";
        case Place::World: return "world";
        case Place::Flying: return "flying";
        case Place::Pending: return "pending";
    }
    return "unknown";
}

inline bool PlaceOf(const std::string& t, Place* out) {
    for (const Place p : {Place::Unknown, Place::Mounted, Place::Hand, Place::World, Place::Flying,
                          Place::Pending}) {
        if (t == PlaceText(p)) {
            *out = p;
            return true;
        }
    }
    return false;
}

// In the world (a frame, the world's rows as the mod keeps them, cm).
inline bool InWorld(Place p) { return p == Place::World || p == Place::Flying; }

struct Instance {
    uint64_t id = 0;
    std::string kind;
    std::string source = "own";  // own, enemy, gear
    int32_t tag = 0;             // enemy: the game's weapon type (7 katana, 8 and 9 sabers, 49)
    Place place = Place::Unknown;
    uint32_t mount = 0;          // Mounted: kHip ...
    int side = -1;               // Hand: 0 left, 1 right (the mod's dualwield sides)
    int grip = 0;                // Hand: 0 forward, 1 reverse
    float m[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};  // World / Flying
    bool stuck = false;
    float depth = 0.0f;
    int surface = -1;
    Place was = Place::Unknown;  // Pending: where it was when it became pending
    std::string extra;           // keys this build does not know, kept as they were
};

struct Count {
    std::string name;
    int value = 0;
};

struct Record {
    int format = kFormat;
    uint64_t key = 0;
    std::string slot;
    std::string source = "save";  // save, timer
    std::string time;
    std::string mode = "normal";  // or no_katana: the dev switch was on (the truth is kept)
    bool jinKnown = false;
    float jin[3] = {};
    uint64_t next = 5;  // the next instance id (1..4: Jin's own)
    std::vector<Instance> items;
    std::vector<Count> counts;
    std::vector<std::string> unknownLines;  // a newer build's lines, kept
};

inline const Instance* FindItem(const Record& r, const char* kind) {
    for (const Instance& i : r.items) {
        if (i.kind == kind) return &i;
    }
    return nullptr;
}

// --- The text ----------------------------------------------------------------------------------

namespace detail {

inline std::string Escape(const std::string& s) {
    std::string out;
    for (const char c : s) {
        const auto u = static_cast<uint8_t>(c);
        if (u <= ' ' || c == '=' || c == '%' || u >= 0x7F) {
            char hex[4];
            std::snprintf(hex, sizeof(hex), "%%%02X", u);
            out += hex;
        } else {
            out += c;
        }
    }
    return out.empty() ? std::string("%00") : out;
}

inline std::string Unescape(const std::string& s) {
    if (s == "%00") return {};
    const auto hex = [](char c) {
        return c >= '0' && c <= '9'   ? c - '0'
               : c >= 'A' && c <= 'F' ? c - 'A' + 10
               : c >= 'a' && c <= 'f' ? c - 'a' + 10
                                      : -1;
    };
    std::string out;
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] == '%' && i + 2 < s.size()) {
            const int a = hex(s[i + 1]), b = hex(s[i + 2]);
            if (a >= 0 && b >= 0) {
                out += static_cast<char>(a * 16 + b);
                i += 2;
                continue;
            }
        }
        out += s[i];
    }
    return out;
}

inline std::string Num(float v) {
    char t[32];
    std::snprintf(t, sizeof(t), "%.9g", std::isfinite(v) ? v : 0.0f);
    return t;
}

inline bool ToFloat(const std::string& s, float* out) {
    if (s.empty()) return false;
    char* end = nullptr;
    const float v = std::strtof(s.c_str(), &end);
    if (!end || *end || !std::isfinite(v)) return false;
    *out = v;
    return true;
}

inline bool ToInt(const std::string& s, long long* out) {
    if (s.empty()) return false;
    char* end = nullptr;
    const long long v = std::strtoll(s.c_str(), &end, 10);
    if (!end || *end) return false;
    *out = v;
    return true;
}

inline std::vector<std::string> Split(const std::string& line, char by) {
    std::vector<std::string> out;
    std::string w;
    for (const char c : line) {
        if (c == by) {
            if (!w.empty()) out.push_back(w);
            w.clear();
        } else {
            w += c;
        }
    }
    if (!w.empty()) out.push_back(w);
    return out;
}

inline std::string ItemLine(const Instance& i) {
    std::string s = "item id=" + std::to_string(i.id) + " kind=" + Escape(i.kind) +
                    " source=" + Escape(i.source);
    if (i.tag) s += " tag=" + std::to_string(i.tag);
    s += std::string(" place=") + PlaceText(i.place);
    if (i.place == Place::Pending) s += std::string(" was=") + PlaceText(i.was);
    if (i.mount) s += std::string(" mount=") + MountText(i.mount);
    if (i.side >= 0) s += std::string(" side=") + (i.side == 0 ? "left" : "right");
    if (i.place == Place::Hand || i.grip) s += std::string(" grip=") + (i.grip ? "reverse" : "forward");
    if (InWorld(i.place) || InWorld(i.was)) {
        s += " m=";
        for (int k = 0; k < 16; ++k) s += (k ? "," : "") + Num(i.m[k]);
        if (i.stuck) s += " stuck=1 depth=" + Num(i.depth);
        if (i.surface >= 0) s += " surface=" + std::to_string(i.surface);
    }
    if (!i.extra.empty()) s += " " + i.extra;
    return s;
}

inline bool ParseItem(const std::vector<std::string>& words, Instance* out, std::string* why) {
    Instance i;
    bool haveId = false, haveKind = false, havePlace = false;
    for (size_t w = 1; w < words.size(); ++w) {
        const size_t eq = words[w].find('=');
        if (eq == std::string::npos || eq == 0) {
            *why = "an item's word without '=': " + words[w];
            return false;
        }
        const std::string k = words[w].substr(0, eq), v = words[w].substr(eq + 1);
        long long n = 0;
        if (k == "id") {
            if (!ToInt(v, &n) || n <= 0) { *why = "a bad id: " + v; return false; }
            i.id = static_cast<uint64_t>(n);
            haveId = true;
        } else if (k == "kind") {
            i.kind = Unescape(v);
            haveKind = !i.kind.empty();
        } else if (k == "source") {
            i.source = Unescape(v);
        } else if (k == "tag") {
            if (!ToInt(v, &n)) { *why = "a bad tag: " + v; return false; }
            i.tag = static_cast<int32_t>(n);
        } else if (k == "place") {
            if (!PlaceOf(v, &i.place)) { *why = "a bad place: " + v; return false; }
            havePlace = true;
        } else if (k == "was") {
            if (!PlaceOf(v, &i.was)) { *why = "a bad was: " + v; return false; }
        } else if (k == "mount") {
            i.mount = MountOf(v);
            if (!i.mount) { *why = "a bad mount: " + v; return false; }
        } else if (k == "side") {
            if (v != "left" && v != "right") { *why = "a bad side: " + v; return false; }
            i.side = v == "left" ? 0 : 1;
        } else if (k == "grip") {
            if (v != "forward" && v != "reverse") { *why = "a bad grip: " + v; return false; }
            i.grip = v == "reverse" ? 1 : 0;
        } else if (k == "m") {
            const std::vector<std::string> parts = Split(v, ',');
            if (parts.size() != 16) { *why = "a frame without 16 numbers"; return false; }
            for (int j = 0; j < 16; ++j) {
                if (!ToFloat(parts[j], &i.m[j])) { *why = "a bad number in a frame: " + parts[j]; return false; }
            }
        } else if (k == "stuck") {
            i.stuck = v == "1";
        } else if (k == "depth") {
            if (!ToFloat(v, &i.depth)) { *why = "a bad depth: " + v; return false; }
        } else if (k == "surface") {
            if (!ToInt(v, &n)) { *why = "a bad surface: " + v; return false; }
            i.surface = static_cast<int>(n);
        } else {
            i.extra += (i.extra.empty() ? "" : " ") + words[w];
        }
    }
    if (!haveId || !haveKind || !havePlace) {
        *why = "an item without its id, kind or place";
        return false;
    }
    *out = i;
    return true;
}

}  // namespace detail

// The record's text, its last line the checksum of everything before it.
inline std::string Write(const Record& r) {
    std::string s = std::string(kHeader) + " " + std::to_string(r.format) + "\n";
    s += "key " + KeyText(r.key) + "\n";
    s += "slot " + detail::Escape(r.slot) + "\n";
    s += "source " + detail::Escape(r.source) + "\n";
    s += "time " + detail::Escape(r.time) + "\n";
    s += "mode " + detail::Escape(r.mode) + "\n";
    if (r.jinKnown) {
        s += "jin " + detail::Num(r.jin[0]) + " " + detail::Num(r.jin[1]) + " " + detail::Num(r.jin[2]) + "\n";
    }
    s += "next " + std::to_string(r.next) + "\n";
    for (const Instance& i : r.items) s += detail::ItemLine(i) + "\n";
    for (const Count& c : r.counts) s += "count " + detail::Escape(c.name) + " " + std::to_string(c.value) + "\n";
    for (const std::string& u : r.unknownLines) s += u + "\n";
    char end[32];
    std::snprintf(end, sizeof(end), "end %08x\n", Fnv32(s));
    return s + end;
}

// Strict: anything wrong refuses the whole record (`why`), never half of it.
inline bool Read(const std::string& text, Record* out, std::string* why) {
    std::string unused;
    if (!why) why = &unused;
    if (text.empty()) {
        *why = "empty";
        return false;
    }
    if (text.back() != '\n') {
        *why = "cut short (no last line)";
        return false;
    }
    const size_t last = text.rfind('\n', text.size() - 2);
    const size_t endAt = last == std::string::npos ? 0 : last + 1;
    const std::string endLine = text.substr(endAt, text.size() - 1 - endAt);
    if (endLine.size() != 12 || endLine.compare(0, 4, "end ") != 0) {
        *why = "cut short (no end line)";
        return false;
    }
    const std::string body = text.substr(0, endAt);
    char want[16];
    std::snprintf(want, sizeof(want), "%08x", Fnv32(body));
    if (endLine.substr(4) != want) {
        *why = "its checksum does not match (changed or damaged)";
        return false;
    }
    Record r;
    r.next = 1;
    bool header = false, haveKey = false;
    size_t at = 0;
    while (at < body.size()) {
        size_t nl = body.find('\n', at);
        if (nl == std::string::npos) nl = body.size();
        std::string line = body.substr(at, nl - at);
        at = nl + 1;
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty()) continue;
        const std::vector<std::string> words = detail::Split(line, ' ');
        if (words.empty()) continue;
        const std::string& k = words[0];
        long long n = 0;
        if (!header) {
            if (k != kHeader || words.size() != 2 || !detail::ToInt(words[1], &n)) {
                *why = "not an equipment record";
                return false;
            }
            if (n < 1 || n > kFormat) {
                *why = "format " + words[1] + " (this build reads up to " + std::to_string(kFormat) + ")";
                return false;
            }
            r.format = static_cast<int>(n);
            header = true;
        } else if (k == "key" && words.size() == 2) {
            if (!ParseKey(words[1], &r.key)) { *why = "a bad key"; return false; }
            haveKey = true;
        } else if (k == "slot" && words.size() == 2) {
            r.slot = detail::Unescape(words[1]);
        } else if (k == "source" && words.size() == 2) {
            r.source = detail::Unescape(words[1]);
        } else if (k == "time" && words.size() == 2) {
            r.time = detail::Unescape(words[1]);
        } else if (k == "mode" && words.size() == 2) {
            r.mode = detail::Unescape(words[1]);
        } else if (k == "jin" && words.size() == 4) {
            for (int i = 0; i < 3; ++i) {
                if (!detail::ToFloat(words[1 + i], &r.jin[i])) { *why = "a bad place for Jin"; return false; }
            }
            r.jinKnown = true;
        } else if (k == "next" && words.size() == 2) {
            if (!detail::ToInt(words[1], &n) || n < 1) { *why = "a bad next id"; return false; }
            r.next = static_cast<uint64_t>(n);
        } else if (k == "item") {
            Instance i;
            if (!detail::ParseItem(words, &i, why)) return false;
            for (const Instance& o : r.items) {
                if (o.id == i.id) { *why = "two items with id " + std::to_string(i.id); return false; }
            }
            if (i.kind == "enemy_shield" && i.place == Place::Mounted && i.mount == kWristLeft) {
                i.mount = kBack;  // stowed on the forearm by a build before 2026-12-17
            }
            r.items.push_back(i);
        } else if (k == "count" && words.size() == 3) {
            Count c;
            c.name = detail::Unescape(words[1]);
            if (!detail::ToInt(words[2], &n)) { *why = "a bad count"; return false; }
            c.value = static_cast<int>(n);
            r.counts.push_back(c);
        } else {
            r.unknownLines.push_back(line);  // a newer build's: kept
        }
    }
    if (!header || !haveKey) {
        *why = "no header or key";
        return false;
    }
    for (const Instance& i : r.items) {
        if (i.id >= r.next) r.next = i.id + 1;
    }
    if (r.next < 5) r.next = 5;
    *out = r;
    return true;
}

// --- Files (std::filesystem only: tested on its own) -----------------------------------------

inline bool ReadText(const std::filesystem::path& path, std::string* out) {
    std::ifstream f(path, std::ios::binary);
    if (!f) return false;
    out->assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
    return true;
}

// Written whole to `<path>.tmp`, read back, then renamed over `path` (MoveFileExW with replace on
// Windows): a crash leaves the old file or the new, never half of one.
inline bool WriteAtomic(const std::filesystem::path& path, const std::string& text, std::string* why) {
    std::string unused;
    if (!why) why = &unused;
    std::error_code ec;
    std::filesystem::create_directories(path.parent_path(), ec);
    std::filesystem::path tmp = path;
    tmp += ".tmp";
    {
        std::ofstream f(tmp, std::ios::binary | std::ios::trunc);
        if (!f) {
            *why = "could not open the temp file";
            return false;
        }
        f.write(text.data(), static_cast<std::streamsize>(text.size()));
        f.flush();
        if (!f) {
            *why = "could not write the temp file";
            return false;
        }
    }
    std::string back;
    if (!ReadText(tmp, &back) || back != text) {
        std::filesystem::remove(tmp, ec);
        *why = "the temp file did not read back the same";
        return false;
    }
    std::filesystem::rename(tmp, path, ec);
    if (ec) {
        std::filesystem::remove(tmp, ec);
        *why = "could not rename the temp file into place";
        return false;
    }
    return true;
}

// --- Slots and the index ---------------------------------------------------------------------

// A game save slot's file name (auto.sav, backup_00.sav, manual_0001.sav ...): not user.sav (the
// options), no folders.
inline bool IsSlot(const std::string& name) {
    if (name.size() < 5 || name.size() > 64) return false;
    std::string low;
    for (const char c : name) {
        if (c == '\\' || c == '/' || c == ':' || static_cast<uint8_t>(c) < ' ') return false;
        low += static_cast<char>(c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c);
    }
    return low.compare(low.size() - 4, 4, ".sav") == 0 && low != "user.sav";
}

inline std::wstring RecordName(uint64_t key) {
    const std::string k = KeyText(key);
    return std::wstring(k.begin(), k.end()) + kRecordExt;
}

struct SlotRow {
    std::string slot;
    uint64_t key = 0;
    std::string time;
};

struct SlotIndex {
    std::vector<SlotRow> rows;

    void Note(const std::string& slot, uint64_t key, const std::string& time) {
        for (SlotRow& r : rows) {
            if (r.slot == slot) {
                r.key = key;
                r.time = time;
                return;
            }
        }
        rows.push_back({slot, key, time});
    }
    const SlotRow* Of(const std::string& slot) const {
        for (const SlotRow& r : rows) {
            if (r.slot == slot) return &r;
        }
        return nullptr;
    }
    bool Names(uint64_t key) const {
        for (const SlotRow& r : rows) {
            if (r.key == key) return true;
        }
        return false;
    }
    std::string Text() const {
        std::string s;
        for (const SlotRow& r : rows) {
            s += detail::Escape(r.slot) + " " + KeyText(r.key) + " " + detail::Escape(r.time) + "\n";
        }
        return s;
    }
    // Lenient: a bad line is skipped (the index only names, it never decides a load).
    static SlotIndex Parse(const std::string& text) {
        SlotIndex x;
        for (const std::string& line : detail::Split(text, '\n')) {
            std::string l = line;
            if (!l.empty() && l.back() == '\r') l.pop_back();
            const std::vector<std::string> w = detail::Split(l, ' ');
            uint64_t key = 0;
            if (w.size() >= 2 && ParseKey(w[1], &key)) {
                x.Note(detail::Unescape(w[0]), key, w.size() >= 3 ? detail::Unescape(w[2]) : "");
            }
        }
        return x;
    }
};

// Which record files to remove: all but the `keep` newest and those the index names. `files`:
// (key, age order: larger is newer).
struct RecordFile {
    uint64_t key = 0;
    long long stamp = 0;
};

inline std::vector<uint64_t> ToPrune(std::vector<RecordFile> files, const SlotIndex& index, size_t keep) {
    for (size_t i = 1; i < files.size(); ++i) {  // newest first (insertion: few files)
        for (size_t j = i; j > 0 && files[j].stamp > files[j - 1].stamp; --j) {
            std::swap(files[j], files[j - 1]);
        }
    }
    std::vector<uint64_t> out;
    for (size_t i = keep; i < files.size(); ++i) {
        if (!index.Names(files[i].key)) out.push_back(files[i].key);
    }
    return out;
}

// --- What the game shows now (fed every image), and the record made of it ---------------------

struct Seen {
    bool known = false;  // the state was read this time (or lately)
    Place place = Place::Unknown;
    uint32_t mount = kHip;
    int side = -1;
    int grip = 0;
    float m[16] = {};
    bool stuck = false;
    float depth = 0.0f;
    int surface = -1;
};

struct Snapshot {
    Seen katana, scabbard, tanto, sheath;
    // An enemy's weapon in a hand (0 left, 1 right): its game type, 0 none.
    int32_t foreign[2] = {};
    int foreignGrip[2] = {};
    // back_slot.txt (BackSlot.h): the enemy weapons in the two slots (a weapon's, a shield's), each
    // its game type (0 none), its kind (BackSlot.h EquipKind) and where it hangs (kBack). Each is
    // its own item of the record, so one with both is read by any build.
    struct Slung {
        int32_t type = 0;
        const char* kind = "enemy_sword";
        uint32_t mount = kBack;
        int grip = 0;
    };
    Slung slung[2];
    bool jinKnown = false;
    float jin[3] = {};
    bool noKatanaMode = false;
    int counts[3] = {-1, -1, -1};  // kunai, sticky bomb, smoke bomb; -1 not read
};

inline constexpr const char* kCountNames[3] = {"kunai", "sticky_bomb", "smoke_bomb"};

inline Instance FromSeen(const char* kind, uint64_t id, const Seen& s) {
    Instance i;
    i.id = id;
    i.kind = kind;
    i.place = s.known ? s.place : Place::Unknown;
    if (i.place == Place::Mounted) i.mount = s.mount ? s.mount : kHip;
    if (i.place == Place::Hand) {
        i.side = s.side;
        i.grip = s.grip;
    }
    if (InWorld(i.place)) {
        std::memcpy(i.m, s.m, sizeof(i.m));
        i.stuck = s.stuck;
        i.depth = s.depth;
        i.surface = s.surface;
    }
    return i;
}

// The record of now: the snapshot's own things, except those still `pending` from the last load
// (a katana or tanto in the world Jin has not come back to is not "at the hip" because the belt
// hides it); then the carried ones (never dropped, at most kMostCarried) and the enemy weapons in
// the hands. `nextId` is the record's counter, kept across saves.
inline Record Build(const Snapshot& s, const std::vector<Instance>& pending, uint64_t nextId) {
    Record r;
    r.next = nextId < 5 ? 5 : nextId;
    r.mode = s.noKatanaMode ? "no_katana" : "normal";
    r.jinKnown = s.jinKnown;
    std::memcpy(r.jin, s.jin, sizeof(r.jin));
    const auto pendingOf = [&](const char* kind) -> const Instance* {
        for (const Instance& p : pending) {
            if (p.kind == kind) return &p;
        }
        return nullptr;
    };
    const struct {
        const char* kind;
        const Seen* seen;
    } own[4] = {{"katana", &s.katana}, {"katana_scabbard", &s.scabbard}, {"tanto", &s.tanto},
                {"tanto_sheath", &s.sheath}};
    for (const auto& o : own) {
        if (const Instance* p = pendingOf(o.kind)) {
            r.items.push_back(*p);
        } else {
            r.items.push_back(FromSeen(o.kind, FindKind(o.kind)->ownId, *o.seen));
        }
    }
    int carried = 0;
    for (const Instance& p : pending) {
        const KindDef* k = FindKind(p.kind);
        if (k && k->ownId) continue;  // above
        if (carried >= kMostCarried) break;
        r.items.push_back(p);
        ++carried;
        if (p.id >= r.next) r.next = p.id + 1;
    }
    for (int side = 0; side < 2; ++side) {
        if (!s.foreign[side]) continue;
        Instance i;
        i.id = r.next++;
        i.kind = "enemy_sword";
        i.source = "enemy";
        i.tag = s.foreign[side];
        i.place = Place::Hand;
        i.side = side;
        i.grip = s.foreignGrip[side];
        r.items.push_back(i);
    }
    for (const Snapshot::Slung& w : s.slung) {
        if (!w.type) continue;
        Instance i;
        i.id = r.next++;
        i.kind = w.kind && FindKind(w.kind) ? w.kind : "enemy_sword";
        i.source = "enemy";
        i.tag = w.type;
        i.place = Place::Mounted;
        i.mount = w.mount ? w.mount : kBack;
        i.grip = w.grip;
        r.items.push_back(i);
    }
    for (int k = 0; k < 3; ++k) {
        if (s.counts[k] >= 0) r.counts.push_back({kCountNames[k], s.counts[k]});
    }
    return r;
}

// back_slot.txt: an enemy's weapon or shield the record has on the back.
inline bool SlungEnemy(const Instance& i) {
    return i.source == "enemy" && i.place == Place::Mounted && i.mount == kBack;
}

// --- The plan for a load -------------------------------------------------------------------------

enum class Why : uint8_t { Record, NoRecord, Broken, NewGame };

inline const char* WhyName(Why w) {
    switch (w) {
        case Why::Record: return "its record";
        case Why::NoRecord: return "no record (a save from before, or not written by the mod)";
        case Why::Broken: return "a BROKEN record";
        case Why::NewGame: return "a new game";
    }
    return "?";
}

// What Jin has on him for the belt and the draw (arms::Kit): both, unless the record says not.
struct Owned {
    bool katana = true;
    bool tanto = true;
    bool operator==(const Owned& o) const { return katana == o.katana && tanto == o.tanto; }
    bool operator!=(const Owned& o) const { return !(*this == o); }
};

struct Plan {
    Why why = Why::NoRecord;
    Owned kit;
    // Jin's own things in the world, to put back when he comes near (the katana, the tanto).
    std::vector<Instance> world;
    // Not restorable by this build (an enemy's weapon, a kind not known yet): kept, written into
    // every later record as pending, never dropped.
    std::vector<Instance> carried;
    // back_slot.txt: the slot's weapon, not restorable (BackSlot.h CanRemake): dropped, logged.
    std::vector<Instance> slungLost;
    std::vector<std::string> notes;  // for the log, one line each
    uint64_t next = 5;
};

inline Instance AsPending(const Instance& i) {
    Instance p = i;
    if (p.place != Place::Pending) {
        p.was = p.place;
        p.place = Place::Pending;
    }
    return p;
}

// The katana and the tanto stay on him after a load, wherever the record has them: a katana lying in
// the world is not shown there (EQUIPMENT-PERSISTENCE.md 3.5), and the game saves as the onryō dies,
// so a sword dropped in that fight would be gone from the belt and nowhere to be seen.
inline void KeepOwnOnHim(Plan* p) {
    if (p->kit != Owned{}) p->notes.push_back("the katana and the tanto stay on him after a load");
    p->kit = Owned{};
    p->world.clear();  // only his own two are ever in it
}

// The decisions: a record, or none (then the game's own gear: the katana and the tanto on him,
// nothing pending). Pure, so each rule is tested.
inline Plan PlanApply(const Record* r, Why why) {
    Plan p;
    p.why = r ? Why::Record : why;
    if (!r) {
        p.notes.push_back(std::string("the game's own gear (") + WhyName(why) + "): the katana and the tanto on him");
        return p;
    }
    p.next = r->next;
    const auto own = [&](const char* kind, bool* owned) {
        const Instance* i = FindItem(*r, kind);
        if (!i) {
            *owned = false;
            p.notes.push_back(std::string(KindName(kind)) + ": NOT in the record: Jin does not have it");
            return;
        }
        const Place where = i->place == Place::Pending ? i->was : i->place;
        if (InWorld(where)) {
            *owned = false;
            Instance w = *i;
            if (w.place == Place::Pending) {
                w.place = w.was;
                w.was = Place::Unknown;
            }
            p.world.push_back(w);
            p.notes.push_back(std::string(KindName(kind)) + ": in the world" + (i->stuck ? " (stuck)" : "") +
                              ": not on him until he comes back to it");
            return;
        }
        *owned = true;  // mounted, in a hand (a load starts with it put away), or not known
        p.notes.push_back(std::string(KindName(kind)) + ": on him (" +
                          (where == Place::Hand ? "it was in a hand: put away" : PlaceText(where)) + ")");
    };
    own("katana", &p.kit.katana);
    own("tanto", &p.kit.tanto);
    for (const Instance& i : r->items) {
        const KindDef* k = FindKind(i.kind);
        if (k && k->ownId) {
            if (k->restore == Restore::GameGives) {
                const Place where = i.place == Place::Pending ? i.was : i.place;
                if (InWorld(where) || where == Place::Hand) {
                    p.notes.push_back(std::string(k->name) + ": was " + PlaceText(where) +
                                      ": the game gives it back on a load");
                }
            }
            continue;
        }
        if (SlungEnemy(i)) {
            // back_slot.txt (the owner, 2026-12-14): restored if its kind can be made again,
            // else logged and dropped. Its game object went with the load, and this build cannot
            // make one (BackSlot.h CanRemake): not carried into later records.
            p.slungLost.push_back(i);
            p.notes.push_back(std::string(KindName(i.kind)) + " (type " + std::to_string(i.tag) + ") was " +
                              "slung on the back" +
                              ": the game's weapon cannot be made again: DROPPED from the record");
            continue;
        }
        if (static_cast<int>(p.carried.size()) >= kMostCarried) {
            p.notes.push_back("more than " + std::to_string(kMostCarried) + " carried things: the rest not kept");
            break;
        }
        p.carried.push_back(AsPending(i));
        p.notes.push_back(std::string(KindName(i.kind)) + (i.tag ? " (type " + std::to_string(i.tag) + ")" : "") +
                          ": kept in the record, not restorable yet");
    }
    return p;
}

// --- Coming back to a thing in the world ---------------------------------------------------------

inline float DistanceTo(const Instance& i, const float jin[3]) {
    return std::hypot(i.m[12] - jin[0], i.m[13] - jin[1], i.m[14] - jin[2]);
}

// Whether a thing in the world is due to be put back: Jin within `radius` (cm).
inline bool Due(const Instance& i, const float jin[3], float radius) {
    if (!InWorld(i.place)) return false;
    const float d = DistanceTo(i, jin);
    return std::isfinite(d) && d <= radius;
}

// The katana's interim pick-up: Jin within `pickup` of where it lay, on the ground plane (a
// blade in a slope or a tree is reached from below or above).
inline bool WalkedTo(const Instance& i, const float jin[3], float pickup) {
    if (!InWorld(i.place)) return false;
    const float flat = std::hypot(i.m[12] - jin[0], i.m[13] - jin[1]);
    return std::isfinite(flat) && flat <= pickup && std::fabs(i.m[14] - jin[2]) <= 400.0f;
}

// One line of a record for the log ("the katana at the hip, the tanto in the world (stuck), 1
// carried; kunai 5").
inline std::string Describe(const Record& r) {
    std::string s;
    int carried = 0;
    for (const Instance& i : r.items) {
        const KindDef* k = FindKind(i.kind);
        if (!k || !k->ownId) {
            ++carried;
            continue;
        }
        if (i.kind == "katana_scabbard" || i.kind == "tanto_sheath") {
            if (i.place == Place::Mounted || i.place == Place::Unknown) continue;  // as usual
        }
        if (!s.empty()) s += ", ";
        s += k->name;
        switch (i.place) {
            case Place::Mounted: s += std::string(" at the ") + MountText(i.mount); break;
            case Place::Hand: s += i.side == 0 ? " in the left hand" : " in the right hand"; break;
            case Place::World: s += i.stuck ? " in the world (stuck)" : " in the world"; break;
            case Place::Flying: s += " in the air"; break;
            case Place::Pending: s += std::string(" pending (was ") + PlaceText(i.was) + ")"; break;
            case Place::Unknown: s += " (not known)"; break;
        }
    }
    if (carried) s += ", " + std::to_string(carried) + " other";
    for (size_t c = 0; c < r.counts.size(); ++c) {
        s += (c ? ", " : "; ") + r.counts[c].name + " " + std::to_string(r.counts[c].value);
    }
    return s;
}

}  // namespace tsv::equipment
