#pragma once
// The world look's gate (worldlook::Allowed): when the mod may change the world's light and sky.
// Both sunshine.txt (the clock, the sun and the weather) and legends_world.txt (the red look)
// act only while it is open, and give the game its own values back the moment it closes, so a
// cutscene always sees the game's own lighting.
//
// Bouts 254-256 (2026-12-09): during the New game intro the cutscene of Lord Adachi and the
// Khan (and Adachi's fall) went all white with both switches on; with both off from the start
// it was right. The logs: legends_world's red never wrote in the intro (no "red <w>" line; only
// its read-only probe), while sunshine set the world's clock from 17:12 and then from 18:42 (the
// cutscene's own dusk, period 3) to 12:00 and asked Clear over the game's Thunder. A scene lit
// for a stormy dusk, shown with a noon sun (SCALE_DIRECTIONAL_LIGHT_BRIGHTNESS 4, SUN_BRIGHTNESS
// 100000 under the scene's own fixed EXPOSURE -8), blows out to white. Turning sunshine off live
// did not clear it because "off" left the clock where it was (12:00) and running on.
//
// The owner: "Don't make players toggle the red sky off. Bypass it for the intro: off for the
// intro scene, and once Jin loads onto the beach - once the intro is completely skipped (the
// spirit start is done) - turn it on." So the gate is closed:
//   - in the prologue: a prologue mission (m_gp_invasion .. m_gp_storm) Active, or the spirit
//     start armed / running (storystamp::HoldsWorldRequests), until the spirit start is done;
//   - on the title screen (its world is the title's);
//   - in any cutscene (a scripted camera on the main view): the game's cutscenes light themselves;
//   - in a load (no image of play, a cutscene or a menu for a while).
// A menu (the pause screen) leaves it as it was. It closes at once and opens only after the
// reason has been gone for kOpenAfterMs (no flicker between a cutscene's shots).
//
// No game or Windows code here (world_look_selftest).
#include <cstdint>

namespace tsv::worldlook {

inline constexpr uint64_t kOpenAfterMs = 1000;   // the reason gone this long: open again
inline constexpr uint64_t kImageFreshMs = 500;   // an image older than this is not "now"

// Why the gate is closed (None: open).
enum class Why : uint8_t {
    None,
    Starting,     // nothing seen yet
    Prologue,     // a prologue mission Active
    SpiritStart,  // the spirit start armed or running
    Title,        // the title screen's world
    Cutscene,     // a scripted camera on the main view
    Load,         // no image of play for a while
};

inline const char* WhyName(Why w) {
    switch (w) {
        case Why::None: return "play";
        case Why::Starting: return "not in play yet";
        case Why::Prologue: return "the prologue";
        case Why::SpiritStart: return "the spirit start";
        case Why::Title: return "the title screen";
        case Why::Cutscene: return "a cutscene";
        case Why::Load: return "a load";
    }
    return "?";
}

// What the game's thread saw, now.
struct Inputs {
    bool prologue = false;      // a prologue mission Active (the graph read once a second)
    bool spiritRuns = false;    // the spirit start armed or running
    bool spiritDone = false;    // the spirit start's "done" in this world: the prologue is over
    bool title = false;         // the title screen's world
    bool cutscene = false;      // a scripted camera on the main view now
    bool play = false;          // an image of play (Jin's camera) now
    bool menu = false;          // the menu camera now (the pause screen, the title's menu)
};

// The reason the gate would be closed now (None: it may open). In order: the prologue, the
// title, a cutscene, a load. A menu alone: *hold (the caller keeps what it had).
inline Why Decide(const Inputs& in, bool* hold) {
    *hold = false;
    if (in.spiritRuns) return Why::SpiritStart;
    if (in.prologue && !in.spiritDone) return Why::Prologue;
    if (in.title) return Why::Title;
    if (in.cutscene) return Why::Cutscene;
    if (in.play) return Why::None;
    if (in.menu) {
        *hold = true;
        return Why::None;
    }
    return Why::Load;
}

// The gate: closes at once, opens after the reason has been gone kOpenAfterMs.
class Gate {
public:
    // True when Allowed() changed; `*from` the reason it was closed for (on opening).
    bool Update(const Inputs& in, uint64_t now, Why* from = nullptr) {
        bool hold = false;
        const Why w = Decide(in, &hold);
        if (hold) {
            clearSince_ = 0;  // a menu: no change, and the time to open starts again after it
            return false;
        }
        if (w != Why::None) {
            clearSince_ = 0;
            const bool wasOpen = open_;
            open_ = false;
            why_ = w;
            return wasOpen;
        }
        if (open_) return false;
        if (!clearSince_) clearSince_ = now ? now : 1;
        if (now - clearSince_ < kOpenAfterMs) return false;
        if (from) *from = why_;
        open_ = true;
        clearSince_ = 0;
        return true;
    }
    bool open() const { return open_; }
    // The reason it is closed (None while open).
    Why why() const { return open_ ? Why::None : why_; }

private:
    bool open_ = false;
    Why why_ = Why::Starting;
    uint64_t clearSince_ = 0;
};

// The prologue's missions (StoryStamp.h kMissions, without the open world's systemics switch),
// by their ids; the graph's Active is 3.
inline constexpr uint64_t kPrologue[] = {
    0x72FE562F15BBF931ull,  // m_gp_invasion
    0x38B83A390F4CD736ull,  // m_gp_invasion_2
    0x921B30CEA1E78B3Full,  // m_gp_occupation
    0x36F684D790106E5Aull,  // m_gp_omi_training
    0x6767B1D2B27AAA3Full,  // m_gp_escape
    0xCBE924442F83133Bull,  // m_gp_assault
    0xCBE9291CBB4D6DA7ull,  // m_gp_funeral
    0x84D36725E9255C7Bull,  // m_gp_storm
};
inline constexpr const char* kPrologueNames[] = {
    "m_gp_invasion", "m_gp_invasion_2", "m_gp_occupation", "m_gp_omi_training",
    "m_gp_escape",   "m_gp_assault",    "m_gp_funeral",    "m_gp_storm",
};
inline constexpr int kPrologueCount = static_cast<int>(sizeof(kPrologue) / sizeof(kPrologue[0]));
inline constexpr int32_t kActive = 3;

// The index of a prologue mission in kPrologue (-1: not one).
inline int PrologueIndex(uint64_t mission) {
    for (int i = 0; i < kPrologueCount; ++i) {
        if (kPrologue[i] == mission) return i;
    }
    return -1;
}

// A mission's state as read: the index of the prologue mission when it is one and Active.
inline int ActivePrologue(uint64_t mission, int32_t graphState) {
    return graphState == kActive ? PrologueIndex(mission) : -1;
}

}  // namespace tsv::worldlook
