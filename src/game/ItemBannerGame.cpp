#include "game/ItemBannerGame.h"

#include <windows.h>

#include <atomic>
#include <mutex>

#include "common/Log.h"
#include "core/SwitchFiles.h"
#include "feature/Feature.h"
#include "game/ItemBanner.h"
#include "game/HudNoticesGame.h"
#include "game/ItemGrantsGame.h"
#include "xr/DebugPanelLayer.h"

namespace tsv::itembanner {
namespace {

std::atomic<bool> g_on{false};
std::mutex g_lock;   // g_tracker and g_config
Tracker g_tracker;
Config g_config;

// What the banner said and why, in the owner's words for the log.
const char* KeptOut(Source s) {
    switch (s) {
        case Source::PromptStop: return "the game's time stop taken away at once, its card kept off the HUD";
        case Source::RewardCard: return "the game's RewardCelebration kept out, no pause";
        case Source::ToolCard: return "the game's ToolUnlockFullscreen kept out, no pause";
        case Source::Named: return "named by the mod";
    }
    return "?";
}

// Under g_lock: shows and logs what a verdict asks.
void Act(const Verdict& v, const Config& c) {
    if (v.banner && v.source != Source::Named) {
        // A game item's sign slipped past the item block and the notice stamp: what the HUD last
        // tried to show names its path (HudNoticesGame.cpp logs each with its kind and caller).
        const hudnotice::Last last = hudnotice::LastSeen();
        const uint64_t now = GetTickCount64();
        Log("itembanner: slipped past the item block (items.txt %s; %u of the game's grants blocked so "
            "far, the last gear kind %d; notices %s, %u stamped so far; the HUD's last message kind "
            "%d %s, %s %llu ms ago): the card came by another path",
            itemgrants::Hooked() ? "hooked" : "NOT hooked", itemgrants::BlockedSoFar(),
            itemgrants::LastBlockedKind(), hudnotice::Hooked() ? "hooked" : "NOT hooked",
            hudnotice::StampedSoFar(), last.kind, hudnotice::KindName(last.kind),
            last.stamped ? "stamped" : "shown",
            static_cast<unsigned long long>(last.tick && now > last.tick ? now - last.tick : 0));
    }
    if (ShowsBanner(v, c)) {
        xr::debugpanellayer::ShowBanner(v.text, static_cast<uint64_t>(c.seconds * 1000.0f), c.yawDeg,
                                        c.pitchDeg);
        Log("itembanner: \"%s\" shown as a banner (%s; %.0f s, lower left)", v.text.c_str(),
            KeptOut(v.source), c.seconds);
    } else if (v.banner) {
        Log("itembanner: the game's own item (%s): no banner (the banner is for the mod's loot; `game` "
            "in item_banner.txt shows one)",
            KeptOut(v.source));
    }
    if (v.cardHidden) {
        Log("itembanner: the HUD's card kept off the headset (it came with a new item)");
    }
    if (v.cardBack) {
        Log("itembanner: the kept-off HUD card went (the game is done with it)");
    }
}

}  // namespace

void ReadSwitch(const std::wstring& dir) {
    // items.txt rides on this row's read: the game's own grants blocked at the source
    // (ItemGrants.h); the banner below is the fallback for what still comes.
    itemgrants::ReadSwitch(dir);
    static const wchar_t* kFile = L"item_banner.txt";
    bool there = false;
    const std::string text = switches::SwitchText(dir, kFile, &there);
    const Config c = Parse(there, text);
    bool changed = false;
    {
        std::lock_guard lock(g_lock);
        changed = c.on != g_config.on || c.seconds != g_config.seconds || c.yawDeg != g_config.yawDeg ||
                  c.pitchDeg != g_config.pitchDeg || c.gameBanners != g_config.gameBanners;
        g_config = c;
    }
    g_on.store(c.on, std::memory_order_relaxed);
    static bool logged = false;
    if (!logged || changed) {
        logged = true;
        Log("itembanner: %s (item_banner.txt%s)%s", c.on ? "ON" : "off",
            c.on ? (c.gameBanners ? ": a new item's time stop and card get no A and go at once; a banner "
                                    "at the lower left says what came (the game's items too: `game`)"
                                  : ": a new item's time stop and card get no A and go at once; the "
                                    "banner at the lower left only for the mod's own loot")
                 : (there ? " says off: the game's item cards as prompt_stop.txt and progression.txt say"
                          : " not there: the game's item cards as prompt_stop.txt and progression.txt say"),
            c.unknown ? "; words not understood in it (on|off game seconds <s> yaw <deg> pitch <deg>)" : "");
        if (c.on) {
            Log("itembanner: the banner %.0f s, %.0f deg left and %.0f deg down", c.seconds, c.yawDeg,
                -c.pitchDeg);
        }
    }
}

bool On() { return g_on.load(std::memory_order_relaxed); }

void NoteStop(int dilation) {
    if (!On()) return;
    std::lock_guard lock(g_lock);
    const uint64_t now = GetTickCount64();
    const Verdict v = g_tracker.NoteStop(now);
    static uint64_t lastLog = 0;
    static int quiet = 0;
    if (now - lastLog >= 1000) {
        lastLog = now;
        Log("itembanner: a script's time stop (dilation %d) taken away at once, no A pressed (the "
            "game never stopped for the player); a HUD card that comes with it is kept off the headset%s",
            dilation, quiet > 0 ? " (more not logged)" : "");
        quiet = 0;
    } else {
        ++quiet;
    }
    Act(v, g_config);
}

void NoteScreen(int screen) {
    if (!On() || !IsItemScreen(screen)) return;
    std::lock_guard lock(g_lock);
    Act(g_tracker.NoteScreen(screen, GetTickCount64()), g_config);
}

bool KeepCardOff(bool cardOn) {
    if (!On()) return false;
    std::lock_guard lock(g_lock);
    const Verdict v = g_tracker.HudCard(cardOn, GetTickCount64());
    Act(v, g_config);
    return v.hideCard;
}

void Show(const std::string& name, const char* prefix) {
    if (!On()) return;
    std::lock_guard lock(g_lock);
    Act(g_tracker.NoteNamed(name, GetTickCount64(), prefix), g_config);
}

// The feature table's row (docs/FEATURE-BASE.md): the switch's read from the table.
namespace {

class TableRowFeature final : public feature::Feature {
public:
    std::string_view Name() const override { return "itembanner"; }
    std::wstring_view Switch() const override { return L"item_banner.txt"; }
    void ReadSwitch(const feature::SwitchView& v) override { itembanner::ReadSwitch(v.Dir()); }
};
TableRowFeature g_tableRow;

}  // namespace

feature::Feature& TableRow() { return g_tableRow; }

}  // namespace tsv::itembanner
