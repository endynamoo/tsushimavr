#pragma once

// The rescue (docs/RESCUE-AGGRESSION.md). The owner, 2026-12-10: "Make it so enemies don't stop
// attacking you just because you're doing an assassination or a finisher. They should become even
// more aggressive and be trying to help their friend not get killed."
//
// While Jin is in one of the game's kills (a finisher, an execution, ending the suffering, an
// assassination, a backstab, the Kage-Kubi cut) and for kTailMs after it, the nearest enemies
// near Jin are his victim's rescuers: their director gets a melee wave with them as attackers,
// and the wave's cap does not hold them back (RescueGame.cpp). Words in more_attackers.txt:
// `rescue on|off`, `rescue_count <n>`, `rescue_range <m>`, `rescue_alarm on|off`. Pure logic, no
// game or Windows code (rescue_selftest).

#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>

#include "game/GameMove.h"

namespace tsv::rescue {

inline constexpr int kDefaultCount = 3;
inline constexpr int kMostRescuers = 8;
inline constexpr float kDefaultRangeM = 12.0f;
inline constexpr float kLeastRangeM = 2.0f, kMostRangeM = 40.0f;
inline constexpr uint64_t kTailMs = 1500;  // they keep coming this long after the kill
inline constexpr int kMostDirectors = 16;  // directors given a wave in one kill

struct Settings {
    bool on = true;
    int count = kDefaultCount;
    float rangeM = kDefaultRangeM;
    bool alarm = true;      // alarm their encounters when Jin is in a fight
    bool interrupt = true;  // a rescuer's hit that lands breaks Jin's kill
    bool lift = true;       // a rescuer's own start checks (cooldown, incoming) are skipped
};

// A hit counts as a rescuer's when one of them began an attack this long before it landed.
inline constexpr uint64_t kHitAfterStartMs = 2000;

// The kills the rescue answers, and their names for the log. Null: not one (a counter, a dash
// strike, Mushin's strike or a standoff's strike are left as they were).
inline const char* KillName(gamemove::Kind kind) {
    switch (kind) {
        case gamemove::Kind::Finisher: return "finisher";
        case gamemove::Kind::Execution: return "execution";
        case gamemove::Kind::EndSuffering: return "ending of the suffering";
        case gamemove::Kind::Assassination: return "assassination";
        case gamemove::Kind::Backstab: return "backstab";
        case gamemove::Kind::KageKubi: return "Kage-Kubi cut";
        default: return nullptr;
    }
}

// A kill that is fought in the open: the enemies are in a fight with Jin whether or not the
// census has them (an assassination, a backstab or a Kage-Kubi cut may be quiet).
// 2026-12-11 (the owner: "the enemies, they basically auto-detect you"): the Kage-Kubi cut, a
// blink and a stab from the smoke, was counted as in the open, so each one alarmed the nearest
// three's encounters even with nobody aware of Jin; and every quiet kill sent the nearest three
// in to attack (13:09:51.8: "Jin's backstab of 4E8B88FD000: 2 enemies sent in").
inline bool OpenKill(gamemove::Kind kind) {
    return kind == gamemove::Kind::Finisher || kind == gamemove::Kind::Execution ||
           kind == gamemove::Kind::EndSuffering;
}

// Whether the rescuers are sent in at all: a kill in the open, or a quiet one (an assassination,
// a backstab, a Kage-Kubi cut) with some enemy near already aware of Jin. A quiet kill nobody is
// aware of stays quiet: nobody is sent in, no alarm.
inline bool SendsRescuers(gamemove::Kind kind, bool anyAware) { return OpenKill(kind) || anyAware; }

namespace detail {
inline bool IsSpace(char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n' || c == '='; }
inline bool Word(const char* at, const char* word) {
    const size_t n = std::strlen(word);
    return std::strncmp(at, word, n) == 0 && (at[n] == 0 || IsSpace(at[n]) || at[n] == ':');
}
// The value after a word: the next token on the same line, or null.
inline const char* After(const char* at, const char* word) {
    at += std::strlen(word);
    while (*at == ' ' || *at == '\t' || *at == '=' || *at == ':') ++at;
    return *at && *at != '\r' && *at != '\n' ? at : nullptr;
}
inline bool OnOff(const char* v, bool fallback) {
    if (!v) return fallback;
    if (Word(v, "on") || Word(v, "1") || Word(v, "yes")) return true;
    if (Word(v, "off") || Word(v, "0") || Word(v, "no")) return false;
    return fallback;
}
}  // namespace detail

// The rescue's words in more_attackers.txt (its numbers are MoreAttackers.h Parse's). Each word
// starts a line; anything unknown is skipped.
inline Settings Parse(const char* text) {
    Settings s;
    if (!text) return s;
    const char* at = text;
    while (*at) {
        while (detail::IsSpace(*at)) ++at;
        if (!*at) break;
        if (detail::Word(at, "rescue_count")) {
            if (const char* v = detail::After(at, "rescue_count")) {
                const long n = std::strtol(v, nullptr, 10);
                s.count = n < 0 ? 0 : (n > kMostRescuers ? kMostRescuers : static_cast<int>(n));
            }
        } else if (detail::Word(at, "rescue_range")) {
            if (const char* v = detail::After(at, "rescue_range")) {
                const float m = std::strtof(v, nullptr);
                if (std::isfinite(m) && m > 0.0f) {
                    s.rangeM = m < kLeastRangeM ? kLeastRangeM : (m > kMostRangeM ? kMostRangeM : m);
                }
            }
        } else if (detail::Word(at, "rescue_interrupt")) {
            s.interrupt = detail::OnOff(detail::After(at, "rescue_interrupt"), s.interrupt);
        } else if (detail::Word(at, "rescue_lift")) {
            s.lift = detail::OnOff(detail::After(at, "rescue_lift"), s.lift);
        } else if (detail::Word(at, "rescue_alarm")) {
            s.alarm = detail::OnOff(detail::After(at, "rescue_alarm"), s.alarm);
        } else if (detail::Word(at, "rescue")) {
            s.on = detail::OnOff(detail::After(at, "rescue"), s.on);
        }
        while (*at && *at != '\n') ++at;  // the rest of the line
    }
    return s;
}

// An enemy near Jin: the person, where he is from Jin on the flat (cm), and whether he is aware
// of Jin (in the census: he fights him).
struct Foe {
    uintptr_t who = 0;
    float dx = 0.0f, dy = 0.0f;
    bool aware = false;
};

inline float Flat(const Foe& f) { return std::sqrt(f.dx * f.dx + f.dy * f.dy); }

// The rescuers: the nearest `count` of `foes` within `rangeM`, never the victim, nulls or the
// same person twice, nearest first, into `out` (room for kMostRescuers). Returns how many.
inline int Choose(const Foe* foes, int n, uintptr_t victim, int count, float rangeM, Foe* out) {
    const int want = count < 0 ? 0 : (count > kMostRescuers ? kMostRescuers : count);
    const float range = rangeM * 100.0f;
    int chosen = 0;
    while (chosen < want) {
        int best = -1;
        float bestD = 0.0f;
        for (int i = 0; i < n; ++i) {
            const Foe& f = foes[i];
            if (!f.who || f.who == victim) continue;
            const float d = Flat(f);
            if (!std::isfinite(d) || d > range) continue;
            bool taken = false;
            for (int k = 0; k < chosen && !taken; ++k) taken = out[k].who == f.who;
            if (taken) continue;
            if (best < 0 || d < bestD) {
                best = i;
                bestD = d;
            }
        }
        if (best < 0) break;
        out[chosen++] = foes[best];
    }
    return chosen;
}

// Whether the rescuers' encounters are alarmed: only with the alarm on, and only when Jin is in a
// fight (a kill in the open, or some enemy near is aware of him). A quiet assassination with
// nobody aware alarms no one.
inline bool ShouldAlarm(const Settings& s, gamemove::Kind kind, bool anyAware) {
    return s.on && s.alarm && (OpenKill(kind) || anyAware);
}

// The director's wave, as the rescue sees it (RescueGame.cpp reads the vtable).
enum class Wave : uint8_t { None, Melee, Ranged, Other };

// Whether the rescue sets a melee wave on a director with `added` rescuers missing from its
// attackers: never over another kind of wave (a standoff, a duel, a retreat: the script's), and
// not when every rescuer is already attacking in its melee wave.
inline bool SetsWave(Wave wave, int added) {
    if (added <= 0 || wave == Wave::Other) return false;
    return true;
}

// The scheduler's member at its cap check (+0xCCD40D): a rescuer is told to attack now, past the
// wave's cap and gap, when he has an attack picked (`ready` is not 0x7FFFFFFF) and his instruction
// is not 5 (an archer's shot, as the game leaves it). The others go on as the game has it.
inline bool TellNow(bool rescuer, int32_t instruction, int32_t ready) {
    return rescuer && instruction != 5 && ready != INT32_MAX;
}

// Whether a hit on Jin breaks his kill: the interrupt is on, the game's move still has his body,
// and a rescuer began an attack shortly before (`lastStartMs`, 0: none), so the hit is likely his
// and not the victim's own (bout of 2026-12-10 16:51: the victim's swing landed 38 ms into the
// backstab).
inline bool ShouldInterrupt(const Settings& s, bool inMove, uint64_t now, uint64_t lastStartMs) {
    return s.on && s.interrupt && inMove && lastStartMs != 0 && now >= lastStartMs &&
           now - lastStartMs <= kHitAfterStartMs;
}

// Where a rescuer's attack stopped, from the brain hooks' counts this kill (RescueGame.cpp):
// `reached` the brain's start step (+0xA8736E), `lifted` its own checks skipped there, `started`
// its attack began (+0xA873C8).
inline const char* GateText(uint32_t reached, uint32_t lifted, uint32_t started) {
    if (started > 0) return "his attack began";
    if (reached == 0) return "his brain never reached the start step (held before it: not told 3 in his brain, an own-state key, the distance gate or no attack candidate)";
    if (lifted > 0) return "reached the start and the checks were lifted, but the attack itself was refused (+0xA7B830: the game's ability ask at Jin)";
    return "reached the start but his own checks refused (cooldown or an attack coming at him)";
}

// One kill at a time: when a new one starts (another kind or victim, or after a gap), and when the
// rescue's window (the kill and kTailMs after it) is over.
class Window {
public:
    enum class Step : uint8_t { None, Started, Ended };

    // `moving`: a kill of the rescue's runs now; `kind`, `victim` its kind and enemy. A kill of
    // another kind or on another enemy is a new one, even inside the last one's tail.
    Step Update(bool moving, gamemove::Kind kind, uintptr_t victim, uint64_t now) {
        if (moving) {
            inMove_ = true;
            lastMs_ = now;
            if (active_ && kind == kind_ && victim == victim_) {
                return Step::None;
            }
            pendingEnd_ = active_;
            active_ = true;
            kind_ = kind;
            victim_ = victim;
            startMs_ = now;
            ++generation_;
            return Step::Started;
        }
        inMove_ = false;
        if (active_ && now - lastMs_ >= kTailMs) {
            active_ = false;
            return Step::Ended;
        }
        return Step::None;
    }

    bool active() const { return active_; }
    bool inMove() const { return inMove_; }
    gamemove::Kind kind() const { return kind_; }
    uintptr_t victim() const { return victim_; }
    uint64_t startMs() const { return startMs_; }
    uint64_t lastMs() const { return lastMs_; }  // the move was last seen running
    uint32_t generation() const { return generation_; }
    // A new kill started while the last one's window was still open (its summary is due).
    bool TakeReplaced() {
        const bool was = pendingEnd_;
        pendingEnd_ = false;
        return was;
    }

private:
    bool active_ = false;
    bool inMove_ = false;
    bool pendingEnd_ = false;
    gamemove::Kind kind_ = gamemove::Kind::Finisher;
    uintptr_t victim_ = 0;
    uint64_t startMs_ = 0, lastMs_ = 0;
    uint32_t generation_ = 0;
};

// Jin's health over the kill: each fall is a hit that landed.
class Hits {
public:
    void Start(float health) {
        first_ = last_ = health;
        hits_ = 0;
    }
    // True when this reading is a new hit.
    bool Read(float health) {
        if (!std::isfinite(health) || health < 0.0f) return false;
        if (!(last_ >= 0.0f)) {
            first_ = last_ = health;
            return false;
        }
        const bool hit = health < last_ - 0.01f;
        if (hit) ++hits_;
        last_ = health;
        return hit;
    }
    int hits() const { return hits_; }
    float first() const { return first_; }
    float last() const { return last_; }

private:
    float first_ = -1.0f, last_ = -1.0f;
    int hits_ = 0;
};

}  // namespace tsv::rescue
