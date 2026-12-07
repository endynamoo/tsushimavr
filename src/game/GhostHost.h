#pragma once

#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <vector>

// "Ghost Host" (the mod's own name), the first hand-sign spell (game/HandSigns.h, research
// build/housekeeping/captures/HAND-SIGN-SPELLS-RESEARCH.md section 5, option A: echo strikes).
//
// On cast: every enemy in the fight near Jin (in the census or fought lately, within `range`,
// at most `most`) gets an invisible ghost, an anchor `anchor` cm in front of him toward Jin.
// Each swing of the player's that is a cut or a thrust and fast enough (`speed` at its peak)
// gives every ghosted enemy one hit at its end (the enemy Jin's own blade hit in that swing is
// skipped, so nobody is hit twice), from a line-of-sight ray from his ghost's anchor, at `echo`
// times the weapon's damage. An enemy who guards (reacting to Jin) takes it as a blocked hit,
// unless the swing was heavy (through his guard). Each echo hit costs `per hit` Resolve, each
// hit Jin takes `per taken`; the spell costs `cost` to cast (refused below it, when Resolve is
// known) and ends when Resolve is spent, after `time` s, or when Jin is down, rides, or a
// cutscene or a menu comes. infinite_resolve.txt makes it free.
//
// ghost_host.txt (the game folder; on with no file, the spell itself needs hand_signs.txt):
//   off              the spell does nothing
//   dry              P2: each swing logs the enemies it would echo (distance, guard, amount,
//                    the ray's answer); no hit, no Resolve
//   resolve probe    P3: on cast, Resolve before and after a direct write of -0.5 (the HUD's
//                    bar: does it move?)
//   echo <0..2>  time <s>  range <m>  most <n>  cost <r>  per hit <r>  per taken <r>
//   speed <cm/s>  anchor <cm>
//
// Pure: tested in tests/ghost_host_selftest.cpp; RealHit.cpp runs it in the camera update.
namespace tsv::ghosthost {

inline constexpr const char* kName = "Ghost Host";
inline constexpr int kMostGhosts = 8;

struct Config {
    bool on = true;
    bool dry = false;
    bool resolveProbe = false;
    float echo = 0.6f;       // of the weapon's damage
    float time = 20.0f;      // s
    float range = 15.0f;     // m
    int most = 6;
    float cost = 1.0f;       // Resolve to cast
    float perHit = 0.10f;    // Resolve per echo hit dealt
    float perTaken = 0.25f;  // Resolve per hit Jin takes
    float speed = 700.0f;    // cm/s: the swing's peak tip speed at least
    float anchor = 130.0f;   // cm in front of him
    int badLines = 0;
};

inline std::vector<std::string> Words(const std::string& line) {
    std::vector<std::string> words;
    size_t i = 0;
    while (i < line.size()) {
        while (i < line.size() && (line[i] == ' ' || line[i] == '\t' || line[i] == '\r')) ++i;
        const size_t start = i;
        while (i < line.size() && line[i] != ' ' && line[i] != '\t' && line[i] != '\r') ++i;
        if (i > start) words.push_back(line.substr(start, i - start));
    }
    return words;
}

inline bool Number(const std::string& word, float lo, float hi, float* out) {
    char* end = nullptr;
    const float v = std::strtof(word.c_str(), &end);
    if (end == word.c_str() || *end != '\0' || !(v >= lo) || !(v <= hi)) return false;
    *out = v;
    return true;
}

inline Config Parse(bool exists, const std::string& text) {
    Config c;
    (void)exists;  // on with no file
    size_t at = 0;
    while (at <= text.size()) {
        size_t end = text.find('\n', at);
        if (end == std::string::npos) end = text.size();
        std::string line = text.substr(at, end - at);
        at = end + 1;
        const size_t hash = line.find('#');
        if (hash != std::string::npos) line.resize(hash);
        const std::vector<std::string> w = Words(line);
        if (w.empty()) continue;
        bool ok = false;
        float v = 0.0f;
        if (w.size() == 1 && w[0] == "off") {
            c.on = false;
            ok = true;
        } else if (w.size() == 1 && w[0] == "dry") {
            c.dry = true;
            ok = true;
        } else if (w.size() == 2 && w[0] == "resolve" && w[1] == "probe") {
            c.resolveProbe = true;
            ok = true;
        } else if (w.size() == 2) {
            if (w[0] == "echo") ok = Number(w[1], 0.0f, 2.0f, &c.echo);
            else if (w[0] == "time") ok = Number(w[1], 1.0f, 300.0f, &c.time);
            else if (w[0] == "range") ok = Number(w[1], 1.0f, 60.0f, &c.range);
            else if (w[0] == "most" && Number(w[1], 1.0f, static_cast<float>(kMostGhosts), &v) &&
                     v == std::floor(v)) {
                c.most = static_cast<int>(v);
                ok = true;
            } else if (w[0] == "cost") ok = Number(w[1], 0.0f, 10.0f, &c.cost);
            else if (w[0] == "speed") ok = Number(w[1], 0.0f, 6000.0f, &c.speed);
            else if (w[0] == "anchor") ok = Number(w[1], 30.0f, 400.0f, &c.anchor);
        } else if (w.size() == 3 && w[0] == "per") {
            if (w[1] == "hit") ok = Number(w[2], 0.0f, 5.0f, &c.perHit);
            else if (w[1] == "taken") ok = Number(w[2], 0.0f, 5.0f, &c.perTaken);
        }
        if (!ok) ++c.badLines;
    }
    return c;
}

// The ghost's anchor on the flat: from the enemy `foe` toward Jin `jin` (x, y in cm, the game's
// Z up), `anchor` cm, but never past half way when Jin is nearer than that (at least 40 cm).
inline bool Anchor(const float jin[2], const float foe[2], float anchor, float out[2]) {
    const float dx = jin[0] - foe[0], dy = jin[1] - foe[1];
    const float apart = std::sqrt(dx * dx + dy * dy);
    if (!(apart > 1.0f) || !std::isfinite(apart)) return false;
    float reach = anchor;
    if (reach > 0.5f * apart) reach = std::fmax(40.0f, 0.5f * apart);
    if (reach > apart) reach = apart;
    out[0] = foe[0] + dx / apart * reach;
    out[1] = foe[1] + dy / apart * reach;
    return true;
}

// An echo hit's damage: the weapon's times `echo`.
inline float EchoAmount(float weapon, float echo) {
    if (!(weapon > 0.0f) || !std::isfinite(weapon)) weapon = 25.0f;  // a katana's
    if (!(echo >= 0.0f)) echo = 0.0f;
    return weapon * echo;
}

// When a swing echoes: once per swing number, at its end (the swing stops, the next one
// starts, or kEchoWaitMs after it qualified), if it ever qualified (a cut or a thrust, its
// peak fast enough). At the end, so the enemy Jin's own blade hit in it is known.
inline constexpr uint64_t kEchoWaitMs = 350;

class EchoTimer {
public:
    // `number` the swing's (0: none yet), `active` whether it is being swung, `qualified` it
    // is a cut or thrust fast enough now. Returns the swing number to echo now, else 0.
    uint32_t Update(uint32_t number, bool active, bool qualified, uint64_t nowMs) {
        uint32_t fire = 0;
        if (number != current_) {
            if (pending_ && current_ != fired_) fire = current_;  // the swing before ended
            current_ = number;
            pending_ = false;
        }
        if (active && qualified && !pending_ && current_ != fired_ && current_ != 0) {
            pending_ = true;
            qualifiedAt_ = nowMs;
        }
        if (fire == 0 && pending_ && current_ != fired_ &&
            (!active || nowMs - qualifiedAt_ >= kEchoWaitMs)) {
            fire = current_;
        }
        if (fire != 0) {
            fired_ = fire;
            if (fire == current_) pending_ = false;
        }
        return fire;
    }
    // The swing now is not echoed (the spell began during it).
    void Skip(uint32_t number) {
        current_ = number;
        fired_ = number;
        pending_ = false;
    }

private:
    uint32_t current_ = 0;
    uint32_t fired_ = 0;
    bool pending_ = false;
    uint64_t qualifiedAt_ = 0;
};

// Why it ends, or None.
enum class End { None, Time, Resolve, Down, Riding, Cutscene, Menu, NoFoes, Off };

inline const char* EndName(End why) {
    switch (why) {
        case End::Time: return "its time is over";
        case End::Resolve: return "Resolve is spent";
        case End::Down: return "Jin is down";
        case End::Riding: return "Jin rides";
        case End::Cutscene: return "a cutscene";
        case End::Menu: return "a menu";
        case End::NoFoes: return "no enemy left in the fight";
        case End::Off: return "ghost_host.txt \"off\"";
        default: return "";
    }
}

struct World {
    bool down = false;
    bool riding = false;
    bool cutscene = false;
    bool menu = false;
    bool resolveKnown = false;
    float resolve = 0.0f;
    bool free = false;  // infinite_resolve.txt
    int foes = 0;       // living ghosted enemies
};

// Its end now, `sinceMs` after it began.
inline End EndNow(const Config& c, const World& w, uint64_t sinceMs) {
    if (!c.on) return End::Off;
    if (w.down) return End::Down;
    if (w.riding) return End::Riding;
    if (w.cutscene) return End::Cutscene;
    if (w.menu) return End::Menu;
    if (static_cast<double>(sinceMs) >= static_cast<double>(c.time) * 1000.0) return End::Time;
    if (!c.dry && !w.free && w.resolveKnown && !(w.resolve > 0.001f)) return End::Resolve;
    if (w.foes <= 0 && sinceMs >= 1500) return End::NoFoes;  // a moment for the list
    return End::None;
}

// The cast: refused when Resolve is known, not free, and under the cost.
inline bool MayCast(const Config& c, bool resolveKnown, float resolve, bool free) {
    if (!c.on) return false;
    if (c.dry || free || !resolveKnown) return true;
    return resolve + 0.001f >= c.cost;
}

// Resolve to take for `hits` echo hits dealt and `taken` hits on Jin.
inline float Drain(const Config& c, int hits, int taken) {
    return c.perHit * static_cast<float>(hits > 0 ? hits : 0) +
           c.perTaken * static_cast<float>(taken > 0 ? taken : 0);
}

}  // namespace tsv::ghosthost
