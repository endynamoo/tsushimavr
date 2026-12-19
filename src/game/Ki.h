#pragma once

// Ki (気): the mod's own resource for its abilities, in keys (2026-12-11; the design:
// build/housekeeping/captures/KI-SYSTEM-DESIGN.md, stage 1). The owner: "We need to rebuild it.
// It's not working. We need to make a new like key system, like KI key."
//
// One pool the mod owns (a float, never written to the game): each whole unit is a key, at most
// `most` (5). Abilities cost whole keys by default (Mushin 1 to begin, then its drain; Kage-Kubi 1;
// Bunshin (ghost_host) 2; Genjutsu 2; the onryō's arts 1, Ikazuchi and Tsukumo 2; Sumigakure 1 without a
// smoke bomb). Ki fills from skilful acts (a perfect parry 0.5, a perfect dodge 0.4, a parry
// 0.1, a kill 0.25) and, out of combat, slowly back up to 1 key. After a load or a respawn it is
// at least `floor` keys.
// The game's own Resolve (the revive, the Ghost weapons) is not touched.
//
// Gadgets too (2026-12-17, the owner: "Make gadgets cost ki so there's always a gadet option
// available. 1 ki per gadet or arrow or kunai or smoke or black bomb or gourd"): an arrow loosed,
// a smoke bomb or any other bomb thrown and a drink from the gourd cost 1 each, a kunai a fifth
// (the full fan of five is 1), instead of ammunition (and of the heal's Resolve). GadgetKi.h has the rules, GadgetKiGame.cpp the game.
//
// ki.txt (the game folder; the defaults without it), words on any line, `#` a comment:
//   off                      the old path: the mod's abilities spend the game's Resolve
//   free                     the mod's abilities cost nothing (infinite_resolve.txt does not,
//                            while Ki is on: it keeps the game's Resolve full only)
//   most <keys>              1 to 10 (5)
//   start <keys>             what a session starts with (3)
//   floor <keys>             at least this after a load or a respawn (2)
//   regen <Ki/s>             out of combat only (0.05), up to `regen_to` keys (1)
//   calm <s>                 out of combat: no aware enemy for this long (10)
//   koiguchi_regen <x>       in combat, while the thumb holds the katana's hilt up (the koiguchi,
//                            Koiguchi.h: the left grip on the scabbard and L3) and 1 s after, Ki
//                            fills at `regen` times this (2: 0.1 Ki/s), up to `most`; 0: none
//   cost <ability> <keys>    mushin kage_kubi iai raiken, and the jutsu: gofu hitodama urami onibi
//                            ikazuchi tsukumo sumigakure ghost_host genjutsu kagefumi reigan
//                            nukegara shijima kanashibari (the old chi_homura kemuri hachiman
//                            spirit_dog are read as urami sumigakure ikazuchi tsukumo), and the
//                            gadgets: arrow kunai smoke bomb gourd (0: free)
//   gadgets ki | ammo        what pays for the gadgets: Ki (the default), or the game's own
//                            ammunition and the heal's Resolve, as before 2026-12-17
//   cooldown <ability> <s>   Ki's own cooldown (0: the ability's own only, stage 1); no gadgets
//   gain <source> <Ki>       perfect_parry perfect_dodge parry kill clean_kill decapitation
//                            hand_to_hand standoff_win
//   mushin_drain <s>         real seconds per key while Mushin runs (0, the default: the cost once;
//                            Mushin is a toggle by the kick, 2026-12-11)
//   mushin_swing <Ki>        more per Mushin draw-cut (0)
//
// Pure: no game or Windows code (tests/ki_selftest.cpp). The game side is KiGame.cpp.

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <mutex>
#include <string>

namespace tsv::ki {

inline constexpr const char* kName = "ki";

// The jutsu's rows (2026-12-16, docs/JUTSU-TREE.md): the four Legends copies' rows are the arts
// that took their place (Urami, Sumigakure, Ikazuchi, Tsukumo; their old ids still read in
// ki.txt), then the new arts.
enum class Ability : uint8_t {
    Mushin, KageKubi, Iai, Urami, GhostHost, Sumigakure, Ikazuchi, Tsukumo, Genjutsu, Raiken,
    Kanashibari, Gofu, Hitodama, Onibi, Kagefumi, Reigan, Nukegara, Shijima,
    // The gadgets (GadgetKi.h), last (IsGadget): one use each.
    Arrow, Kunai, Smoke, Bomb, Gourd, Count,
    // The replaced rows' names, for the code not moved yet: each is the art that took its place.
    ChiHomura = Urami, Kemuri = Sumigakure, Hachiman = Ikazuchi, SpiritDog = Tsukumo,
};
inline constexpr int kAbilities = static_cast<int>(Ability::Count);
inline constexpr bool IsGadget(Ability a) { return a >= Ability::Arrow && a < Ability::Count; }

enum class Source : uint8_t {
    PerfectParry, PerfectDodge, Parry, Kill, CleanKill, Decapitation, HandToHand, StandoffWin,
    Regen, Ibuki, Count
};
inline constexpr int kSources = static_cast<int>(Source::Count);

// NoTarget: an ability that needs a target found none (Kage-Kubi with the tanto in the hand).
// Seen: Kage-Kubi's targets in front are all aware of the player and out of its smoke.
enum class Refusal : uint8_t { None, NotEnough, Cooldown, Off, NoTarget, Seen };

inline const char* AbilityId(Ability a) {
    switch (a) {
        case Ability::Mushin: return "mushin";
        case Ability::KageKubi: return "kage_kubi";
        case Ability::Iai: return "iai";
        case Ability::Urami: return "urami";
        case Ability::GhostHost: return "ghost_host";
        case Ability::Sumigakure: return "sumigakure";
        case Ability::Ikazuchi: return "ikazuchi";
        case Ability::Tsukumo: return "tsukumo";
        case Ability::Genjutsu: return "genjutsu";
        case Ability::Raiken: return "raiken";
        case Ability::Kanashibari: return "kanashibari";
        case Ability::Gofu: return "gofu";
        case Ability::Hitodama: return "hitodama";
        case Ability::Onibi: return "onibi";
        case Ability::Kagefumi: return "kagefumi";
        case Ability::Reigan: return "reigan";
        case Ability::Nukegara: return "nukegara";
        case Ability::Shijima: return "shijima";
        case Ability::Arrow: return "arrow";
        case Ability::Kunai: return "kunai";
        case Ability::Smoke: return "smoke";
        case Ability::Bomb: return "bomb";
        case Ability::Gourd: return "gourd";
        default: return "?";
    }
}

inline const char* AbilityName(Ability a) {
    switch (a) {
        case Ability::Mushin: return "Mushin";
        case Ability::KageKubi: return "Kage-Kubi";
        case Ability::Iai: return "Iai";
        case Ability::Urami: return "Urami";
        case Ability::GhostHost: return "Bunshin";
        case Ability::Sumigakure: return "Sumigakure";
        case Ability::Ikazuchi: return "Ikazuchi";
        case Ability::Tsukumo: return "Tsukumo";
        case Ability::Genjutsu: return "Genjutsu";
        case Ability::Raiken: return "Raiken";
        case Ability::Kanashibari: return "Kanashibari";  // ASCII: the Ki banner's font
        case Ability::Gofu: return "Gofu";
        case Ability::Hitodama: return "Hitodama";
        case Ability::Onibi: return "Onibi";
        case Ability::Kagefumi: return "Kagefumi";
        case Ability::Reigan: return "Reigan";
        case Ability::Nukegara: return "Nukegara";
        case Ability::Shijima: return "Shijima";
        case Ability::Arrow: return "Arrow";
        case Ability::Kunai: return "Kunai";
        case Ability::Smoke: return "Smoke bomb";
        case Ability::Bomb: return "Bomb";
        case Ability::Gourd: return "Gourd";
        default: return "?";
    }
}

inline const char* SourceId(Source s) {
    switch (s) {
        case Source::PerfectParry: return "perfect_parry";
        case Source::PerfectDodge: return "perfect_dodge";
        case Source::Parry: return "parry";
        case Source::Kill: return "kill";
        case Source::CleanKill: return "clean_kill";
        case Source::Decapitation: return "decapitation";
        case Source::HandToHand: return "hand_to_hand";
        case Source::StandoffWin: return "standoff_win";
        case Source::Regen: return "regen";
        case Source::Ibuki: return "ibuki";
        default: return "?";
    }
}

inline const char* SourceName(Source s) {
    switch (s) {
        case Source::PerfectParry: return "a perfect parry";
        case Source::PerfectDodge: return "a perfect dodge";
        case Source::Parry: return "a parry";
        case Source::Kill: return "a kill";
        case Source::CleanKill: return "a clean kill";
        case Source::Decapitation: return "a decapitation";
        case Source::HandToHand: return "a hand-to-hand kill";
        case Source::StandoffWin: return "a standoff won";
        case Source::Regen: return "out of combat";
        case Source::Ibuki: return "Ibuki";
        default: return "?";
    }
}

inline const char* RefusalName(Refusal r) {
    switch (r) {
        case Refusal::None: return "none";
        case Refusal::NotEnough: return "not enough Ki";
        case Refusal::Cooldown: return "cooldown";
        case Refusal::Off: return "off";
        case Refusal::NoTarget: return "no target in front";
        case Refusal::Seen: return "the enemies in front are aware";
    }
    return "?";
}

// The old ids of the replaced rows (2026-12-16): ki.txt's `cost chi_homura 1` is Urami's.
inline bool OldAbilityId(const std::string& id, Ability* out) {
    struct Old {
        const char* id;
        Ability now;
    };
    static constexpr Old kOld[] = {{"chi_homura", Ability::Urami},
                                   {"kemuri", Ability::Sumigakure},
                                   {"hachiman", Ability::Ikazuchi},
                                   {"spirit_dog", Ability::Tsukumo}};
    for (const Old& o : kOld) {
        if (id == o.id) {
            if (out) *out = o.now;
            return true;
        }
    }
    return false;
}

inline bool AbilityOfId(const std::string& id, Ability* out) {
    for (int i = 0; i < kAbilities; ++i) {
        if (id == AbilityId(static_cast<Ability>(i))) {
            if (out) *out = static_cast<Ability>(i);
            return true;
        }
    }
    return OldAbilityId(id, out);
}

inline bool SourceOfId(const std::string& id, Source* out) {
    for (int i = 0; i < kSources; ++i) {
        if (id == SourceId(static_cast<Source>(i))) {
            if (out) *out = static_cast<Source>(i);
            return true;
        }
    }
    return false;
}

struct Cost {
    float ki = 0.0f;           // keys (whole by default; fractions allowed for tuning)
    uint64_t cooldownMs = 0;   // Ki's own cooldown (0: none; the ability keeps its own)
};

struct Ask {
    bool ok = true;
    Refusal why = Refusal::None;
    float have = 0.0f;
    float need = 0.0f;
    uint64_t leftMs = 0;       // Refusal::Cooldown
};

inline constexpr float kMostKeys = 10.0f;
inline constexpr float kMostGearMost = 2.0f;  // the most slots gear adds (Pool::SetGearMost)
inline constexpr float kMostCost = 10.0f;
inline constexpr float kMostGain = 5.0f;
inline constexpr float kSlack = 1e-3f;  // 0.999 keys is a key (float sums)

inline Cost DefaultCost(Ability a) {
    switch (a) {
        case Ability::Mushin: return Cost{1.0f, 0};
        case Ability::KageKubi: return Cost{1.0f, 0};
        // 2026-12-18: per KILL by the Iai Flash, which pays for its slow motion and chain (the owner:
        // "Let the slomo and iai flash chain cost 1 ki per kill"); a flash that does not kill: 0.
        case Ability::Iai: return Cost{1.0f, 0};
        case Ability::GhostHost: return Cost{2.0f, 0};
        case Ability::Genjutsu: return Cost{2.0f, 0};
        case Ability::Raiken: return Cost{1.0f, 0};  // Raiken.h: 1 once, no drain (as Mushin)
        // Kanashibari.h: nothing to open the realm; this is each kill's inside it.
        case Ability::Kanashibari: return Cost{1.0f, 0};
        // The onryō's arts (docs/JUTSU-TREE.md 0): Urami 1 to light (then its bursts' own),
        // Ikazuchi 2 (Hachiman's Fury, whose row it took, was 3), Tsukumo 2 (the Spirit Dog's).
        case Ability::Urami: return Cost{1.0f, 0};
        case Ability::Sumigakure: return Cost{1.0f, 0};
        case Ability::Ikazuchi: return Cost{2.0f, 0};
        case Ability::Tsukumo: return Cost{2.0f, 0};
        case Ability::Gofu: return Cost{1.0f, 0};
        case Ability::Hitodama: return Cost{1.0f, 0};
        case Ability::Onibi: return Cost{1.0f, 0};
        case Ability::Kagefumi: return Cost{1.0f, 0};
        case Ability::Reigan: return Cost{1.0f, 0};
        case Ability::Nukegara: return Cost{1.0f, 0};
        case Ability::Shijima: return Cost{1.0f, 0};
        // GadgetKi.h: one use each (the owner, 2026-12-17: "1 ki per gadet or arrow or kunai or
        // smoke or black bomb or gourd"; then "all 5 cost 1 ki, but 1/5th for individual").
        case Ability::Kunai: return Cost{0.2f, 0};
        case Ability::Arrow:
        case Ability::Smoke:
        case Ability::Bomb:
        case Ability::Gourd: return Cost{1.0f, 0};
        default: return Cost{};
    }
}

inline float DefaultGain(Source s) {
    switch (s) {
        case Source::PerfectParry: return 0.50f;
        case Source::PerfectDodge: return 0.40f;
        case Source::Parry: return 0.10f;
        case Source::Kill: return 0.25f;
        case Source::CleanKill: return 0.25f;
        case Source::Decapitation: return 0.50f;
        case Source::HandToHand: return 0.35f;
        case Source::StandoffWin: return 1.00f;
        case Source::Regen: return 0.05f;  // Ki per second, out of combat
        case Source::Ibuki: return 0.0f;   // not a table gain: Ibuki fills the pool (Pool::Fill)
        default: return 0.0f;
    }
}

struct Config {
    bool on = true;            // "off": the old Resolve path
    bool free = false;         // "free": nothing is spent
    bool gadgets = true;       // "gadgets ammo": the gadgets use the game's ammunition again
    float most = 5.0f;
    float start = 3.0f;
    float floor = 2.0f;
    float regenTo = 1.0f;      // regen stops at this many keys
    uint64_t calmMs = 10000;   // out of combat after this long with no aware enemy
    // The koiguchi's boost (2026-12-18, the owner: "bring back the hilt flick up ... and make it so
    // that gives you increase ki regen during combat"): `regen` times this in combat while the
    // hilt is up (KoiguchiBoost); 0: none.
    float koiguchiRegen = 2.0f;
    float mushinDrain = 0.0f;  // s per key while Mushin runs (0: its cost once at the start)
    float mushinSwing = 0.0f;  // more per Mushin draw-cut
    Cost costs[kAbilities];
    float gains[kSources];
    int badLines = 0;
    std::string firstBad;

    Config() {
        for (int i = 0; i < kAbilities; ++i) costs[i] = DefaultCost(static_cast<Ability>(i));
        for (int i = 0; i < kSources; ++i) gains[i] = DefaultGain(static_cast<Source>(i));
    }
    const Cost& cost(Ability a) const { return costs[static_cast<int>(a) % kAbilities]; }
    float gain(Source s) const { return gains[static_cast<int>(s) % kSources]; }
    float regen() const { return gain(Source::Regen); }
};

namespace detail {
inline bool Number(const std::string& w, double* out) {
    if (w.empty()) return false;
    char* end = nullptr;
    const double v = std::strtod(w.c_str(), &end);
    if (end != w.c_str() + w.size() || !std::isfinite(v)) return false;
    *out = v;
    return true;
}
}  // namespace detail

// ki.txt's text (see the top). Out-of-range numbers keep the default and count as bad lines.
inline Config Parse(const std::string& text) {
    Config c;
    size_t at = 0;
    while (at <= text.size()) {
        size_t end = text.find_first_of("\r\n", at);
        if (end == std::string::npos) end = text.size();
        std::string line = text.substr(at, end - at);
        at = end + 1;
        const size_t hash = line.find('#');
        if (hash != std::string::npos) line.resize(hash);
        std::string words[4];
        int n = 0;
        {
            std::string w;
            for (size_t i = 0; i <= line.size(); ++i) {
                const char ch = i < line.size() ? line[i] : ' ';
                if (ch == ' ' || ch == '\t' || ch == ',') {
                    if (!w.empty()) {
                        if (n < 4) words[n] = w;
                        ++n;
                        w.clear();
                    }
                } else {
                    w += static_cast<char>(ch >= 'A' && ch <= 'Z' ? ch - 'A' + 'a' : ch);
                }
            }
        }
        if (n == 0) continue;
        double v = 0.0;
        bool ok = false;
        const std::string& w = words[0];
        if (n == 1 && (w == "off" || w == "on" || w == "free")) {
            if (w == "off") c.on = false;
            if (w == "on") c.on = true;
            if (w == "free") c.free = true;
            ok = true;
        } else if (n == 2 && w == "gadgets" && (words[1] == "ki" || words[1] == "ammo")) {
            c.gadgets = words[1] == "ki";
            ok = true;
        } else if (n == 2 && detail::Number(words[1], &v)) {
            if (w == "most" && v >= 1.0 && v <= kMostKeys) {
                c.most = static_cast<float>(v);
                ok = true;
            } else if (w == "start" && v >= 0.0 && v <= kMostKeys) {
                c.start = static_cast<float>(v);
                ok = true;
            } else if (w == "floor" && v >= 0.0 && v <= kMostKeys) {
                c.floor = static_cast<float>(v);
                ok = true;
            } else if (w == "regen" && v >= 0.0 && v <= 1.0) {
                c.gains[static_cast<int>(Source::Regen)] = static_cast<float>(v);
                ok = true;
            } else if (w == "regen_to" && v >= 0.0 && v <= kMostKeys) {
                c.regenTo = static_cast<float>(v);
                ok = true;
            } else if (w == "koiguchi_regen" && v >= 0.0 && v <= 20.0) {
                c.koiguchiRegen = static_cast<float>(v);
                ok = true;
            } else if (w == "calm" && v >= 0.0 && v <= 600.0) {
                c.calmMs = static_cast<uint64_t>(v * 1000.0 + 0.5);
                ok = true;
            } else if (w == "mushin_drain" && (v == 0.0 || (v >= 0.5 && v <= 60.0))) {
                c.mushinDrain = static_cast<float>(v);
                ok = true;
            } else if (w == "mushin_swing" && v >= 0.0 && v <= 2.0) {
                c.mushinSwing = static_cast<float>(v);
                ok = true;
            }
        } else if (n == 3 && detail::Number(words[2], &v)) {
            Ability a = Ability::Count;
            Source s = Source::Count;
            if (w == "cost" && AbilityOfId(words[1], &a) && v >= 0.0 && v <= kMostCost) {
                c.costs[static_cast<int>(a)].ki = static_cast<float>(v);
                ok = true;
            } else if (w == "cooldown" && AbilityOfId(words[1], &a) && !IsGadget(a) && v >= 0.0 &&
                       v <= 600.0) {
                c.costs[static_cast<int>(a)].cooldownMs = static_cast<uint64_t>(v * 1000.0 + 0.5);
                ok = true;
            } else if (w == "gain" && SourceOfId(words[1], &s) && s != Source::Regen && s != Source::Ibuki && v >= 0.0 &&
                       v <= kMostGain) {
                c.gains[static_cast<int>(s)] = static_cast<float>(v);
                ok = true;
            }
        }
        if (!ok) {
            if (c.badLines == 0) c.firstBad = line;
            ++c.badLines;
        }
    }
    if (c.start > c.most) c.start = c.most;
    if (c.floor > c.most) c.floor = c.most;
    if (c.regenTo > c.most) c.regenTo = c.most;
    return c;
}

// Whole keys in `have` (0.999 is one).
inline int KeysOf(float have) {
    if (!(have > 0.0f)) return 0;
    return static_cast<int>(std::floor(have + kSlack));
}

// The bar to the next key, 0 to 1.
inline float PartOf(float have) {
    if (!(have > 0.0f)) return 0.0f;
    const float part = have - static_cast<float>(KeysOf(have));
    return part > 0.0f ? part : 0.0f;
}

// --- The pool --------------------------------------------------------------------------------

// The only place Ki changes. Thread-safe (one mutex): spends come from the XR and game threads,
// gains from the game thread (kills) and the XR thread (the defense bus, the regen).
class Pool {
public:
    Pool() { have_ = config_.start; }

    // A new ki.txt: the table; Ki kept, but never above `most`. `fresh`: the session's start
    // (Ki set to `start`).
    void Configure(const Config& c, bool fresh) {
        std::lock_guard lock(lock_);
        config_ = c;
        if (fresh) have_ = c.start;
        if (have_ > CapLocked()) have_ = CapLocked();
        ++version_;
    }

    Config config() const {
        std::lock_guard lock(lock_);
        return config_;
    }

    float CostOf(Ability a) const {
        std::lock_guard lock(lock_);
        return config_.cost(a).ki;
    }

    // The check every caller asks: `need` below 0 is the table's cost.
    Ask CanPay(Ability a, uint64_t now, float need = -1.0f) const {
        std::lock_guard lock(lock_);
        return CanPayLocked(a, now, need);
    }

    // Check, spend and start Ki's cooldown, at once. False: nothing spent (`*why` says why).
    bool Pay(Ability a, uint64_t now, float need = -1.0f, Ask* why = nullptr) {
        std::lock_guard lock(lock_);
        const Ask ask = CanPayLocked(a, now, need);
        if (why) *why = ask;
        if (!ask.ok) return false;
        const int i = static_cast<int>(a) % kAbilities;
        const float take = config_.free ? 0.0f : ask.need;
        have_ -= take;
        if (have_ < 0.0f) have_ = 0.0f;
        last_[i] = take;
        const uint64_t cd = config_.cost(a).cooldownMs;
        readyAt_[i] = cd ? now + cd : 0;
        if (take > 0.0f) ++version_;
        return true;
    }

    // A running cost (Mushin's drain, Ghost Host's per hit): as much as there is, at most
    // `amount`. Returns what was taken (all of `amount` while free, nothing taken then).
    float Drain(Ability, float amount) {
        if (!(amount > 0.0f)) return 0.0f;
        std::lock_guard lock(lock_);
        if (config_.free) return amount;
        const float take = amount < have_ ? amount : have_;
        have_ -= take;
        if (have_ < 0.0f) have_ = 0.0f;
        if (take > 0.0f) ++version_;
        return take;
    }

    // The last Pay of `a` undone (the effect could not go): its Ki back and no cooldown.
    float Refund(Ability a) {
        std::lock_guard lock(lock_);
        const int i = static_cast<int>(a) % kAbilities;
        const float back = last_[i];
        last_[i] = 0.0f;
        readyAt_[i] = 0;
        if (back > 0.0f) {
            have_ += back;
            if (have_ > CapLocked()) have_ = CapLocked();
            ++version_;
        }
        return back;
    }

    // The gain table: what `s` gives, added up to `most`. Returns what was added.
    float Earn(Source s) {
        std::lock_guard lock(lock_);
        return AddLocked(config_.gain(s));
    }

    // Ibuki (Ibuki.h): the pool to `most` at once. Returns what was added (0: it was full).
    float Fill() {
        std::lock_guard lock(lock_);
        return AddLocked(CapLocked() - have_);
    }

    // A slot more than `most` for a while (2026-12-18, the challenge's grant for the Iai chain: "give
    // you one extra ki and fill it for the iai flash, after the flash max ki goes back to what it
    // was before"). 0 takes it away: Ki over `most` is trimmed to it. Returns the Ki trimmed.
    float SetExtraMost(float extra) {
        std::lock_guard lock(lock_);
        extra_ = extra > 0.0f && std::isfinite(extra) ? (extra < kMostKeys ? extra : kMostKeys) : 0.0f;
        float trimmed = 0.0f;
        if (have_ > CapLocked()) {
            trimmed = have_ - CapLocked();
            have_ = CapLocked();
        }
        ++version_;
        return trimmed;
    }
    float ExtraMost() const {
        std::lock_guard lock(lock_);
        return extra_;
    }

    // ki levels (docs/KI-LEVELS.md 6): the slots the worn gear adds over `most` (the Ki-slot perk,
    // at most 2), while it is worn. 0 takes them away: Ki over the new most is trimmed to it.
    // Returns the Ki trimmed.
    float SetGearMost(float slots) {
        std::lock_guard lock(lock_);
        gear_ = slots > 0.0f && std::isfinite(slots) ? (slots < kMostGearMost ? slots : kMostGearMost) : 0.0f;
        float trimmed = 0.0f;
        if (have_ > CapLocked()) {
            trimmed = have_ - CapLocked();
            have_ = CapLocked();
        }
        ++version_;
        return trimmed;
    }
    float GearMost() const {
        std::lock_guard lock(lock_);
        return gear_;
    }

    // Out of combat: `ms` of the regen, up to `regenTo` keys (never takes Ki away).
    float Regen(uint64_t ms) {
        std::lock_guard lock(lock_);
        if (have_ >= config_.regenTo) return 0.0f;
        float add = config_.regen() * static_cast<float>(ms) / 1000.0f;
        if (have_ + add > config_.regenTo) add = config_.regenTo - have_;
        return AddLocked(add);
    }

    // In combat, the koiguchi's boost (KoiguchiBoost): `ms` at `regen` x `koiguchiRegen`, up to
    // `most` (never takes Ki away). Returns what was added.
    float KoiguchiRegen(uint64_t ms) {
        std::lock_guard lock(lock_);
        const float rate = config_.regen() * config_.koiguchiRegen;
        if (!(rate > 0.0f) || have_ >= CapLocked()) return 0.0f;
        return AddLocked(rate * static_cast<float>(ms) / 1000.0f);
    }

    // A load or a respawn: at least `floor` keys. Returns what was added.
    float Floor() {
        std::lock_guard lock(lock_);
        if (have_ >= config_.floor) return 0.0f;
        return AddLocked(config_.floor - have_);
    }

    float Have() const {
        std::lock_guard lock(lock_);
        return have_;
    }
    // `most`, with the extra slot while it is given and the gear's slots while worn.
    float Most() const {
        std::lock_guard lock(lock_);
        return CapLocked();
    }
    int Keys() const { return KeysOf(Have()); }
    bool Free() const {
        std::lock_guard lock(lock_);
        return config_.free;
    }
    // Changes each time Ki changes (for the readout).
    uint32_t Version() const {
        std::lock_guard lock(lock_);
        return version_;
    }

private:
    Ask CanPayLocked(Ability a, uint64_t now, float need) const {
        Ask ask;
        const int i = static_cast<int>(a) % kAbilities;
        ask.have = have_;
        ask.need = need >= 0.0f ? need : config_.cost(a).ki;
        if (readyAt_[i] > now) {
            ask.ok = false;
            ask.why = Refusal::Cooldown;
            ask.leftMs = readyAt_[i] - now;
            return ask;
        }
        if (!config_.free && ask.need > 0.0f && have_ + kSlack < ask.need) {
            ask.ok = false;
            ask.why = Refusal::NotEnough;
        }
        return ask;
    }
    float AddLocked(float add) {
        if (!(add > 0.0f)) return 0.0f;
        const float before = have_;
        have_ += add;
        if (have_ > CapLocked()) have_ = CapLocked();
        if (have_ != before) ++version_;
        return have_ - before;
    }

    float CapLocked() const { return config_.most + extra_ + gear_; }

    mutable std::mutex lock_;
    Config config_;
    float extra_ = 0.0f;  // SetExtraMost
    float gear_ = 0.0f;   // SetGearMost
    float have_ = 0.0f;
    float last_[kAbilities] = {};
    uint64_t readyAt_[kAbilities] = {};
    uint32_t version_ = 0;
};

// --- Out of combat ---------------------------------------------------------------------------

// No aware enemy for `calmMs`: the regen may run. `combat` each look (an aware enemy near now).
class Calm {
public:
    bool Update(uint64_t now, bool combat, uint64_t calmMs) {
        if (combat || !seen_) lastCombat_ = now;  // the first look counts as combat's end
        seen_ = true;
        return !combat && now >= lastCombat_ + calmMs;
    }

private:
    uint64_t lastCombat_ = 0;
    bool seen_ = false;
};

// --- The koiguchi's boost, in combat -------------------------------------------------------------

// The thumb pushes the katana's hilt up (Koiguchi.h, the left grip on the scabbard and L3): in
// combat (an aware enemy near, Jin up) Ki fills while it is up and kKoiguchiWindowMs after it
// comes down (a flick counts). Nothing out of combat (the calm's regen is the one there).
inline constexpr uint64_t kKoiguchiWindowMs = 1000;

struct BoostOut {
    bool on = false;     // the boost runs this look
    bool began = false;  // ... and began now (the pulse, the log)
    bool ended = false;  // it ended now
};

class KoiguchiBoost {
public:
    BoostOut Update(uint64_t now, bool up, bool combat, bool down) {
        BoostOut out;
        if (up) lastUp_ = now ? now : 1;
        out.on = combat && !down && lastUp_ != 0 && now >= lastUp_ && now - lastUp_ <= kKoiguchiWindowMs;
        out.began = out.on && !on_;
        out.ended = !out.on && on_;
        if (out.began) since_ = now;
        on_ = out.on;
        return out;
    }
    uint64_t since() const { return since_; }

private:
    uint64_t lastUp_ = 0;
    uint64_t since_ = 0;
    bool on_ = false;
};

// --- What the player reads -------------------------------------------------------------------

// "Ki [##---] 2/5, next 60%": lit keys, then the bar to the next key.
inline int MeterText(float have, float most, char* out, size_t size) {
    int slots = static_cast<int>(std::ceil(most - kSlack));
    if (slots < 1) slots = 1;
    if (slots > static_cast<int>(kMostKeys)) slots = static_cast<int>(kMostKeys);
    const int keys = KeysOf(have);
    char bar[16] = {};
    for (int i = 0; i < slots; ++i) bar[i] = i < keys ? '#' : '-';
    bar[slots] = '\0';
    const int part = static_cast<int>(PartOf(have) * 100.0f + 0.5f);
    if (keys >= slots || part <= 0) {
        return std::snprintf(out, size, "Ki [%s] %d/%d", bar, keys, slots);
    }
    return std::snprintf(out, size, "Ki [%s] %d/%d, next %d%%", bar, keys, slots, part);
}

// "1 Ki", "2 Ki", "0.5 Ki" (2026-12-11, the owner: just "Ki", never "keys").
inline int KeysText(float need, char* out, size_t size) {
    const float whole = std::round(need);
    if (std::fabs(need - whole) < kSlack) {
        const int n = static_cast<int>(whole);
        return std::snprintf(out, size, "%d Ki", n);
    }
    return std::snprintf(out, size, "%.1f Ki", need);
}

// The refusal's banner: "Chi-Homura: 1 Ki, you have 0 (+0.9)" or "Chi-Homura: 4.2 s".
inline int RefuseText(const char* name, const Ask& ask, char* out, size_t size) {
    if (ask.why == Refusal::Cooldown) {
        return std::snprintf(out, size, "%s: %.1f s", name, ask.leftMs / 1000.0);
    }
    if (ask.why == Refusal::Off) return std::snprintf(out, size, "%s: off", name);
    if (ask.why == Refusal::NoTarget) return std::snprintf(out, size, "%s: no target in front", name);
    if (ask.why == Refusal::Seen) return std::snprintf(out, size, "%s: they see you", name);
    char need[24];
    KeysText(ask.need, need, sizeof(need));
    const int keys = KeysOf(ask.have);
    const float part = PartOf(ask.have);
    if (part >= 0.05f) {
        return std::snprintf(out, size, "%s: %s, you have %d (+%.1f)", name, need, keys, part);
    }
    return std::snprintf(out, size, "%s: %s, you have %d", name, need, keys);
}

// The one log line: "ki: Chi-Homura REFUSED: not enough Ki (have 0.90, need 1, keys 0/5)".
inline int RefuseLine(const char* name, const Ask& ask, float most, char* out, size_t size) {
    if (ask.why == Refusal::Cooldown) {
        return std::snprintf(out, size, "%s: %s REFUSED: cooldown (%.1f s left, have %.2f, keys %d/%d)",
                             kName, name, ask.leftMs / 1000.0, ask.have, KeysOf(ask.have),
                             static_cast<int>(std::ceil(most - kSlack)));
    }
    return std::snprintf(out, size, "%s: %s REFUSED: %s (have %.2f, need %g, keys %d/%d)", kName,
                         name, RefusalName(ask.why), ask.have, static_cast<double>(ask.need),
                         KeysOf(ask.have), static_cast<int>(std::ceil(most - kSlack)));
}

// The readout's time: shown while an ability runs, for kLingerMs after a change, and the
// refusal's text for kRefuseMs (over the meter).
inline constexpr uint64_t kLingerMs = 2000;
inline constexpr uint64_t kRefuseMs = 1500;
inline constexpr uint64_t kBannerMs = 600;   // each update's time (longer than an update's gap)
inline constexpr uint64_t kRedrawMs = 300;   // the same text drawn again this often
inline constexpr float kYawDeg = 20.0f;      // ResolveHud's place (the item banner's strip)
inline constexpr float kPitchDeg = -26.0f;

struct ReadoutIn {
    uint64_t now = 0;
    bool running = false;    // an ability with a running cost (Mushin, Chi-Homura)
    bool changed = false;    // Ki changed since the last image
    float have = 0.0f;
    float most = 5.0f;
    const char* refusal = nullptr;  // a new refusal's text (shown kRefuseMs)
    bool keyGained = false;         // a key completed now ("+key")
};

struct ReadoutOut {
    bool show = false;
    bool redraw = false;
    bool began = false;
    bool ended = false;
};

class Readout {
public:
    ReadoutOut Update(const ReadoutIn& in, char* text, size_t size) {
        ReadoutOut out;
        if (in.refusal) {
            refusal_ = in.refusal;
            refuseUntil_ = in.now + kRefuseMs;
            lingerUntil_ = refuseUntil_ + kLingerMs / 2;
        }
        if (in.keyGained) keyUntil_ = in.now + kLingerMs / 2;
        if (in.running || in.changed) {
            const uint64_t until = in.now + kLingerMs;
            if (until > lingerUntil_) lingerUntil_ = until;
        }
        out.show = in.running || in.now < lingerUntil_;
        if (out.show) {
            if (in.now < refuseUntil_) {
                std::snprintf(text, size, "%s", refusal_.c_str());
            } else {
                const int n = MeterText(in.have, in.most, text, size);
                if (in.now < keyUntil_ && n > 0 && static_cast<size_t>(n) + 8 < size) {
                    std::snprintf(text + n, size - static_cast<size_t>(n), "  +1 Ki");
                }
            }
            const std::string now(text);
            out.redraw = now != last_ || in.now >= redrawAt_;
            if (out.redraw) {
                last_ = now;
                redrawAt_ = in.now + kRedrawMs;
            }
        } else {
            last_.clear();
            redrawAt_ = 0;
        }
        out.began = out.show && !shown_;
        out.ended = !out.show && shown_;
        shown_ = out.show;
        return out;
    }

private:
    uint64_t lingerUntil_ = 0;
    uint64_t refuseUntil_ = 0;
    uint64_t keyUntil_ = 0;
    uint64_t redrawAt_ = 0;
    bool shown_ = false;
    std::string refusal_;
    std::string last_;
};

// The same kind from the mod and the game (both publish a parry) within this: counted once.
inline constexpr uint64_t kSameEventMs = 250;

}  // namespace tsv::ki
