#pragma once

// The game's paired kills, named, and which of them a strike becomes (2026-12-17;
// docs/KATANA-FINISHERS.md has the research). Pure logic, no game or Windows code, tested in
// tests/katana_finish_selftest.cpp.
//
// The owner: "Make it so RT on katana class weapons with two hands does the beheading animation
// when the strik is on the head and other than that pick sword finishers like how we did with the
// tanto." "Might be called terrorize or something, but it's a leader specific assassination. Were
// just bringing it to the masses." And: "Count and dodge perfect kills should vary in animation
// ... it should be alot of different ones."
//
// Three parts:
//   - kKills, the shared catalogue: each ability by its key and its own name (the keys are the
//     game's name hash, h = h * 101 + c, so KeyOf(name) is the key: the selftest checks every one),
//     the carried thing it is asked on, the blade it looks right with, the side, what it needs;
//   - Picker, the varied choice: Next(context, blade) is the list of kills to ask, in order, never
//     one of the last two first (RealHit.cpp: the two-hand finisher; the perfect counters');
//   - Judge, the two-hand rule: both hands on a katana-class blade and the right trigger held, a real
//     strike that meets a normal enemy is a finisher (an elite or a brute: only when it kills by its own
//     damage). No trigger: a plain cut, as ever.
//
// The beheading is `fear_kill_quick_dfg` on the hidden tanto's thing: 1.6 s, the blow 0.37 s in, and
// its victim's clip calls the game's own head dismemberment. The leader is never asked about by key:
// he is only what the game's PROMPT picker (+0x888DD0) looks at ([person+0x3E90]+0x68 == 1), so
// there is no check to get past. A man without the leader's head row keeps his head through the
// game's call, so the mod takes it off at that very moment (RealHit.cpp HeadDueStep).
//
// finishers.txt words (the file on; a word alone is its first value):
//   two_hand on|off          the two-hand finishers
//   two_hand_head on|off     the beheading on a head or neck strike (off: a finisher there too)
//   two_hand_reach <cm>      how near his neck joint counts as the neck (10 to 60; 36)
//   two_hand_behead quick|full   the 1.6 s beheading, or the long one the game plays before
//                            witnesses (he is seized, turned and beheaded: 7 s; untested)

#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>

namespace tsv::katanafinish {

inline constexpr const char* kName = "two-hand finish";

// The game's name hash (+0x4E0870).
constexpr uint64_t KeyOf(const char* s) {
    uint64_t h = 0;
    for (; *s; ++s) h = h * 101 + static_cast<unsigned char>(*s);
    return h;
}

// --- The catalogue -----------------------------------------------------------------------------

inline constexpr int kKatana = 7;       // the carried thing's type: the katana
inline constexpr int kHiddenTanto = 5;  // the game's hidden tanto

enum class Blade : uint8_t { Katana, Tanto };  // the blade in the hand
inline constexpr uint8_t kWithKatana = 1, kWithTanto = 2, kWithBoth = 3;

enum class Side : uint8_t { Any, Front, Back };  // where the samurai stands to him

// What a kill needs beyond one standing man. Only None is asked by the picker, and Brute of a brute.
enum class Needs : uint8_t {
    None, Brute, Down, Lying, Vulnerable, Air, Horse, Door, Ladder, Chain, Sequence, Run,
};
inline const char* NeedsName(Needs n) {
    switch (n) {
        case Needs::None: return "nothing";
        case Needs::Brute: return "a brute";
        case Needs::Down: return "a man down, suffering";
        case Needs::Lying: return "a man lying";
        case Needs::Vulnerable: return "a man in the game's vulnerable state";
        case Needs::Air: return "a fall on him";
        case Needs::Horse: return "the saddle";
        case Needs::Door: return "a paper door between";
        case Needs::Ladder: return "a ladder";
        case Needs::Chain: return "the chain assassination running";
        case Needs::Sequence: return "the long beheading's own order";
        case Needs::Run: return "a run or a jump";
    }
    return "?";
}

// The strikes a kill suits (a reading of its name and stance, not seen yet but for the proven ones).
inline constexpr uint8_t kThrust = 1, kFromRight = 2, kFromLeft = 4, kDown = 8, kUp = 16;
inline constexpr uint8_t kAnyStroke = 0;

struct Kill {
    uint64_t key;
    const char* name;      // the game's own
    int thing;             // the type of the carried thing it is asked on
    uint8_t with;          // the blades it looks right with
    Side side;
    Needs needs;
    uint8_t fits;          // strokes (kThrust...), kAnyStroke none in particular
    bool head;             // it takes the head off (the game's own call in the victim's clip)
    bool reserve;          // only after every other (the sure one)
    float seconds;         // its longest paired clip [data]
    bool proven;           // seen to play at a standing enemy
    const char* evidence;
};

inline constexpr const char* kPairedLeaf =
    "data: its clip has a long paired half for a kill, as light_attack_water_2's";

// [data] = read from the player's own core_common package; [log] = the bouts' logs. Every katana row
// here has NO script condition of its own, so reason 123 asks it in any stance.
inline constexpr Kill kKills[] = {
    // The beheading: the leader's.
    {0x84A04B4442D11CEDull, "fear_kill_quick_dfg", kHiddenTanto, kWithBoth, Side::Any, Needs::None,
     kAnyStroke, true, false, 1.6f, false,
     "data: the blow at 0.37 s; the victim's clip calls SETUP_DISMEMBERMENT with the head row"},
    // The hidden tanto's kills of a standing man.
    {0x0F2E52D49C0F3A98ull, "dfg_light", kHiddenTanto, kWithBoth, Side::Any, Needs::None, kThrust,
     false, false, 5.6f, true,
     "log: every logged yes, from the front the stomach stab; 18 paired variants in its clip"},
    {0xB389AF1B71B01FCDull, "dfg_light_legends", kHiddenTanto, kWithBoth, Side::Any, Needs::None,
     kThrust, false, false, 5.6f, false, "data: its own clip and victim's half, 14 paired variants"},
    {0x01D188D5B365482Eull, "dfg_chain_finisher", kHiddenTanto, kWithBoth, Side::Any, Needs::None,
     kThrust, false, false, 3.9f, false, "data: the last kill of a chain, one man, 3.9 s"},
    {0xAA797558BD8D92ABull, "dfg_chain_opener", kHiddenTanto, kWithBoth, Side::Any, Needs::None,
     kThrust, false, false, 1.7f, false, "data: the first kill of a chain, one man, 1.7 s"},
    {0x0F2E52D4830016D5ull, "dfg_heavy", kHiddenTanto, kWithBoth, Side::Any, Needs::Brute, kThrust,
     false, false, 3.6f, true, "log: the game's own pick on brutes (5 of 30); +0x8895EB picks it by his class"},
    {0x27F38F2AB3F9ED6Aull, "dfg_heavy_legends", kHiddenTanto, kWithBoth, Side::Any, Needs::Brute,
     kThrust, false, false, 3.6f, false, "data: dfg_heavy's own clip under another row"},
    {0x0F2E4D09AEDED8E2ull, "dfa_light", kHiddenTanto, kWithBoth, Side::Front, Needs::None, kDown,
     false, true, 3.3f, true, "log: the kill from above, taken 11 of 11 by men on their feet"},
    {0x93BD761A80F23DC3ull, "shoji_kill_fallback", kHiddenTanto, kWithKatana, Side::Front,
     Needs::None, kThrust, false, false, 2.2f, false,
     "data: the katana's charged stone thrust (the clip of 150CF80D26DC7606)"},
    // The katana's: the light attacks of the four stances.
    {0x74BF0C27C640EF4Eull, "light_attack_water_2", kKatana, kWithKatana, Side::Front, Needs::None,
     kFromLeft | kDown, false, false, 2.6f, true, "log: the finisher learned from X, asked by key"},
    {0x74BF0C27C640EF4Dull, "light_attack_water_1", kKatana, kWithKatana, Side::Front, Needs::None,
     kFromRight | kDown, false, false, 3.2f, false, kPairedLeaf},
    {0x74BF08798839B183ull, "light_attack_stone_1", kKatana, kWithKatana, Side::Front, Needs::None,
     kFromRight | kDown, false, false, 2.1f, false, kPairedLeaf},
    {0x74BF08798839B184ull, "light_attack_stone_2", kKatana, kWithKatana, Side::Front, Needs::None,
     kFromLeft | kThrust, false, false, 2.5f, false, kPairedLeaf},
    {0x6913A256C3B05740ull, "light_attack_wind_1", kKatana, kWithKatana, Side::Front, Needs::None,
     kFromRight, false, false, 1.7f, false, kPairedLeaf},
    {0x6913A256C3B05741ull, "light_attack_wind_2", kKatana, kWithKatana, Side::Front, Needs::None,
     kFromLeft, false, false, 2.9f, false, kPairedLeaf},
    {0x6913A23E7076912Bull, "light_attack_moon_1", kKatana, kWithKatana, Side::Front, Needs::None,
     kFromRight, false, false, 3.1f, false, kPairedLeaf},
    {0x6913A23E7076912Cull, "light_attack_moon_2", kKatana, kWithKatana, Side::Front, Needs::None,
     kFromLeft, false, false, 2.1f, false, kPairedLeaf},
    // The heavy ones.
    {0x522BABA1B8C7943Cull, "heavy_attack_stone_1", kKatana, kWithKatana, Side::Front, Needs::None,
     kThrust, false, false, 2.2f, false, kPairedLeaf},
    {0x522BABA1B8C7943Dull, "heavy_attack_stone_2", kKatana, kWithKatana, Side::Front, Needs::None,
     kThrust, false, false, 2.7f, false, kPairedLeaf},
    {0x522BABA1B8C7943Eull, "heavy_attack_stone_3", kKatana, kWithKatana, Side::Front, Needs::None,
     kThrust, false, false, 2.4f, false, kPairedLeaf},
    {0x522BAF4FF6CED206ull, "heavy_attack_water_1", kKatana, kWithKatana, Side::Front, Needs::None,
     kDown, false, false, 3.5f, false, kPairedLeaf},
    {0x522BAF4FF6CED207ull, "heavy_attack_water_2", kKatana, kWithKatana, Side::Front, Needs::None,
     kUp, false, false, 2.4f, false, kPairedLeaf},
    {0x522BAF4FF6CED208ull, "heavy_attack_water_3", kKatana, kWithKatana, Side::Front, Needs::None,
     kDown, false, false, 2.0f, false, kPairedLeaf},
    {0x89AF52D86DFDC905ull, "heavy_attack_wind_1", kKatana, kWithKatana, Side::Front, Needs::None,
     kAnyStroke, false, false, 1.9f, false, kPairedLeaf},
    {0x89AF52D86DFDC906ull, "heavy_attack_wind_2", kKatana, kWithKatana, Side::Front, Needs::None,
     kAnyStroke, false, false, 1.9f, false, kPairedLeaf},
    // The charged ones' later strikes.
    {0xE3E51FB8540C84EBull, "super_attack_stone_2", kKatana, kWithKatana, Side::Front, Needs::None,
     kThrust, false, false, 2.2f, false, kPairedLeaf},
    {0xE3E51FB8540C84ECull, "super_attack_stone_3", kKatana, kWithKatana, Side::Front, Needs::None,
     kThrust, false, false, 2.5f, false, kPairedLeaf},
    {0xE3E523669213C2B5ull, "super_attack_water_2", kKatana, kWithKatana, Side::Front, Needs::None,
     kFromLeft, false, false, 2.1f, false, kPairedLeaf},
    {0xE3E523669213C2B6ull, "super_attack_water_3", kKatana, kWithKatana, Side::Front, Needs::None,
     kFromRight, false, false, 2.5f, false, kPairedLeaf},
    {0xE3E523669213C2B8ull, "super_attack_water_5", kKatana, kWithKatana, Side::Front, Needs::None,
     kDown, false, false, 2.5f, false, kPairedLeaf},
    // The Ghost stance's three killing cuts (the game's word for that stance is `brutal`).
    {0xEBD94BE52EA96A55ull, "brutal_attack_1", kKatana, kWithKatana, Side::Front, Needs::None,
     kFromRight | kDown, false, false, 3.2f, false, kPairedLeaf},
    {0xEBD94BE52EA96A56ull, "brutal_attack_2", kKatana, kWithKatana, Side::Front, Needs::None,
     kFromLeft | kUp, false, false, 3.1f, false, kPairedLeaf},
    {0xEBD94BE52EA96A57ull, "brutal_attack_3", kKatana, kWithKatana, Side::Front, Needs::None,
     kThrust | kDown, false, false, 2.9f, false, kPairedLeaf},
    {0x0CBAF16B68D70885ull, "brutal_attack_ex", kKatana, kWithKatana, Side::Front, Needs::None,
     kAnyStroke, false, false, 2.5f, false, kPairedLeaf},
    // The standoff's strikes.
    {0xD7CBEA709BDF3A9Cull, "standoff_attack_1", kKatana, kWithKatana, Side::Front, Needs::None,
     kUp | kFromLeft, false, false, 2.7f, false, "data: a killing strike with four victims' halves"},
    {0xD7CBEA709BDF3A9Dull, "standoff_attack_2", kKatana, kWithKatana, Side::Front, Needs::None,
     kFromRight, false, false, 2.7f, false, "data: a killing strike with four victims' halves"},
    {0xD7CBEA709BDF3A9Eull, "standoff_attack_3", kKatana, kWithKatana, Side::Front, Needs::None,
     kDown, false, false, 2.7f, false, "data: a killing strike with four victims' halves"},
    // Out of another attack, by side; and the dodge's two dash strikes (a name for four rows).
    {0x2A41EBAAE9353FA9ull, "branch_attack_light_r", kKatana, kWithKatana, Side::Front, Needs::None,
     kFromRight, false, false, 2.9f, false, kPairedLeaf},
    {0x2A41EBAAE9353FA3ull, "branch_attack_light_l", kKatana, kWithKatana, Side::Front, Needs::None,
     kFromLeft, false, false, 1.9f, false, kPairedLeaf},
    {0xC35806AF2D079700ull, "counter_attacks_perfect_dodge", kKatana, kWithKatana, Side::Front,
     Needs::None, kAnyStroke, false, false, 3.5f, true,
     "log: its row E67A4894AAAB7606 was a paired kill twice (2026-12-08), 9D0BD26E2ABECFEF the dash"},
    // Known, and never asked by the picker: each needs something more.
    {0x1BD00A6B79C16165ull, "fear_intro_dfg", kHiddenTanto, kWithBoth, Side::Any, Needs::Sequence,
     kAnyStroke, true, false, 1.1f, false, "data: leads to fear_turn, then fear_finish (6 s)"},
    {0xD6C6A41AFA547286ull, "fear_finish", kHiddenTanto, kWithBoth, Side::Any, Needs::Sequence,
     kAnyStroke, true, false, 6.0f, false, "data: the long beheading; the head row in the victim's clip"},
    {0x7C81438F87D68CB5ull, "wounded_kill", kHiddenTanto, kWithBoth, Side::Any, Needs::Down,
     kAnyStroke, false, false, 0.0f, true, "log: the end of suffering"},
    {0xDB35A111A76F9265ull, "lying_down_kill", kHiddenTanto, kWithBoth, Side::Any, Needs::Lying,
     kAnyStroke, false, false, 0.0f, false, "static: +0x8892AC, his flag 4"},
    {0x4465C9E191838F46ull, "vulnerable_attack_down", kHiddenTanto, kWithBoth, Side::Any,
     Needs::Vulnerable, kAnyStroke, false, false, 0.0f, false, "static: +0x88928F, his flag 2"},
    {0xD1B0DD3115D22DD2ull, "fear_kill_quick_dfa_air", kHiddenTanto, kWithBoth, Side::Any, Needs::Air,
     kAnyStroke, true, false, 2.5f, false, "data: the beheading from the air; the same head row"},
    {0xB09DF8EEC81D1F13ull, "fear_kill_quick_dfa_ledge", kHiddenTanto, kWithBoth, Side::Any,
     Needs::Air, kAnyStroke, true, false, 2.5f, false, "data: the beheading from a ledge"},
    {0x1391019E543676D7ull, "dfa_light_legends", kHiddenTanto, kWithBoth, Side::Any, Needs::Air,
     kAnyStroke, false, false, 3.0f, false, "data: its own clip and victim's half"},
    {0x0F2E4D0995CFB51Full, "dfa_heavy", kHiddenTanto, kWithBoth, Side::Any, Needs::Air, kAnyStroke,
     false, false, 3.3f, false, "data: the brutes' kill from above"},
    {0x73A9B075EAE28BEDull, "dfa_chain_opener", kHiddenTanto, kWithBoth, Side::Any, Needs::Air,
     kAnyStroke, false, false, 0.0f, false, "data"},
    {0xA9493D8649692401ull, "kunai_chain_finisher", kHiddenTanto, kWithBoth, Side::Any, Needs::Chain,
     kAnyStroke, false, false, 0.0f, false, "data: no victim's half (thrown)"},
    {0x001AAE9B0BD360BBull, "tackle_from_horse", kHiddenTanto, kWithBoth, Side::Any, Needs::Horse,
     kAnyStroke, false, false, 0.0f, false, "data"},
    {0xE141F803D7385CB8ull, "shoji_kill", kHiddenTanto, kWithKatana, Side::Front, Needs::Door,
     kAnyStroke, false, false, 0.0f, false, "data"},
    {0xFD44C65464CB7FBBull, "dfb_ladder", kHiddenTanto, kWithBoth, Side::Any, Needs::Ladder,
     kAnyStroke, false, false, 2.6f, false, "data"},
    {0xE753001093B9C2B8ull, "run_attack_light_r", kKatana, kWithKatana, Side::Front, Needs::Run,
     kAnyStroke, false, false, 2.3f, false, kPairedLeaf},
    {0xF8956FE92F6CD9D3ull, "jump_attack_light_r", kKatana, kWithKatana, Side::Front, Needs::Run,
     kAnyStroke, false, false, 2.3f, false, kPairedLeaf},
};
inline constexpr int kKillCount = static_cast<int>(sizeof(kKills) / sizeof(kKills[0]));

inline constexpr uint64_t kBehead = 0x84A04B4442D11CEDull;       // fear_kill_quick_dfg
inline constexpr uint64_t kBeheadIntro = 0x1BD00A6B79C16165ull;  // fear_intro_dfg
inline constexpr uint64_t kBeheadTurn = 0x0F7ADCC1BE7042B2ull;   // fear_turn (no clip of its own)
inline constexpr uint64_t kBeheadFinish = 0xD6C6A41AFA547286ull; // fear_finish
inline constexpr uint64_t kHeadRow = 0x0F7FD04893972489ull;      // the game's head dismember row

inline const Kill* Find(uint64_t key) {
    for (const Kill& k : kKills) {
        if (k.key == key) return &k;
    }
    return nullptr;
}
inline const char* NameOf(uint64_t key) {
    const Kill* k = Find(key);
    return k ? k->name : "?";
}

// --- The varied choice ---------------------------------------------------------------------------

inline constexpr int kMostAsk = 6;  // a strike asks at most this many, in one frame

struct Context {
    bool head = false;      // the strike met the head or neck: the beheading first
    bool mayBehead = false; // elsewhere too the beheading is one of the kills (nobody's since bout 378)
    uint8_t stroke = 0;     // kThrust, kFromRight...: the kills that suit it first (0: all alike)
    bool behind = false;    // the samurai stands behind him
    bool brute = false;     // a brute's body: the kills made for it first
    bool air = false;       // the air dash: the kills from above alone, the plunge one of them
};

struct Order {
    const Kill* kill[kMostAsk] = {};
    int count = 0;
};

inline constexpr uint64_t kPlunge = 0x0F2E4D09AEDED8E2ull;       // dfa_light
inline constexpr uint64_t kPlungeHeavy = 0x0F2E4D0995CFB51Full;  // dfa_heavy

// The game takes the ask, plays the samurai's half and the blow never lands: the enemy lives and the
// player's killing cut is gone. Bouts 350 to 409, 59 kills asked: this one landed 0 of 4, the
// rest 51 of 55. The other two standoff strikes were never asked, so
// they stay. Kept in the table for its name in the log.
inline constexpr uint64_t kNeverLands = 0xD7CBEA709BDF3A9Cull;  // standoff_attack_1

// Whether a kill may be asked here at all.
inline bool Eligible(const Kill& k, const Context& c, Blade blade) {
    if (k.key == kNeverLands) return false;
    if (!(k.with & (blade == Blade::Katana ? kWithKatana : kWithTanto))) return false;
    if (c.air) {
        if (k.key == kPlunge) return true;
        // Never a beheading (the owner, bout 378: "Beheading should only happen from RT situation on the
        // ground, the in air one is only air assassination. Same with tanto").
        return k.needs == Needs::Air && !k.head && k.seconds > 0.0f && (k.key != kPlungeHeavy || c.brute);
    }
    if (k.side == Side::Front && c.behind) return false;
    if (k.side == Side::Back && !c.behind) return false;
    if (k.needs != Needs::None && !(k.needs == Needs::Brute && c.brute)) return false;
    return !k.head || c.head || c.mayBehead;
}

// The camera update only (no locks).
class Picker {
public:
    explicit Picker(uint64_t seed = 0x9E3779B97F4A7C15ull) { Seed(seed); }
    void Seed(uint64_t seed) { rng_ = seed ? seed : 1; }

    // The kills to ask, in order: on the head the beheading; a brute's own; then the ones that suit the
    // stroke, shuffled; then the rest, shuffled; the last two that played, and any the game keeps
    // refusing or that keep missing, after those; the sure one (`reserve`) always the last of the list.
    Order Next(const Context& c, Blade blade) {
        int at[kKillCount], rank[kKillCount], n = 0;
        const Kill* sure = nullptr;
        for (int i = 0; i < kKillCount; ++i) {
            const Kill& k = kKills[i];
            if (!Eligible(k, c, blade)) continue;
            if (k.reserve && !c.air) {
                sure = &k;
                continue;
            }
            const bool fits = c.stroke != 0 && (k.fits & c.stroke) != 0;
            int r = c.head && k.head ? 0 : k.needs == Needs::Brute ? 1 : fits ? 2 : 3;
            if (Lately(k.key) && r > 0) r = k.key == last_[0] ? 5 : 4;  // the beheading of a head strike is never put off
            if (Failing(i)) r = 6;
            at[n] = i;
            rank[n++] = r;
        }
        for (int i = n - 1; i > 0; --i) {  // shuffled, then by rank (stable)
            const int j = static_cast<int>(Roll() % static_cast<uint64_t>(i + 1));
            const int a = at[i], r = rank[i];
            at[i] = at[j], rank[i] = rank[j];
            at[j] = a, rank[j] = r;
        }
        Order o;
        const int room = sure ? kMostAsk - 1 : kMostAsk;
        for (int r = 0; r <= 6; ++r) {
            for (int i = 0; i < n && o.count < room; ++i) {
                if (rank[i] == r) o.kill[o.count++] = &kKills[at[i]];
            }
        }
        if (sure) o.kill[o.count++] = sure;
        return o;
    }

    // The game's answer to an ask of `key`.
    void Answered(uint64_t key, bool yes) {
        const int i = IndexOf(key);
        if (i < 0) return;
        if (yes) {
            ++yes_[i];
            last_[1] = last_[0];
            last_[0] = key;
        } else {
            ++no_[i];
        }
    }
    // How the kill that played ended: its blow landed, or it ended with nothing.
    void Ended(uint64_t key, bool landed) {
        const int i = IndexOf(key);
        if (i >= 0) ++(landed ? landed_ : missed_)[i];
    }
    bool Lately(uint64_t key) const { return key && (key == last_[0] || key == last_[1]); }
    uint64_t last() const { return last_[0]; }
    // "yes 3 no 0, landed 2 missed 1", for the log.
    void Tell(uint64_t key, char* out, size_t size) const {
        const int i = IndexOf(key);
        std::snprintf(out, size, "yes %d no %d, landed %d missed %d", i < 0 ? 0 : yes_[i],
                      i < 0 ? 0 : no_[i], i < 0 ? 0 : landed_[i], i < 0 ? 0 : missed_[i]);
    }

private:
    static int IndexOf(uint64_t key) {
        for (int i = 0; i < kKillCount; ++i) {
            if (kKills[i].key == key) return i;
        }
        return -1;
    }
    // Refused three times and never taken, or missed twice and never landed.
    bool Failing(int i) const {
        return (no_[i] >= 3 && yes_[i] == 0) || (missed_[i] >= 2 && landed_[i] == 0);
    }
    uint64_t Roll() {
        rng_ ^= rng_ << 13;
        rng_ ^= rng_ >> 7;
        rng_ ^= rng_ << 17;
        return rng_;
    }
    uint64_t rng_ = 1;
    uint64_t last_[2] = {};
    int yes_[kKillCount] = {}, no_[kKillCount] = {}, landed_[kKillCount] = {}, missed_[kKillCount] = {};
};

// --- Where and how the blade met him ---------------------------------------------------------------

struct Settings {
    bool on = true;
    bool head = true;
    bool full = false;     // two_hand_behead full
    float reach = 36.0f;   // cm from his neck joint
    float release = 0.7f;       // s after a kill lands: from then on a new swing gives the body back (0: never)
    float releaseStick = 0.9f;  // s: from then on the stick does, held 0.2 s (0: never)
    bool operator==(const Settings& o) const {
        return on == o.on && head == o.head && full == o.full && reach == o.reach;
    }
    bool operator!=(const Settings& o) const { return !(*this == o); }
};

inline constexpr float kHeadFlat = 35.0f;     // cm on the flat: over the neck joint is the head
inline constexpr float kHeadHeight = 145.0f;  // cm over his feet with no neck joint known
inline constexpr float kLowHeight = 85.0f;    // under this: his legs
inline constexpr float kDownSteep = 0.7f;     // the blade's way at least this far down (or up)

struct Met {
    float at[3] = {NAN, NAN, NAN};      // where the blade met him
    float feet[3] = {NAN, NAN, NAN};
    float neck[3] = {NAN, NAN, NAN};    // his neck joint
    bool neckKnown = false;
    float jin[3] = {NAN, NAN, NAN};     // the samurai's feet
    float forward[3] = {NAN, NAN, NAN}; // his front
    float move[3] = {NAN, NAN, NAN};    // the blade's way
    bool thrust = false;
};

// The strike in plain facts.
struct Strike {
    bool head = false;
    uint8_t stroke = 0;
    float height = NAN;   // cm over his feet
    float side = NAN;     // cm to the player's right of his middle
    bool behind = false;
    float neckAway = NAN; // cm from his neck joint
};

inline Strike Read(const Settings& s, const Met& m) {
    Strike r;
    r.height = m.at[2] - m.feet[2];
    if (m.neckKnown) {
        const float dx = m.at[0] - m.neck[0], dy = m.at[1] - m.neck[1], dz = m.at[2] - m.neck[2];
        const float flat = std::sqrt(dx * dx + dy * dy);
        r.neckAway = std::sqrt(flat * flat + dz * dz);
        r.head = r.neckAway <= s.reach || (dz > 0.0f && flat <= kHeadFlat);
    } else {
        r.head = std::isfinite(r.height) && r.height >= kHeadHeight;
    }
    // The player's right of the way to him: (y, -x) of it (z up), as ParryCounter.h CutOf.
    const float tx = m.feet[0] - m.jin[0], ty = m.feet[1] - m.jin[1];
    const float len = std::sqrt(tx * tx + ty * ty);
    const bool way = std::isfinite(len) && len > 1.0f;
    const float rx = way ? ty / len : 0.0f, ry = way ? -tx / len : 0.0f;
    if (way) {
        r.side = (m.at[0] - m.feet[0]) * rx + (m.at[1] - m.feet[1]) * ry;
        const float facing = m.forward[0] * tx + m.forward[1] * ty;
        r.behind = std::isfinite(facing) && facing > 0.0f;  // he looks the way the samurai does
    }
    const float n = std::sqrt(m.move[0] * m.move[0] + m.move[1] * m.move[1] + m.move[2] * m.move[2]);
    if (m.thrust) {
        r.stroke = kThrust;
    } else if (std::isfinite(n) && n > 1e-3f) {
        const float up = m.move[2] / n;
        const float right = (m.move[0] * rx + m.move[1] * ry) / n;
        r.stroke = up <= -kDownSteep ? kDown
                   : up >= kDownSteep ? kUp
                   : !way             ? 0
                   : right <= 0.0f    ? kFromRight  // it travels to the left: it came from the right
                                      : kFromLeft;
    }
    return r;
}

inline const char* StrokeName(uint8_t s) {
    switch (s) {
        case kThrust: return "a thrust";
        case kFromRight: return "a cut from the right";
        case kFromLeft: return "a cut from the left";
        case kDown: return "a downward cut";
        case kUp: return "a rising cut";
        default: return "a cut";
    }
}
inline const char* HeightName(const Strike& s) {
    return s.head ? "the HEAD" : s.height < kLowHeight ? "the legs" : s.height >= 120.0f ? "the chest" : "the belly";
}

inline Context ContextOf(const Settings& s, const Strike& r, bool brute) {
    Context c;
    c.head = r.head && s.head;
    c.stroke = r.stroke;
    c.behind = r.behind;
    c.brute = brute;
    return c;
}

// --- The two-hand rule -------------------------------------------------------------------------------

enum class Act : uint8_t {
    None,     // the strike as any other
    AskGame,  // one of the game's kills, the mod's killing hit behind it
    OwnKill,  // the mod's killing hit alone (an enemy's sword in the hands: the game's moves show the
              // katana), the head off when the strike is on it
};

enum class Why : uint8_t {
    Yes, Off, FinishersOff, SecondHand, Tanto, NotKatanaClass, OneHand, Pinched, NoTrigger, Down,
    Boss, Riding, Air, AirDash, Mushin, SlowBeat, GameMove, Guard, Tough, NoKatana,
};
inline const char* WhyText(Why w) {
    switch (w) {
        case Why::Yes: return "a finisher";
        case Why::Off: return "finishers.txt `two_hand off`";
        case Why::FinishersOff: return "finishers.txt";
        case Why::SecondHand: return "the second hand's blade";
        case Why::Tanto: return "the tanto (it has its own rule)";
        case Why::NotKatanaClass: return "not a katana-class blade (a pole or a mace)";
        case Why::OneHand: return "one hand on the hilt";
        case Why::Pinched: return "the right trigger holds the tanto's pinch";
        case Why::NoTrigger: return "the right trigger is not held";
        case Why::Down: return "a downed enemy: his suffering ends";
        case Why::Boss: return "a boss or a duelist";
        case Why::Riding: return "in the saddle";
        case Why::Air: return "in the air";
        case Why::AirDash: return "the air dash's strike";
        case Why::Mushin: return "Mushin keeps the samurai's body free";
        case Why::SlowBeat: return "a slow beat (a challenge's, Kage-Kubi's or a perfect's)";
        case Why::GameMove: return "a game move is playing";
        case Why::Guard: return "the enemy's guard is up";
        case Why::Tough: return "an elite or a brute, and the strike alone does not kill";
        case Why::NoKatana: return "no katana is owned";
    }
    return "?";
}

struct Input {
    bool finishers = true;    // finishers.txt
    bool second = false;      // the second hand's track
    bool tanto = false;
    bool foreign = false;     // an enemy's weapon in the hand
    bool foreignSword = false;  // and it is a sword (no pole's shares)
    bool twoHands = false;    // RealHit's own two-hand state
    bool trigger = false;     // the right trigger held
    bool pinched = false;     // the tanto pinched beside the katana (DualWield.h)
    bool down = false;
    bool boss = false;
    bool riding = false;
    bool air = false;
    bool airDash = false;
    bool mushin = false;
    bool slowBeat = false;
    bool moving = false;
    bool guardUp = false;     // the blade met his guard and went through it
    bool guardBroken = false;
    bool unaware = false;
    bool tough = false;       // an elite or a brute
    bool kills = false;       // the strike kills by its own damage
    bool katanaOwned = true;
};

// What a real strike that meets him becomes. `why`: the first reason it is not a finisher; the ones
// before NoTrigger need no line of the log (the player did not ask).
inline Act Judge(const Settings& s, const Input& i, Why* why) {
    const auto no = [why](Why w) {
        *why = w;
        return Act::None;
    };
    if (!s.on) return no(Why::Off);
    if (!i.finishers) return no(Why::FinishersOff);
    if (i.second) return no(Why::SecondHand);
    if (i.tanto) return no(Why::Tanto);
    if (i.foreign && !i.foreignSword) return no(Why::NotKatanaClass);
    if (!i.twoHands) return no(Why::OneHand);
    if (i.pinched) return no(Why::Pinched);
    if (!i.trigger) return no(Why::NoTrigger);
    if (i.down) return no(Why::Down);
    if (i.boss) return no(Why::Boss);
    if (i.riding) return no(Why::Riding);
    if (i.airDash) return no(Why::AirDash);
    if (i.air) return no(Why::Air);
    if (i.mushin) return no(Why::Mushin);
    if (i.slowBeat) return no(Why::SlowBeat);
    if (i.moving) return no(Why::GameMove);
    if (i.guardUp && !i.guardBroken && !i.unaware) return no(Why::Guard);
    if (i.tough && !i.kills) return no(Why::Tough);  // no easy kills of brutes (the owner, bout 375)
    *why = Why::Yes;
    if (i.foreign) return Act::OwnKill;
    if (!i.katanaOwned) return no(Why::NoKatana);
    return Act::AskGame;
}
// Whether the player asked for it (both hands on the blade, the trigger held): then a no is logged.
inline bool Asked(Why w) { return w == Why::Yes || w > Why::NoTrigger; }

// Whether the right trigger is the finisher's now, so it is kept from the game and the mod's other
// uses of it (HeadTracking.cpp, as AirDash.h KeepTrigger): both hands on a katana-class blade, on foot.
inline bool KeepsTrigger(const Settings& s, const Input& i) {
    return s.on && i.finishers && i.twoHands && !i.pinched && !i.tanto && !i.riding &&
           (!i.foreign || i.foreignSword);
}

struct Shared {
    std::atomic<uint64_t> readyAt{0};  // GetTickCount64: KeepsTrigger was true (the camera update)
};
inline Shared& Live() {
    static Shared s;
    return s;
}

// --- finishers.txt ----------------------------------------------------------------------------------
inline Settings Parse(const std::string& text) {
    Settings s;
    std::string was, word;
    bool comment = false;
    const auto flush = [&] {
        if (word.empty()) return;
        const bool on = word == "on" || word == "1", off = word == "off" || word == "0";
        if (was == "two_hand" && (on || off)) s.on = on;
        if (was == "two_hand_head" && (on || off)) s.head = on;
        if (was == "two_hand_behead" && (word == "quick" || word == "full")) s.full = word == "full";
        if (was == "two_hand_reach") {
            const float v = static_cast<float>(std::atof(word.c_str()));
            if (v >= 10.0f && v <= 60.0f) s.reach = v;
        }
        if (was == "release" || was == "release_stick") {
            const float v = static_cast<float>(std::atof(word.c_str()));
            if (word[0] >= '0' && word[0] <= '9' && v >= 0.0f && v <= 3.0f) {
                (was == "release" ? s.release : s.releaseStick) = v;
            }
        }
        was = word;
        word.clear();
    };
    for (char ch : text) {
        if (ch == '#') {
            flush();
            comment = true;
        }
        if (ch == '\n') comment = false;
        if (comment) continue;
        if (ch >= 'A' && ch <= 'Z') ch = static_cast<char>(ch - 'A' + 'a');
        if ((ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9') || ch == '_' || ch == '.') {
            word += ch;
        } else {
            flush();
        }
    }
    flush();
    return s;
}

}  // namespace tsv::katanafinish
