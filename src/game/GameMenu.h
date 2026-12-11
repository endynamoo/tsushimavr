#pragma once

// The game's own menus, read only (game_menu.txt `probe`; docs/GAME-MENU.md). Pure logic, no game
// or Windows code: tests/game_menu_selftest.cpp. The game's side is GameMenuGame.cpp.
//
// The owner (2026-12-09): "Research how to make the game menu compliant with our VR systems. We
// need to know how to get into every single tab, open it, close it, and everything inside each
// tab too." The research is docs/GAME-MENU.md; this is its probe, so one run through every tab
// fills in what the exe alone cannot say (which screen each tab is, the lit row, the lit tab).
//
// [static, build v1053.9.1110.1020] The game's screens are an enum of 88 (names at +0x17BB800,
// named by +0x832530). The scripts register one UI object per screen (the REGISTER_UI native,
// +0xCF2F60 -> +0x6596B0) in an array of 88 pointers at +0x348F7F8 (read by +0x99A600). Each is
// a CUi: +0x75E "shown" (set by Show +0x6F7D80, cleared by Hide +0x6F9220), +0x75F "active"
// (set once its data is loaded, then vtable +0x230 runs). A CMenu (vtable +0x11502A8) adds
// +0x7F8 JOYSTICK, +0x7F9 SOUND_PAUSE_KIND, +0x7FA REMOVE_ACTIONS, +0x7FB IS_OPTIONS_MENU (1 by
// default), +0x7FC IS_PAUSE_MENU (an enum, 9 by default), +0x800 its input context (the actions
// it takes from play) and +0x810 "active" (SetActive +0x7D7D10, which pauses the game with
// reason 4 for an options menu).
//
// game_menu.txt: `probe` turns the probe on (no file, or `off`: nothing). `every <ms>` (50 to
// 2000, 100 by default) how often the screens are read; `nodes <n>` (100 to 20000, 4000) the most
// UI nodes walked under one screen; `text 0` leaves the language lookup out (ids only).
// `keep_notice` leaves the stuck "NEW GHOST WEAPON AVAILABLE" HUD notice up (StuckNoticeText;
// without it the notice is hidden with the game's own Hide whether or not `probe` is on, and its
// source, the HUD message kind 42, is taken off the HUD: `reminder` below).

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <map>
#include <sstream>
#include <string>
#include <vector>

namespace tsv::gamemenu {

inline constexpr int kScreenCount = 88;

// The screens' enum, in order (+0x17BB800). Checked against the exe in the selftest's count and
// against the game's own table at run time (GameMenuGame.cpp compares each name).
inline const char* const kScreenNames[kScreenCount] = {
    "OverlayTitleE3", "OverlaySonypresentsE3", "ArrowHudSelect", "BowHudSelect", "QuickFire",
    "GrappleTarget", "HeroHealth", "HeroStatus", "HeroStatusIconList", "HeroQuickFireIcon",
    "HeroStanceIcon", "HitMarker", "Hwacha", "InterestTarget", "Letterbox", "LetterboxMenu",
    "Reticle", "ReticleBow", "ScareLevel", "Showdown", "ThrowAimArc", "ThrowAimArcNew",
    "TouchSelect", "Ultimate", "StanceSelect", "ToolSelect", "NavPainting", "DuelEnemyHealth",
    "FearEnemyHealth", "SaveNotification", "BokkenDuel", "GameMenu", "ItemsPage", "GearUpgrades",
    "Journal", "Settings", "WorldMap", "LegendsMenu", "LegendsMenuTabs", "LegendsRolesTabs",
    "LegendsEssence", "LegendsPlayerOverview", "LegendsCustomStory", "LegendsStorySelect",
    "LegendsReady", "LegendsChallenges", "LegendsChallengesDetail", "LegendsAccount",
    "LegendsRoles", "LegendsOptionsMenu", "LegendsMissionInfo", "LegendsSocial",
    "LegendsCrafting", "LegendsLeaderboards", "LegendsTeamfightSelect", "MeditationMenu",
    "HeroUpgrades", "PauseMenu", "SimplePauseMenu", "PurchaseItemMenu", "PurchaseItemPage",
    "DonationItemMenu", "DonationItemPage", "StartupMenu", "TitleMenu", "TitleBasePage",
    "ObeliskMeter", "Party", "Recap", "LegendsComplete", "LegendsCompleteMenu",
    "LegendsSurvivalBonusTracker", "LegendsVoiceStatus", "HaikuMenu", "PlayerChoiceMenu",
    "StartMissionMenu", "SurveyLandscapeMenu", "MissionFail", "PlaceholderCutscene", "PhotoMode",
    "MovieText", "SkipCutscene", "ConfirmationPopup", "RewardCelebration", "BlackScreen",
    "ToolUnlockFullscreen", "UpsellNotification", "LegendsInvite"};

inline const char* ScreenName(int id) {
    return id >= 0 && id < kScreenCount ? kScreenNames[id] : "?";
}

inline int ScreenId(const std::string& name) {
    for (int i = 0; i < kScreenCount; ++i) {
        if (name == kScreenNames[i]) return i;
    }
    return -1;
}

// The HUD's own screens (always coming and going in play): their changes are logged only with
// `hud` in game_menu.txt, so a walk through the menus is not drowned by the reticle.
inline bool IsHudScreen(int id) {
    return (id >= 2 && id <= 28) || id == 66 || id == 71 || id == 72;
}

// The labels of the game menu's tab bars and the Options pages [live: bout 188 for the tab bar,
// bout 252 for Options' pages, both from MainMenuGame.cpp's label hook]. A lit box with one of
// these ids names the tab or page that is open.
struct KnownLabel {
    uint64_t id;
    const char* name;
    const char* bar;  // "tabs" (the game menu), "options" (the Options pages), "legends"
};

inline constexpr KnownLabel kKnownLabels[] = {
    {0x493A7ABD1845E903ull, "Map", "tabs"},
    {0xC83EE0348AC55DD8ull, "Journal", "tabs"},
    {0xFD3923112661BFF4ull, "Gear", "tabs"},
    {0x113439B29E483399ull, "Techniques", "tabs"},
    {0xCB06802232AB2FD8ull, "Collections", "tabs"},
    {0xD4B4D13338C497EEull, "Rewards", "tabs"},
    {0x1FDE31EF928F2DCEull, "Legend", "legends"},
    {0xCDFC7200E8E5DA70ull, "Social", "legends"},
    {0x8817E24295D48521ull, "Stats", "legends"},
    {0x105B1A3C2ECCF631ull, "Play", "legends"},
    {0xD88FC7A84A16A3C1ull, "Feats", "legends"},
    {0x2DC8A40FEEBA5FF2ull, "Options", "tabs"},
    {0x469F662DF22FDF8Full, "Gamepad", "options"},
    {0x8AE7CAA49767A002ull, "Game", "options"},
    {0x1F9A2D81FC0749E6ull, "Audio", "options"},
    {0x4BD7D4B56C144A8Cull, "Display", "options"},
    {0xEC28189FC57A44D3ull, "Graphics", "options"},
    {0x3648EAF303650E52ull, "Mouse & Keyboard", "options"},
    {0xF148C162CCCF7C78ull, "Accessibility", "options"},
};

inline const KnownLabel* FindLabel(uint64_t id) {
    for (const KnownLabel& k : kKnownLabels) {
        if (k.id == id) return &k;
    }
    return nullptr;
}

struct Settings {
    bool probe = false;
    int everyMs = 100;
    int nodes = 4000;
    bool text = true;   // the language lookup for the lit boxes' text
    bool hud = false;   // the HUD screens' changes logged too
    bool keepNotice = false;  // `keep_notice`: the stuck HUD notice left up (StuckNoticeText)
    bool unknown = false;
};

inline Settings Parse(const std::string& text) {
    Settings s;
    std::istringstream in(text);
    std::string word;
    while (in >> word) {
        if (!word.empty() && word[0] == '#') {
            std::string rest;
            std::getline(in, rest);
            continue;
        }
        auto number = [&](int lo, int hi, int* out) {
            std::string v;
            if (!(in >> v)) {
                s.unknown = true;
                return;
            }
            char* end = nullptr;
            const long n = std::strtol(v.c_str(), &end, 10);
            if (!end || *end || n < lo || n > hi) {
                s.unknown = true;
                return;
            }
            *out = static_cast<int>(n);
        };
        if (word == "probe" || word == "on") {
            s.probe = true;
        } else if (word == "off") {
            s.probe = false;
        } else if (word == "every") {
            number(50, 2000, &s.everyMs);
        } else if (word == "nodes") {
            number(100, 20000, &s.nodes);
        } else if (word == "text") {
            int v = 1;
            number(0, 1, &v);
            s.text = v != 0;
        } else if (word == "hud") {
            s.hud = true;
        } else if (word == "keep_notice") {
            s.keepNotice = true;
        } else {
            s.unknown = true;
        }
    }
    return s;
}

// One screen slot's state, as read.
struct Screen {
    bool present = false;   // a UI object is registered in the slot
    bool shown = false;     // +0x75E
    bool active = false;    // +0x75F
    bool menu = false;      // a CMenu
    bool menuActive = false;  // +0x810
    bool options = false;     // +0x7FB: pauses the game while active
    bool input = false;       // +0x800: holds an input context
    int pauseKind = -1;       // +0x7FC
    uintptr_t object = 0;

    bool operator==(const Screen& o) const {
        return present == o.present && shown == o.shown && active == o.active && menu == o.menu &&
               menuActive == o.menuActive && options == o.options && input == o.input &&
               pauseKind == o.pauseKind && object == o.object;
    }
    bool operator!=(const Screen& o) const { return !(*this == o); }
};

inline std::string Describe(const Screen& s) {
    if (!s.present) return "not registered";
    std::string out = s.shown ? "SHOWN" : "hidden";
    if (s.active) out += ", active";
    if (s.menu) {
        out += ", menu ";
        out += s.menuActive ? "ACTIVE" : "inactive";
        if (s.options) out += ", options pause";
        if (s.input) out += ", takes input";
        out += ", pause kind " + std::to_string(s.pauseKind);
    }
    return out;
}

// The screens that are the game's menus (bout 254): the pause menu and its pages, the map, the
// journal, gear, skills, the shops, photo mode, the confirmation popup, meditation, the title.
// Not the HUD, not the cards, not the cutscene's own screens (letterbox, skip prompt, black
// screen, movie text) and not the in-world choices (haiku, player choice).
inline bool IsMenuScreen(int id) {
    switch (id) {
        case 31:  // GameMenu
        case 32:  // ItemsPage
        case 33:  // GearUpgrades
        case 34:  // Journal
        case 35:  // Settings
        case 36:  // WorldMap
        case 37:  // LegendsMenu
        case 49:  // LegendsOptionsMenu
        case 55:  // MeditationMenu
        case 56:  // HeroUpgrades
        case 57:  // PauseMenu
        case 58:  // SimplePauseMenu
        case 59:  // PurchaseItemMenu
        case 60:  // PurchaseItemPage
        case 61:  // DonationItemMenu
        case 62:  // DonationItemPage
        case 63:  // StartupMenu
        case 64:  // TitleMenu
        case 79:  // PhotoMode
        case 82:  // ConfirmationPopup
            return true;
        default:
            return false;
    }
}

// One screen counts as a game menu up: a menu screen shown and active, or its menu active (the
// pause menu is "hidden, active, menu ACTIVE" while it is up: bout 254, 16:11:59).
//
// The full-screen cards (83 RewardCelebration, 85 ToolUnlockFullscreen, 86, 87) count too while
// their menu is active (they pause the game and take input: bout 266, 19:07:52, the owner stuck
// behind 85 for two minutes): the floating screen shows them and the player's buttons go to the
// game. Progression.h closes them for the player (progression.txt).
inline bool IsCardMenuScreen(int id) { return id == 83 || id == 85 || id == 86 || id == 87; }

inline bool MenuScreenUp(int id, const Screen& s) {
    if (!s.present) return false;
    if (IsCardMenuScreen(id)) return s.menu && s.menuActive;
    return IsMenuScreen(id) && ((s.shown && s.active) || (s.menu && s.menuActive));
}

// Whether a game menu is up (mainmenu::GameMenuUp, bout 254). The screens decide when they can
// be read: the options pause count stays 1 through the New game's opening with no menu at all
// (bout 254), and the menu camera's site is the opening cutscene's too, so neither counts
// then. Only when the screens cannot be read (not this build) is the options pause count the
// sign. Never the camera, never the time scale.
inline bool GameMenuDecision(bool screensRead, int menuScreensUp, int optionsPauses) {
    if (screensRead) return menuScreensUp > 0;
    return optionsPauses > 0;
}

// --- The fail screen: the game's own time stops are not a tutorial's (crash 2026-12-11 15:14) --
//
// Jin's final death shows screen 77 MissionFail ("SHOWN, active, menu ACTIVE, options pause,
// pause kind 9"). On every death so far the mod then took the fail's own time stop off the list
// of time dilations (prompt stop, 15 ms after the screen) and put the clock slot it holds at 0
// (slot 27) back to 1 (the tutorial unfreeze, 0.8 s after), as if a tutorial's prompt waited in
// play: the world ran on through the fail and into the reload's unload. At 15:14:43 the unload
// (+0x9A0AA0 -> +0x849E30) ended a CUi (+0x6EB440 -> +0x58C670) whose animation object (+0x2F8)
// still listed a freed element (+0x6D8, vtable = a free-list link) and called its [vtable+0x48]
// = 0. So while the fail screen is up, and for kFailHoldMs after it goes (the reload's load and
// first images), neither touches the game's time: the fail's freeze and its unload stay the
// game's own.
inline constexpr int kMissionFailScreen = 77;
inline constexpr uint64_t kFailHoldMs = 5000;

inline bool FailScreenUp(int id, const Screen& s) {
    return id == kMissionFailScreen && s.present && (s.shown || (s.menu && s.menuActive));
}

// The game's thread: fed the fail screen's state each image; Held() while the game's time stops
// are its own (the screen up, or gone less than kFailHoldMs ago).
class FailHold {
public:
    void Update(bool up, uint64_t now) {
        if (up) {
            seen_ = true;
            last_ = now;
        }
    }
    bool Held(uint64_t now) const { return seen_ && now - last_ < kFailHoldMs; }

private:
    bool seen_ = false;
    uint64_t last_ = 0;
};

// The order the menus became active in, newest first: the newest active menu is the one with
// the focus [guess, medium: the game keeps no stack of its own that was found; each active menu
// holds an input context, and a newer one's actions come first]. Fed every read.
class FocusOrder {
public:
    // `active[i]`: screen i's menu is active (+0x810). Returns true when the focus changed.
    bool Update(const bool* active, int count) {
        for (int i = 0; i < count; ++i) {
            const bool was = Has(i);
            if (active[i] && !was) {
                order_.insert(order_.begin(), i);
            } else if (!active[i] && was) {
                Erase(i);
            }
        }
        const int focus = Focus();
        if (focus == last_) return false;
        last_ = focus;
        return true;
    }
    int Focus() const { return order_.empty() ? -1 : order_.front(); }
    const std::vector<int>& Order() const { return order_; }

private:
    bool Has(int id) const {
        for (int v : order_) {
            if (v == id) return true;
        }
        return false;
    }
    void Erase(int id) {
        for (size_t i = 0; i < order_.size(); ++i) {
            if (order_[i] == id) {
                order_.erase(order_.begin() + static_cast<std::ptrdiff_t>(i));
                return;
            }
        }
    }
    std::vector<int> order_;
    int last_ = -1;
};

// A text box under a screen, as read.
struct Box {
    uintptr_t box = 0;
    uintptr_t parent = 0;  // its row
    uintptr_t list = 0;    // its row's parent
    uint64_t textId = ~0ull;  // -1: none (its own string)
    uint32_t colour = 0;      // +0x1FC
};

// The lit boxes: the highlight is drawn by a different text colour on the chosen row (the title,
// bout 190: FFD4D9D2 normal, FF000000 on the white brush; a dim row's highlight FFFFFFFF). In a
// list (the boxes sharing a row's parent) of 3 or more boxes, a box whose colour is held by no
// other box of the list, while another colour is held by 2 or more, is lit. Returns indexes.
inline std::vector<size_t> Lit(const std::vector<Box>& boxes) {
    std::map<uintptr_t, std::vector<size_t>> lists;
    for (size_t i = 0; i < boxes.size(); ++i) {
        const uintptr_t key = boxes[i].list ? boxes[i].list : boxes[i].parent;
        if (key) lists[key].push_back(i);
    }
    std::vector<size_t> out;
    for (const auto& [key, members] : lists) {
        if (members.size() < 3) continue;
        std::map<uint32_t, int> counts;
        for (size_t i : members) ++counts[boxes[i].colour];
        int most = 0;
        for (const auto& [colour, n] : counts) {
            if (n > most) most = n;
        }
        if (most < 2 || counts.size() < 2) continue;
        for (size_t i : members) {
            if (counts[boxes[i].colour] == 1) out.push_back(i);
        }
    }
    return out;
}

// The open tab or page from the lit boxes: the first lit box whose id is a known label of `bar`.
inline const KnownLabel* LitLabel(const std::vector<Box>& boxes, const std::vector<size_t>& lit,
                                  const char* bar) {
    for (size_t i : lit) {
        const KnownLabel* k = FindLabel(boxes[i].textId);
        if (k && std::string(k->bar) == bar) return k;
    }
    return nullptr;
}

// The game's pause counts (game +0x80F24 all, +0x80F38 reason 1, +0x80F3C reason 2, +0x80F40
// reason 4: an options menu).
struct Pauses {
    int all = -1, reason1 = -1, reason2 = -1, reason4 = -1;
    bool operator==(const Pauses& o) const {
        return all == o.all && reason1 == o.reason1 && reason2 == o.reason2 && reason4 == o.reason4;
    }
    bool operator!=(const Pauses& o) const { return !(*this == o); }
};

inline std::string Describe(const Pauses& p) {
    return "pauses " + std::to_string(p.all) + " (reason 1: " + std::to_string(p.reason1) +
           ", reason 2: " + std::to_string(p.reason2) + ", options menus: " +
           std::to_string(p.reason4) + ")";
}

// Text from the game, made safe for one log line: control characters become spaces, and it is
// cut to `most` bytes (on a UTF-8 boundary).
inline std::string Clean(const std::string& text, size_t most = 80) {
    std::string out;
    for (unsigned char c : text) {
        out += c < 0x20 ? ' ' : static_cast<char>(c);
    }
    if (out.size() > most) {
        size_t cut = most;
        while (cut > 0 && (static_cast<unsigned char>(out[cut]) & 0xC0) == 0x80) --cut;
        out.resize(cut);
        out += "...";
    }
    return out;
}

// --- The stuck HUD notice (owner 2026-12-10: "The banner is still in the way.") ----------------
//
// The flat game's "NEW GHOST WEAPON AVAILABLE / OPEN THE MENU TO UNLOCK / PRESS (>) TO VIEW"
// card sits on the right of the HUD for whole sessions (docs/UI-AUDIT.md I-1: every recording of
// 2026-12-10; the unlock waits for the game's own menu). In the headset it is always in view.
// The game's side (GameMenuGame.cpp HideNotice) looks through the shown non-menu screens' UI
// trees for a text box with this text, takes the notice's own widget (NoticeTarget) and hides it
// with the game's Hide (as the cards are closed, Progression.h). The game menu's own pages are
// never touched (the Gear tab may say "Ghost Weapon" too).

// Whether a text box's text is the stuck notice's (English; case ignored).
inline bool StuckNoticeText(const std::string& text) {
    std::string low;
    low.reserve(text.size());
    for (unsigned char c : text) low += static_cast<char>(c >= 'A' && c <= 'Z' ? c + 32 : c);
    return low.find("ghost weapon") != std::string::npos ||
           low.find("menu to unlock") != std::string::npos;
}

// The screens looked through: shown, not a menu (no CMenu, not the game menu's pages, not the
// full-screen cards, which Progression.h closes on its own).
inline bool NoticeScreen(int id, const Screen& s) {
    return s.present && s.shown && !s.menu && !IsMenuScreen(id) && !IsCardMenuScreen(id) &&
           id != 14 && id != 15;  // the letterbox bars
}

// One node of a screen's tree, depth first (the screen itself first, depth 0).
struct NoticeNode {
    int depth = 0;
    bool ui = false;      // a CUi or CMenu (the game's Hide takes it); the screen itself counts
    bool box = false;     // a text box
    bool text = false;    // a text box with any text
    bool notice = false;  // a text box with the notice's text (StuckNoticeText)
};

// The most a notice's own widget holds: text boxes with text that are not the notice's ("PRESS
// (>) TO VIEW", a count), text boxes in all, and nodes. Past these it is a bigger part of the HUD.
inline constexpr int kNoticeOtherTexts = 3;
inline constexpr int kNoticeBoxes = 8;
inline constexpr int kNoticeNodes = 120;

// The node to hide for the notice's text box at `match`: the highest CUi above it (the screen
// itself included) whose whole subtree is still only the notice (the limits above). -1: none
// (the caller then fades the notice's text instead).
inline int NoticeTarget(const std::vector<NoticeNode>& tree, int match) {
    const int n = static_cast<int>(tree.size());
    if (match < 0 || match >= n || !tree[match].notice) return -1;
    int best = -1;
    int depth = tree[match].depth;
    for (int a = match - 1; a >= 0; --a) {
        if (tree[a].depth >= depth) continue;  // not an ancestor
        depth = tree[a].depth;
        int nodes = 0, boxes = 0, others = 0;
        for (int k = a; k < n && (k == a || tree[k].depth > tree[a].depth); ++k) {
            ++nodes;
            if (tree[k].box) ++boxes;
            if (tree[k].text && !tree[k].notice) ++others;
        }
        if (nodes > kNoticeNodes || boxes > kNoticeBoxes || others > kNoticeOtherTexts) break;
        if (tree[a].ui) best = a;
        if (depth == 0) break;
    }
    return best;
}

// --- The Ghost Weapon reminder at its source (docs/UI-AUDIT.md I-1b) ---------------------------
//
// [static, build v1053.9.1110.1020] The notice is not a screen: it is the HUD message kind 42
// `GhostToolUnlockReminder` (83 kinds, names at +0x17BC2A0), queued by a script into one of 20
// "letterboxes" (message-queue UI objects, ids named at +0x17BC200). The UI manager +0x348F7E0
// (its +0x18 is the screens' table, kUiMaps) holds the letterboxes at +0x3B8 + id*0x18 and one
// row per kind at +0x598 + kind*0x18 (+0 the letterbox id, int). ENQUEUE (+0x6E5EF0) finds the
// letterbox with +0x6EFAC0: the message's own override (msg+0x54, -1 none), else the kind's row;
// an id past 0x13 means no letterbox (not shown). A letterbox's queue: +0x7E0 an array of entry
// pointers, +0x7E8 their count; an entry +8 the message, +0x18 its kind. DEQUEUE (+0x6E3530,
// (msg, now)) removes a message from the letterbox in msg+0x48.
//
// GameMenuGame.cpp (Reminder): the kind-42 row set to -1 ("no letterbox", the game's own value),
// re-checked every second (a world load registers the rows again), and any kind-42 entry still
// queued in any letterbox dequeued (only kind 42; a letterbox is never hidden). `keep_notice`
// puts the row back.
namespace reminder {

inline constexpr int kKind = 42;          // GhostToolUnlockReminder
inline constexpr int kKinds = 83;         // ENQUEUE's cmp edx, 52h
inline constexpr int kLetterboxes = 20;   // ids 0..0x13
inline constexpr int kNoLetterbox = -1;   // the game's "none" (+0x756AE3's default)
inline constexpr uintptr_t kManager = 0x348F7E0;
inline constexpr uintptr_t kRows = 0x598, kRowSize = 0x18;
inline constexpr uintptr_t kSlots = 0x3B8, kSlotSize = 0x18;
inline constexpr uintptr_t kEntries = 0x7E0, kEntryCount = 0x7E8;  // in a letterbox
inline constexpr uintptr_t kEntryMessage = 0x8, kEntryKind = 0x18;  // in an entry
inline constexpr uintptr_t kMessageKind = 0x30, kMessageLetterbox = 0x48;  // in a message
inline constexpr int kMostEntries = 64;   // past this a letterbox's count is not believed

// A kind's row and a letterbox's slot, from the manager.
constexpr uintptr_t RowAt(int kind) { return kRows + static_cast<uintptr_t>(kind) * kRowSize; }
constexpr uintptr_t SlotAt(int letterbox) {
    return kSlots + static_cast<uintptr_t>(letterbox) * kSlotSize;
}
static_assert(kManager + RowAt(kKind) == 0x3490168, "kind 42's row (docs/UI-AUDIT.md I-1b)");
static_assert(kManager + SlotAt(0) == 0x348FB98, "the first letterbox's slot");

// As every reader of the row checks it (cmp eax, 13h; ja): 0..19 is a letterbox, else none.
constexpr bool IsLetterbox(int id) { return static_cast<unsigned>(id) < kLetterboxes; }

inline const char* LetterboxName(int id) {
    static const char* const kNames[kLetterboxes] = {
        "Alert", "DestinationReentry", "LegendsDefend", "Log", "Loot", "MagatamaTicker",
        "MenuTrainer", "ObjectiveExtra", "PolycutInfo", "PolycutTitle", "Popover",
        "ScreenHighlight", "TeamfightCurse", "LegendsProgress", "HudSymbol", "MissionStart",
        "Primary", "Objective", "Secondary", "Trainer"};
    return IsLetterbox(id) ? kNames[id] : "none";
}

// What a kind's row says. The manager is zero at load (BSS) until the scripts register the
// rows, so an all-zero row is "not filled yet", not letterbox 0.
enum class Row { Empty, Routed, Off };

inline Row ReadRow(const uint8_t* row, size_t size) {
    bool any = false;
    for (size_t i = 0; i < size; ++i) any = any || row[i] != 0;
    if (!any || size < 4) return Row::Empty;
    int32_t id = 0;
    for (int i = 3; i >= 0; --i) id = static_cast<int32_t>((static_cast<uint32_t>(id) << 8) | row[i]);
    return IsLetterbox(id) ? Row::Routed : Row::Off;
}

// One queued entry, as read from a letterbox.
struct Entry {
    uintptr_t message = 0;
    int kind = -1;               // the entry's +0x18
    int messageKind = -1;        // the message's own +0x30
    bool inThisLetterbox = false;  // msg+0x48 is the letterbox read (DEQUEUE looks there)
};

inline bool CountOk(int count) { return count >= 0 && count <= kMostEntries; }

// The messages to dequeue: kind 42 by both the entry and the message, in this letterbox, each
// once. Nothing else is ever touched.
inline std::vector<uintptr_t> ToRemove(const std::vector<Entry>& entries) {
    std::vector<uintptr_t> out;
    for (const Entry& e : entries) {
        if (!e.message || e.kind != kKind || e.messageKind != kKind || !e.inThisLetterbox) continue;
        bool seen = false;
        for (uintptr_t m : out) seen = seen || m == e.message;
        if (!seen) out.push_back(e.message);
    }
    return out;
}

// The row's next value: -1 when it is routed and the notice is not kept; the letterbox it had
// (`original`) when it is kept and the row still holds our -1; else left as it is (no write).
// Returns false when nothing is to be written.
inline bool NextRow(Row row, int current, int original, bool keep, int* write) {
    if (!keep && row == Row::Routed) {
        *write = kNoLetterbox;
        return true;
    }
    if (keep && row == Row::Off && current == kNoLetterbox && IsLetterbox(original)) {
        *write = original;
        return true;
    }
    return false;
}

}  // namespace reminder

}  // namespace tsv::gamemenu
