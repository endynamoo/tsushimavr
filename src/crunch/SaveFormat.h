#pragma once

// The mod's own save for 0.2 (docs/CRUNCH-SAVE.md): what the game will not keep, such as
// freed, contested and retaken villages, raid timers, unlocks and loadouts. This header is
// the format only: the state, a small JSON reader and writer, the checksum and the schema
// migrations. No files, no game code, no Windows, so tests/crunch_save_selftest.cpp checks
// it on its own. Files are in SaveFile.h, the API in CrunchSave.h.
//
// A file (tsushimavr_saves/slot_<id>.json):
//
//   {
//     "format": "tsushimavr-crunch-save",
//     "schema": 1,
//     "slot": "manual_0003",
//     "written_by": "TsushimaVR",
//     "play_clock_s": 5400.25,
//     "zones": {
//       "komatsu_forge": {"state": "freed", "changed_s": 4100.5, "raid_at_s": 9000}
//     },
//     "flags": {"unlock.fast_travel": "true", "loadout": "ronin"},
//     "checksum": "fnv1a64:0123456789abcdef"
//   }
//
// The checksum is FNV-1a 64 over every byte before the line with it (",\n  \"checksum\"").
// A file without one (written by hand) is read; one whose checksum is wrong is corrupt.

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace tsv::crunch::save {

inline constexpr const char* kFormatName = "tsushimavr-crunch-save";
inline constexpr int kSchema = 1;  // what this build writes

// A zone's state. Occupied is where every zone starts in 0.2 ("overrun").
enum class ZoneState { Occupied, Freed, Contested, Retaken };

inline const char* ZoneStateName(ZoneState state) {
    switch (state) {
        case ZoneState::Freed: return "freed";
        case ZoneState::Contested: return "contested";
        case ZoneState::Retaken: return "retaken";
        default: return "occupied";
    }
}

inline bool ParseZoneState(std::string_view text, ZoneState* out) {
    static const std::pair<const char*, ZoneState> kNames[] = {
        {"occupied", ZoneState::Occupied},
        {"freed", ZoneState::Freed},
        {"contested", ZoneState::Contested},
        {"retaken", ZoneState::Retaken}};
    for (const auto& [name, state] : kNames) {
        if (text == name) {
            *out = state;
            return true;
        }
    }
    return false;
}

// Clocks are the mod's play clock in seconds (State::playClock): it runs while the game
// runs, stops when it is paused and is kept in the save, so timers survive a reload.
inline constexpr double kNoRaid = -1.0;

struct Zone {
    ZoneState state = ZoneState::Occupied;
    double changedAt = 0.0;   // the play clock at the last change of state
    double raidAt = kNoRaid;  // the play clock when the next raid is due, kNoRaid for none
    bool operator==(const Zone&) const = default;
};

struct State {
    std::string slot;          // the game's save slot it belongs to ("manual_0003", "auto")
    double playClock = 0.0;    // seconds
    std::map<std::string, Zone> zones;
    std::map<std::string, std::string> flags;  // free-form: unlocks, loadouts
    bool operator==(const State&) const = default;
};

// --- JSON ---------------------------------------------------------------------------------
// Enough JSON for this file and its older schemas: objects, arrays, strings, numbers,
// true, false and null. Object members keep their order.

struct Json {
    enum class Type { Null, Bool, Number, String, Array, Object };
    Type type = Type::Null;
    bool boolean = false;
    double number = 0.0;
    std::string text;
    std::vector<Json> items;
    std::vector<std::pair<std::string, Json>> members;

    static Json Str(std::string s) {
        Json j;
        j.type = Type::String;
        j.text = std::move(s);
        return j;
    }
    static Json Num(double n) {
        Json j;
        j.type = Type::Number;
        j.number = n;
        return j;
    }
    static Json Obj() {
        Json j;
        j.type = Type::Object;
        return j;
    }
    const Json* Find(std::string_view key) const {
        if (type != Type::Object) {
            return nullptr;
        }
        for (const auto& [k, v] : members) {
            if (k == key) {
                return &v;
            }
        }
        return nullptr;
    }
    Json* Find(std::string_view key) {
        return const_cast<Json*>(static_cast<const Json*>(this)->Find(key));
    }
    void Set(std::string key, Json value) {
        if (Json* found = Find(key)) {
            *found = std::move(value);
        } else {
            members.emplace_back(std::move(key), std::move(value));
        }
    }
    void Erase(std::string_view key) {
        for (auto it = members.begin(); it != members.end(); ++it) {
            if (it->first == key) {
                members.erase(it);
                return;
            }
        }
    }
};

namespace detail {

class Parser {
public:
    explicit Parser(std::string_view text) : s_(text) {}

    bool Parse(Json* out, std::string* error) {
        if (!Value(out, 0)) {
            *error = error_.empty() ? "bad JSON" : error_;
            return false;
        }
        Space();
        if (i_ != s_.size()) {
            *error = "text after the JSON at byte " + std::to_string(i_);
            return false;
        }
        return true;
    }

private:
    bool Fail(const char* what) {
        if (error_.empty()) {
            error_ = std::string(what) + " at byte " + std::to_string(i_);
        }
        return false;
    }
    void Space() {
        while (i_ < s_.size() &&
               (s_[i_] == ' ' || s_[i_] == '\t' || s_[i_] == '\r' || s_[i_] == '\n')) {
            ++i_;
        }
    }
    bool Word(std::string_view w) {
        if (s_.substr(i_, w.size()) != w) {
            return Fail("unknown word");
        }
        i_ += w.size();
        return true;
    }
    static void PutUtf8(std::string& out, uint32_t c) {
        if (c < 0x80) {
            out += static_cast<char>(c);
        } else if (c < 0x800) {
            out += static_cast<char>(0xC0 | (c >> 6));
            out += static_cast<char>(0x80 | (c & 0x3F));
        } else if (c < 0x10000) {
            out += static_cast<char>(0xE0 | (c >> 12));
            out += static_cast<char>(0x80 | ((c >> 6) & 0x3F));
            out += static_cast<char>(0x80 | (c & 0x3F));
        } else {
            out += static_cast<char>(0xF0 | (c >> 18));
            out += static_cast<char>(0x80 | ((c >> 12) & 0x3F));
            out += static_cast<char>(0x80 | ((c >> 6) & 0x3F));
            out += static_cast<char>(0x80 | (c & 0x3F));
        }
    }
    bool Hex4(uint32_t* out) {
        if (i_ + 4 > s_.size()) {
            return Fail("short \\u escape");
        }
        uint32_t v = 0;
        for (int k = 0; k < 4; ++k) {
            const char c = s_[i_++];
            v <<= 4;
            if (c >= '0' && c <= '9') v |= static_cast<uint32_t>(c - '0');
            else if (c >= 'a' && c <= 'f') v |= static_cast<uint32_t>(c - 'a' + 10);
            else if (c >= 'A' && c <= 'F') v |= static_cast<uint32_t>(c - 'A' + 10);
            else return Fail("bad \\u escape");
        }
        *out = v;
        return true;
    }
    bool String(std::string* out) {
        if (i_ >= s_.size() || s_[i_] != '"') {
            return Fail("expected a string");
        }
        ++i_;
        out->clear();
        while (i_ < s_.size()) {
            const char c = s_[i_++];
            if (c == '"') {
                return true;
            }
            if (static_cast<unsigned char>(c) < 0x20) {
                return Fail("control character in a string");
            }
            if (c != '\\') {
                *out += c;
                continue;
            }
            if (i_ >= s_.size()) {
                break;
            }
            const char e = s_[i_++];
            switch (e) {
                case '"': *out += '"'; break;
                case '\\': *out += '\\'; break;
                case '/': *out += '/'; break;
                case 'b': *out += '\b'; break;
                case 'f': *out += '\f'; break;
                case 'n': *out += '\n'; break;
                case 'r': *out += '\r'; break;
                case 't': *out += '\t'; break;
                case 'u': {
                    uint32_t c1 = 0;
                    if (!Hex4(&c1)) return false;
                    if (c1 >= 0xD800 && c1 < 0xDC00 && s_.substr(i_, 2) == "\\u") {
                        i_ += 2;
                        uint32_t c2 = 0;
                        if (!Hex4(&c2)) return false;
                        if (c2 < 0xDC00 || c2 >= 0xE000) return Fail("bad surrogate pair");
                        c1 = 0x10000 + ((c1 - 0xD800) << 10) + (c2 - 0xDC00);
                    }
                    PutUtf8(*out, c1);
                    break;
                }
                default: return Fail("bad escape");
            }
        }
        return Fail("unterminated string");
    }
    bool Number(Json* out) {
        const size_t start = i_;
        if (i_ < s_.size() && s_[i_] == '-') ++i_;
        while (i_ < s_.size() && ((s_[i_] >= '0' && s_[i_] <= '9') || s_[i_] == '.' ||
                                  s_[i_] == 'e' || s_[i_] == 'E' || s_[i_] == '+' ||
                                  s_[i_] == '-')) {
            ++i_;
        }
        const std::string text(s_.substr(start, i_ - start));
        if (text.empty() || text == "-") {
            return Fail("expected a value");
        }
        char* end = nullptr;
        const double v = std::strtod(text.c_str(), &end);
        if (!end || *end != '\0' || !std::isfinite(v)) {
            return Fail("bad number");
        }
        *out = Json::Num(v);
        return true;
    }
    bool Value(Json* out, int depth) {
        if (depth > 32) {
            return Fail("too deep");
        }
        Space();
        if (i_ >= s_.size()) {
            return Fail("unexpected end");
        }
        const char c = s_[i_];
        if (c == '{') {
            ++i_;
            *out = Json::Obj();
            Space();
            if (i_ < s_.size() && s_[i_] == '}') {
                ++i_;
                return true;
            }
            for (;;) {
                Space();
                std::string key;
                if (!String(&key)) return false;
                Space();
                if (i_ >= s_.size() || s_[i_] != ':') return Fail("expected ':'");
                ++i_;
                Json value;
                if (!Value(&value, depth + 1)) return false;
                out->Set(std::move(key), std::move(value));
                Space();
                if (i_ < s_.size() && s_[i_] == ',') {
                    ++i_;
                    continue;
                }
                if (i_ < s_.size() && s_[i_] == '}') {
                    ++i_;
                    return true;
                }
                return Fail("expected ',' or '}'");
            }
        }
        if (c == '[') {
            ++i_;
            out->type = Json::Type::Array;
            out->items.clear();
            Space();
            if (i_ < s_.size() && s_[i_] == ']') {
                ++i_;
                return true;
            }
            for (;;) {
                Json value;
                if (!Value(&value, depth + 1)) return false;
                out->items.push_back(std::move(value));
                Space();
                if (i_ < s_.size() && s_[i_] == ',') {
                    ++i_;
                    continue;
                }
                if (i_ < s_.size() && s_[i_] == ']') {
                    ++i_;
                    return true;
                }
                return Fail("expected ',' or ']'");
            }
        }
        if (c == '"') {
            out->type = Json::Type::String;
            return String(&out->text);
        }
        if (c == 't') {
            out->type = Json::Type::Bool;
            out->boolean = true;
            return Word("true");
        }
        if (c == 'f') {
            out->type = Json::Type::Bool;
            out->boolean = false;
            return Word("false");
        }
        if (c == 'n') {
            out->type = Json::Type::Null;
            return Word("null");
        }
        return Number(out);
    }

    std::string_view s_;
    size_t i_ = 0;
    std::string error_;
};

inline void Quote(std::string& out, std::string_view s) {
    out += '"';
    for (const char ch : s) {
        const auto c = static_cast<unsigned char>(ch);
        switch (c) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (c < 0x20) {
                    char buf[8];
                    std::snprintf(buf, sizeof(buf), "\\u%04x", c);
                    out += buf;
                } else {
                    out += ch;
                }
        }
    }
    out += '"';
}

// Shortest text that reads back to the same double.
inline std::string NumberText(double v) {
    if (!std::isfinite(v)) {
        return "0";
    }
    char buf[40];
    for (int precision = 1; precision <= 17; ++precision) {
        std::snprintf(buf, sizeof(buf), "%.*g", precision, v);
        if (std::strtod(buf, nullptr) == v) {
            break;
        }
    }
    return buf;
}

}  // namespace detail

inline bool ParseJson(std::string_view text, Json* out, std::string* error) {
    return detail::Parser(text).Parse(out, error);
}

// --- Checksum -----------------------------------------------------------------------------

inline uint64_t Fnv1a64(std::string_view bytes) {
    uint64_t h = 0xcbf29ce484222325ull;
    for (const char c : bytes) {
        h ^= static_cast<unsigned char>(c);
        h *= 0x100000001b3ull;
    }
    return h;
}

inline constexpr std::string_view kChecksumLine = ",\n  \"checksum\": \"fnv1a64:";

// --- Writing ------------------------------------------------------------------------------

inline std::string Serialize(const State& state) {
    using detail::NumberText;
    using detail::Quote;
    std::string out = "{\n  \"format\": ";
    Quote(out, kFormatName);
    out += ",\n  \"schema\": " + std::to_string(kSchema) + ",\n  \"slot\": ";
    Quote(out, state.slot);
    out += ",\n  \"written_by\": \"TsushimaVR\",\n  \"play_clock_s\": ";
    out += NumberText(state.playClock);
    out += ",\n  \"zones\": {";
    bool first = true;
    for (const auto& [id, zone] : state.zones) {
        out += first ? "\n    " : ",\n    ";
        first = false;
        Quote(out, id);
        out += ": {\"state\": ";
        Quote(out, ZoneStateName(zone.state));
        out += ", \"changed_s\": " + NumberText(zone.changedAt);
        out += ", \"raid_at_s\": " + NumberText(zone.raidAt) + "}";
    }
    out += first ? "}" : "\n  }";
    out += ",\n  \"flags\": {";
    first = true;
    for (const auto& [name, value] : state.flags) {
        out += first ? "\n    " : ",\n    ";
        first = false;
        Quote(out, name);
        out += ": ";
        Quote(out, value);
    }
    out += first ? "}" : "\n  }";
    char sum[20];
    std::snprintf(sum, sizeof(sum), "%016llx", static_cast<unsigned long long>(Fnv1a64(out)));
    out += kChecksumLine;
    out += sum;
    out += "\"\n}\n";
    return out;
}

// --- Migrations ---------------------------------------------------------------------------
// One step per schema: kMigrations[n] takes a document at schema n to schema n + 1, in
// place. A later schema adds its step here and raises kSchema; files are upgraded when read
// and written back in the new schema at the next save.
//
// Schema 0 was the prototype's (never shipped, kept as the worked example and for the
// tests): "villages": {"<id>": "freed" | "occupied"} with no clocks, and "unlocks": ["<name>"].

using Migration = std::function<bool(Json& doc, std::string* error)>;

inline bool MigrateV0ToV1(Json& doc, std::string* error) {
    Json zones = Json::Obj();
    if (const Json* villages = doc.Find("villages")) {
        if (villages->type != Json::Type::Object) {
            *error = "schema 0: villages is not an object";
            return false;
        }
        for (const auto& [id, value] : villages->members) {
            Json zone = Json::Obj();
            zone.Set("state", Json::Str(value.type == Json::Type::String ? value.text : "occupied"));
            zone.Set("changed_s", Json::Num(0.0));
            zone.Set("raid_at_s", Json::Num(kNoRaid));
            zones.Set(id, std::move(zone));
        }
    }
    Json flags = Json::Obj();
    if (const Json* unlocks = doc.Find("unlocks")) {
        for (const Json& name : unlocks->items) {
            if (name.type == Json::Type::String) {
                flags.Set(name.text, Json::Str("true"));
            }
        }
    }
    doc.Erase("villages");
    doc.Erase("unlocks");
    doc.Set("zones", std::move(zones));
    doc.Set("flags", std::move(flags));
    if (!doc.Find("play_clock_s")) {
        doc.Set("play_clock_s", Json::Num(0.0));
    }
    doc.Set("schema", Json::Num(1));
    return true;
}

inline const std::vector<Migration>& DefaultMigrations() {
    static const std::vector<Migration> kMigrations = {MigrateV0ToV1};
    return kMigrations;
}

// --- Reading ------------------------------------------------------------------------------

enum class ParseStatus {
    Ok,
    Migrated,   // read from an older schema and upgraded
    Corrupt,    // not JSON, a wrong checksum, or not this format
    TooNew,     // written by a newer mod: kept as it is, never overwritten
};

inline const char* ParseStatusName(ParseStatus s) {
    switch (s) {
        case ParseStatus::Ok: return "ok";
        case ParseStatus::Migrated: return "migrated";
        case ParseStatus::TooNew: return "from a newer version";
        default: return "corrupt";
    }
}

struct ParseResult {
    ParseStatus status = ParseStatus::Corrupt;
    int schema = -1;  // as found in the file
    std::string error;
};

// `migrations` defaults to DefaultMigrations(), and `current` to kSchema; tests pass their own.
inline ParseResult Parse(std::string_view text, State* out,
                         const std::vector<Migration>* migrations = nullptr,
                         int current = kSchema) {
    ParseResult r;
    if (!migrations) {
        migrations = &DefaultMigrations();
    }
    // The checksum, when there is one.
    const size_t at = text.rfind(kChecksumLine);
    if (at != std::string_view::npos) {
        const std::string_view hex = text.substr(at + kChecksumLine.size(), 16);
        char want[20];
        std::snprintf(want, sizeof(want), "%016llx",
                      static_cast<unsigned long long>(Fnv1a64(text.substr(0, at))));
        if (hex != want) {
            r.error = "the checksum does not match (a torn or damaged file)";
            return r;
        }
    }
    Json doc;
    if (!ParseJson(text, &doc, &r.error)) {
        return r;
    }
    const Json* format = doc.Find("format");
    if (!format || format->type != Json::Type::String || format->text != kFormatName) {
        r.error = "not a TsushimaVR crunch save (no \"format\")";
        return r;
    }
    const Json* schema = doc.Find("schema");
    if (!schema || schema->type != Json::Type::Number || schema->number < 0 ||
        schema->number != std::floor(schema->number)) {
        r.error = "no schema version";
        return r;
    }
    r.schema = static_cast<int>(schema->number);
    if (r.schema > current) {
        r.status = ParseStatus::TooNew;
        r.error = "schema " + std::to_string(r.schema) + " is newer than " +
                  std::to_string(current);
        return r;
    }
    for (int v = r.schema; v < current; ++v) {
        if (v >= static_cast<int>(migrations->size()) || !(*migrations)[v]) {
            r.error = "no migration from schema " + std::to_string(v);
            return r;
        }
        if (!(*migrations)[v](doc, &r.error)) {
            if (r.error.empty()) r.error = "migration from schema " + std::to_string(v) + " failed";
            return r;
        }
    }
    State state;
    if (const Json* slot = doc.Find("slot"); slot && slot->type == Json::Type::String) {
        state.slot = slot->text;
    }
    if (const Json* clock = doc.Find("play_clock_s"); clock && clock->type == Json::Type::Number) {
        state.playClock = clock->number;
    }
    if (const Json* zones = doc.Find("zones")) {
        if (zones->type != Json::Type::Object) {
            r.error = "zones is not an object";
            return r;
        }
        for (const auto& [id, value] : zones->members) {
            Zone zone;
            const Json* s = value.Find("state");
            if (!s || s->type != Json::Type::String || !ParseZoneState(s->text, &zone.state)) {
                r.error = "zone \"" + id + "\" has no known state";
                return r;
            }
            if (const Json* c = value.Find("changed_s"); c && c->type == Json::Type::Number) {
                zone.changedAt = c->number;
            }
            if (const Json* a = value.Find("raid_at_s"); a && a->type == Json::Type::Number) {
                zone.raidAt = a->number;
            }
            state.zones[id] = zone;
        }
    }
    if (const Json* flags = doc.Find("flags")) {
        if (flags->type != Json::Type::Object) {
            r.error = "flags is not an object";
            return r;
        }
        for (const auto& [name, value] : flags->members) {
            if (value.type == Json::Type::String) {
                state.flags[name] = value.text;
            } else if (value.type == Json::Type::Bool) {
                state.flags[name] = value.boolean ? "true" : "false";
            } else if (value.type == Json::Type::Number) {
                state.flags[name] = detail::NumberText(value.number);
            }
        }
    }
    *out = std::move(state);
    r.status = r.schema < current ? ParseStatus::Migrated : ParseStatus::Ok;
    return r;
}

// --- The game's save slots ----------------------------------------------------------------
// The game (Nixxes' NxSave layer) names its files <steam id>\auto.sav, manual_NNNN.sav
// ("manual_%04i"), backup_NN.sav ("backup_%02i", its own copies) and user.sav (settings).
// The slot is the name without its folder and ".sav"; only auto and manual_N are game
// slots. Empty if the name is not one.
inline std::string SlotFromGameFile(std::string_view name) {
    const size_t slash = name.find_last_of("/\\");
    if (slash != std::string_view::npos) {
        name.remove_prefix(slash + 1);
    }
    std::string lower(name);
    for (char& c : lower) {
        c = (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c;
    }
    if (lower.size() > 4 && lower.compare(lower.size() - 4, 4, ".sav") == 0) {
        lower.resize(lower.size() - 4);
    }
    if (lower == "auto") {
        return lower;
    }
    if (lower.rfind("manual_", 0) == 0 && lower.size() > 7 && lower.size() <= 7 + 6) {
        for (size_t k = 7; k < lower.size(); ++k) {
            if (lower[k] < '0' || lower[k] > '9') {
                return {};
            }
        }
        return lower;
    }
    return {};
}

// A slot id that is safe as part of a file name: [a-z0-9_-], up to 48 characters.
inline bool SlotIdValid(std::string_view id) {
    if (id.empty() || id.size() > 48) {
        return false;
    }
    for (const char c : id) {
        if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '-')) {
            return false;
        }
    }
    return true;
}

}  // namespace tsv::crunch::save
