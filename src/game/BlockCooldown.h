#pragma once

// The attack cooldown after a block (2026-12-16, the owner in the headset: "When you guard, if
// you just blocked an enemy, you should be given a 400 millisecond attack cooldown so you don't
// immediately kill an enemy from a weird poke, or from trying to block and it being read as an
// attack." Then: "Make it a 50 millisecond block instead, because 400 is a bit too much.")
//
// A guard of the player's that stops an enemy's attack (blockhit::NoteAttackStopped: the mod
// meeting it with a blade, a held guard, a forearm or a shield; the game's guard landing, its
// block of a hit on Jin, its perfect parry's slow motion) starts it. For `ms` after it the
// player's weapons hit nobody (RealHit.cpp: the blades' Meet, both hands, the tanto and taken
// weapons; the scabbard's and the fists' blows): the stroke that touches someone then does no
// damage, no stagger and no kill, and hits nobody for the rest of that stroke; the next stroke
// hits as ever. The game's own counter (its move in its slow motion after a perfect parry) still
// starts: that is the game's animation, not a hit of the mod's.
//
// real_hits.txt's word `block_cooldown <ms>`: kDefaultMs without it, 0 for none, at most kMostMs.
// Read live. No game or Windows code here (block_cooldown_selftest).

#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <string>

namespace tsv::blockcooldown {

inline constexpr uint32_t kDefaultMs = 50;   // the owner, 2026-12-16 ~09:20 (was 400 at ~09:15)
inline constexpr uint32_t kMostMs = 2000;
inline constexpr uint64_t kEveryMs = 10000;  // the count of held hits is said this often
inline constexpr char kWord[] = "block_cooldown";

// real_hits.txt's text: the number after the word block_cooldown (ms, rounded; "block_cooldown
// 50", "block_cooldown=50" or "block_cooldown: 50"), clamped to 0..kMostMs. kDefaultMs without
// the word, or when what follows it is no number.
inline uint32_t Parse(const std::string& text) {
    const size_t size = text.size() < 8192 ? text.size() : 8192;
    std::string lower(text, 0, size);
    for (char& c : lower) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    uint32_t ms = kDefaultMs;
    const size_t word = sizeof(kWord) - 1;
    for (size_t at = lower.find(kWord); at != std::string::npos;
         at = lower.find(kWord, at + word)) {
        const bool startsWord = at == 0 || !(std::isalnum(static_cast<unsigned char>(lower[at - 1])) ||
                                             lower[at - 1] == '_');
        size_t i = at + word;
        if (!startsWord || (i < lower.size() && (std::isalnum(static_cast<unsigned char>(lower[i])) ||
                                                 lower[i] == '_'))) {
            continue;  // a longer word that only holds it
        }
        while (i < lower.size() && (lower[i] == ' ' || lower[i] == '\t' || lower[i] == '=' ||
                                    lower[i] == ':')) {
            ++i;
        }
        const char* from = lower.c_str() + i;
        char* end = nullptr;
        const double v = std::strtod(from, &end);
        if (end == from || !std::isfinite(v)) {
            continue;
        }
        const double clamped = v < 0.0 ? 0.0 : (v > kMostMs ? kMostMs : v);
        ms = static_cast<uint32_t>(clamped + 0.5);
    }
    return ms;
}

// Whether a hit at `now` is held by a guard that stopped an attack at `stopped` (ms, 0: none
// yet), with `ms` the cooldown (0: none). `since` (may be null): ms since that guard, 0 when the
// clock read before it was noted (another thread noted it just now).
inline bool Holds(uint64_t now, uint64_t stopped, uint32_t ms, uint64_t* since = nullptr) {
    const uint64_t s = stopped == 0 ? ~0ull : (now > stopped ? now - stopped : 0);
    if (since) {
        *since = s;
    }
    return ms > 0 && stopped != 0 && s < ms;
}

// The held hits, said every kEveryMs while there were any.
class Count {
public:
    void Add() { ++held_; }
    // Whether the count is due at `now` (ms): kEveryMs since the last one, and a hit held. The
    // first call starts the clock.
    bool Due(uint64_t now) {
        if (!started_) {
            started_ = true;
            since_ = now;
            return false;
        }
        return held_ > 0 && now >= since_ && now - since_ >= kEveryMs;
    }
    // The count since the last one; counting starts again at `now`.
    int Take(uint64_t now) {
        const int n = held_;
        held_ = 0;
        since_ = now;
        return n;
    }
    int held() const { return held_; }

private:
    int held_ = 0;
    bool started_ = false;
    uint64_t since_ = 0;
};

}  // namespace tsv::blockcooldown
