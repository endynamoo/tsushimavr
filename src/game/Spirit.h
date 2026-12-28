#pragma once

// The vengeful spirit (docs/SPIRIT-RESPAWN.md; the owner, 2026-12-10): after the spirit start,
// every time Jin spawns in (a load, the respawn after a death, a fast-travel arrival, the wake on
// the shore) he arrives in the Legends spawn smoke; death is final (the game's revive is never
// offered); and in hard mode the weapons he dropped at his death stay where they fell.
// spirit.txt. The pure part (no game or Windows code; tests/spirit_selftest.cpp); SpiritGame.cpp
// is the game's side.

#include <cctype>
#include <cstdint>
#include <cstdlib>
#include <string>

#include "game/EffectCatalogue.h"  // NameHash
#include "game/SpiritFx.h"

namespace tsv::spirit {

inline constexpr char kName[] = "spirit";

// --- The smoke: the game's names (docs/SPIRIT-RESPAWN.md sections 1 and 8, [data]) -------------
// These were tried as particle systems until 2026-12-11; they are the game's AUDIO cues (init_sound
// and common_sound list them; no package holds a resource of these names). They are no longer looked
// up as psys: the visual is the hero script's `fxp_spawn` (SpiritFx.h), the sound is section 7's.
struct SmokeName {
    const char* name;
    const char* what;
};
inline constexpr SmokeName kSmokeNames[] = {
    {"fx_legends_player_spawn_in", "the Legends player's spawn-in"},
    {"fx_legends_warp_player", "the Legends player's warp"},
    {"fx_legends_vanish_appear", "the Legends vanish's appearing"},
};
inline constexpr int kSmokeNameCount = static_cast<int>(sizeof(kSmokeNames) / sizeof(kSmokeNames[0]));

enum class SmokeWay : uint8_t {
    Off,
    Auto,  // the Legends spawn-in (the hero's `fxp_spawn`); not started: the game's smoke bomb
    Psys,  // the Legends spawn-in only
    Bomb,  // the game's smoke bomb only (the WIP smoke)
    Probe, // the smoke bomb shown; the Legends spawn-in looked for and logged, never started
};

// spirit.txt's `spawn_fx` is the same choice by its new words (SpiritFx.h).
inline SmokeWay SmokeOfSpawnFx(fx::SpawnFx f) {
    switch (f) {
        case fx::SpawnFx::Legends: return SmokeWay::Auto;
        case fx::SpawnFx::LegendsOnly: return SmokeWay::Psys;
        case fx::SpawnFx::Smoke: return SmokeWay::Bomb;
        case fx::SpawnFx::Off: return SmokeWay::Off;
        case fx::SpawnFx::Probe: return SmokeWay::Probe;
    }
    return SmokeWay::Auto;
}
inline fx::SpawnFx SpawnFxOfSmoke(SmokeWay w) {
    switch (w) {
        case SmokeWay::Auto: return fx::SpawnFx::Legends;
        case SmokeWay::Psys: return fx::SpawnFx::LegendsOnly;
        case SmokeWay::Bomb: return fx::SpawnFx::Smoke;
        case SmokeWay::Off: return fx::SpawnFx::Off;
        case SmokeWay::Probe: return fx::SpawnFx::Probe;
    }
    return fx::SpawnFx::Legends;
}

inline const char* SmokeWayName(SmokeWay w) {
    switch (w) {
        case SmokeWay::Off: return "off";
        case SmokeWay::Auto: return "auto";
        case SmokeWay::Psys: return "psys";
        case SmokeWay::Bomb: return "bomb";
        case SmokeWay::Probe: return "probe";
    }
    return "?";
}

// --- The sound (the owner, 2026-12-10: "the smoke effect is good", its sound should be the
// Legends spawn-in's): the game's audio cues are named by the same 64-bit hash (they are posted
// through the audio spawn +0x5B4600, Chi-Homura's `sound`). common_sound.sprig (always loaded)
// lists `fx_legends_player_spawn_in` and `fx_legends_warp_player` among its cue IDs (file
// +0x398A2BCC, +0x398A2B4C; docs/SPIRIT-RESPAWN.md section 7).
inline constexpr char kSpawnSoundName[] = "fx_legends_player_spawn_in";

enum class SoundWay : uint8_t {
    Legends,  // the spirit's bomb's own sounds dropped, the Legends spawn-in cue played on Jin
    Bomb,     // the smoke bomb's own sound (as before)
    Off,      // the bomb's own sounds dropped, nothing played
};

inline const char* SoundWayName(SoundWay w) {
    switch (w) {
        case SoundWay::Legends: return "legends";
        case SoundWay::Bomb: return "bomb";
        case SoundWay::Off: return "off";
    }
    return "?";
}

// The spirit's bomb's own sounds (the audio spawns it owns: +0xBADBAE posts its impact with the
// bomb as the owner) are dropped this long after it is made; never a bomb the player throws.
inline constexpr uint64_t kBombSoundWindowMs = 3000;

inline bool DropsBombSound(SoundWay w) { return w != SoundWay::Bomb; }
inline bool PlaysLegendsSound(SoundWay w) { return w == SoundWay::Legends; }

// An audio spawn `owner` asked `sinceMs` after the spirit made `bomb` (0: none made): dropped?
inline bool DropAudio(uint64_t owner, uint64_t bomb, uint64_t sinceMs, SoundWay w) {
    return bomb && owner == bomb && sinceMs <= kBombSoundWindowMs && DropsBombSound(w);
}

// --- spirit.txt ----------------------------------------------------------------------------------
struct Settings {
    bool on = false;
    SmokeWay smoke = SmokeWay::Auto;
    uint64_t key = 0;        // `effect <hex|name>`: tried before the names (0: none)
    std::string keyName;     // as written
    bool finalDeath = true;  // the game's revive never offered (the gate open)
    bool hard = false;       // the weapons dropped at a death stay where they fell
    // `down_blow <s>|end` (2026-12-18, JinDown.h DownBlows): with final death, each blow on him in
    // the down cuts this many seconds off the down's end (the game's 3.5 s); `end`: the first one
    // ends it. 0: the blows are still dropped (no reaction) but leave the down's length alone.
    float downBlow = 1.5f;
    // `down <s>` (2026-12-28, JinDown.h EndByLength): with final death the down lasts this long at most. 0: dead
    // at once, no lying "downed" with no revive to come. 10: the game's own length (3.5 s).
    float down = 0.0f;
    bool wake = true;        // the spirit start's wake on the shore is a spawn
    int delayMs = 600;       // the smoke this long after play settles
    bool anytime = false;    // no gate (tests)
    SoundWay sound = SoundWay::Legends;  // `sound legends|bomb|off`
    uint64_t soundEvent = 0;             // `sound_event <hex|name>` (0: the Legends spawn-in's)
    std::string soundEventName;
    bool operator==(const Settings&) const = default;
};
inline constexpr int kMostDelayMs = 10000;
inline constexpr float kMostDownBlow = 10.0f;  // `end`: more than any down (3.5 s, 10 with a revive)

inline std::string Lower(const std::string& s) {
    std::string out = s;
    for (char& c : out) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return out;
}

// "on"/"off" (and yes/no, 1/0) as a bool; false when it is neither.
inline bool OnOff(const std::string& w, bool* out) {
    if (w == "on" || w == "yes" || w == "1" || w == "true") {
        *out = true;
        return true;
    }
    if (w == "off" || w == "no" || w == "0" || w == "false") {
        *out = false;
        return true;
    }
    return false;
}

// A key: 0x-prefixed or bare hex of 9 to 16 digits; else a name, hashed as the game does.
inline uint64_t KeyOf(const std::string& word) {
    std::string w = word;
    bool hex = false;
    if (w.size() > 2 && w[0] == '0' && (w[1] == 'x' || w[1] == 'X')) {
        w = w.substr(2);
        hex = true;
    }
    bool digits = !w.empty() && w.size() <= 16;
    for (char c : w) digits = digits && std::isxdigit(static_cast<unsigned char>(c));
    if (digits && (hex || w.size() >= 9)) return std::strtoull(w.c_str(), nullptr, 16);
    return fxcat::NameHash(word);
}

// spirit.txt: `exists` is the file there. '#' starts a comment. `*bad` counts words not known.
inline Settings Parse(bool exists, const std::string& text, int* bad = nullptr) {
    Settings s;
    s.on = exists;
    if (bad) *bad = 0;
    std::string clean;
    bool comment = false;
    for (char c : text) {
        if (c == '#') comment = true;
        if (c == '\n') comment = false;
        clean.push_back(comment ? ' ' : c);
    }
    size_t at = 0;
    const auto next = [&](std::string* w) {
        while (at < clean.size() && std::isspace(static_cast<unsigned char>(clean[at]))) ++at;
        if (at >= clean.size()) return false;
        const size_t from = at;
        while (at < clean.size() && !std::isspace(static_cast<unsigned char>(clean[at]))) ++at;
        *w = clean.substr(from, at - from);
        return true;
    };
    // A switch word with an optional on/off after it (bare: on).
    const auto flag = [&](bool* out) {
        const size_t back = at;
        std::string v;
        bool b = true;
        if (next(&v) && OnOff(Lower(v), &b)) {
            *out = b;
            return;
        }
        at = back;
        *out = true;
    };
    std::string raw;
    while (next(&raw)) {
        const std::string w = Lower(raw);
        if (w == "off") {
            s.on = false;
        } else if (w == "on") {
            s.on = true;
        } else if (w == "smoke") {
            const size_t back = at;
            std::string v;
            if (!next(&v)) continue;
            v = Lower(v);
            if (v == "auto" || v == "on") s.smoke = SmokeWay::Auto;
            else if (v == "psys" || v == "legends") s.smoke = SmokeWay::Psys;
            else if (v == "bomb") s.smoke = SmokeWay::Bomb;
            else if (v == "off" || v == "none") s.smoke = SmokeWay::Off;
            else {
                at = back;
                s.smoke = SmokeWay::Auto;
            }
        } else if (w == "spawn_fx" || w == "spawnfx") {
            std::string v;
            fx::SpawnFx f = fx::SpawnFx::Legends;
            if (next(&v) && fx::ParseSpawnFx(Lower(v).c_str(), &f)) {
                s.smoke = SmokeOfSpawnFx(f);
            } else if (bad) {
                ++*bad;
            }
        } else if (w == "nosmoke" || w == "no_smoke") {
            s.smoke = SmokeWay::Off;
        } else if (w == "effect" || w == "key") {
            std::string v;
            if (next(&v)) {
                s.key = KeyOf(v);
                s.keyName = v;
            } else if (bad) {
                ++*bad;
            }
        } else if (w == "final_death" || w == "final") {
            flag(&s.finalDeath);
        } else if (w == "no_final_death" || w == "revive") {
            s.finalDeath = false;
        } else if (w == "hard") {
            flag(&s.hard);
        } else if (w == "down") {
            std::string v;
            char* end = nullptr;
            const float sec = next(&v) ? std::strtof(v.c_str(), &end) : -1.0f;
            if (end && end != v.c_str() && *end == '\0' && sec >= 0.0f && sec <= kMostDownBlow) {
                s.down = sec;
            } else if (bad) {
                ++*bad;
            }
        } else if (w == "down_blow") {
            std::string v;
            if (next(&v)) {
                v = Lower(v);
                if (v == "end" || v == "all") {
                    s.downBlow = kMostDownBlow;
                    continue;
                }
                char* end = nullptr;
                const float sec = std::strtof(v.c_str(), &end);
                if (end && *end == '\0' && sec >= 0.0f && sec <= kMostDownBlow) {
                    s.downBlow = sec;
                    continue;
                }
            }
            if (bad) ++*bad;
        } else if (w == "wake") {
            flag(&s.wake);
        } else if (w == "nowake" || w == "no_wake") {
            s.wake = false;
        } else if (w == "sound") {
            std::string v;
            if (!next(&v)) {
                if (bad) ++*bad;
                continue;
            }
            v = Lower(v);
            if (v == "legends" || v == "on") s.sound = SoundWay::Legends;
            else if (v == "bomb") s.sound = SoundWay::Bomb;
            else if (v == "off" || v == "none") s.sound = SoundWay::Off;
            else if (bad) ++*bad;
        } else if (w == "sound_event") {
            std::string v;
            if (next(&v)) {
                s.soundEvent = KeyOf(v);
                s.soundEventName = v;
            } else if (bad) {
                ++*bad;
            }
        } else if (w == "anytime") {
            s.anytime = true;
        } else if (w == "delay") {
            std::string v;
            char* end = nullptr;
            if (next(&v)) {
                const long ms = std::strtol(v.c_str(), &end, 10);
                if (end && *end == '\0' && ms >= 0 && ms <= kMostDelayMs) {
                    s.delayMs = static_cast<int>(ms);
                    continue;
                }
            }
            if (bad) ++*bad;
        } else if (bad) {
            ++*bad;
        }
    }
    return s;
}

// The psys keys tried by name after the hero's `fxp_spawn`: the file's `effect` only (the names
// above are audio cues, 2026-12-11). Returns how many.
inline int SmokeKeys(const Settings& s, uint64_t* out, const char** names, int most) {
    int n = 0;
    if (s.key && n < most) {
        out[n] = s.key;
        names[n] = "spirit.txt's effect";
        ++n;
    }
    return n;
}

// The cue played on Jin: the file's `sound_event`, else the Legends spawn-in's.
inline uint64_t SpawnSound(const Settings& s) {
    return s.soundEvent ? s.soundEvent : fxcat::NameHash(kSpawnSoundName);
}

// --- The gate: after the spirit start, never in the intro ---------------------------------------
struct GateIn {
    bool spiritStartDone = false;  // the spirit start's summary in this world (StoryStampGame.h)
    bool graphKnown = false;       // the task graph was read lately
    bool title = false;            // the title's world
    bool prologueActive = false;   // a prologue mission Active (WorldLook.h kPrologue)
    bool anytime = false;          // spirit.txt `anytime`
};

enum class GateWhy : uint8_t { Open, Title, Prologue, Unknown };

inline const char* GateWhyName(GateWhy w) {
    switch (w) {
        case GateWhy::Open: return "open (after the spirit start)";
        case GateWhy::Title: return "the title";
        case GateWhy::Prologue: return "the prologue (the intro) is Active";
        case GateWhy::Unknown: return "the story is not known (the task graph not read)";
    }
    return "?";
}

inline GateWhy Gate(const GateIn& in) {
    if (in.anytime) return GateWhy::Open;
    if (in.title) return GateWhy::Title;
    if (in.spiritStartDone) return GateWhy::Open;
    if (!in.graphKnown) return GateWhy::Unknown;
    return in.prologueActive ? GateWhy::Prologue : GateWhy::Open;
}

// --- Jin's life and the death event -------------------------------------------------------------
enum class Life : uint8_t { Unknown, Alive, Downed, Dead };

inline const char* LifeName(Life l) {
    switch (l) {
        case Life::Unknown: return "unknown";
        case Life::Alive: return "alive";
        case Life::Downed: return "downed";
        case Life::Dead: return "dead";
    }
    return "?";
}

// From realhit::JinState: the life state (0 alive, 2 downed, 3 dead) and the health, each with
// whether it was read lately.
inline Life LifeOf(bool lifeRead, int32_t life, bool healthRead, float health) {
    if (!lifeRead) return Life::Unknown;
    if (life == 3) return Life::Dead;
    if (life == 2) return Life::Downed;
    if (life == 0) return healthRead && !(health > 0.0f) ? Life::Unknown : Life::Alive;
    return Life::Unknown;
}

enum class DeathEvent : uint8_t {
    None,
    Downed,  // alive -> downed (no health, not dead yet)
    Died,    // alive or downed -> dead
    GotUp,   // downed -> alive: a revive (none with final death)
    Back,    // dead -> alive: the respawn (or the game's own revive of a dead Jin)
};

inline const char* DeathEventName(DeathEvent e) {
    switch (e) {
        case DeathEvent::None: return "none";
        case DeathEvent::Downed: return "downed";
        case DeathEvent::Died: return "died";
        case DeathEvent::GotUp: return "got up";
        case DeathEvent::Back: return "alive again after a death";
    }
    return "?";
}

// Jin's life over the images: one event per change. Unknown (a load, no Jin) changes nothing,
// so a death followed by a load and a new Jin alive is Died, then Back.
class DeathWatch {
public:
    DeathEvent Update(Life now) {
        if (now == Life::Unknown) return DeathEvent::None;
        const Life was = last_;
        last_ = now;
        if (was == Life::Unknown || was == now) return DeathEvent::None;
        if (now == Life::Dead) return DeathEvent::Died;
        if (now == Life::Downed) return was == Life::Alive ? DeathEvent::Downed : DeathEvent::None;
        // now Alive
        return was == Life::Dead ? DeathEvent::Back : DeathEvent::GotUp;
    }
    Life last() const { return last_; }

private:
    Life last_ = Life::Unknown;
};

// --- Final death: the revive's cost ------------------------------------------------------------
// The game offers the revive when Jin's Resolve is at least the cost (+0x8E6E60); this is more
// than any Resolve (the meter has a handful of segments; infinite Resolve gives the most).
inline constexpr float kNoRevive = 1.0e9f;

inline float ReviveCost(float gameCost, bool final) { return final ? kNoRevive : gameCost; }

// --- Hard mode: the weapons stay where they fell ---------------------------------------------------
// A death is "pending" from the moment Jin dies until shortly after the spawn that follows it
// (the give-backs come with the reload's clock restart and with "alive again", both before the
// spawn settles), and at most kDeathPendingMs (a death screen left open, then a load).
inline constexpr uint64_t kDeathPendingMs = 180000;
inline constexpr uint64_t kAfterSpawnMs = 5000;

class DeathMemory {
public:
    void Died(uint64_t now) {
        died_ = now ? now : 1;
        spawned_ = 0;
    }
    void Spawned(uint64_t now) {
        if (died_ && !spawned_) spawned_ = now ? now : 1;
    }
    // A load from the menu after the death (the title seen): not the death's respawn.
    void Forget() { died_ = spawned_ = 0; }
    bool Pending(uint64_t now) const {
        if (!died_ || now < died_ || now - died_ > kDeathPendingMs) return false;
        return !spawned_ || now < spawned_ || now - spawned_ <= kAfterSpawnMs;
    }

private:
    uint64_t died_ = 0;
    uint64_t spawned_ = 0;
};

// Keep the dropped weapons in the world instead of giving them back.
inline bool KeepWeapons(bool hard, bool gateOpen, bool deathPending) {
    return hard && gateOpen && deathPending;
}

// --- Spawns ------------------------------------------------------------------------------------
enum class Why : uint8_t { None, Load, Death, Travel, Wake };

inline const char* WhyName(Why w) {
    switch (w) {
        case Why::None: return "none";
        case Why::Load: return "a load";
        case Why::Death: return "the respawn after a death";
        case Why::Travel: return "a fast-travel arrival";
        case Why::Wake: return "the spirit start's wake on the shore";
    }
    return "?";
}

// Which of two causes names the spawn: a death first, then fast travel, the wake, a load.
inline int WhyRank(Why w) {
    switch (w) {
        case Why::Death: return 4;
        case Why::Travel: return 3;
        case Why::Wake: return 2;
        case Why::Load: return 1;
        case Why::None: return 0;
    }
    return 0;
}

struct SpawnIn {
    uint64_t now = 0;
    uintptr_t jin = 0;        // 0: none now
    bool play = false;        // Jin's own camera (gameplay)
    bool scene = false;       // a cutscene or a menu
    bool black = false;       // the mod's fade still more than half black (xr/Fade.h)
    bool alive = false;       // Life::Alive
    bool dead = false;        // Life::Dead or Downed: a death is under way
    bool restart = false;     // the game's clock restarted this image
    bool travelled = false;   // ... and TravelWatch says fast travel
    bool wake = false;        // the spirit start's summary just logged
    int delayMs = 600;
};

inline constexpr uint64_t kMostPendingMs = 300000;  // a spawn not settled by then is dropped
inline constexpr uint64_t kDeathOverMs = 30000;     // alive this long with no spawn: not a death's

// One spawn per arrival: asked by its cause, played once play has settled for `delayMs`.
class SpawnWatch {
public:
    // The spawn to play now (its cause), or Why::None.
    Why Update(const SpawnIn& in) {
        if (in.dead) died_ = true;
        // Alive a while with nothing asked (a get-up without the respawn): that death is over.
        aliveSince_ = in.alive ? (aliveSince_ ? aliveSince_ : (in.now ? in.now : 1)) : 0;
        if (died_ && !in.dead && pending_ == Why::None && aliveSince_ &&
            in.now - aliveSince_ > kDeathOverMs) {
            died_ = false;
        }
        Why cause = Why::None;
        if (in.jin && in.jin != jin_) cause = died_ ? Why::Death : Why::Load;
        if (in.restart) {
            const Why r = in.travelled ? Why::Travel : died_ ? Why::Death : Why::Load;
            if (WhyRank(r) > WhyRank(cause)) cause = r;
        }
        if (in.wake && WhyRank(Why::Wake) > WhyRank(cause)) cause = Why::Wake;
        if (in.jin) jin_ = in.jin;
        if (cause != Why::None) {
            if (pending_ == Why::None) askedAt_ = in.now;
            if (WhyRank(cause) > WhyRank(pending_)) pending_ = cause;
            settledSince_ = 0;
        }
        if (pending_ == Why::None) return Why::None;
        if (in.now - askedAt_ > kMostPendingMs) {
            pending_ = Why::None;
            dropped_ = true;
            return Why::None;
        }
        const bool ready = in.jin && in.play && !in.scene && !in.black && in.alive;
        if (!ready) {
            settledSince_ = 0;
            return Why::None;
        }
        if (!settledSince_) settledSince_ = in.now ? in.now : 1;
        if (in.now - settledSince_ < static_cast<uint64_t>(in.delayMs < 0 ? 0 : in.delayMs)) {
            return Why::None;
        }
        const Why out = pending_;
        pending_ = Why::None;
        died_ = false;
        settledSince_ = 0;
        return out;
    }
    Why pending() const { return pending_; }
    // A pending spawn was dropped (never settled); cleared by reading it.
    bool TakeDropped() {
        const bool d = dropped_;
        dropped_ = false;
        return d;
    }

private:
    uintptr_t jin_ = 0;
    bool died_ = false;
    uint64_t aliveSince_ = 0;
    Why pending_ = Why::None;
    uint64_t askedAt_ = 0;
    uint64_t settledSince_ = 0;
    bool dropped_ = false;
};

// --- After the psys was tried --------------------------------------------------------------------
enum class PsysResult : uint8_t { Started, Scanning, NotFound, NotReady, Failed };

inline const char* PsysResultName(PsysResult r) {
    switch (r) {
        case PsysResult::Started: return "started";
        case PsysResult::Scanning: return "waiting for the global scan";
        case PsysResult::NotFound: return "not found";
        case PsysResult::NotReady: return "the game's particle code not found";
        case PsysResult::Failed: return "the game's call failed";
    }
    return "?";
}

enum class After : uint8_t { Done, Wait, Bomb, Nothing };

inline constexpr uint64_t kScanWaitMs = 8000;  // the global scan: at most this long, then the bomb

inline After AfterPsys(SmokeWay way, PsysResult r, uint64_t waitedMs) {
    if (r == PsysResult::Started) return After::Done;
    if (r == PsysResult::Scanning && waitedMs < kScanWaitMs) return After::Wait;
    return way == SmokeWay::Auto ? After::Bomb : After::Nothing;
}

// How long a started psys is kept counted before it is let go (it plays out on its own).
inline constexpr uint64_t kPsysHoldMs = 8000;

}  // namespace tsv::spirit
