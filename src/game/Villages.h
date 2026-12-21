// Villages: the design table, villages.txt (docs/VILLAGES.md). The owner, 2026-12-21: "a tool to
// track and manipulate these villages and control what they produce". This file is the table's
// reader and writer; the editor (tools/villages.html, later) and the mod share its format.
//
// What a village *is* (its trade, roles, cap, on) lives here; what is happening to it in a save
// (phase, stock) lives in the territory book (Territory.h). A village with no line, or a field
// with a bad value, gets the built-in default for that field, so the mod plays the same without
// the file as it did before it: the economy's hash pick (Economy.h TradeOf), no roles, the
// tuning's cap, on.
//
// The format, one line each, `#` starts a comment:
//
//   0x9988E08C5C2AC3FC  Azamo  izuhara  rice  headman,recruiter,smith  3h  on
//   vendor  0x9988E08C5C2AC3FC  smith  x=1234.5 y=-8765 z=12 yaw=90 look=smith  on
//
// A village line: the id (the game's destination id, as the book has it: 0x hex or decimal), then
// the name for people (words that start with a capital or a non-ASCII letter, such as "Komatsu
// Forge" or "Ōmi", or any text in double quotes; `-` for none), then its fields in any order, each
// told apart by its words: a region (izuhara toyotama kamiagata), a trade (Economy.h's nine), the
// roles (headman recruiter smith trader, comma-separated, or `none`), the cap (`3h`, 1 to 48 hours)
// and `on` or `off`. A missing field is the default. A word that is none of these is counted,
// logged and ignored, so an older mod reads a newer file. A field's word with a bad value (`0h`,
// `smith,cook`) is logged and that field falls back.
//
// A vendor line (placed "like the enemy spawner", the owner 2026-12-21): `vendor`, the village's
// id, the role, then `x= y= z=` (the game's world, cm), `yaw=` (degrees), `look=` (a word: which
// look it wears), `tag=` (a word naming this vendor) and `on`/`off`, in any order. No village id or
// no role: the line is unreadable. A spot missing or bad: it stands at the game's vendor, else at
// the village's centre. A village may have any number of vendors, several of one role too (the
// owner, 2026-12-21: "Several allowed"), each line its own, like the enemy spawner's entries.
//
// A vendor's identity, for the editor: its `tag=` when it has one (unique within the village),
// else its place among its village's vendors in file order (Write keeps that order).
//
// Twice the same village: the last line wins (as a later line overrides an earlier one when people
// append to a file). Twice the same vendor (the same tag in a village, or with no tags the same
// role, spot and look): the last wins in the first one's place. The log says so each time.
//
// Pure: no game memory, no Windows, no I/O. Selftested by tests/villages_selftest.cpp.
#pragma once

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include "game/Economy.h"
#include "game/KiLevel.h"

namespace tsv::villages {

using economy::Trade;
using kilevel::Region;

// --- The words -------------------------------------------------------------------------------------

enum class Role : uint8_t { Headman, Recruiter, Smith, Trader, Count };
inline constexpr int kRoleCount = static_cast<int>(Role::Count);

inline const char* RoleWord(Role r) {
    switch (r) {
        case Role::Headman: return "headman";
        case Role::Recruiter: return "recruiter";
        case Role::Smith: return "smith";
        case Role::Trader: return "trader";
        default: return "?";
    }
}
inline uint8_t RoleBit(Role r) { return static_cast<uint8_t>(1u << static_cast<int>(r)); }
inline constexpr uint8_t kAllRoles = (1u << kRoleCount) - 1;

inline const char* RegionWord(Region r) {
    switch (r) {
        case Region::Izuhara: return "izuhara";
        case Region::Toyotama: return "toyotama";
        case Region::Kamiagata: return "kamiagata";
        default: return "?";
    }
}

// The cap's range in hours: at least one hour's stock (0 would be `off` by another name), at most
// two days, far past any session.
inline constexpr int kLeastCapHours = 1;
inline constexpr int kMostCapHours = 48;
// A spot farther than this from the world's origin (100 km, cm) is a typo: the island is ~14 km.
inline constexpr float kMostCoordCm = 10000000.0f;
inline constexpr size_t kMostLookChars = 31;

inline std::string Lower(std::string s) {
    for (char& c : s) {
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    }
    return s;
}

inline bool RegionFrom(const std::string& w, Region* out) {
    const std::string l = Lower(w);
    for (int i = 0; i < kilevel::kRegions; ++i) {
        if (l == RegionWord(static_cast<Region>(i))) {
            *out = static_cast<Region>(i);
            return true;
        }
    }
    return false;
}

inline bool TradeFrom(const std::string& w, Trade* out) {
    const std::string l = Lower(w);
    for (int i = 0; i < economy::kTradeCount; ++i) {
        if (l == economy::kTrades[i].name) {
            *out = static_cast<Trade>(i);
            return true;
        }
    }
    return false;
}

inline bool RoleFrom(const std::string& w, Role* out) {
    const std::string l = Lower(w);
    for (int i = 0; i < kRoleCount; ++i) {
        if (l == RoleWord(static_cast<Role>(i))) {
            *out = static_cast<Role>(i);
            return true;
        }
    }
    return false;
}

// "0x9988E08C5C2AC3FC" or a decimal; 0 and anything else: false (no place has id 0).
inline bool IdFrom(const std::string& w, uint64_t* out) {
    if (w.empty()) return false;
    uint64_t v = 0;
    if (w.size() > 2 && w[0] == '0' && (w[1] == 'x' || w[1] == 'X')) {
        if (w.size() > 18) return false;
        for (size_t i = 2; i < w.size(); ++i) {
            const char c = w[i];
            const int d = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
            if (d < 0) return false;
            v = v * 16 + static_cast<uint64_t>(d);
        }
    } else {
        if (w.size() > 20) return false;
        for (const char c : w) {
            if (c < '0' || c > '9') return false;
            const uint64_t d = static_cast<uint64_t>(c - '0');
            if (v > (UINT64_MAX - d) / 10) return false;
            v = v * 10 + d;
        }
    }
    if (v == 0) return false;
    *out = v;
    return true;
}

inline std::string IdText(uint64_t id) {
    char buf[24];
    std::snprintf(buf, sizeof(buf), "0x%016llX", static_cast<unsigned long long>(id));
    return buf;
}

// A finite number, the whole word (no trailing letters).
inline bool NumberFrom(const std::string& w, float* out) {
    if (w.empty()) return false;
    char* end = nullptr;
    const float v = std::strtof(w.c_str(), &end);
    if (!end || *end != '\0' || !std::isfinite(v)) return false;
    *out = v;
    return true;
}

// The shortest text that reads back as the same float, so a write and a read change nothing.
inline std::string FloatText(float v) {
    char buf[40];
    for (int p = 0; p <= 6; ++p) {
        std::snprintf(buf, sizeof(buf), "%.*f", p, static_cast<double>(v));
        if (std::strtof(buf, nullptr) == v) return buf;
    }
    std::snprintf(buf, sizeof(buf), "%.9g", static_cast<double>(v));
    return buf;
}

// --- The table -------------------------------------------------------------------------------------

// One village line as read. A `has` flag false: the field was not given (or was bad), and the
// default applies.
struct Village {
    uint64_t id = 0;
    std::string name;
    bool hasRegion = false;
    Region region = Region::Izuhara;
    bool hasTrade = false;
    Trade trade = Trade::Rice;
    bool hasRoles = false;
    uint8_t roles = 0;  // RoleBit()s
    bool hasCap = false;
    int capHours = 0;
    bool hasOn = false;
    bool on = true;
    int line = 0;  // where it was read (0: not from a file); not part of the design
};

inline bool SameDesign(const Village& a, const Village& b) {
    return a.id == b.id && a.name == b.name && a.hasRegion == b.hasRegion && (!a.hasRegion || a.region == b.region) &&
           a.hasTrade == b.hasTrade && (!a.hasTrade || a.trade == b.trade) && a.hasRoles == b.hasRoles &&
           (!a.hasRoles || a.roles == b.roles) && a.hasCap == b.hasCap && (!a.hasCap || a.capHours == b.capHours) &&
           a.hasOn == b.hasOn && (!a.hasOn || a.on == b.on);
}

// One vendor line: a role placed at a spot of a village.
struct Vendor {
    uint64_t village = 0;
    Role role = Role::Headman;
    bool hasSpot = false;  // false: at the game's vendor, else the village's centre
    float x = 0.0f, y = 0.0f, z = 0.0f;
    bool hasYaw = false;
    float yaw = 0.0f;   // degrees, 0 to under 360
    std::string look;   // empty: the role's own look
    std::string tag;    // empty: none; else this vendor's name within its village (the editor's key)
    bool hasOn = false;
    bool on = true;
    int line = 0;
};

inline bool SameDesign(const Vendor& a, const Vendor& b) {
    return a.village == b.village && a.role == b.role && a.hasSpot == b.hasSpot &&
           (!a.hasSpot || (a.x == b.x && a.y == b.y && a.z == b.z)) && a.hasYaw == b.hasYaw &&
           (!a.hasYaw || a.yaw == b.yaw) && a.look == b.look && a.tag == b.tag && a.hasOn == b.hasOn && (!a.hasOn || a.on == b.on);
}

// What the log says about a line: an unreadable line, a value that fell back, an unknown word, or
// a duplicate replaced.
enum class Trouble : uint8_t { Unreadable, BadValue, UnknownWord, Duplicate, Repeated };

struct Problem {
    int line = 0;
    Trouble kind = Trouble::Unreadable;
    std::string what;  // "trade `rce`: not a trade, the default kept"
};

struct Table {
    std::vector<Village> villages;  // file order; a duplicate replaces the earlier one in place
    std::vector<Vendor> vendors;
    std::vector<Problem> problems;
    int lines = 0;  // lines in the text, comments and blanks included

    int Count(Trouble k) const {
        int n = 0;
        for (const Problem& p : problems) n += p.kind == k ? 1 : 0;
        return n;
    }
};

inline bool SameDesign(const Table& a, const Table& b) {
    if (a.villages.size() != b.villages.size() || a.vendors.size() != b.vendors.size()) return false;
    for (size_t i = 0; i < a.villages.size(); ++i) {
        if (!SameDesign(a.villages[i], b.villages[i])) return false;
    }
    for (size_t i = 0; i < a.vendors.size(); ++i) {
        if (!SameDesign(a.vendors[i], b.vendors[i])) return false;
    }
    return true;
}

inline const Village* Find(const Table& t, uint64_t id) {
    for (const Village& v : t.villages) {
        if (v.id == id) return &v;
    }
    return nullptr;
}

// All of a village's vendors, in file order (the order is the identity of an untagged one).
inline std::vector<Vendor> VendorsOf(const Table& t, uint64_t id) {
    std::vector<Vendor> out;
    for (const Vendor& v : t.vendors) {
        if (v.village == id) out.push_back(v);
    }
    return out;
}

// --- Reading ---------------------------------------------------------------------------------------

struct Token {
    std::string text;
    bool quoted = false;
};

// A line's words: blank-separated, a double-quoted run is one word (its quotes taken off), `#`
// outside quotes ends the line.
inline std::vector<Token> Tokens(const std::string& line) {
    std::vector<Token> out;
    size_t i = 0;
    const size_t n = line.size();
    while (i < n) {
        const char c = line[i];
        if (c == ' ' || c == '\t' || c == '\r') {
            ++i;
            continue;
        }
        if (c == '#') break;
        Token t;
        if (c == '"') {
            const size_t close = line.find('"', i + 1);
            const size_t end = close == std::string::npos ? n : close;
            t.text = line.substr(i + 1, end - i - 1);
            t.quoted = true;
            i = close == std::string::npos ? n : close + 1;
        } else {
            size_t j = i;
            while (j < n && line[j] != ' ' && line[j] != '\t' && line[j] != '\r' && line[j] != '#') ++j;
            t.text = line.substr(i, j - i);
            i = j;
        }
        out.push_back(std::move(t));
    }
    return out;
}

// A word of a bare name: it starts with a capital letter or a non-ASCII byte (a macron: Ō), so the
// lowercase field words after the name are never taken for it.
inline bool NameWord(const std::string& w) {
    if (w.empty()) return false;
    const unsigned char c = static_cast<unsigned char>(w[0]);
    return (c >= 'A' && c <= 'Z') || c >= 0x80;
}

namespace detail {

inline void Note(Table* t, int line, Trouble k, const std::string& what) { t->problems.push_back({line, k, what}); }

inline std::string Quote(const std::string& w) { return "`" + w + "`"; }

// The cap word: digits then `h`. False: not a cap word at all; true with *ok false: a cap word out
// of range.
inline bool CapWord(const std::string& w, int* hours, bool* ok) {
    if (w.size() < 2 || (w.back() != 'h' && w.back() != 'H')) return false;
    long v = 0;
    for (size_t i = 0; i + 1 < w.size(); ++i) {
        if (w[i] < '0' || w[i] > '9') return false;
        if (v < 100000) v = v * 10 + (w[i] - '0');
    }
    *ok = v >= kLeastCapHours && v <= kMostCapHours;
    *hours = static_cast<int>(v);
    return true;
}

// The roles word: `none`, or role words joined by commas. False: not a roles word (no part is a
// role); true with *ok false: some part is not a role.
inline bool RolesWord(const std::string& w, uint8_t* roles, bool* ok) {
    if (Lower(w) == "none") {
        *roles = 0;
        *ok = true;
        return true;
    }
    uint8_t bits = 0;
    bool any = false, bad = false;
    size_t start = 0;
    while (start <= w.size()) {
        size_t comma = w.find(',', start);
        if (comma == std::string::npos) comma = w.size();
        Role r;
        if (RoleFrom(w.substr(start, comma - start), &r)) {
            bits |= RoleBit(r);
            any = true;
        } else {
            bad = true;
        }
        start = comma + 1;
    }
    if (!any) return false;
    *roles = bits;
    *ok = !bad;
    return true;
}

inline void ReadVillage(Table* t, const std::vector<Token>& tok, int line) {
    Village v;
    v.line = line;
    if (tok[0].quoted || !IdFrom(tok[0].text, &v.id)) {
        Note(t, line, Trouble::Unreadable, "no village id at its start (" + Quote(tok[0].text) + "): the line is skipped");
        return;
    }
    size_t i = 1;
    if (i < tok.size() && tok[i].quoted) {
        v.name = tok[i].text;
        ++i;
    } else if (i < tok.size() && !tok[i].quoted && tok[i].text == "-") {
        ++i;
    } else {
        while (i < tok.size() && !tok[i].quoted && NameWord(tok[i].text)) {
            if (!v.name.empty()) v.name += ' ';
            v.name += tok[i].text;
            ++i;
        }
    }
    const auto again = [&](bool had, const char* field) {
        if (had) Note(t, line, Trouble::Repeated, std::string(field) + " given twice: the last wins");
    };
    for (; i < tok.size(); ++i) {
        const std::string& w = tok[i].text;
        const std::string l = Lower(w);
        Region r;
        Trade tr;
        int hours = 0;
        uint8_t roles = 0;
        bool ok = true;
        if (tok[i].quoted) {
            Note(t, line, Trouble::UnknownWord, "unknown word \"" + w + "\": ignored");
        } else if (RegionFrom(w, &r)) {
            again(v.hasRegion, "region");
            v.hasRegion = true;
            v.region = r;
        } else if (TradeFrom(w, &tr)) {
            again(v.hasTrade, "trade");
            v.hasTrade = true;
            v.trade = tr;
        } else if (l == "on" || l == "off") {
            again(v.hasOn, "on/off");
            v.hasOn = true;
            v.on = l == "on";
        } else if (CapWord(w, &hours, &ok)) {
            again(v.hasCap, "cap");
            if (ok) {
                v.hasCap = true;
                v.capHours = hours;
            } else {
                v.hasCap = false;
                Note(t, line, Trouble::BadValue, "cap " + Quote(w) + ": not 1h to 48h, the default kept");
            }
        } else if (RolesWord(w, &roles, &ok)) {
            again(v.hasRoles, "roles");
            if (ok) {
                v.hasRoles = true;
                v.roles = roles;
            } else {
                v.hasRoles = false;
                v.roles = 0;
                Note(t, line, Trouble::BadValue, "roles " + Quote(w) + ": not all of headman recruiter smith trader, the default kept");
            }
        } else {
            Note(t, line, Trouble::UnknownWord, "unknown word " + Quote(w) + ": ignored");
        }
    }
    for (Village& old : t->villages) {
        if (old.id == v.id) {
            Note(t, line, Trouble::Duplicate,
                 "village " + IdText(v.id) + " again (line " + std::to_string(old.line) + "'s is replaced: the last wins)");
            old = v;
            return;
        }
    }
    t->villages.push_back(std::move(v));
}

// The same vendor twice: the same tag in the same village; or, both untagged, the same role, spot
// and look (two of them would stand in one another). Several of a role at different spots are not.
inline bool SameVendor(const Vendor& a, const Vendor& b) {
    if (a.village != b.village) return false;
    if (!a.tag.empty() || !b.tag.empty()) return a.tag == b.tag;
    return a.role == b.role && a.hasSpot == b.hasSpot && (!a.hasSpot || (a.x == b.x && a.y == b.y && a.z == b.z)) &&
           a.look == b.look;
}

inline void ReadVendor(Table* t, const std::vector<Token>& tok, int line) {
    Vendor v;
    v.line = line;
    if (tok.size() < 2 || tok[1].quoted || !IdFrom(tok[1].text, &v.village)) {
        Note(t, line, Trouble::Unreadable, "a vendor with no village id: the line is skipped");
        return;
    }
    if (tok.size() < 3 || tok[2].quoted || !RoleFrom(tok[2].text, &v.role)) {
        Note(t, line, Trouble::Unreadable,
             "a vendor with no role (" + (tok.size() < 3 ? std::string("none") : Quote(tok[2].text)) +
                 "; headman recruiter smith trader): the line is skipped");
        return;
    }
    bool hasX = false, hasY = false, hasZ = false, badSpot = false;
    for (size_t i = 3; i < tok.size(); ++i) {
        const std::string& w = tok[i].text;
        const std::string l = Lower(w);
        const size_t eq = tok[i].quoted ? std::string::npos : w.find('=');
        if (eq == std::string::npos) {
            if (!tok[i].quoted && (l == "on" || l == "off")) {
                if (v.hasOn) Note(t, line, Trouble::Repeated, "on/off given twice: the last wins");
                v.hasOn = true;
                v.on = l == "on";
            } else {
                Note(t, line, Trouble::UnknownWord, "unknown word " + Quote(w) + ": ignored");
            }
            continue;
        }
        const std::string key = Lower(w.substr(0, eq));
        const std::string val = w.substr(eq + 1);
        float f = 0.0f;
        if (key == "x" || key == "y" || key == "z") {
            if (NumberFrom(val, &f) && std::fabs(f) <= kMostCoordCm) {
                (key == "x" ? v.x : key == "y" ? v.y : v.z) = f;
                (key == "x" ? hasX : key == "y" ? hasY : hasZ) = true;
            } else {
                badSpot = true;
                Note(t, line, Trouble::BadValue, key + " " + Quote(val) + ": not a number within 100 km, the spot falls back");
            }
        } else if (key == "yaw") {
            if (NumberFrom(val, &f) && std::fabs(f) <= 36000.0f) {
                float y = std::fmod(f, 360.0f);
                if (y < 0.0f) y += 360.0f;
                if (y >= 360.0f) y = 0.0f;
                v.hasYaw = true;
                v.yaw = y;
            } else {
                v.hasYaw = false;
                v.yaw = 0.0f;
                Note(t, line, Trouble::BadValue, "yaw " + Quote(val) + ": not a number of degrees, 0 kept");
            }
        } else if (key == "look" || key == "tag") {
            bool ok = !val.empty() && val.size() <= kMostLookChars;
            for (const char c : val) ok = ok && ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_');
            std::string& field = key == "look" ? v.look : v.tag;
            if (ok) {
                field = Lower(val);
            } else {
                field.clear();
                Note(t, line, Trouble::BadValue,
                     key + " " + Quote(val) + (key == "look" ? ": not one word of letters, digits or _, the role's own kept"
                                                             : ": not one word of letters, digits or _, no tag kept"));
            }
        } else {
            Note(t, line, Trouble::UnknownWord, "unknown word " + Quote(w) + ": ignored");
        }
    }
    if (hasX && hasY && hasZ && !badSpot) {
        v.hasSpot = true;
    } else {
        if ((hasX || hasY || hasZ) && !badSpot) {
            Note(t, line, Trouble::BadValue, "the spot needs all of x= y= z=: the vendor stands at the game's vendor or the village's centre");
        }
        v.hasSpot = false;
        v.x = v.y = v.z = 0.0f;
    }
    for (Vendor& old : t->vendors) {
        if (SameVendor(old, v)) {
            Note(t, line, Trouble::Duplicate,
                 std::string("vendor ") + (v.tag.empty() ? RoleWord(v.role) : v.tag.c_str()) + " of " + IdText(v.village) +
                     " again (line " + std::to_string(old.line) + "'s is replaced: the last wins)");
            old = v;
            return;
        }
    }
    t->vendors.push_back(std::move(v));
}

}  // namespace detail

// The whole file's text into the table. Never fails: what can't be read is in `problems`.
inline Table Parse(const std::string& text) {
    Table t;
    size_t start = 0;
    int line = 0;
    while (start < text.size()) {
        size_t end = text.find('\n', start);
        if (end == std::string::npos) end = text.size();
        ++line;
        std::string row = text.substr(start, end - start);
        // A UTF-8 byte order mark (Notepad can write one) is not a word.
        if (line == 1 && row.size() >= 3 && static_cast<unsigned char>(row[0]) == 0xEF &&
            static_cast<unsigned char>(row[1]) == 0xBB && static_cast<unsigned char>(row[2]) == 0xBF) {
            row.erase(0, 3);
        }
        const std::vector<Token> tok = Tokens(row);
        if (!tok.empty()) {
            if (!tok[0].quoted && Lower(tok[0].text) == "vendor") detail::ReadVendor(&t, tok, line);
            else detail::ReadVillage(&t, tok, line);
        }
        start = end + 1;
    }
    t.lines = line;
    return t;
}

// --- The design of one village: the file's fields, else the defaults -------------------------------

struct Design {
    uint64_t id = 0;
    std::string name;      // the file's name for people; empty when none (the game's own is used)
    Region region = Region::Izuhara;
    Trade trade = Trade::Rice;
    uint8_t roles = 0;
    int capHours = economy::Tuning{}.capHours;
    bool on = true;
    bool fromFile = false;  // the village has a line
};

// `positionRegion`: the region from the village's position (kilevel::RegionOf), used when its line
// names none. The default trade is the hash pick in the region the village ends up in, so a line
// that moves a village to another region also moves its default trade there.
inline Design DesignOf(const Table& t, uint64_t id, Region positionRegion, const economy::Tuning& tune = economy::Tuning{}) {
    Design d;
    d.id = id;
    d.region = positionRegion;
    const Village* v = Find(t, id);
    if (v) {
        d.fromFile = true;
        d.name = v->name;
        if (v->hasRegion) d.region = v->region;
    }
    d.trade = v && v->hasTrade ? v->trade : economy::TradeOf(id, d.region);
    d.roles = v && v->hasRoles ? v->roles : 0;
    d.capHours = v && v->hasCap ? v->capHours : tune.capHours;
    d.on = v && v->hasOn ? v->on : true;
    return d;
}

// What the economy needs (Economy.h VillagePlan): equal to economy::DefaultPlan for a village with
// no line.
inline economy::VillagePlan PlanOf(const Table& t, uint64_t id, Region positionRegion,
                                   const economy::Tuning& tune = economy::Tuning{}) {
    const Design d = DesignOf(t, id, positionRegion, tune);
    economy::VillagePlan p;
    p.trade = d.trade;
    p.capHours = d.capHours;
    p.on = d.on;
    return p;
}

// --- Validation, for the log -----------------------------------------------------------------------

struct Summary {
    int fromFile = 0;      // known villages with a line
    int fromDefaults = 0;  // known villages without one
    int notKnown = 0;      // lines whose id is none of the known villages (a typo, or a place not met yet)
};

// Against the villages the mod knows (the territory book's): which come from the file.
inline Summary Summarize(const Table& t, const std::vector<uint64_t>& known) {
    Summary s;
    for (const uint64_t id : known) (Find(t, id) ? s.fromFile : s.fromDefaults)++;
    for (const Village& v : t.villages) {
        bool k = false;
        for (const uint64_t id : known) k = k || id == v.id;
        if (!k) ++s.notKnown;
    }
    return s;
}

// The log's one line about the file: "3 villages and 2 vendors from the file (1 line unreadable,
// 2 values fell back, 1 unknown word, 0 duplicates); every other village keeps the built-in defaults".
inline std::string SummaryLine(const Table& t) {
    char buf[320];
    std::snprintf(buf, sizeof(buf),
                  "%d village%s and %d vendor%s from the file (%d line%s unreadable, %d value%s fell back, %d unknown "
                  "word%s, %d duplicate%s replaced); every other village keeps the built-in defaults",
                  static_cast<int>(t.villages.size()), t.villages.size() == 1 ? "" : "s", static_cast<int>(t.vendors.size()),
                  t.vendors.size() == 1 ? "" : "s", t.Count(Trouble::Unreadable), t.Count(Trouble::Unreadable) == 1 ? "" : "s",
                  t.Count(Trouble::BadValue), t.Count(Trouble::BadValue) == 1 ? "" : "s", t.Count(Trouble::UnknownWord),
                  t.Count(Trouble::UnknownWord) == 1 ? "" : "s", t.Count(Trouble::Duplicate),
                  t.Count(Trouble::Duplicate) == 1 ? "" : "s");
    return buf;
}

// "line 7: trade `rce`: ..." for the log, one per problem.
inline std::string ProblemLine(const Problem& p) { return "line " + std::to_string(p.line) + ": " + p.what; }

// --- Writing (the editor's side; the mod only reads) ------------------------------------------------

inline std::string RolesText(uint8_t roles) {
    if (!(roles & kAllRoles)) return "none";
    std::string out;
    for (int i = 0; i < kRoleCount; ++i) {
        if (!(roles & RoleBit(static_cast<Role>(i)))) continue;
        if (!out.empty()) out += ',';
        out += RoleWord(static_cast<Role>(i));
    }
    return out;
}

// The name as it reads back the same: bare when every word is a name word and it holds no quote or
// `#`; quoted otherwise; `-` when empty. A `"` inside a name can't be kept: it is taken out.
inline std::string NameText(const std::string& name) {
    std::string n;
    for (const char c : name) {
        if (c != '"' && c != '\n' && c != '\r') n += c;
    }
    if (n.empty()) return "-";
    bool bare = n.find('#') == std::string::npos && n.find('\t') == std::string::npos && n.front() != ' ' &&
                n.back() != ' ' && n.find("  ") == std::string::npos;
    size_t start = 0;
    while (bare && start < n.size()) {
        size_t sp = n.find(' ', start);
        if (sp == std::string::npos) sp = n.size();
        bare = NameWord(n.substr(start, sp - start));
        start = sp + 1;
    }
    return bare ? n : "\"" + n + "\"";
}

inline std::string Pad(std::string s, size_t width) {
    if (s.size() < width) s.append(width - s.size(), ' ');
    return s;
}

inline std::string VillageText(const Village& v) {
    std::string out = Pad(IdText(v.id), 20) + Pad(NameText(v.name), 20);
    std::vector<std::string> fields;
    if (v.hasRegion) fields.push_back(Pad(RegionWord(v.region), 11));
    if (v.hasTrade) fields.push_back(Pad(economy::TradeName(v.trade), 9));
    if (v.hasRoles) fields.push_back(Pad(RolesText(v.roles), 32));
    if (v.hasCap) fields.push_back(Pad(std::to_string(v.capHours) + "h", 5));
    if (v.hasOn) fields.push_back(v.on ? "on" : "off");
    for (const std::string& f : fields) out += f + " ";
    while (!out.empty() && out.back() == ' ') out.pop_back();
    return out;
}

inline std::string VendorText(const Vendor& v) {
    std::string out = "vendor  " + IdText(v.village) + "  " + Pad(RoleWord(v.role), 10);
    if (v.hasSpot) out += "x=" + FloatText(v.x) + " y=" + FloatText(v.y) + " z=" + FloatText(v.z) + " ";
    if (v.hasYaw) out += "yaw=" + FloatText(v.yaw) + " ";
    if (!v.look.empty()) out += "look=" + v.look + " ";
    if (!v.tag.empty()) out += "tag=" + v.tag + " ";
    if (v.hasOn) out += v.on ? "on" : "off";
    while (!out.empty() && out.back() == ' ') out.pop_back();
    return out;
}

// The table as villages.txt: `header` (comment lines, kept as given) first, then the villages in
// table order, then the vendors. Parse(Write(t)) has the same design as t.
inline std::string Write(const Table& t, const std::string& header = std::string()) {
    std::string out = header;
    if (!out.empty() && out.back() != '\n') out += '\n';
    for (const Village& v : t.villages) out += VillageText(v) + "\n";
    for (const Vendor& v : t.vendors) out += VendorText(v) + "\n";
    return out;
}

}  // namespace tsv::villages
