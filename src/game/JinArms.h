#pragma once

// Jin's arms: what is in each hand and what he owns, whatever the weapon (2026-12-09). No game
// code here, so it is tested on its own (jin_arms_selftest). The audit and the decisions:
// docs/NO-KATANA.md.
//
// The owner, 2026-12-09: "Research the main risk, the game (and our mod) assuming Jin has a
// katana, so we get ahead of it and build the system how we need it. If we need to decouple it,
// decouple it. If we need to build around it, build around it. If we need to stamp out the
// game's checks and make our own event system, stamp it out and make our own events."
//
// Before this, each of the mod's systems asked "is the katana in a hand?" by itself (the draw
// machine's g_weapons[kKatanaSlot], realhit::KatanaEnds, the tanto's own flags, the foreign
// weapon's phase). Now one STATE says, for each hand, Nothing / Katana / Tanto / Foreign (an
// enemy's weapon) / Gear (a kunai, a bomb, the gourd: anything else in the hand), and what he
// OWNS (the katana, the tanto). Each change is an EVENT on a bus, as the defense events are:
// Equipped and Unequipped (a hand took or let go of a thing), Owned and Lost (he got or lost a
// weapon of his own). Systems read the state, or subscribe.
//
// The game's katana is NOT removed when Jin owns none (docs/NO-KATANA.md, "Build around"): the
// game's object stays in his things, sheathed and out of sight, because the game's hit, its
// counters and its button dispatcher all need a weapon object of his. "Owned" is the mod's.

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <string>

#include "game/DefenseEvents.h"

namespace tsv::arms {

inline constexpr char kName[] = "arms";

// --- The state -----------------------------------------------------------------------------

enum class Item : uint8_t { Nothing, Katana, Tanto, Foreign, Gear };
inline constexpr int kItems = 5;

inline const char* ItemName(Item i) {
    switch (i) {
        case Item::Nothing: return "nothing";
        case Item::Katana: return "the katana";
        case Item::Tanto: return "the tanto";
        case Item::Foreign: return "an enemy's weapon";
        case Item::Gear: return "a gadget";
    }
    return "?";
}

// A blade: what cuts, bleeds and guards as a blade (Katana, Tanto, Foreign).
inline bool IsBlade(Item i) { return i == Item::Katana || i == Item::Tanto || i == Item::Foreign; }

inline constexpr int kRight = 0;
inline constexpr int kLeft = 1;

struct Hand {
    Item item = Item::Nothing;
    // For Foreign: the game's weapon type (7 a katana, 8 and 9 sabers, 49 the elite sword); for
    // Gear: the gadget's kind. 0 otherwise.
    int32_t tag = 0;
    bool operator==(const Hand& o) const { return item == o.item && tag == o.tag; }
    bool operator!=(const Hand& o) const { return !(*this == o); }
};

// What Jin owns: his own weapons. An enemy's weapon is never owned, only held.
struct Kit {
    bool katana = true;
    bool tanto = true;
    bool operator==(const Kit& o) const { return katana == o.katana && tanto == o.tanto; }
};

struct State {
    Hand hands[2];  // [kRight], [kLeft]
    Kit kit;
};

inline bool Owns(const Kit& k, Item i) {
    return i == Item::Katana ? k.katana : i == Item::Tanto ? k.tanto : false;
}

// A blade in either hand (Mushin's strikes, Iai, the real hits: "a blade in hand", not "the
// katana").
inline bool BladeInHand(const State& s) {
    return IsBlade(s.hands[kRight].item) || IsBlade(s.hands[kLeft].item);
}

// The first blade: the right hand's, else the left's, else Nothing (DualWield.h FirstBlade
// keeps the katana first when both hold one; the right hand leads otherwise).
inline Item MainBlade(const State& s) {
    const Item r = s.hands[kRight].item, l = s.hands[kLeft].item;
    if (r == Item::Katana || l == Item::Katana) return Item::Katana;
    if (IsBlade(r)) return r;
    if (IsBlade(l)) return l;
    return Item::Nothing;
}

inline bool Holds(const State& s, Item i) {
    return s.hands[kRight].item == i || s.hands[kLeft].item == i;
}

// --- The events ----------------------------------------------------------------------------

enum class Kind : uint8_t { Equipped, Unequipped, Owned, Lost };
inline constexpr int kKinds = 4;

inline const char* KindName(Kind k) {
    switch (k) {
        case Kind::Equipped: return "equipped";
        case Kind::Unequipped: return "unequipped";
        case Kind::Owned: return "owned";
        case Kind::Lost: return "lost";
    }
    return "?";
}

inline constexpr uint32_t Bit(Kind k) { return 1u << static_cast<uint32_t>(k); }
inline constexpr uint32_t kAllKinds = (1u << kKinds) - 1u;

struct Event {
    Kind kind = Kind::Equipped;
    Item item = Item::Nothing;
    int hand = -1;      // kRight or kLeft for Equipped / Unequipped; -1 for Owned / Lost
    int32_t tag = 0;    // Hand::tag
    uint64_t time = 0;  // GetTickCount64
    uint32_t id = 0;    // set by the bus
};

// The events from `before` to `after`, in order: what left a hand first (Unequipped), then what
// came (Equipped), each hand right then left; then Owned / Lost (katana, then tanto). A hand that
// changed from one thing straight to another gives both. Returns how many (at most `most`).
inline int Diff(const State& before, const State& after, uint64_t time, Event* out, int most) {
    int n = 0;
    const auto put = [&](Kind k, Item i, int hand, int32_t tag) {
        if (n < most && out) {
            out[n] = Event{k, i, hand, tag, time, 0};
        }
        ++n;
    };
    for (int h = 0; h < 2; ++h) {
        const Hand& b = before.hands[h];
        const Hand& a = after.hands[h];
        if (b != a && b.item != Item::Nothing) put(Kind::Unequipped, b.item, h, b.tag);
    }
    for (int h = 0; h < 2; ++h) {
        const Hand& b = before.hands[h];
        const Hand& a = after.hands[h];
        if (b != a && a.item != Item::Nothing) put(Kind::Equipped, a.item, h, a.tag);
    }
    if (before.kit.katana != after.kit.katana) {
        put(after.kit.katana ? Kind::Owned : Kind::Lost, Item::Katana, -1, 0);
    }
    if (before.kit.tanto != after.kit.tanto) {
        put(after.kit.tanto ? Kind::Owned : Kind::Lost, Item::Tanto, -1, 0);
    }
    return n < most ? n : most;
}

struct Cursor {
    uint32_t mask = kAllKinds;
    uint32_t next = 1;
    uint32_t missed = 0;
};

// A ring of the newest kSize events (DefenseEvents.h's Bus, for arms). Not thread-safe by itself.
class Bus {
public:
    static constexpr uint32_t kSize = 64;

    uint32_t Publish(Event e) {
        e.id = ++last_;
        ring_[e.id % kSize] = e;
        ++count_[static_cast<int>(e.kind) % kKinds];
        return e.id;
    }
    Cursor Subscribe(uint32_t mask) const {
        Cursor c;
        c.mask = mask;
        c.next = last_ + 1;
        return c;
    }
    bool Next(Cursor& c, Event* out) {
        const uint32_t oldest = last_ >= kSize ? last_ - kSize + 1 : 1;
        if (c.next < oldest) {
            c.missed += oldest - c.next;
            c.next = oldest;
        }
        while (c.next <= last_) {
            const Event& e = ring_[c.next % kSize];
            ++c.next;
            if (c.mask & Bit(e.kind)) {
                if (out) *out = e;
                return true;
            }
        }
        return false;
    }
    uint32_t last() const { return last_; }
    uint32_t count(Kind k) const { return count_[static_cast<int>(k) % kKinds]; }

private:
    Event ring_[kSize] = {};
    uint32_t last_ = 0;
    uint32_t count_[kKinds] = {};
};

// The state and its bus, with a lock: the camera update writes, any thread reads.
class Arms {
public:
    // Sets the hands (the kit is kept); publishes what changed. Returns how many events.
    int SetHands(const Hand& right, const Hand& left, uint64_t time) {
        std::lock_guard lock(lock_);
        State next = state_;
        next.hands[kRight] = right;
        next.hands[kLeft] = left;
        return ApplyLocked(next, time);
    }
    // Sets what he owns; publishes Owned / Lost.
    int SetKit(const Kit& kit, uint64_t time) {
        std::lock_guard lock(lock_);
        State next = state_;
        next.kit = kit;
        return ApplyLocked(next, time);
    }
    State Get() const {
        std::lock_guard lock(lock_);
        return state_;
    }
    Cursor Subscribe(uint32_t mask) {
        std::lock_guard lock(lock_);
        return bus_.Subscribe(mask);
    }
    bool Next(Cursor& c, Event* out) {
        std::lock_guard lock(lock_);
        return bus_.Next(c, out);
    }
    uint32_t Count(Kind k) const {
        std::lock_guard lock(lock_);
        return bus_.count(k);
    }
    // True once SetHands has been called (before it, readers keep their old katana rules).
    bool Fed() const {
        std::lock_guard lock(lock_);
        return fed_;
    }

private:
    int ApplyLocked(const State& next, uint64_t time) {
        Event events[8];
        const int n = Diff(state_, next, time, events, 8);
        for (int i = 0; i < n; ++i) bus_.Publish(events[i]);
        state_ = next;
        fed_ = true;
        return n;
    }

    mutable std::mutex lock_;
    State state_;
    Bus bus_;
    bool fed_ = false;
};

// The one arms state of the mod.
inline Arms& Global() {
    static Arms arms;
    return arms;
}

// For the log: one line of an event.
inline int Describe(const Event& e, char* out, size_t size) {
    if (e.hand >= 0) {
        return std::snprintf(out, size, "#%u %s %s (%s hand, tag %d)", e.id, KindName(e.kind),
                             ItemName(e.item), e.hand == kRight ? "right" : "left", e.tag);
    }
    return std::snprintf(out, size, "#%u %s %s", e.id, KindName(e.kind), ItemName(e.item));
}

// --- The no_katana test mode ---------------------------------------------------------------

// no_katana.txt in the game folder: the mod behaves as if Jin owns no katana (and, unless the
// file says `tanto`, no tanto): no draw from the hip, nothing on the belt, enemy weapons and
// fists only. So the opening (docs/NO-KATANA.md) can be tested without editing the save. The
// game's own katana object stays (hidden): see the top of this file.
struct Mode {
    bool noKatana = false;
    bool keepTanto = false;  // `tanto`: the tanto stays his
};

// The file's words (`present`: the file exists). Unknown words are ignored.
inline Mode ParseMode(bool present, const std::string& text) {
    Mode m;
    m.noKatana = present;
    if (!present) return m;
    std::string lower;
    for (char c : text) lower += static_cast<char>(c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c);
    size_t at = 0;
    while (at < lower.size()) {
        while (at < lower.size() && (lower[at] == ' ' || lower[at] == '\t' || lower[at] == '\r' ||
                                     lower[at] == '\n' || lower[at] == ',')) {
            ++at;
        }
        size_t end = at;
        while (end < lower.size() && lower[end] != ' ' && lower[end] != '\t' && lower[end] != '\r' &&
               lower[end] != '\n' && lower[end] != ',') {
            ++end;
        }
        if (end > at) {
            const std::string word = lower.substr(at, end - at);
            if (word == "tanto") m.keepTanto = true;
            if (word == "off") m.noKatana = false;
        }
        at = end;
    }
    return m;
}

// What he owns in that mode (the save's own kit otherwise: both, as always).
inline Kit KitFor(const Mode& m) {
    Kit k;
    k.katana = !m.noKatana;
    k.tanto = !m.noKatana || m.keepTanto;
    return k;
}

// --- The decisions (docs/NO-KATANA.md, one per audited path) -------------------------------

// The defense events' weapon (DefenseEvents.h) for what a hand holds: a blade's own row, else
// the bare hands' (a gadget in the hand guards as a hand holding something: Unarmed.h).
inline defense::Weapon DefenseWeaponOf(Item i) {
    switch (i) {
        case Item::Katana: return defense::Weapon::Katana;
        case Item::Tanto: return defense::Weapon::Tanto;
        case Item::Foreign: return defense::Weapon::Foreign;
        case Item::Nothing:
        case Item::Gear: return defense::Weapon::Hands;
    }
    return defense::Weapon::Hands;
}

// Which of Jin's game objects lends the game's hit (RealHit.cpp): the game's damage step needs a
// weapon object OWNED BY JIN as the hit's weapon, whatever is in the hand (the tanto, an enemy's
// sword and the fists all borrow it, scaled by their own share). The katana's object first (it
// is in his things even when he owns no katana: Build around), then the tanto's, then the last
// weapon he attacked with. 0 for each that is not known.
enum class Lender : uint8_t { None, Katana, Tanto, Seen };

inline const char* LenderName(Lender l) {
    switch (l) {
        case Lender::None: return "none";
        case Lender::Katana: return "the katana's object";
        case Lender::Tanto: return "the tanto's object";
        case Lender::Seen: return "the last weapon he attacked with";
    }
    return "?";
}

inline Lender ChooseLender(uintptr_t katana, uintptr_t tanto, uintptr_t seen) {
    if (katana) return Lender::Katana;
    if (tanto) return Lender::Tanto;
    if (seen) return Lender::Seen;
    return Lender::None;
}

inline uintptr_t LenderObject(Lender l, uintptr_t katana, uintptr_t tanto, uintptr_t seen) {
    switch (l) {
        case Lender::Katana: return katana;
        case Lender::Tanto: return tanto;
        case Lender::Seen: return seen;
        case Lender::None: return 0;
    }
    return 0;
}

// The draw machine: the katana may come out of the scabbard on the hip (the right hand on the
// hilt, LB's draw, a re-grip at the belt) only if he owns it. The tanto from its sheath likewise.
inline bool MayDrawFromHip(const Kit& k, Item i) { return Owns(k, i); }

// The katana and its scabbard, the tanto and its sheath on his belt: shown only if owned.
inline bool ShowOnBelt(const Kit& k, Item i) { return Owns(k, i); }

// The game's own katana moves (finishers, the dash strike, counters, the standoff's strike,
// Mushin's dive or X, the parry kick's ask): they animate the game's katana, so only with the
// katana in a hand AND owned (RealHit.cpp already refuses them for the tanto and an enemy's
// weapon; with no katana owned it refuses them for everything).
inline bool MayStartGameMove(Item held, const Kit& k) { return held == Item::Katana && k.katana; }

// LB passed to the game: the game's block draws its katana (Unarmed.h, xr/SwordButtons.h). With
// no katana owned it never goes to the game; the mod meets attacks itself (arm guards, held
// blades).
inline bool MayPassBlockToGame(const Kit& k) { return k.katana; }

// The force pull and the weapon finder: the katana (and its scabbard) are pullable only if
// owned; an unowned katana is not lying in the world to be pulled.
inline bool MayPull(const Kit& k, Item i) {
    return i == Item::Katana || i == Item::Tanto ? Owns(k, i) : true;
}

// Mushin's and Iai's strikes, and the challenge's: a blade in the hand (any of the weapon table),
// not the katana. `katanaRule` is the old gate's answer, for the logs' "was".
inline bool StrikeReady(const State& s) { return BladeInHand(s); }

// Blood on the blade and the wipe (WeaponBlood.h, BladeWipe.h): the blade that cut.
inline bool Bleeds(Item i) { return IsBlade(i); }

}  // namespace tsv::arms
