#pragma once

// Spawn zones, the Friday version (zones.txt; docs/SPAWN-ZONES.md section 5.2). The pure part:
// the file, the kinds, the automatic zones, the territory's say, the wake rule, the zone book and
// the lines. No game or Windows code; tested by tests/spawn_zones_selftest.cpp. The game side is
// SpawnZonesGame.cpp.
//
// A zone is a place that fills when you come near: when the onryō is between `near` and `far`
// (60..150 m) of it and it is out of the head's view, it wakes; the game's systemic manager's
// next spawn is redirected to the zone's place (state 6: the spot at manager+0x1E0) and given a
// free proxy of the zone's kind (the proxy +0x9FAC70 returned, swapped). The game's own point
// checks, AI, streaming and clean-up stay as they are. A fixed number of zone groups live at once
// (`live`, 3 by default); never a dynamic cap, never a back-off of the frame rate.
//
// zones.txt (game folder; one entry a line, '#' starts a comment, case-blind, metres):
//   zone <name> <x> <y> <z> [radius] [kind] [count] [respawn] [facing]
//     radius m (5..200, 30), kind (patrol), count groups (1..4, 1), respawn minutes of play after
//     it is cleared (0..600, 20; 0: the next load), facing degrees (0 is +X; the mark's head yaw)
//   auto on|off          the automatic zones (about 300 from map locations and roads)
//   live <n>             zone groups alive at once (1..6, 3)
//   near <m>  far <m>    the wake ring (60 <= near < far <= 150)
//   spacing <m>          how near another live group a zone may fill (10..150, 40)
//   dead_proxies on|off  every JapaneseDead proxy opened to the dead pool (5, not the 2 it lists)
//   off                  the whole file read as absent
// The open world's spawns (docs/WORLD-SPAWNS.md, 2026-12-18; each the default with no word):
//   view <deg>|off       no spawn within this many degrees of the headset's gaze, each side (45..170,
//                        100); `off`: the rule not used (SpawnView.h)
//   view_los on|off      inside the view, a spot with the world between counts as hidden (on)
//   view_near <m>        no person of the mod's nearer than this to the eyes (0..60, 10)
//   roads <percent>|off  of the road pool's draws of Japanese travellers, this many made Mongols
//                        (0..100, 75); never within 500 m of a freed place
//   road_steer on|off    after a road spot was refused for the view, the next road search looks
//                        out of view, not ahead (on)
//   animals <n>|off      animal groups (Prey, Predator) alive at most (1..12, 3), their pools out of
//                        the people's pool group (no longer blocked by Mongols, nor blocking them)
//   mongols <x>|off      the people's pools of the pool group: their spacing a third (1..4, 3; never
//                        under 30 m)
// No file: off. The mod ships it with kShippedText (core/ShippedDefaults.h).

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

namespace tsv::spawnzones {

// --- Kinds ----------------------------------------------------------------------------------------

enum class Kind : uint8_t { Patrol, Hostage, Outpost, Oni, Dead, Bandit, Ronin, Count };
inline constexpr int kKinds = static_cast<int>(Kind::Count);

inline const char* KindName(Kind k) {
    static const char* const n[kKinds] = {"patrol", "hostage", "outpost", "oni", "dead", "bandit", "ronin"};
    const int i = static_cast<int>(k);
    return i >= 0 && i < kKinds ? n[i] : "?";
}

namespace detail {
inline std::string Lower(std::string s) {
    for (char& c : s) {
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    }
    return s;
}
inline bool Number(const std::string& w, float* out) {
    if (w.empty()) return false;
    char* end = nullptr;
    const float v = std::strtof(w.c_str(), &end);
    if (end != w.c_str() + w.size() || !std::isfinite(v)) return false;
    *out = v;
    return true;
}
inline bool Integer(const std::string& w, int* out) {
    float v = 0.0f;
    if (!Number(w, &v) || v != std::floor(v)) return false;
    *out = static_cast<int>(v);
    return true;
}
inline uint64_t Mix(uint64_t x) {  // splitmix64's finaliser: a seed from a place
    x += 0x9E3779B97F4A7C15ull;
    x = (x ^ (x >> 30)) * 0xBF58476D1CE4E5B9ull;
    x = (x ^ (x >> 27)) * 0x94D049BB133111EBull;
    return x ^ (x >> 31);
}
}  // namespace detail

inline bool KindFromName(const std::string& name, Kind* out) {
    const std::string n = detail::Lower(name);
    for (int i = 0; i < kKinds; ++i) {
        if (n == KindName(static_cast<Kind>(i))) {
            *out = static_cast<Kind>(i);
            return true;
        }
    }
    return false;
}

// The game's encounter kind (SYSENCK, SystemicDump.h EncounterKindName) a zone's proxy has.
inline int EncounterOf(Kind k) {
    switch (k) {
        case Kind::Patrol: return 3;   // MongolOnly
        case Kind::Hostage: return 4;  // MongolWithHostage
        case Kind::Outpost: return 5;  // MongolTertiary
        case Kind::Oni: return 3;      // MongolOnly, then made Oni by OniGroups
        case Kind::Dead: return 2;     // JapaneseDead
        case Kind::Bandit: return 7;   // BanditOnly
        case Kind::Ronin: return 11;   // RoninOnly
        default: return -1;
    }
}
inline constexpr int kJapaneseDead = 2;

// The encounter kinds of people (Japanese, JapaneseTertiary, JapaneseDead, MongolOnly,
// MongolWithHostage, MongolTertiary, BanditOnly, RoninOnly): a pool with one of them may take
// any zone after kFallbackMs; a pool of animals only never does.
inline constexpr uint32_t kPeopleMask = (1u << 0) | (1u << 1) | (1u << 2) | (1u << 3) | (1u << 4) | (1u << 5) |
                                        (1u << 7) | (1u << 11);
inline constexpr uint64_t kFallbackMs = 20000;

// Whether a pool (its encounter mask) may make a zone of `k`: its own kinds first; any pool of
// people once the zone has waited kFallbackMs (`fallback`).
inline bool PoolTakes(Kind k, uint32_t poolMask, bool fallback) {
    const int e = EncounterOf(k);
    if (e < 0) return false;
    if (poolMask & (1u << e)) return true;
    return fallback && (poolMask & kPeopleMask) != 0;
}

// A pool of the dead only (the battlefield pool 0): dead_proxies swaps its busy draws.
inline bool DeadOnlyPool(uint32_t mask) { return mask && (mask & ~(1u << kJapaneseDead)) == 0; }

// A second Ctrl+F7 within kCycleMs changes the last mark's kind, in this order.
inline Kind NextMarkKind(Kind k) {
    switch (k) {
        case Kind::Patrol: return Kind::Outpost;
        case Kind::Outpost: return Kind::Hostage;
        case Kind::Hostage: return Kind::Oni;
        case Kind::Oni: return Kind::Dead;
        default: return Kind::Patrol;
    }
}
inline constexpr uint64_t kCycleMs = 3000;

// --- The file ---------------------------------------------------------------------------------------

enum class Source : uint8_t { Hand, Auto, Freed, Fort, Battlefield };
inline const char* SourceName(Source s) {
    switch (s) {
        case Source::Hand: return "marked";
        case Source::Auto: return "auto";
        case Source::Freed: return "freed place";
        case Source::Fort: return "fortified place";
        case Source::Battlefield: return "battlefield dead";
    }
    return "?";
}

struct Zone {
    std::string name;      // the key (the book's too)
    float at[3] = {};      // world cm, Z up
    float radiusM = 30.0f;
    Kind kind = Kind::Patrol;
    int respawnMin = 20;   // minutes of play after it is cleared; 0: the next load
    float facingDeg = 0.0f;
    Source source = Source::Hand;
    uint64_t owner = 0;    // Battlefield: the stronghold's book id
    int ownerWant = 0;     // Battlefield: its groups up at once (the spots are twice as many)
};

inline constexpr float kMinNearM = 60.0f, kMaxFarM = 150.0f;  // the frame budget's ring (fixed)
inline constexpr int kMostLive = 6;
inline constexpr int kMostCount = 4;
inline constexpr size_t kMostHandZones = 512;

struct Settings {
    bool on = false;
    bool autoZones = true;
    int live = 3;
    float nearM = kMinNearM, farM = kMaxFarM;
    float spacingM = 40.0f;
    bool deadProxies = true;
    std::vector<Zone> zones;  // the hand-placed ones, each `count` expanded (name#2, name#3 ...)
    // The open world's spawns (docs/WORLD-SPAWNS.md).
    float viewHalfDeg = 100.0f;  // 0: the never-in-view rule not used
    bool viewLos = true;
    float viewNearM = 10.0f;
    int roadsPct = 75;           // 0: the road pool's draws as the game makes them
    bool roadSteer = true;
    int animals = 3;             // 0: the animal pools as the game has them
    int mongols = 3;             // 1: the people's spacing as the game has it
};

// The open world's words, their bounds.
inline constexpr float kMinViewDeg = 45.0f, kMaxViewDeg = 170.0f, kMostViewNearM = 60.0f;
inline constexpr int kMostAnimals = 12, kMostMongols = 4;
inline constexpr float kLeastMongolSpacingCm = 3000.0f;  // the people's spacing never under 30 m
inline constexpr float kRoadFreedCm = 50000.0f;          // no Mongol road draw within 500 m of a freed place

inline constexpr const char* kShippedText =
    "# Spawn zones (docs/SPAWN-ZONES.md). Ctrl+F7 or the war table's \"Mark a zone here\" adds a line.\n"
    "auto on\n"
    "live 3\n"
    "near 60\n"
    "far 150\n"
    "dead_proxies on\n"
    "# The open world (docs/WORLD-SPAWNS.md): nothing appears within 100 degrees of the gaze; Mongols on the\n"
    "# roads; up to 3 animal groups; a third of the spacing between the Mongols' groups.\n"
    "view 100\n"
    "view_los on\n"
    "view_near 10\n"
    "roads 75\n"
    "road_steer on\n"
    "animals 3\n"
    "mongols 3\n";

// The place of the k-th group (k >= 1) of a zone of `count`: the first at the point, the rest on a
// circle of the zone's radius, evenly round.
inline void GroupPlace(const float at[3], float radiusM, int k, int count, float out[3]) {
    out[0] = at[0];
    out[1] = at[1];
    out[2] = at[2];
    if (k <= 1 || count <= 1) return;
    const float a = 6.2831853f * static_cast<float>(k - 2) / static_cast<float>(count - 1);
    out[0] += std::cos(a) * radiusM * 100.0f;
    out[1] += std::sin(a) * radiusM * 100.0f;
}

// `bad` counts the lines (or words) not understood; `badText` the first of them.
inline Settings Parse(const std::string& text, bool present, int* bad, std::string* badText = nullptr) {
    Settings s;
    s.on = present;
    int notUnderstood = 0;
    auto fail = [&](const std::string& line) {
        if (!notUnderstood && badText) *badText = line;
        ++notUnderstood;
    };
    std::istringstream lines(text);
    std::string raw;
    bool sawNear = false, sawFar = false;
    float nearM = s.nearM, farM = s.farM;
    while (std::getline(lines, raw)) {
        const size_t hash = raw.find('#');
        const std::string line = hash == std::string::npos ? raw : raw.substr(0, hash);
        std::istringstream in(line);
        std::vector<std::string> w;
        for (std::string t; in >> t;) w.push_back(t);
        size_t i = 0;
        while (i < w.size()) {
            const std::string k = detail::Lower(w[i]);
            if (k == "zone") {
                // The rest of the line is the zone.
                Zone z;
                float x = 0, y = 0, h = 0;
                if (w.size() - i < 5 || !detail::Number(w[i + 2], &x) || !detail::Number(w[i + 3], &y) ||
                    !detail::Number(w[i + 4], &h)) {
                    fail(line);
                    break;
                }
                z.name = w[i + 1];
                z.at[0] = x * 100.0f;
                z.at[1] = y * 100.0f;
                z.at[2] = h * 100.0f;
                int count = 1;
                bool ok = true;
                float f = 0.0f;
                int n = 0;
                if (w.size() > i + 5) ok = ok && detail::Number(w[i + 5], &f) && f >= 5.0f && f <= 200.0f && ((z.radiusM = f), true);
                if (w.size() > i + 6) ok = ok && KindFromName(w[i + 6], &z.kind);
                if (w.size() > i + 7) ok = ok && detail::Integer(w[i + 7], &n) && n >= 1 && n <= kMostCount && ((count = n), true);
                if (w.size() > i + 8) ok = ok && detail::Integer(w[i + 8], &n) && n >= 0 && n <= 600 && ((z.respawnMin = n), true);
                if (w.size() > i + 9) ok = ok && detail::Number(w[i + 9], &f) && ((z.facingDeg = f), true);
                if (w.size() > i + 10) ok = false;
                if (!ok || s.zones.size() >= kMostHandZones) {
                    fail(line);
                    break;
                }
                for (int g = 1; g <= count; ++g) {
                    Zone one = z;
                    if (g > 1) one.name = z.name + "#" + std::to_string(g);
                    GroupPlace(z.at, z.radiusM, g, count, one.at);
                    s.zones.push_back(one);
                }
                break;
            }
            const bool hasValue = i + 1 < w.size();
            const std::string v = hasValue ? detail::Lower(w[i + 1]) : std::string();
            float num = 0.0f;
            int whole = 0;
            if (k == "off") {
                s.on = false;
                ++i;
            } else if (k == "on") {
                ++i;
            } else if ((k == "auto" || k == "dead_proxies") && (v == "on" || v == "off")) {
                (k == "auto" ? s.autoZones : s.deadProxies) = v == "on";
                i += 2;
            } else if (k == "live" && hasValue && detail::Integer(v, &whole) && whole >= 1 && whole <= kMostLive) {
                s.live = whole;
                i += 2;
            } else if (k == "near" && hasValue && detail::Number(v, &num)) {
                nearM = num;
                sawNear = true;
                i += 2;
            } else if (k == "far" && hasValue && detail::Number(v, &num)) {
                farM = num;
                sawFar = true;
                i += 2;
            } else if (k == "spacing" && hasValue && detail::Number(v, &num) && num >= 10.0f && num <= 150.0f) {
                s.spacingM = num;
                i += 2;
            } else if (k == "view" && v == "off") {
                s.viewHalfDeg = 0.0f;
                i += 2;
            } else if (k == "view" && hasValue && detail::Number(v, &num) && num >= kMinViewDeg && num <= kMaxViewDeg) {
                s.viewHalfDeg = num;
                i += 2;
            } else if ((k == "view_los" || k == "road_steer") && (v == "on" || v == "off")) {
                (k == "view_los" ? s.viewLos : s.roadSteer) = v == "on";
                i += 2;
            } else if (k == "view_near" && hasValue && detail::Number(v, &num) && num >= 0.0f && num <= kMostViewNearM) {
                s.viewNearM = num;
                i += 2;
            } else if (k == "roads" && v == "off") {
                s.roadsPct = 0;
                i += 2;
            } else if (k == "roads" && hasValue && detail::Integer(v, &whole) && whole >= 0 && whole <= 100) {
                s.roadsPct = whole;
                i += 2;
            } else if (k == "animals" && v == "off") {
                s.animals = 0;
                i += 2;
            } else if (k == "animals" && hasValue && detail::Integer(v, &whole) && whole >= 1 && whole <= kMostAnimals) {
                s.animals = whole;
                i += 2;
            } else if (k == "mongols" && v == "off") {
                s.mongols = 1;
                i += 2;
            } else if (k == "mongols" && hasValue && detail::Integer(v, &whole) && whole >= 1 && whole <= kMostMongols) {
                s.mongols = whole;
                i += 2;
            } else {
                fail(line);
                break;
            }
        }
    }
    // The ring stays inside the frame budget's 60..150 m.
    if (sawNear || sawFar) {
        if (nearM >= kMinNearM && farM <= kMaxFarM && nearM + 10.0f <= farM) {
            s.nearM = nearM;
            s.farM = farM;
        } else {
            fail("near/far outside 60..150 m");
        }
    }
    if (bad) *bad = notUnderstood;
    return s;
}

// --- Marking -------------------------------------------------------------------------------------

// The next free mark name in the file's text: mark_<n>, one past the highest.
inline std::string NextMarkName(const std::string& text) {
    int most = 0;
    for (size_t at = text.find("mark_"); at != std::string::npos; at = text.find("mark_", at + 5)) {
        int n = 0;
        size_t i = at + 5;
        bool digits = false;
        while (i < text.size() && text[i] >= '0' && text[i] <= '9') {
            n = n * 10 + (text[i] - '0');
            ++i;
            digits = true;
            if (n > 1000000) break;
        }
        if (digits && n > most) most = n;
    }
    return "mark_" + std::to_string(most + 1);
}

// One zone line (metres, one decimal), as Ctrl+F7 appends it.
inline std::string ZoneLine(const std::string& name, const float atCm[3], float radiusM, Kind k, int count,
                            int respawnMin, float facingDeg) {
    char b[200];
    std::snprintf(b, sizeof(b), "zone %s %.1f %.1f %.1f %.0f %s %d %d %.0f\n", name.c_str(), atCm[0] / 100.0f,
                  atCm[1] / 100.0f, atCm[2] / 100.0f, radiusM, KindName(k), count, respawnMin, facingDeg);
    return b;
}

// The file with the zone `name`'s kind changed (its line found by "zone <name> "); the text as it
// was when there is no such line.
inline std::string WithKind(const std::string& text, const std::string& name, Kind k) {
    const std::string head = "zone " + name + " ";
    size_t at = text.rfind(head);
    while (at != std::string::npos && at > 0 && text[at - 1] != '\n') at = at ? text.rfind(head, at - 1) : std::string::npos;
    if (at == std::string::npos) return text;
    const size_t end = text.find('\n', at);
    const std::string line = text.substr(at, end == std::string::npos ? std::string::npos : end - at);
    std::istringstream in(line);
    std::vector<std::string> w;
    for (std::string t; in >> t;) w.push_back(t);
    if (w.size() < 7) return text;
    w[6] = KindName(k);
    std::string out;
    for (size_t i = 0; i < w.size(); ++i) out += (i ? " " : "") + w[i];
    return text.substr(0, at) + out + (end == std::string::npos ? std::string() : text.substr(end));
}

// --- The automatic zones (docs/SPAWN-ZONES.md 3.1) ------------------------------------------------

// A map location (HERODESTK, Fortress.h KindName) and a road (ROADK: 0 primary).
struct Anchor {
    int kind = -1;
    float at[3] = {};
};
struct Road {
    int kind = -1;
    std::vector<float> points;  // x, y, z each (cm)
};

inline constexpr float kRoadEveryM = 400.0f;      // one patrol each this far along a primary road
inline constexpr float kAutoApartM = 120.0f;      // no two zones nearer than this
inline constexpr size_t kMostAuto = 400;

struct AutoStats {
    int roads = 0, anchors = 0, made = 0, tooNear = 0, capped = 0;
    int byKind[kKinds] = {};
};

namespace detail {
inline float Flat(const float a[3], const float b[3]) {
    return std::hypot(a[0] - b[0], a[1] - b[1]);
}
// 0..1 from a seed and a salt.
inline float Frac(uint64_t seed, uint64_t salt) {
    return static_cast<float>(Mix(seed ^ (salt * 0x632BE59BD9B4E019ull)) >> 40) / static_cast<float>(1ull << 24);
}
inline uint64_t SeedOf(const float at[3]) {
    const int64_t x = static_cast<int64_t>(std::floor(at[0] / 100.0f));
    const int64_t y = static_cast<int64_t>(std::floor(at[1] / 100.0f));
    return Mix(static_cast<uint64_t>(x) * 0x100000001B3ull ^ static_cast<uint64_t>(y));
}
}  // namespace detail

inline std::string AutoName(Kind k, const float at[3]) {
    char b[80];
    std::snprintf(b, sizeof(b), "auto_%s_%.0f_%.0f", KindName(k), std::floor(at[0] / 100.0f), std::floor(at[1] / 100.0f));
    return b;
}

// Zones made from what the game has, the same every load (seeded by place). `taken`: the zones
// already there (the marked ones), kept kAutoApartM clear.
inline std::vector<Zone> AutoZones(const std::vector<Anchor>& anchors, const std::vector<Road>& roads,
                                   const std::vector<Zone>& taken, AutoStats* stats = nullptr) {
    AutoStats st;
    std::vector<Zone> out;
    auto clear = [&](const float at[3]) {
        for (const Zone& z : taken) {
            if (detail::Flat(z.at, at) < kAutoApartM * 100.0f) return false;
        }
        for (const Zone& z : out) {
            if (detail::Flat(z.at, at) < kAutoApartM * 100.0f) return false;
        }
        return true;
    };
    // `turn`: added to the seeded angle (the second zone of a place goes opposite the first).
    auto add = [&](Kind k, const float base[3], float minM, float maxM, uint64_t seed, int respawn, float turn = 0.0f) {
        float at[3] = {base[0], base[1], base[2]};
        if (maxM > 0.0f) {
            const float a = detail::Frac(seed, 1) * 6.2831853f + turn;
            const float r = (minM + (maxM - minM) * detail::Frac(seed, 2)) * 100.0f;
            at[0] += std::cos(a) * r;
            at[1] += std::sin(a) * r;
        }
        if (out.size() >= kMostAuto) {
            ++st.capped;
            return;
        }
        if (!clear(at)) {
            ++st.tooNear;
            return;
        }
        Zone z;
        z.kind = k;
        std::copy(at, at + 3, z.at);
        z.name = AutoName(k, at);
        z.radiusM = 30.0f;
        z.respawnMin = respawn;
        z.facingDeg = detail::Frac(seed, 3) * 360.0f;
        z.source = Source::Auto;
        out.push_back(z);
        ++st.made;
        ++st.byKind[static_cast<int>(k)];
    };
    // Places first (their zones mean the most), then the roads between them.
    for (const Anchor& a : anchors) {
        const uint64_t seed = detail::SeedOf(a.at);
        bool used = true;
        switch (a.kind) {
            case 3: case 4: case 5:  // Farmstead, Roadblock, Warcamp: an outpost and the dead round the camp
                add(Kind::Outpost, a.at, 120.0f, 200.0f, seed, 20);
                add(Kind::Dead, a.at, 120.0f, 200.0f, seed, 0, 3.14159265f);
                break;
            case 0: case 2: case 25:  // Town, MajorHub, Castle: a patrol and a hostage scene at the edge
                add(Kind::Patrol, a.at, 150.0f, 220.0f, seed, 20);
                add(Kind::Hostage, a.at, 150.0f, 220.0f, seed, 30, 3.14159265f);
                break;
            case 7: case 10: case 11: case 12: case 14:  // shrines, haiku, onsen: 1 in 3
                if (detail::Frac(seed, 7) < 1.0f / 3.0f) {
                    add(detail::Frac(seed, 8) < 0.5f ? Kind::Outpost : Kind::Hostage, a.at, 25.0f, 40.0f, seed, 30);
                } else {
                    used = false;
                }
                break;
            case 26: case 42:  // Landmark, Quaternary: 1 in 4
                if (detail::Frac(seed, 9) < 0.25f) add(Kind::Patrol, a.at, 30.0f, 60.0f, seed, 20);
                else used = false;
                break;
            default: used = false;
        }
        st.anchors += used ? 1 : 0;
    }
    for (const Road& r : roads) {
        if (r.kind != 0 || r.points.size() < 6) continue;
        ++st.roads;
        float walked = kRoadEveryM * 0.5f * 100.0f;  // the first half way in
        const size_t n = r.points.size() / 3;
        for (size_t i = 1; i < n; ++i) {
            const float* p = &r.points[(i - 1) * 3];
            const float* q = &r.points[i * 3];
            const float dx = q[0] - p[0], dy = q[1] - p[1];
            const float len = std::hypot(dx, dy);
            if (!std::isfinite(len) || len <= 0.0f) continue;
            float along = kRoadEveryM * 100.0f - walked;  // where in this piece the next one falls
            while (along <= len) {
                const float t = along / len;
                float at[3] = {p[0] + dx * t, p[1] + dy * t, p[2] + (q[2] - p[2]) * t};
                const uint64_t seed = detail::SeedOf(at);
                const float side = detail::Frac(seed, 4) < 0.5f ? -1.0f : 1.0f;
                const float off = (25.0f + 15.0f * detail::Frac(seed, 5)) * 100.0f * side;
                at[0] += -dy / len * off;
                at[1] += dx / len * off;
                add(Kind::Patrol, at, 0.0f, 0.0f, seed, 20);
                along += kRoadEveryM * 100.0f;
            }
            walked = std::fmod(walked + len, kRoadEveryM * 100.0f);
        }
    }
    if (stats) *stats = st;
    return out;
}

// --- The territory's say (Territory.h's book) -------------------------------------------------

inline constexpr float kPlaceReachM = 500.0f;  // a place's zones: within this of it

// A place of the territory book as zones need it: its state (territory::State as a number:
// 0 occupied, 1 clearing, 2 freed, 3 raided, 4 lost) and fortify level (0..3).
struct PlaceIn {
    uint64_t id = 0;
    float at[3] = {};
    int state = 0;
    int fort = 0;
};
inline bool Freed(int state) { return state == 2; }
inline bool Raided(int state) { return state == 3; }
inline bool MongolHeld(int state) { return state == 0 || state == 1 || state == 4; }

// --- The battlefield dead round a stronghold (fortress_react.txt `dead`) ---------------------------
//
// A place the Mongols hold at fortify level 3 (a stronghold) is littered with the dead: the game's
// own JapaneseDead encounters (five bodies each, CDeadJob x5 [live, battlefield probe 20]) called to
// spots in the camp's own area, 30..60 m from its centre, through the zones' redirect. There are
// five JapaneseDead proxies, each one group at a time (docs/SPAWN-ZONES.md 1), so at most five
// groups; the roadside dead share them. Twice as many spots as groups are made (a spot the game
// refuses, off its path mesh: in a wall, water or rock, gives way to the next), and at most
// `ownerWant` of a place's spots are up or waiting at once. They wake nearer than the other zones
// (kBfNearM, inside the camp) and only out of a wider view (kBfViewHalfRad). Nothing is saved: the
// spots come from the place's id, the same every load, while it stays level 3.

inline constexpr int kDeadPerGroup = 5;        // bodies in one JapaneseDead encounter
inline constexpr int kDeadMostGroups = 5;      // the JapaneseDead proxies
inline constexpr int kDeadMostBodies = 25;
inline constexpr float kBfRingInM = 30.0f, kBfRingOutM = 60.0f;
inline constexpr float kBfNearM = 15.0f;       // the wake ring's inside for these spots
inline constexpr float kBfViewHalfRad = 1.40f; // 80 degrees each side of the head: no pop-in at the edge
inline constexpr float kBfSpacingM = 12.0f;    // the pool's spacing while one of these spawns
inline constexpr float kBfMinApartM = 12.0f;   // two spots of a place at least this far apart
inline constexpr int kBfMostRefusals = 3;      // a spot the game refused this often rests 60 s

// Groups for `bodies` (fortress_react.txt `dead`): five a group, rounded up, at most the proxies.
inline int DeadGroupsFor(int bodies) {
    if (bodies <= 0) return 0;
    return std::min(kDeadMostGroups, (std::min(bodies, kDeadMostBodies) + kDeadPerGroup - 1) / kDeadPerGroup);
}
inline int BattlefieldSpotCount(int groups) { return groups <= 0 ? 0 : std::min(2 * groups, 2 * kDeadMostGroups); }

inline bool Stronghold(const PlaceIn& p) { return p.id && MongolHeld(p.state) && p.fort >= 3; }

// The spots of a stronghold: evenly round, each turned a little and at its own distance (seeded
// by the place's id), facing out from the centre; named bf_<id>_<k>.
inline void BattlefieldSpots(const PlaceIn& p, int groups, std::vector<Zone>* out) {
    const int n = BattlefieldSpotCount(groups);
    if (n <= 0 || !Stronghold(p)) return;
    const uint64_t seed = detail::Mix(p.id ^ 0xBA77EF1E1Dull);
    const float base = detail::Frac(seed, 21) * 6.2831853f;
    const float sector = 6.2831853f / static_cast<float>(n);
    for (int k = 0; k < n; ++k) {
        Zone z;
        const float a = base + sector * (static_cast<float>(k) + 0.4f * (detail::Frac(seed, 100 + k) - 0.5f));
        const float r = (kBfRingInM + (kBfRingOutM - kBfRingInM) * detail::Frac(seed, 200 + k)) * 100.0f;
        z.at[0] = p.at[0] + std::cos(a) * r;
        z.at[1] = p.at[1] + std::sin(a) * r;
        z.at[2] = p.at[2];
        char b[64];
        std::snprintf(b, sizeof(b), "bf_%llX_%d", static_cast<unsigned long long>(p.id), k + 1);
        z.name = b;
        z.radiusM = 10.0f;
        z.kind = Kind::Dead;
        z.respawnMin = 0;
        z.facingDeg = std::fmod(a * 57.29578f + 360.0f, 360.0f);
        z.source = Source::Battlefield;
        z.owner = p.id;
        z.ownerWant = std::min(groups, kDeadMostGroups);
        out->push_back(z);
    }
}

// The strongholds the zones hold dead for, with their groups (for the batch lines).
struct DeadOwner {
    uint64_t id = 0;
    int groups = 0, spots = 0;
};
inline std::vector<DeadOwner> DeadOwners(const std::vector<Zone>& zones) {
    std::vector<DeadOwner> out;
    for (const Zone& z : zones) {
        if (z.source != Source::Battlefield) continue;
        auto it = std::find_if(out.begin(), out.end(), [&](const DeadOwner& o) { return o.id == z.owner; });
        if (it == out.end()) {
            out.push_back({z.owner, z.ownerWant, 1});
        } else {
            ++it->spots;
        }
    }
    return out;
}

// The zones the book adds: a freed place keeps one dead zone (the battle happened); a place the
// Mongols hold with fortify level L gets L more groups outside it (150..250 m: fortress_react's
// garrison growth is inside), the first of them Oni from level 2.
// `deadGroups` (DeadGroupsFor fortress_react.txt's `dead`; 0 none): a stronghold's battlefield dead.
inline std::vector<Zone> PlaceZones(const std::vector<PlaceIn>& places, int deadGroups = 0) {
    std::vector<Zone> out;
    for (const PlaceIn& p : places) {
        if (!p.id) continue;
        BattlefieldSpots(p, deadGroups, &out);
        const uint64_t seed = detail::Mix(p.id);
        char b[64];
        if (Freed(p.state)) {
            Zone z;
            const float a = detail::Frac(seed, 11) * 6.2831853f;
            z.at[0] = p.at[0] + std::cos(a) * 8000.0f;
            z.at[1] = p.at[1] + std::sin(a) * 8000.0f;
            z.at[2] = p.at[2];
            std::snprintf(b, sizeof(b), "freed_%llX", static_cast<unsigned long long>(p.id));
            z.name = b;
            z.kind = Kind::Dead;
            z.respawnMin = 0;
            z.source = Source::Freed;
            out.push_back(z);
        } else if (MongolHeld(p.state) && p.fort > 0) {
            const int n = std::min(p.fort, 3);
            for (int k = 1; k <= n; ++k) {
                Zone z;
                const float a = (detail::Frac(seed, 12) + static_cast<float>(k) / static_cast<float>(n)) * 6.2831853f;
                const float r = (150.0f + 100.0f * detail::Frac(seed, 13 + k)) * 100.0f;
                z.at[0] = p.at[0] + std::cos(a) * r;
                z.at[1] = p.at[1] + std::sin(a) * r;
                z.at[2] = p.at[2];
                std::snprintf(b, sizeof(b), "fort_%llX_%d", static_cast<unsigned long long>(p.id), k);
                z.name = b;
                z.kind = k == 1 && p.fort >= 2 ? Kind::Oni : Kind::Patrol;
                z.respawnMin = 20;
                z.source = Source::Fort;
                out.push_back(z);
            }
        }
    }
    return out;
}

// Whether a zone sleeps for the territory: within kPlaceReachM of a freed place and of no raided
// one (a raid wakes them). Dead zones never sleep: the dead stay.
inline bool Dormant(const Zone& z, const std::vector<PlaceIn>& places, const PlaceIn** why = nullptr) {
    if (z.kind == Kind::Dead) return false;
    const PlaceIn* freed = nullptr;
    for (const PlaceIn& p : places) {
        if (detail::Flat(z.at, p.at) > kPlaceReachM * 100.0f) continue;
        if (Raided(p.state)) return false;
        if (Freed(p.state) && !freed) freed = &p;
    }
    if (why) *why = freed;
    return freed != nullptr;
}

// --- The wake rule -----------------------------------------------------------------------------

inline constexpr float kViewHalfRad = 1.05f;  // 60 degrees each side of the head (Overrun.h's)

// `spot` in the view of an eye at `eye` looking along `yaw` (radians, 0 is +X).
inline bool InView(const float spot[3], const float eye[3], float yaw, float halfRad = kViewHalfRad) {
    const float dx = spot[0] - eye[0], dy = spot[1] - eye[1];
    if (!std::isfinite(dx) || !std::isfinite(dy) || !std::isfinite(yaw)) return true;
    if (dx * dx + dy * dy < 1.0f) return true;
    float off = std::atan2(dy, dx) - yaw;
    while (off > 3.14159265f) off -= 6.2831853f;
    while (off < -3.14159265f) off += 6.2831853f;
    return std::fabs(off) <= halfRad;
}

enum class Why : uint8_t { Due, TooNear, TooFar, InView, NoView };
inline const char* WhyName(Why w) {
    switch (w) {
        case Why::Due: return "due";
        case Why::TooNear: return "too near";
        case Why::TooFar: return "too far";
        case Why::InView: return "in view";
        case Why::NoView: return "the head's view not known";
    }
    return "?";
}

inline Why WakeWhy(float distM, bool viewKnown, bool inView, const Settings& s, float nearM = -1.0f) {
    if (distM < (nearM >= 0.0f ? nearM : s.nearM)) return Why::TooNear;
    if (distM > s.farM) return Why::TooFar;
    if (!viewKnown) return Why::NoView;
    if (inView) return Why::InView;
    return Why::Due;
}

// A zone's own wake ring's inside and view cone: the battlefield dead wake inside the camp, out
// of a wider view.
inline float NearOf(const Zone& z, const Settings& s) { return z.source == Source::Battlefield ? kBfNearM : s.nearM; }
// The never-in-view rule's half angle widens a zone's own (a zone woken at 70 degrees would be refused
// by the rule at the game's draw, docs/WORLD-SPAWNS.md).
inline float ViewOf(const Zone& z, float ruleHalfDeg = 0.0f) {
    const float own = z.source == Source::Battlefield ? kBfViewHalfRad : kViewHalfRad;
    return std::max(own, ruleHalfDeg * 0.0174532925f);
}
inline float SpacingOf(const Zone& z, const Settings& s) {
    return z.source == Source::Battlefield ? std::min(kBfSpacingM, s.spacingM) : s.spacingM;
}

// The game's answer when +0x9FAC70 gives no proxy (its status word, [rsp+0x74] in state 6).
inline const char* RefusalName(int code) {
    switch (code) {
        case 1: return "no entry drawn";
        case 2: return "the entry's proxy not configured";
        case 4: return "no path polygon";
        case 5: return "no path mesh";
        case 6: return "too near a live group of the pool";
        case 7: return "too near a live group of its pool group";
        case 8: return "too near the same proxy's group";
        case 9: return "in the onryō's view (the mod's rule, SpawnView.h)";
        default: return "refused";
    }
}
inline constexpr int kRefusalKinds = 10;
inline constexpr int kRefusedInView = 9;  // not the game's: the mod's never-in-view rule

// --- The open world's pools (docs/WORLD-SPAWNS.md) ------------------------------------------------

inline constexpr int kEncJapanese = 0, kEncMongolOnly = 3, kEncMongolHostage = 4, kEncPredator = 15, kEncPrey = 16;
inline constexpr uint32_t kAnimalMask = (1u << kEncPredator) | (1u << kEncPrey);
// A pool of animals only (Prey, Predator; not the guide fox): `animals` counts and caps its groups.
inline bool AnimalPool(uint32_t mask) { return mask && (mask & ~kAnimalMask) == 0; }
// A pool of people: `mongols` thins its spacing.
inline bool PeoplePool(uint32_t mask) { return (mask & kPeopleMask) != 0; }
// The game's OnRoad pool kind (pool +0x20).
inline constexpr int32_t kOnRoad = 1;

// The people's spacing with `mongols` (a third with 3), never under kLeastMongolSpacingCm, never
// more than the game's own.
inline float MongolSpacing(float gameCm, int mongols) {
    if (!(gameCm > 0.0f) || mongols <= 1) return gameCm;
    return std::min(gameCm, std::max(gameCm / static_cast<float>(mongols), kLeastMongolSpacingCm));
}

// Whether this road draw of Japanese travellers is made Mongol: `roadsPct` of them, evenly (an
// accumulator, not a die: the same numbers every run).
inline bool RoadSwapDue(int roadsPct, int* acc) {
    if (roadsPct <= 0 || !acc) return false;
    *acc += roadsPct;
    if (*acc < 100) return false;
    *acc -= 100;
    return true;
}

// Whether a spot is within kRoadFreedCm of a freed place (`freed`: their places, flat).
inline bool NearFreed(const float spot[3], const std::vector<std::pair<float, float>>& freed) {
    for (const auto& f : freed) {
        const float dx = spot[0] - f.first, dy = spot[1] - f.second;
        if (dx * dx + dy * dy < kRoadFreedCm * kRoadFreedCm) return true;
    }
    return false;
}

// --- The zones' states ---------------------------------------------------------------------------

enum class Phase : uint8_t { Idle, Dormant, Resting, Paused, Waiting, Live };
inline const char* PhaseName(Phase p) {
    switch (p) {
        case Phase::Idle: return "idle";
        case Phase::Dormant: return "dormant";
        case Phase::Resting: return "resting";
        case Phase::Paused: return "paused";
        case Phase::Waiting: return "waiting";
        case Phase::Live: return "live";
    }
    return "?";
}

inline constexpr uint64_t kWaitMs = 60000;      // a woken zone no pool took this long sleeps
inline constexpr uint64_t kPauseMs = 60000;     // and is not woken again for this long
inline constexpr int kMostRefusals = 10;        // the game refused its spot this often: paused
inline constexpr double kNextLoad = -1.0;       // rests until the next load

struct Run {
    Phase phase = Phase::Idle;
    uint64_t sinceMs = 0;
    uint64_t pauseUntilMs = 0;
    double restUntilS = 0.0;  // the play clock (s); kNextLoad
    int timesCleared = 0;
    bool met = false;         // the onryō came within `near` of its live group
    uintptr_t proxy = 0;      // the proxy object it was given (Live)
    int pool = -1;
    int refusals = 0;
};

// What the director tells the game side to log, and the counts of the summary.
struct Counts {
    int live = 0, waiting = 0, dormant = 0, resting = 0, paused = 0;
    int woke = 0, spawned = 0, cleared = 0, takenAway = 0, slept = 0;
    int refusals[kRefusalKinds] = {};
    int inView = 0, noProxy = 0, notMade = 0, deadSwaps = 0;
};

// The zones and their states; the rules as functions (the game side holds one, under its lock).
class Director {
public:
    // A new set of zones (a load, the file changed, the book's places moved): the states of zones
    // of the same name are kept.
    void SetZones(std::vector<Zone> zones) {
        std::vector<Run> runs(zones.size());
        for (size_t i = 0; i < zones.size(); ++i) {
            for (size_t j = 0; j < zones_.size(); ++j) {
                if (zones_[j].name == zones[i].name) {
                    runs[i] = runs_[j];
                    break;
                }
            }
        }
        zones_ = std::move(zones);
        runs_ = std::move(runs);
    }
    const std::vector<Zone>& zones() const { return zones_; }
    const std::vector<Run>& runs() const { return runs_; }
    Run* RunOf(size_t i) { return i < runs_.size() ? &runs_[i] : nullptr; }
    int Find(const std::string& name) const {
        for (size_t i = 0; i < zones_.size(); ++i) {
            if (zones_[i].name == name) return static_cast<int>(i);
        }
        return -1;
    }

    // A load: groups are gone, rests "until the next load" are over.
    void NewWorld(std::vector<std::string>* lines) {
        for (size_t i = 0; i < runs_.size(); ++i) {
            Run& r = runs_[i];
            if (r.phase == Phase::Live || r.phase == Phase::Waiting) {
                Move(i, Phase::Idle, 0, "a load (the game's groups are new)", lines);
            }
            if (r.phase == Phase::Resting && r.restUntilS == kNextLoad) {
                Move(i, Phase::Idle, 0, "rested until this load", lines);
            }
            r.proxy = 0;
            r.met = false;
            r.refusals = 0;
        }
    }

    // One tick (a few times a second): `dormant[i]` the territory's say; `jin` known (`haveJin`),
    // the view (`viewKnown`); `playS` the play clock. Wakes at most one zone, when none waits and
    // fewer than `live` zone groups are up.
    void Tick(const Settings& s, const std::vector<bool>& dormant, bool haveJin, const float jin[3], bool viewKnown,
              const float eye[3], float yaw, uint64_t nowMs, double playS, std::vector<std::string>* lines) {
        char b[200];
        int live = 0, waiting = 0;
        for (size_t i = 0; i < runs_.size(); ++i) {
            Run& r = runs_[i];
            const Zone& zi = zones_[i];
            const bool bf = zi.source == Source::Battlefield;
            const bool sleep = i < dormant.size() && dormant[i];
            if (sleep && (r.phase == Phase::Idle || r.phase == Phase::Paused || r.phase == Phase::Waiting)) {
                Move(i, Phase::Dormant, nowMs, "its place is freed", lines);
            } else if (!sleep && r.phase == Phase::Dormant) {
                Move(i, Phase::Idle, nowMs, "its place is held by the Mongols again (or raided)", lines);
            }
            if (r.phase == Phase::Resting && r.restUntilS != kNextLoad && playS >= r.restUntilS) {
                Move(i, Phase::Idle, nowMs, "rested", lines);
            }
            if (r.phase == Phase::Paused && nowMs >= r.pauseUntilMs) Move(i, Phase::Idle, nowMs, "pause over", lines, true);
            if (r.phase == Phase::Live) {
                live += bf ? 0 : 1;  // the battlefield dead keep to their stronghold's own count
                if (haveJin && detail::Flat(zones_[i].at, jin) <= s.nearM * 100.0f) r.met = true;
            }
            if (r.phase == Phase::Waiting) {
                const float d = haveJin ? detail::Flat(zones_[i].at, jin) / 100.0f : -1.0f;
                const bool seen = viewKnown && InView(zones_[i].at, eye, yaw, ViewOf(zi, s.viewHalfDeg));
                if (!haveJin) {
                    Move(i, Phase::Idle, nowMs, "the onryō's place not known", lines);
                } else if (d < NearOf(zi, s) || d > s.farM) {
                    std::snprintf(b, sizeof(b), "the onryō left the wake ring (%.0f m)", d);
                    Move(i, Phase::Idle, nowMs, b, lines);
                } else if (seen) {
                    ++counts_.inView;
                    Move(i, Phase::Idle, nowMs, "it came into view before a pool took it", lines);
                } else if (nowMs - r.sinceMs >= kWaitMs) {
                    r.pauseUntilMs = nowMs + kPauseMs;
                    Move(i, Phase::Paused, nowMs, "no pool took it in 60 s; paused 60 s", lines);
                } else {
                    ++waiting;
                }
            }
        }
        if (!s.on || !haveJin || waiting > 0) return;
        int best = -1;
        float bestM = 1e30f;
        bool anyInView = false;
        for (size_t i = 0; i < runs_.size(); ++i) {
            if (runs_[i].phase != Phase::Idle) continue;
            const Zone& z = zones_[i];
            if (z.source == Source::Battlefield ? OwnerBusy(z.owner) >= z.ownerWant : live >= s.live) continue;
            const float d = detail::Flat(z.at, jin) / 100.0f;
            const Why w = WakeWhy(d, viewKnown, viewKnown && InView(z.at, eye, yaw, ViewOf(z, s.viewHalfDeg)), s, NearOf(z, s));
            anyInView = anyInView || w == Why::InView;
            if (w == Why::Due && d < bestM) {
                bestM = d;
                best = static_cast<int>(i);
            }
        }
        if (best < 0) return;
        Run& r = runs_[static_cast<size_t>(best)];
        r.refusals = 0;
        r.met = false;
        r.proxy = 0;
        r.pool = -1;
        if (zones_[static_cast<size_t>(best)].source == Source::Battlefield) {
            const Zone& z = zones_[static_cast<size_t>(best)];
            std::snprintf(b, sizeof(b), "the onryō %.0f m away, out of view; waiting for the dead pool (%d of %d of its stronghold's groups up or waiting)",
                          bestM, OwnerBusy(z.owner), z.ownerWant);
        } else {
            std::snprintf(b, sizeof(b), "the onryō %.0f m away, out of view; waiting for a pool (%d live of %d)", bestM,
                          live, s.live);
        }
        ++counts_.woke;
        Move(static_cast<size_t>(best), Phase::Waiting, nowMs, b, lines, false, "woke");
    }

    // A stronghold's battlefield spots up or waiting.
    int OwnerBusy(uint64_t owner) const {
        int n = 0;
        for (size_t i = 0; i < runs_.size(); ++i) {
            if (zones_[i].source == Source::Battlefield && zones_[i].owner == owner &&
                (runs_[i].phase == Phase::Live || runs_[i].phase == Phase::Waiting)) {
                ++n;
            }
        }
        return n;
    }
    int OwnerLive(uint64_t owner) const {
        int n = 0;
        for (size_t i = 0; i < runs_.size(); ++i) {
            n += zones_[i].source == Source::Battlefield && zones_[i].owner == owner && runs_[i].phase == Phase::Live;
        }
        return n;
    }

    // The zone that waits (the redirect's), or -1.
    int Waiting() const {
        for (size_t i = 0; i < runs_.size(); ++i) {
            if (runs_[i].phase == Phase::Waiting) return static_cast<int>(i);
        }
        return -1;
    }
    bool WaitedPast(int i, uint64_t nowMs, uint64_t ms) const {
        return i >= 0 && static_cast<size_t>(i) < runs_.size() && nowMs - runs_[static_cast<size_t>(i)].sinceMs >= ms;
    }

    // The game's spawn took the zone: pool, the proxy object given.
    void Spawned(int i, int pool, uintptr_t proxy, const char* proxyText, uint64_t nowMs, std::vector<std::string>* lines) {
        if (i < 0 || static_cast<size_t>(i) >= runs_.size() || runs_[static_cast<size_t>(i)].phase != Phase::Waiting) return;
        Run& r = runs_[static_cast<size_t>(i)];
        char b[240];
        std::snprintf(b, sizeof(b), "pool %d, proxy %s (%s), %.1f s after it woke", pool, proxyText,
                      KindName(zones_[static_cast<size_t>(i)].kind), (nowMs - r.sinceMs) / 1000.0);
        r.pool = pool;
        r.proxy = proxy;
        r.met = false;
        ++counts_.spawned;
        Move(static_cast<size_t>(i), Phase::Live, nowMs, b, lines, false, "spawned");
    }
    // The game refused the zone's spot (RefusalName(code)); kMostRefusals pause it.
    void Refused(int i, int code, uint64_t nowMs, std::vector<std::string>* lines) {
        if (i < 0 || static_cast<size_t>(i) >= runs_.size()) return;
        Run& r = runs_[static_cast<size_t>(i)];
        ++counts_.refusals[code >= 0 && code < kRefusalKinds ? code : 0];
        const int most = zones_[static_cast<size_t>(i)].source == Source::Battlefield ? kBfMostRefusals : kMostRefusals;
        if (r.phase != Phase::Waiting || ++r.refusals < most) return;
        char b[160];
        std::snprintf(b, sizeof(b), "the game refused its spot %d times (last: %s); paused 60 s", r.refusals,
                      RefusalName(code));
        r.pauseUntilMs = nowMs + kPauseMs;
        Move(static_cast<size_t>(i), Phase::Paused, nowMs, b, lines);
    }
    void NoProxy(int i, uint64_t nowMs, std::vector<std::string>* lines) {
        ++counts_.noProxy;
        if (i < 0 || static_cast<size_t>(i) >= runs_.size() || runs_[static_cast<size_t>(i)].phase != Phase::Waiting) return;
        runs_[static_cast<size_t>(i)].pauseUntilMs = nowMs + kPauseMs;
        Move(static_cast<size_t>(i), Phase::Paused, nowMs, "no free proxy of its kind (each gives one group at a time); paused 60 s",
             lines);
    }
    // The proxy it was given never got an instance (the game's spawn stopped after the swap).
    void NotMade(int i, uint64_t nowMs, std::vector<std::string>* lines) {
        if (i < 0 || static_cast<size_t>(i) >= runs_.size() || runs_[static_cast<size_t>(i)].phase != Phase::Live) return;
        Run& r = runs_[static_cast<size_t>(i)];
        r.proxy = 0;
        r.pauseUntilMs = nowMs + kPauseMs;
        ++counts_.notMade;
        Move(static_cast<size_t>(i), Phase::Paused, nowMs, "the game did not instantiate its proxy; paused 60 s", lines);
    }
    // The live group's proxy has no instance now: cleared if the onryō met it, else taken away
    // by the game (far). `distM` the onryō from the zone then.
    void Gone(int i, float distM, uint64_t nowMs, double playS, std::vector<std::string>* lines) {
        if (i < 0 || static_cast<size_t>(i) >= runs_.size()) return;
        Run& r = runs_[static_cast<size_t>(i)];
        if (r.phase != Phase::Live) return;
        const Zone& z = zones_[static_cast<size_t>(i)];
        char b[200];
        r.proxy = 0;
        if (z.source == Source::Battlefield) {  // the dead come back whenever the onryō does, while it is a stronghold
            ++counts_.takenAway;
            std::snprintf(b, sizeof(b), "the game took the dead away (the onryō %.0f m away); back when the onryō returns",
                          distM);
            Move(static_cast<size_t>(i), Phase::Idle, nowMs, b, lines);
        } else if (r.met) {
            ++r.timesCleared;
            ++counts_.cleared;
            r.restUntilS = z.respawnMin > 0 ? playS + z.respawnMin * 60.0 : kNextLoad;
            if (z.respawnMin > 0) {
                std::snprintf(b, sizeof(b), "the group is gone after the onryō met it (%.0f m now), %d time(s); respawn in %d min",
                              distM, r.timesCleared, z.respawnMin);
            } else {
                std::snprintf(b, sizeof(b), "the group is gone after the onryō met it (%.0f m now), %d time(s); back at the next load",
                              distM, r.timesCleared);
            }
            Move(static_cast<size_t>(i), Phase::Resting, nowMs, b, lines, false, "cleared");
        } else {
            ++counts_.takenAway;
            std::snprintf(b, sizeof(b), "the game took its group away, never met (the onryō %.0f m away)", distM);
            Move(static_cast<size_t>(i), Phase::Idle, nowMs, b, lines);
        }
    }

    // From the book: a zone's clears and rest.
    void Restore(const std::string& name, int timesCleared, double restUntilS) {
        const int i = Find(name);
        if (i < 0) return;
        Run& r = runs_[static_cast<size_t>(i)];
        r.timesCleared = timesCleared;
        if (restUntilS > 0.0 && r.phase != Phase::Live && r.phase != Phase::Waiting) {
            r.restUntilS = restUntilS;
            r.phase = Phase::Resting;
        }
    }

    Counts& counts() { return counts_; }
    Counts Tally() const {
        Counts c = counts_;
        c.live = c.waiting = c.dormant = c.resting = c.paused = 0;
        for (const Run& r : runs_) {
            c.live += r.phase == Phase::Live;
            c.waiting += r.phase == Phase::Waiting;
            c.dormant += r.phase == Phase::Dormant;
            c.resting += r.phase == Phase::Resting;
            c.paused += r.phase == Phase::Paused;
        }
        return c;
    }

private:
    void Move(size_t i, Phase to, uint64_t nowMs, const std::string& why, std::vector<std::string>* lines,
              bool quiet = false, const char* verb = nullptr) {
        Run& r = runs_[i];
        if (r.phase == to) return;
        const Phase from = r.phase;
        r.phase = to;
        r.sinceMs = nowMs;
        if (from == Phase::Waiting && to != Phase::Live) ++counts_.slept;
        if (quiet || !lines) return;
        const Zone& z = zones_[i];
        const char* v = verb ? verb
                        : to == Phase::Idle ? (from == Phase::Live ? "free again" : from == Phase::Waiting ? "sleeps" : "ready")
                                                      : to == Phase::Dormant ? "dormant"
                                                                             : to == Phase::Paused ? "sleeps"
                                                                                                   : PhaseName(to);
        lines->push_back("zones: " + z.name + " (" + KindName(z.kind) + ", " + SourceName(z.source) + ") " + v + ": " + why);
    }

    std::vector<Zone> zones_;
    std::vector<Run> runs_;
    Counts counts_;
};

// The 10 s summary.
inline std::string SummaryLine(size_t zones, size_t autoZones, size_t placeZones, const Counts& c, int liveCap,
                               bool on) {
    char b[600];
    std::snprintf(b, sizeof(b),
                  "zones: %zu zones (%zu auto, %zu from the book's places)%s, %d live of %d, %d waiting, %d dormant, "
                  "%d resting, %d paused; so far woke %d, spawned %d, cleared %d, taken away %d, slept %d; refusals: "
                  "in view %d, no free proxy %d, spot %d (nav %d, spacing %d, no entry %d); dead proxies swapped %d",
                  zones, autoZones, placeZones, on ? "" : " (OFF)", c.live, liveCap, c.waiting, c.dormant, c.resting,
                  c.paused, c.woke, c.spawned, c.cleared, c.takenAway, c.slept, c.inView + c.refusals[kRefusedInView], c.noProxy,
                  c.refusals[0] + c.refusals[1] + c.refusals[2] + c.refusals[4] + c.refusals[5] + c.refusals[6] +
                      c.refusals[7] + c.refusals[8],
                  c.refusals[4] + c.refusals[5], c.refusals[6] + c.refusals[7] + c.refusals[8], c.refusals[1],
                  c.deadSwaps);
    return b;
}

// --- The zone book (one file per game slot, beside the territory book) -------------------------

struct BookEntry {
    std::string name;
    int timesCleared = 0;
    double restUntilS = 0.0;  // the play clock; kNextLoad
};

// "zones 1", "play <s>", then "<name> <times cleared> <rest until s | -1>" for each zone with a
// record.
inline std::string SaveBook(double playS, const Director& d) {
    std::ostringstream o;
    o << "zones 1\n";
    char b[64];
    std::snprintf(b, sizeof(b), "play %.0f\n", playS);
    o << b;
    for (size_t i = 0; i < d.zones().size(); ++i) {
        const Run& r = d.runs()[i];
        const bool resting = r.phase == Phase::Resting;
        if (!r.timesCleared && !resting) continue;
        std::snprintf(b, sizeof(b), " %d %.0f\n", r.timesCleared, resting ? r.restUntilS : 0.0);
        o << d.zones()[i].name << b;
    }
    return o.str();
}

// False when the text is not a zone book. `bad` lines not understood.
inline bool LoadBook(const std::string& text, double* playS, std::vector<BookEntry>* out, int* bad = nullptr) {
    std::istringstream in(text);
    std::string line;
    int notUnderstood = 0;
    if (!std::getline(in, line) || line.rfind("zones 1", 0) != 0) return false;
    *playS = 0.0;
    out->clear();
    while (std::getline(in, line)) {
        std::istringstream w(line);
        std::string a, b2, c;
        if (!(w >> a)) continue;
        float v = 0.0f;
        if (a == "play" && (w >> b2) && detail::Number(b2, &v) && v >= 0.0f) {
            *playS = v;
            continue;
        }
        int times = 0;
        float rest = 0.0f;
        if ((w >> b2 >> c) && detail::Integer(b2, &times) && times >= 0 && detail::Number(c, &rest)) {
            out->push_back({a, times, rest < 0.0f ? kNextLoad : static_cast<double>(rest)});
        } else {
            ++notUnderstood;
        }
    }
    if (bad) *bad = notUnderstood;
    return true;
}

}  // namespace tsv::spawnzones
