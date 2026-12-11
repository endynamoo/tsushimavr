#pragma once

// The game's own item grants blocked at the source (items.txt; the owner, 2026-12-11: "the intro
// is a little buggy because you still get items ... maybe we completely block it and let's make
// our own"). Pure logic, no Windows code: tests/item_grants_selftest.cpp. The game side is
// ItemGrantsGame.cpp; docs/ITEMS-AND-INVENTORY.md 5.3 has the path and why it is safe.
//
// [static, build v1053.9.1110.1020] A task's state change (+0x6C8B90, the task graph's property
// pass) gives gear through one call: SetGearAcquired +0x52D5D0(inventory, gear kind, acquired,
// flag), its only caller +0x6C9E56. It compares the inventory's acquired byte (+0xE70 + 0x64 +
// kind, the Legends bank +0x3160 + ...) with the new value and returns when they are the same;
// otherwise it writes the byte, marks the save changed and posts the game's event 0x23A (kind,
// value, flag) on its bus (+0x4E5580, 0x47). The hook sits at its entry: a blocked grant gets the
// value the byte already has (0), so the function returns at its own compare. The task itself
// completes as before (the property pass goes on), so no quest script waits on anything.
#include <cstdint>
#include <sstream>
#include <string>

#include "game/HudNotices.h"

namespace tsv::itemgrants {

// items.txt's `grants` word.
enum class Mode : uint8_t {
    Block,     // the game's grants of worn pieces, charms and horse gear are blocked (the default)
    BlockAll,  // every gear kind blocked, weapons and tools too
    Allow,     // the game's own grants
    Probe,     // logged only, as Block would decide
};

inline const char* ModeName(Mode m) {
    switch (m) {
        case Mode::Block: return "block";
        case Mode::BlockAll: return "blockall";
        case Mode::Allow: return "allow";
        case Mode::Probe: return "probe";
    }
    return "?";
}

struct Config {
    Mode mode = Mode::Block;
    // The game's HUD notices (HudNotices.h): `notices stamp|keep|probe`, `stamp <kind>`,
    // `show <kind>` (a kind's number or the game's name for it).
    hudnotice::Mode notices = hudnotice::Mode::Stamp;
    hudnotice::Kinds kinds = hudnotice::Kinds::Defaults();
    bool unknown = false;  // a word not understood
};

// items.txt's text: `grants block|blockall|allow|probe` (or the bare word), `notices
// stamp|keep|probe`, `stamp <kind>`, `show <kind>`; `#` starts a comment. No file, or an empty
// one, is `grants block` and `notices stamp`.
inline Config Parse(const std::string& text) {
    Config c;
    std::istringstream lines(text);
    std::string line;
    while (std::getline(lines, line)) {
        const size_t hash = line.find('#');
        if (hash != std::string::npos) line.resize(hash);
        std::istringstream in(line);
        std::string w;
        std::string pending;  // `notices`, `stamp` or `show`: the next word is theirs
        while (in >> w) {
            if (pending == "notices") {
                pending.clear();
                if (w == "stamp") c.notices = hudnotice::Mode::Stamp;
                else if (w == "keep") c.notices = hudnotice::Mode::Keep;
                else if (w == "probe") c.notices = hudnotice::Mode::Probe;
                else c.unknown = true;
                continue;
            }
            if (pending == "stamp" || pending == "show") {
                const int kind = hudnotice::KindFromWord(w.c_str());
                if (kind < 0) c.unknown = true;
                else c.kinds.Set(kind, pending == "stamp");
                pending.clear();
                continue;
            }
            if (w == "grants") continue;
            if (w == "notices" || w == "stamp" || w == "show") pending = w;
            else if (w == "block") c.mode = Mode::Block;
            else if (w == "blockall") c.mode = Mode::BlockAll;
            else if (w == "allow") c.mode = Mode::Allow;
            else if (w == "probe") c.mode = Mode::Probe;
            else c.unknown = true;
        }
        if (!pending.empty()) c.unknown = true;  // `notices` or `stamp` with nothing after it
    }
    return c;
}

// The gear kinds (GEARK, the exe's names at +0x17C07F0; Gear.h): 0..160 helmets and masks,
// 161..269 charms, 270..291 chest armour, 292..300 swords, 301..305 scabbards, 306 the tanto,
// 307..312 bows, 313..317 tools, 318..332 abilities and loadout pieces, 333 the saddle, 334 the
// horse armour, 335 the saddlebag.
inline constexpr int kGearKinds = 336;

enum class Group : uint8_t { Worn, Charm, Armour, Weapon, Tool, Ability, Horse, Other };

inline Group GroupOf(int kind) {
    if (kind >= 0 && kind <= 160) return Group::Worn;
    if (kind >= 161 && kind <= 269) return Group::Charm;
    if (kind >= 270 && kind <= 291) return Group::Armour;
    if (kind >= 292 && kind <= 312) return Group::Weapon;
    if (kind >= 313 && kind <= 317) return Group::Tool;
    if (kind >= 318 && kind <= 332) return Group::Ability;
    if (kind == 333 || kind == 334) return Group::Horse;
    return Group::Other;
}

inline const char* GroupName(Group g) {
    switch (g) {
        case Group::Worn: return "helmet or mask";
        case Group::Charm: return "charm";
        case Group::Armour: return "armour";
        case Group::Weapon: return "weapon";
        case Group::Tool: return "tool";
        case Group::Ability: return "ability";
        case Group::Horse: return "horse gear";
        case Group::Other: return "other";
    }
    return "?";
}

// What `block` takes away: what Jin wears and carries as loot in the mod (helmets, masks,
// charms, armour, horse gear). Weapons, tools and abilities stay the game's, so Jin keeps his
// katana, bow and tools whatever the story's tasks say.
inline bool BlockedByDefault(int kind) {
    const Group g = GroupOf(kind);
    return g == Group::Worn || g == Group::Charm || g == Group::Armour || g == Group::Horse;
}

enum class Verdict : uint8_t {
    Pass,       // the game's call as it came
    Block,      // the acquired byte stays 0: no write, no save change, no event
    WouldBlock, // probe: Block would have blocked it
};

struct Grant {
    int kind = -1;
    bool acquire = false;  // the new value (a take-away, 0, always passes)
    bool ownedNow = false; // either bank's byte already 1 (then nothing changes anyway)
    bool ours = false;     // the mod's own call (itemgrants::OwnGrant)
};

inline Verdict Decide(Mode mode, const Grant& g) {
    if (mode == Mode::Allow || g.ours || !g.acquire || g.ownedNow) return Verdict::Pass;
    if (g.kind < 0 || g.kind >= kGearKinds) return Verdict::Pass;  // not a kind: the game's own
    const bool block = mode == Mode::BlockAll || BlockedByDefault(g.kind);
    if (!block) return Verdict::Pass;
    return mode == Mode::Probe ? Verdict::WouldBlock : Verdict::Block;
}

}  // namespace tsv::itemgrants
