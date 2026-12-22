// VillagesCapture: what the mod read of the game's villages and fortresses, as a text file for the
// village editor (tools/villages.html, docs/VILLAGES.md "The capture"). The pure part: the file's
// lines, reading them back, and adding a new reading to an old one without losing anything. The game
// side is VillagesCaptureGame.cpp (the developer switch villages_capture.txt).
//
// The file holds names and positions read from the game, so it stays on the player's PC: it is
// never shipped and never committed. Its lines are villages.txt's kind of words (Villages.h Tokens):
//
//   borders -2470 2150
//   village  0x00000000000000A1 "Heron Ford" area=2 region=izuhara x=100 y=-560000 z=900 type=Town
//   fortress 0x00000000000000F1 "" area=2 region=izuhara x=0 y=-500000 z=1200 type=Castle
//   near 0x00000000000000A1 kind=15 type=Swordsmith x=3200 y=-560100 z=905 dist=31
//   here 1 x=3150 y=-560080 z=902 yaw=90 near=0x00000000000000A1 dist=30
//
//   borders   where the three campaign regions meet, in metres north (KiLevel.h)
//   village   a place: its id (the territory book's), the game's name for it, `area` (the book's
//   fortress  village-area index, -1 none), the campaign region its position falls in, the place (cm)
//             and the game's location type
//   near      one of the game's own vendors within kNearM of a place (the place's id first)
//   here      a spot logged in the headset: where the player stood and faced (degrees, 0 is +X,
//             counter-clockwise seen from above, as villages.txt's yaw), numbered from 1
//
// A place keeps its first position: after a reload in the middle of a fight a map marker can follow
// the player (CAMPS-AND-FORTRESSES.md 4), so a later reading must not move it. A line this version
// does not know is kept as it is, so an older mod never loses what a newer one wrote.
//
// Pure: no game memory, no Windows, no I/O. Selftested by tests/villages_capture_selftest.cpp.
#pragma once

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

#include "game/KiLevel.h"
#include "game/Territory.h"
#include "game/Villages.h"

namespace tsv::villagescapture {

using villages::FloatText;
using villages::IdFrom;
using villages::IdText;
using villages::NumberFrom;
using villages::RegionFrom;
using villages::RegionWord;
using villages::Token;
using villages::Tokens;

// A vendor this near a place (flat metres) is listed with it.
inline constexpr float kNearM = 100.0f;
// Two readings of one vendor differ by less than this (flat metres).
inline constexpr float kSameVendorM = 1.0f;
// A place read again farther than this from its kept position is worth a word in the log.
inline constexpr float kDriftM = 30.0f;
// The most spots kept in one file: a stuck button must not grow it without end.
inline constexpr size_t kMostHeres = 500;
inline constexpr size_t kMostNameBytes = 80;

// The game's vendor locations the editor wants (HERODESTK, Fortress.h KindName).
inline bool VendorKind(int32_t kind) { return kind == 15 || kind == 16 || kind == 18; }

struct Spot {
    float x = 0.0f, y = 0.0f, z = 0.0f;
};

inline float FlatM(const Spot& a, const Spot& b) {
    const float dx = a.x - b.x, dy = a.y - b.y;
    return std::sqrt(dx * dx + dy * dy) / 100.0f;
}

struct Place {
    uint64_t id = 0;
    bool fortress = false;
    std::string name;  // the game's own; empty: not read
    int area = -1;
    kilevel::Region region = kilevel::Region::Izuhara;
    Spot at;
    std::string type;  // "Town", "MajorHub", "Castle"
};

struct Near {
    uint64_t place = 0;
    int32_t kind = -1;
    std::string type;
    Spot at;
    int distM = 0;
};

struct Here {
    int n = 0;
    Spot at;
    bool hasYaw = false;
    float yaw = 0.0f;
    uint64_t nearest = 0;  // the nearest known village; 0: none known (`near` is a macro of windows.h)
    int distM = 0;
};

struct Capture {
    bool hasBorders = false;
    float borderM[2] = {};
    std::vector<Place> places;
    std::vector<Near> vendors;
    std::vector<Here> heres;
    std::vector<std::string> kept;  // lines not understood, as they were
};

inline const Place* FindPlace(const Capture& c, uint64_t id) {
    for (const Place& p : c.places) {
        if (p.id == id) return &p;
    }
    return nullptr;
}

// A name in double quotes on one line: no quotes, no control characters, not cut inside a UTF-8 letter.
inline std::string CleanName(const std::string& name) {
    std::string out;
    for (const char ch : name) {
        const unsigned char u = static_cast<unsigned char>(ch);
        if (u >= 0x20 && u != 0x7F && ch != '"') out += ch;
    }
    if (out.size() > kMostNameBytes) {
        size_t n = kMostNameBytes;
        while (n > 0 && (static_cast<unsigned char>(out[n]) & 0xC0) == 0x80) --n;
        out.resize(n);
    }
    while (!out.empty() && out.back() == ' ') out.pop_back();
    while (!out.empty() && out.front() == ' ') out.erase(out.begin());
    return out;
}

// --- Writing ---------------------------------------------------------------------------------------

inline std::string SpotText(const Spot& s) {
    return "x=" + FloatText(s.x) + " y=" + FloatText(s.y) + " z=" + FloatText(s.z);
}

inline std::string PlaceText(const Place& p) {
    return std::string(p.fortress ? "fortress " : "village  ") + IdText(p.id) + " \"" + CleanName(p.name) + "\" area=" +
           std::to_string(p.area) + " region=" + RegionWord(p.region) + " " + SpotText(p.at) +
           (p.type.empty() ? "" : " type=" + p.type);
}

inline std::string NearText(const Near& v) {
    return "near " + IdText(v.place) + " kind=" + std::to_string(v.kind) + (v.type.empty() ? "" : " type=" + v.type) + " " +
           SpotText(v.at) + " dist=" + std::to_string(v.distM);
}

inline std::string HereText(const Here& h) {
    return "here " + std::to_string(h.n) + " " + SpotText(h.at) + (h.hasYaw ? " yaw=" + FloatText(h.yaw) : "") +
           (h.nearest ? " near=" + IdText(h.nearest) + " dist=" + std::to_string(h.distM) : "");
}

inline constexpr const char* kHeader =
    "# villages_capture.txt: the villages and fortresses the mod has read, for tools/villages.html\n"
    "# (docs/VILLAGES.md). It holds names and positions from the game: keep it on this PC, never share it.\n";

inline std::string Write(const Capture& c) {
    std::string out = kHeader;
    if (c.hasBorders) out += "borders " + FloatText(c.borderM[0]) + " " + FloatText(c.borderM[1]) + "\n";
    for (const Place& p : c.places) out += PlaceText(p) + "\n";
    for (const Near& v : c.vendors) out += NearText(v) + "\n";
    for (const Here& h : c.heres) out += HereText(h) + "\n";
    for (const std::string& l : c.kept) out += l + "\n";
    return out;
}

// --- Reading ---------------------------------------------------------------------------------------

namespace detail {

// `key=value` among a line's words from `from` on; false when it is not there.
inline bool Value(const std::vector<Token>& tok, size_t from, const char* key, std::string* out) {
    const std::string k = std::string(key) + "=";
    for (size_t i = from; i < tok.size(); ++i) {
        if (!tok[i].quoted && tok[i].text.rfind(k, 0) == 0) {
            *out = tok[i].text.substr(k.size());
            return true;
        }
    }
    return false;
}

inline bool Number(const std::vector<Token>& tok, size_t from, const char* key, float* out) {
    std::string v;
    return Value(tok, from, key, &v) && NumberFrom(v, out);
}

inline bool Whole(const std::vector<Token>& tok, size_t from, const char* key, int* out) {
    float f = 0.0f;
    if (!Number(tok, from, key, &f) || std::fabs(f) > 1.0e6f || f != std::floor(f)) return false;
    *out = static_cast<int>(f);
    return true;
}

inline bool ReadSpot(const std::vector<Token>& tok, size_t from, Spot* s) {
    return Number(tok, from, "x", &s->x) && Number(tok, from, "y", &s->y) && Number(tok, from, "z", &s->z);
}

// One line; false: not understood (it is kept as it is).
inline bool ReadLine(Capture* c, const std::vector<Token>& tok) {
    if (tok[0].quoted) return false;
    const std::string& w = tok[0].text;
    if (w == "borders") {
        float a = 0.0f, b = 0.0f;
        if (tok.size() != 3 || !NumberFrom(tok[1].text, &a) || !NumberFrom(tok[2].text, &b) || !(a < b)) return false;
        c->hasBorders = true;
        c->borderM[0] = a;
        c->borderM[1] = b;
        return true;
    }
    if (tok.size() < 3) return false;
    std::string v;
    if (w == "village" || w == "fortress") {
        Place p;
        p.fortress = w == "fortress";
        if (!IdFrom(tok[1].text, &p.id) || !tok[2].quoted || !ReadSpot(tok, 3, &p.at) || !Whole(tok, 3, "area", &p.area) ||
            !Value(tok, 3, "region", &v) || !RegionFrom(v, &p.region)) {
            return false;
        }
        p.name = tok[2].text;
        Value(tok, 3, "type", &p.type);
        for (Place& old : c->places) {
            if (old.id == p.id) {
                old = p;
                return true;
            }
        }
        c->places.push_back(p);
        return true;
    }
    if (w == "near") {
        Near n;
        if (!IdFrom(tok[1].text, &n.place) || !Whole(tok, 2, "kind", &n.kind) || !ReadSpot(tok, 2, &n.at)) return false;
        Whole(tok, 2, "dist", &n.distM);
        Value(tok, 2, "type", &n.type);
        c->vendors.push_back(n);
        return true;
    }
    if (w == "here") {
        Here h;
        uint64_t n = 0;
        if (!IdFrom(tok[1].text, &n) || n > 1000000 || !ReadSpot(tok, 2, &h.at)) return false;
        h.n = static_cast<int>(n);
        h.hasYaw = Number(tok, 2, "yaw", &h.yaw);
        if (Value(tok, 2, "near", &v) && IdFrom(v, &h.nearest)) Whole(tok, 2, "dist", &h.distM);
        c->heres.push_back(h);
        return true;
    }
    return false;
}

}  // namespace detail

inline Capture Parse(const std::string& text) {
    Capture c;
    const std::string header = kHeader;
    size_t start = 0;
    while (start < text.size()) {
        size_t end = text.find('\n', start);
        if (end == std::string::npos) end = text.size();
        std::string row = text.substr(start, end - start);
        if (start == 0 && row.rfind("\xEF\xBB\xBF", 0) == 0) row.erase(0, 3);
        if (!row.empty() && row.back() == '\r') row.pop_back();
        start = end + 1;
        const std::vector<Token> tok = Tokens(row);
        // A comment that is not the header's (someone's note) is kept like any other line.
        if (tok.empty() ? !row.empty() && header.find(row + "\n") == std::string::npos : !detail::ReadLine(&c, tok)) {
            c.kept.push_back(row);
        }
    }
    return c;
}

// --- Adding a reading ------------------------------------------------------------------------------

// What one pass over the game's map locations gave (the game side fills it).
struct Reading {
    float borderM[2] = {};
    std::vector<Place> places;  // area and region set by the caller
    struct Vendor {
        int32_t kind = -1;
        std::string type;
        Spot at;
    };
    std::vector<Vendor> vendors;  // every one on the map; Merge lists those near a place
};

struct Added {
    int places = 0, names = 0, vendors = 0;
    int drifted = 0;  // places read far from the position kept
    bool Any() const { return places || names || vendors; }
};

// A reading into the capture. Nothing is ever taken out: a new place or vendor is added, an empty
// name is filled in, and the region and area follow this session's settings.
inline Added Merge(Capture* c, const Reading& r) {
    Added added;
    c->hasBorders = true;
    c->borderM[0] = r.borderM[0];
    c->borderM[1] = r.borderM[1];
    for (const Place& p : r.places) {
        Place* old = nullptr;
        for (Place& q : c->places) {
            if (q.id == p.id) old = &q;
        }
        if (!old) {
            c->places.push_back(p);
            c->places.back().name = CleanName(p.name);
            ++added.places;
            continue;
        }
        old->fortress = p.fortress;
        old->area = p.area;
        if (!p.type.empty()) old->type = p.type;
        const std::string name = CleanName(p.name);
        if (!name.empty() && name != old->name) {
            old->name = name;
            ++added.names;
        }
        if (FlatM(old->at, p.at) > kDriftM) ++added.drifted;
    }
    // The region is the kept position's, not a drifted marker's.
    kilevel::Config borders;
    borders.borderM[0] = r.borderM[0];
    borders.borderM[1] = r.borderM[1];
    for (Place& p : c->places) p.region = kilevel::RegionOf(borders, p.at.y);
    for (const Reading::Vendor& v : r.vendors) {
        if (!VendorKind(v.kind)) continue;
        for (const Place& p : c->places) {
            const float d = FlatM(p.at, v.at);
            if (!(d <= kNearM)) continue;
            bool known = false;
            for (const Near& n : c->vendors) {
                known = known || (n.place == p.id && n.kind == v.kind && FlatM(n.at, v.at) <= kSameVendorM);
            }
            if (known) continue;
            Near n;
            n.place = p.id;
            n.kind = v.kind;
            n.type = v.type;
            n.at = v.at;
            n.distM = static_cast<int>(d + 0.5f);
            c->vendors.push_back(n);
            ++added.vendors;
        }
    }
    return added;
}

// A "here" spot: numbered after the file's highest, with the nearest known village. Returns its
// number, 0 when the file holds the most it may.
inline int AddHere(Capture* c, const Spot& at, bool hasYaw, float yawDeg) {
    if (c->heres.size() >= kMostHeres) return 0;
    Here h;
    for (const Here& o : c->heres) h.n = o.n > h.n ? o.n : h.n;
    ++h.n;
    h.at = at;
    h.hasYaw = hasYaw && std::isfinite(yawDeg);
    if (h.hasYaw) {
        h.yaw = std::fmod(yawDeg, 360.0f);
        if (h.yaw < 0.0f) h.yaw += 360.0f;
        h.yaw = std::floor(h.yaw * 10.0f + 0.5f) / 10.0f;  // a tenth of a degree is plenty
        if (h.yaw >= 360.0f) h.yaw = 0.0f;
    }
    float best = 0.0f;
    for (const Place& p : c->places) {
        if (p.fortress) continue;
        const float d = FlatM(p.at, at);
        if (!h.nearest || d < best) {
            h.nearest = p.id;
            best = d;
        }
    }
    h.distM = static_cast<int>(best + 0.5f);
    c->heres.push_back(h);
    return h.n;
}

}  // namespace tsv::villagescapture
