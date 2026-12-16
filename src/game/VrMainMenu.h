#pragma once

// The VR main menu (docs/VR-MAIN-MENU.md, the owner's decisions of 2026-12-09): the seamless
// boot is always on; on the first launch, whenever Auto load is off, or with no save, the
// player stands in the mod's own Legends-style realm from the first headset frame (instead of
// the boot's black) with a menu panel and a laser from either hand. With Auto load on, the
// newest save loads in the realm and holding B (0.5 s) shows the menu.
//
// Switch: main_menu.txt's `vr on|off` (on with no such line, and with no file; the owner ships
// everything on). `vr off`: the seamless boot as before (black, its own seamless_boot.txt).
//
// One word per button: every button the menu offers is one word (InGameMenu.h OneWord).
//
// The pure part, tested offline by vr_main_menu_selftest: the switch, menu_auto_load= in
// tsushimavr_state.txt, the boot's decision, the save list, the panel's buttons, and the menu's
// state machine (pointer and stick input to an action). No game, Windows or OpenXR code here:
// the launcher includes it for its tick. The panel's place, the laser's hit and the drawing are
// in VrMainMenuPanel.h; the game side in VrMainMenuGame.cpp.

#include <cstdint>
#include <cstdlib>
#include <string>
#include <vector>

namespace tsv::vrmainmenu {

// --- The switch: main_menu.txt `vr on|off` ------------------------------------------------

namespace detail {
inline std::string Lower(std::string s) {
    for (char& c : s) {
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    }
    return s;
}
inline std::string Trim(const std::string& s) {
    size_t a = 0, b = s.size();
    while (a < b && (s[a] == ' ' || s[a] == '\t' || s[a] == '\r')) ++a;
    while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t' || s[b - 1] == '\r')) --b;
    return s.substr(a, b - a);
}
}  // namespace detail

// main_menu.txt's text: on unless a `vr off` line (the last `vr` line wins; '#' starts a
// comment). No file is on too.
inline bool VrFromText(const std::string& text) {
    bool on = true;
    size_t from = 0;
    while (from <= text.size()) {
        size_t to = text.find('\n', from);
        if (to == std::string::npos) to = text.size();
        std::string line = text.substr(from, to - from);
        from = to + 1;
        const size_t hash = line.find('#');
        if (hash != std::string::npos) line.resize(hash);
        line = detail::Lower(detail::Trim(line));
        if (line.rfind("vr", 0) != 0 || (line.size() > 2 && line[2] != ' ' && line[2] != '\t')) continue;
        const std::string value = detail::Trim(line.substr(2));
        if (value == "on") on = true;
        if (value == "off") on = false;
    }
    return on;
}

// main_menu.txt's `yard on|off` (the training yard, PracticeYard.h, TrainingYard.h): ON unless a
// `yard off` line (the last `yard` line wins). A beta gate (the owner, 2026-12-14: "We need the
// training yard in the beta"): shipped on, as the in-game menu's Training page.
inline bool YardFromText(const std::string& text) {
    bool on = true;
    size_t from = 0;
    while (from <= text.size()) {
        size_t to = text.find('\n', from);
        if (to == std::string::npos) to = text.size();
        std::string line = text.substr(from, to - from);
        from = to + 1;
        const size_t hash = line.find('#');
        if (hash != std::string::npos) line.resize(hash);
        line = detail::Lower(detail::Trim(line));
        if (line.rfind("yard", 0) != 0 || (line.size() > 4 && line[4] != ' ' && line[4] != '\t')) continue;
        const std::string value = detail::Trim(line.substr(4));
        if (value == "on") on = true;
        if (value == "off") on = false;
    }
    return on;
}

// --- Auto load: menu_auto_load= in tsushimavr_state.txt -----------------------------------

inline constexpr const wchar_t* kStateFile = L"tsushimavr_state.txt";  // as vrmenu::kStateFile
inline constexpr const char* kAutoLoadKey = "menu_auto_load";

// Unset: the key is not there (the first launch with the menu).
enum class AutoLoad { Unset, Off, On };

inline const char* AutoLoadName(AutoLoad a) {
    return a == AutoLoad::On ? "on" : a == AutoLoad::Off ? "off" : "not set (first launch)";
}

// menu_auto_load= of the state file's text (the last one wins; anything but 0 or 1 is Unset).
inline AutoLoad AutoLoadFromText(const std::string& text) {
    const std::string prefix = std::string(kAutoLoadKey) + "=";
    AutoLoad out = AutoLoad::Unset;
    size_t from = 0;
    while (from < text.size()) {
        size_t to = text.find('\n', from);
        if (to == std::string::npos) to = text.size();
        const std::string line = detail::Trim(text.substr(from, to - from));
        from = to + 1;
        if (line.compare(0, prefix.size(), prefix) != 0) continue;
        const std::string value = line.substr(prefix.size());
        out = value == "1" ? AutoLoad::On : value == "0" ? AutoLoad::Off : AutoLoad::Unset;
    }
    return out;
}

// The state file's text with menu_auto_load=0|1: any other line of the key dropped, the other
// lines kept (guide_seen=, played_s=, ...).
inline std::string WithAutoLoad(const std::string& text, bool on) {
    const std::string prefix = std::string(kAutoLoadKey) + "=";
    std::string out;
    size_t from = 0;
    while (from < text.size()) {
        size_t to = text.find('\n', from);
        if (to == std::string::npos) to = text.size();
        std::string line = text.substr(from, to - from);
        from = to + 1;
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (!line.empty() && line.compare(0, prefix.size(), prefix) != 0) out += line + "\n";
    }
    return out + prefix + (on ? "1" : "0") + "\n";
}

// --- The menu this once: menu_once= in tsushimavr_state.txt --------------------------------
// B pressed after the game's own load had begun: the game restarts (AutoRun below), and the
// next start shows the menu once, whatever menu_auto_load= says. The start reads it and drops
// it (one start only); the Auto load box is not changed by it.

inline constexpr const char* kMenuOnceKey = "menu_once";

// menu_once=1 in the state file's text (the last one wins).
inline bool MenuOnceFromText(const std::string& text) {
    const std::string prefix = std::string(kMenuOnceKey) + "=";
    bool out = false;
    size_t from = 0;
    while (from < text.size()) {
        size_t to = text.find('\n', from);
        if (to == std::string::npos) to = text.size();
        const std::string line = detail::Trim(text.substr(from, to - from));
        from = to + 1;
        if (line.compare(0, prefix.size(), prefix) != 0) continue;
        out = line.substr(prefix.size()) == "1";
    }
    return out;
}

// The state file's text with menu_once=1 (`set`) or with no menu_once= line at all; the other
// lines kept.
inline std::string WithMenuOnce(const std::string& text, bool set) {
    const std::string prefix = std::string(kMenuOnceKey) + "=";
    std::string out;
    size_t from = 0;
    while (from < text.size()) {
        size_t to = text.find('\n', from);
        if (to == std::string::npos) to = text.size();
        std::string line = text.substr(from, to - from);
        from = to + 1;
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (!line.empty() && line.compare(0, prefix.size(), prefix) != 0) out += line + "\n";
    }
    return set ? out + prefix + "1\n" : out;
}

// --- The boot's decision ----------------------------------------------------------------

struct Boot {
    bool menu = false;     // the realm and the menu panel; nothing loads until a pick
    bool autoLoad = false; // the newest save loads in the realm, the panel up with its spinner
    const char* why = "";
};

// `vr`: main_menu.txt's switch; `hasSave`: the scan found a save to go on with; `menuOnce`:
// menu_once=1 (the last start's auto load was cancelled with a restart).
inline Boot Decide(bool vr, AutoLoad autoLoad, bool hasSave, bool menuOnce = false) {
    if (!vr) return {false, false, "the VR main menu is off (main_menu.txt: vr off): the seamless boot as before"};
    if (!hasSave) return {true, false, "no save: the menu (New game)"};
    if (autoLoad == AutoLoad::Unset) return {true, false, "the first launch (no menu_auto_load= yet): the menu"};
    if (autoLoad == AutoLoad::Off) return {true, false, "Auto load is off: the menu"};
    if (menuOnce) {
        return {true, false, "the last start's auto load was cancelled (menu_once=1): the menu this once; Auto load stays ticked"};
    }
    return {false, true, "Auto load is on: the newest save loads in the realm with the panel up (B cancels)"};
}

// --- The auto load's run (the panel up with a spinner while it loads) ----------------------
// Waiting: before the game's own load is taken (the title is still coming). B (or unticking
// the box) cancels it in time: the menu, nothing loads. Loading: the game's load runs; B
// restarts the game into the menu (menu_once=1), after kRestartNoticeMs with "Cancelling:
// restarting to the menu" on the panel. Arriving: Jin is in, the fade is due: B does nothing.
// Done: the fade began (the game has the view), or a pick from the menu took over.

enum class AutoState { Idle, Waiting, Loading, Arriving, Cancelled, Restarting, Restarted, Done };

inline const char* AutoStateName(AutoState s) {
    switch (s) {
        case AutoState::Idle: return "idle";
        case AutoState::Waiting: return "waiting for the game's load";
        case AutoState::Loading: return "the game's load runs";
        case AutoState::Arriving: return "arriving";
        case AutoState::Cancelled: return "cancelled (the menu)";
        case AutoState::Restarting: return "restarting to the menu";
        case AutoState::Restarted: return "restart asked";
        case AutoState::Done: return "done";
    }
    return "?";
}

// The notice's time on the panel before the game closes.
inline constexpr uint64_t kRestartNoticeMs = 1500;

struct AutoStep {
    bool changed = false;   // the state changed this call (log it, redraw)
    bool restart = false;   // close the game now and start it again (once a launch)
    bool showMenu = false;  // cancelled in time: the full menu
    const char* why = "";
};

class AutoRun {
public:
    void Start() {
        state_ = AutoState::Waiting;
        restartAt_ = 0;
        asked_ = false;
    }

    // Each frame, with the seamless boot's state: `loadTaken` the game's load was taken or
    // queued (not by a menu pick), `arriving` Jin's image is in (the settle), `holding` the
    // realm still covers the game.
    AutoStep Update(uint64_t now, bool loadTaken, bool arriving, bool holding) {
        AutoStep s;
        switch (state_) {
            case AutoState::Waiting:
            case AutoState::Loading:
            case AutoState::Arriving:
                if (!holding) return To(AutoState::Done, "the realm handed the view to the game");
                if (arriving && state_ != AutoState::Arriving) return To(AutoState::Arriving, "Jin is in: the fade is due");
                if (loadTaken && state_ == AutoState::Waiting) return To(AutoState::Loading, "the game's load is queued");
                break;
            case AutoState::Cancelled:
                // A load taken after the cancel (the early load's request was already on its way).
                if (loadTaken) {
                    restartAt_ = now;
                    return To(AutoState::Restarting, "a load came after the cancel: restarting to the menu");
                }
                break;
            case AutoState::Restarting:
                if (!asked_ && now >= restartAt_ && now - restartAt_ >= kRestartNoticeMs) {
                    asked_ = true;
                    s = To(AutoState::Restarted, "the notice was shown: the game closes and starts again");
                    s.restart = true;
                    return s;
                }
                break;
            default:
                break;
        }
        return s;
    }

    // B pressed (or the box unticked: `untick`). `inTime`: the seamless boot refused the load
    // for the menu (asked only while Waiting; the caller passes false otherwise).
    AutoStep Cancel(uint64_t now, bool inTime, bool untick) {
        switch (state_) {
            case AutoState::Waiting:
                if (inTime) {
                    AutoStep s = To(AutoState::Cancelled, untick ? "the box unticked before the game's load: the menu"
                                                                 : "B before the game's load: the menu");
                    s.showMenu = true;
                    return s;
                }
                if (untick) return AutoStep{false, false, false, "the box unticked as the load began: it goes on"};
                restartAt_ = now;
                return To(AutoState::Restarting, "B as the game's load began: restarting to the menu");
            case AutoState::Loading:
                if (untick) return AutoStep{false, false, false, "the box unticked while the game loads: from the next start"};
                restartAt_ = now;
                return To(AutoState::Restarting, "B while the game loads: restarting to the menu");
            case AutoState::Arriving:
                return AutoStep{false, false, false, "B as Jin arrives: the fade is due, nothing to cancel"};
            default:
                return AutoStep{false, false, false, "B again: already handled"};
        }
    }

    // A pick from the menu (after a cancel) loads: the run is over.
    AutoStep Finish(const char* why) {
        if (state_ == AutoState::Idle || state_ == AutoState::Done) return {};
        return To(AutoState::Done, why);
    }

    // The restart could not be done (no launcher, the state file not written): back to the
    // load as it was, or the menu.
    AutoStep RestartFailed() { return To(AutoState::Done, "the restart could not be done: the load goes on"); }

    AutoState state() const { return state_; }
    // The panel is the run's (its spinner, the other rows greyed).
    bool Running() const {
        return state_ == AutoState::Waiting || state_ == AutoState::Loading || state_ == AutoState::Arriving ||
               state_ == AutoState::Restarting || state_ == AutoState::Restarted;
    }

private:
    AutoStep To(AutoState s, const char* why) {
        state_ = s;
        AutoStep out;
        out.changed = true;
        out.why = why;
        return out;
    }

    AutoState state_ = AutoState::Idle;
    uint64_t restartAt_ = 0;
    bool asked_ = false;
};

// The line under the Auto load box while the run is up (`save`: what it loads; `ticked`: the
// box as it is now).
inline std::string AutoLine(AutoState s, const std::string& save, bool ticked) {
    const std::string next = ticked ? "" : " Auto load is off from the next start.";
    switch (s) {
        case AutoState::Waiting: return "Auto load: " + save + " in a moment. B cancels." + next;
        case AutoState::Loading: return "Auto load: loading " + save + ". B cancels." + next;
        case AutoState::Arriving: return "Arriving..." + next;
        case AutoState::Restarting:
        case AutoState::Restarted: return "Cancelling: restarting to the menu.";
        default: return "";
    }
}

// The launcher's restart: TsushimaVR.exe --restart-game <pid> waits for that game process to
// end, then starts the game again through Steam.
inline constexpr const wchar_t* kRestartGameArg = L"--restart-game";
// How long the launcher waits for the old game to end before it gives up (not started).
inline constexpr unsigned kRestartWaitMs = 30000;
// After it ended: Steam's own note that the game stopped.
inline constexpr unsigned kRestartSettleMs = 2500;

// The pid after --restart-game in the launcher's arguments, or 0 (none, or not a number).
inline unsigned long RestartPid(const std::vector<std::wstring>& args) {
    for (size_t i = 0; i + 1 < args.size(); ++i) {
        if (args[i] != kRestartGameArg) continue;
        const std::wstring& v = args[i + 1];
        if (v.empty() || v.size() > 10) return 0;
        unsigned long long n = 0;
        for (wchar_t c : v) {
            if (c < L'0' || c > L'9') return 0;
            n = n * 10 + static_cast<unsigned long long>(c - L'0');
        }
        return n > 0 && n <= 0xFFFFFFFFull ? static_cast<unsigned long>(n) : 0;
    }
    return 0;
}

// Holding B this long during an auto load shows the menu.
inline constexpr uint64_t kHoldBMs = 500;

// B held: fires once a hold, kHoldBMs after it went down.
class HoldB {
public:
    bool Update(bool down, uint64_t now) {
        if (!down) {
            since_ = 0;
            fired_ = false;
            return false;
        }
        if (!since_) since_ = now ? now : 1;
        if (!fired_ && now >= since_ && now - since_ >= kHoldBMs) {
            fired_ = true;
            return true;
        }
        return false;
    }

private:
    uint64_t since_ = 0;
    bool fired_ = false;
};

// --- The saves ---------------------------------------------------------------------------
// The game's slots [static: +0x531060 names them]: 0 auto, 1..10 backup_00..09, 11 + N
// manual_NNNN. The Load list shows them all, newest first.

struct SaveFile {
    std::string name;        // the file's name, as found
    uint64_t writeTime = 0;  // FILETIME ticks
};

struct SaveEntry {
    int slot = -1;
    std::string name;   // "auto.sav"
    uint64_t writeTime = 0;
    std::string label;  // what the panel shows (the game side fills in the date)
};

// The slot a save file is: auto.sav, backup_NN.sav (00..09), manual_NNNN.sav (any case). -1
// for anything else (user.sav, the player's own copies).
inline int SlotOfAnySave(const std::string& file) {
    const std::string f = detail::Lower(file);
    if (f.size() < 5 || f.compare(f.size() - 4, 4, ".sav") != 0) return -1;
    const std::string stem = f.substr(0, f.size() - 4);
    if (stem == "auto") return 0;
    auto digits = [](const std::string& s, size_t n, int* v) {
        if (s.size() != n) return false;
        int out = 0;
        for (char c : s) {
            if (c < '0' || c > '9') return false;
            out = out * 10 + (c - '0');
        }
        *v = out;
        return true;
    };
    int n = 0;
    if (stem.rfind("backup_", 0) == 0 && digits(stem.substr(7), 2, &n) && n <= 9) return 1 + n;
    if (stem.rfind("manual_", 0) == 0 && digits(stem.substr(7), 4, &n)) return 11 + n;
    return -1;
}

// Continue's save: auto.sav or a manual one, never a backup (as mainmenu::SlotOfSaveFile).
inline bool ContinueSlot(int slot) { return slot == 0 || slot >= 11; }

// The saves, newest first; files that are not saves are left out.
inline std::vector<SaveEntry> SaveList(const std::vector<SaveFile>& files) {
    std::vector<SaveEntry> out;
    for (const SaveFile& f : files) {
        const int slot = SlotOfAnySave(f.name);
        if (slot < 0) continue;
        SaveEntry e;
        e.slot = slot;
        e.name = f.name;
        e.writeTime = f.writeTime;
        out.push_back(e);
    }
    // Insertion sort, newest first (ties: the lower slot first). Short lists.
    for (size_t i = 1; i < out.size(); ++i) {
        for (size_t j = i; j > 0; --j) {
            const SaveEntry& a = out[j - 1];
            const SaveEntry& b = out[j];
            const bool swap = b.writeTime > a.writeTime || (b.writeTime == a.writeTime && b.slot < a.slot);
            if (!swap) break;
            std::swap(out[j - 1], out[j]);
        }
    }
    return out;
}

// Continue: the newest that is not a backup. -1 when there is none.
inline int NewestContinue(const std::vector<SaveEntry>& saves) {
    for (const SaveEntry& e : saves) {
        if (ContinueSlot(e.slot)) return static_cast<int>(&e - saves.data());
    }
    return -1;
}

// "Autosave", "Backup 3", "Manual save 12".
inline std::string SlotTitle(int slot) {
    if (slot == 0) return "Autosave";
    if (slot >= 1 && slot <= 10) return "Backup " + std::to_string(slot - 1);
    if (slot >= 11) return "Manual save " + std::to_string(slot - 11);
    return "?";
}

// --- The panel's buttons -----------------------------------------------------------------
// The panel's image is kWidth x kHeight pixels for kWidthM x kHeightM metres (1 mm a pixel):
// rows 60 mm tall, at least 16 mm apart (Meta's 3 degree target at 1.2 m).

inline constexpr int kWidth = 960;
inline constexpr int kHeight = 640;
inline constexpr float kWidthM = 0.96f;
inline constexpr float kHeightM = 0.64f;
inline constexpr int kMaxSaveRows = 6;  // the Load page's rows (the newest ones)

enum class Page { Main, Load, ConfirmNew, Busy };

inline const char* PageName(Page p) {
    switch (p) {
        case Page::Main: return "main";
        case Page::Load: return "load";
        case Page::ConfirmNew: return "new game?";
        case Page::Busy: return "busy";
    }
    return "?";
}

enum class Item { None, Continue, Load, NewGame, StartFresh, PracticeYard, Settings, Quit, AutoLoad, Save, Back, Yes, No, Recalibrate };

inline const char* ItemName(Item i) {
    switch (i) {
        case Item::None: return "none";
        case Item::Continue: return "Continue";
        case Item::Load: return "Load";
        case Item::NewGame: return "New game";
        case Item::StartFresh: return "Start fresh";
        case Item::PracticeYard: return "Training yard";
        case Item::Settings: return "Settings";
        case Item::Quit: return "Quit";
        case Item::AutoLoad: return "Auto load";
        case Item::Save: return "a save";
        case Item::Back: return "Back";
        case Item::Yes: return "Yes";
        case Item::No: return "No";
        case Item::Recalibrate: return "Recalibrate";
    }
    return "?";
}

struct Button {
    Item item = Item::None;
    int index = -1;  // Item::Save: the row in the save list
    int x0 = 0, y0 = 0, x1 = 0, y1 = 0;  // pixels, [x0, x1) x [y0, y1)
    bool enabled = true;
};

// What the buttons depend on.
struct View {
    Page page = Page::Main;
    bool hasSave = false;     // Continue and Load lit
    size_t saves = 0;         // the Load page's rows (kMaxSaveRows at most are shown)
    bool startFresh = true;   // Start fresh lit (only with the mod's own save in use)
    bool yard = false;        // Training lit (main_menu.txt `yard`, on by default, and a save to load)
    bool autoRun = false;     // the auto load runs: only the Auto load box is lit
};

inline std::vector<Button> Buttons(const View& v) {
    std::vector<Button> out;
    switch (v.page) {
        case Page::Main: {
            const bool lit = !v.autoRun;
            out.push_back({Item::Continue, -1, 40, 96, 600, 196, lit && v.hasSave});
            out.push_back({Item::Load, -1, 40, 212, 600, 272, lit && v.hasSave});
            out.push_back({Item::NewGame, -1, 40, 288, 600, 348, lit});
            out.push_back({Item::StartFresh, -1, 40, 364, 600, 424, lit && v.startFresh});
            out.push_back({Item::PracticeYard, -1, 40, 440, 600, 500, lit && v.yard && v.hasSave});
            out.push_back({Item::Settings, -1, 640, 96, 920, 156, lit});
            // The body's calibration again (AutoCalibration.h RequestNow): it runs by itself on
            // the first start only (the owner, 2026-12-12).
            out.push_back({Item::Recalibrate, -1, 640, 172, 920, 232, lit});
            out.push_back({Item::Quit, -1, 640, 248, 920, 308, lit});
            out.push_back({Item::AutoLoad, -1, 40, 548, 920, 616, true});
            break;
        }
        case Page::Load: {
            const size_t rows = v.saves < static_cast<size_t>(kMaxSaveRows) ? v.saves : kMaxSaveRows;
            for (size_t i = 0; i < rows; ++i) {
                const int y = 96 + static_cast<int>(i) * 70;
                out.push_back({Item::Save, static_cast<int>(i), 40, y, 920, y + 60, true});
            }
            out.push_back({Item::Back, -1, 40, 540, 320, 600, true});
            break;
        }
        case Page::ConfirmNew:
            out.push_back({Item::Yes, -1, 40, 420, 440, 490, true});
            out.push_back({Item::No, -1, 520, 420, 920, 490, true});
            break;
        case Page::Busy:
            break;
    }
    return out;
}

// The button at the panel's (u, v) (u across from its left, v down from its top, 0..1), or
// -1. A disabled button is hit too (the caller does not click it).
inline int HitButton(const std::vector<Button>& buttons, float u, float v) {
    if (!(u >= 0.0f && u <= 1.0f && v >= 0.0f && v <= 1.0f)) return -1;
    const float x = u * kWidth, y = v * kHeight;
    for (size_t i = 0; i < buttons.size(); ++i) {
        const Button& b = buttons[i];
        if (x >= b.x0 && x < b.x1 && y >= b.y0 && y < b.y1) return static_cast<int>(i);
    }
    return -1;
}

// --- The state machine --------------------------------------------------------------------

enum class Action { None, Continue, LoadSlot, NewGame, StartFresh, Settings, Quit, AutoLoadOn, AutoLoadOff, PracticeYard, Recalibrate };

inline const char* ActionName(Action a) {
    switch (a) {
        case Action::None: return "none";
        case Action::Continue: return "Continue";
        case Action::LoadSlot: return "Load";
        case Action::NewGame: return "New game";
        case Action::StartFresh: return "Start fresh";
        case Action::Settings: return "Settings";
        case Action::Quit: return "Quit";
        case Action::AutoLoadOn: return "Auto load on";
        case Action::AutoLoadOff: return "Auto load off";
        case Action::PracticeYard: return "Training yard";
        case Action::Recalibrate: return "Recalibrate";
    }
    return "?";
}

// The line under the rows after Recalibrate.
inline constexpr const char* kRecalibrateStatus =
    "Recalibrate: once you are in the game, a panel asks you to stand in a T.";

inline constexpr float kPress = 0.5f;       // a trigger at least this far: pulled
inline constexpr float kRelease = 0.3f;     // under this: let go
inline constexpr float kStickFlick = 0.6f;  // the stick up or down: one row
inline constexpr float kStickRest = 0.3f;   // back under this before the next

// One hand's laser this frame.
struct Hand {
    bool onPanel = false;
    float u = 0.0f, v = 0.0f;
    float trigger = 0.0f;
};

struct Input {
    Hand hand[2];
    float stickY = 0.0f;  // either stick's up (+) and down (-), the larger
    bool a = false;       // A (or X): click the highlighted row
    bool b = false;       // B (or Y): Back
};

struct Output {
    Action action = Action::None;
    int slot = -1;             // Action::LoadSlot (and Continue): the slot
    int clickHand = -1;        // the hand whose trigger clicked (-1: none, 2: the stick's A)
    bool hoverTick[2] = {false, false};  // a hand's laser came onto a new lit button
    bool refused = false;      // a click on a greyed button (a dull tick)
    bool cancel = false;       // B while the auto load runs (the game side decides what it does)
    Item clicked = Item::None;
    bool changed = false;      // the panel's image changed (redraw)
};

class Machine {
public:
    // Opened (at the boot, or by holding B): the main page; the triggers must be let go first.
    // `startFresh`: Start fresh is offered (the mod's own save is in use this launch).
    // `yard`: Training is offered (main_menu.txt `yard`, on by default; lit only with a save).
    void Open(bool hasSave, bool autoLoad, const std::vector<SaveEntry>& saves, bool startFresh = true,
              bool yard = false) {
        page_ = Page::Main;
        yard_ = yard;
        hasSave_ = hasSave;
        startFresh_ = startFresh;
        autoLoad_ = autoLoad;
        saves_ = saves;
        armed_[0] = armed_[1] = false;
        aArmed_ = bArmed_ = false;
        stickArmed_ = false;
        hover_[0] = hover_[1] = -1;
        focus_ = FirstLit();
        status_.clear();
        autoRun_ = false;
        busyNote_.clear();
    }

    // Opened for the auto load: the main page with only the Auto load box lit, a spinner by it
    // and `line` under it (SetAutoLine); B cancels (Output::cancel).
    void OpenAuto(bool hasSave, const std::vector<SaveEntry>& saves, bool startFresh, bool yard,
                  const std::string& line) {
        Open(hasSave, true, saves, startFresh, yard);
        autoRun_ = true;
        autoLine_ = line;
        focus_ = FirstLit();
    }
    // The auto load was cancelled in time: the full menu, `status` under the rows.
    void EndAuto(const std::string& status) {
        autoRun_ = false;
        autoLine_.clear();
        Go(Page::Main);
        status_ = status;
    }
    // The game restarts into the menu: the busy page with `status` and `note`.
    void ShowRestart(const std::string& status, const std::string& note) {
        page_ = Page::Busy;
        status_ = status;
        busyNote_ = note;
        hover_[0] = hover_[1] = -1;
        focus_ = -1;
    }
    void SetAutoLine(const std::string& line) { autoLine_ = line; }
    void SetSpin(int spin) { spin_ = spin; }

    Output Update(const Input& in) {
        Output out;
        const std::vector<Button> buttons = Buttons(view());
        // The lasers: hover and the triggers' clicks.
        for (int h = 0; h < 2; ++h) {
            const Hand& hand = in.hand[h];
            const int hit = hand.onPanel ? HitButton(buttons, hand.u, hand.v) : -1;
            if (hit != hover_[h]) {
                if (hit >= 0 && buttons[static_cast<size_t>(hit)].enabled) out.hoverTick[h] = true;
                hover_[h] = hit;
                out.changed = true;
            }
            if (hit >= 0 && buttons[static_cast<size_t>(hit)].enabled && hit != focus_) {
                focus_ = hit;  // the laser and the sticks share one highlight
                out.changed = true;
            }
            const bool click = Trigger(h, hand.trigger);
            if (click && out.action == Action::None && out.clicked == Item::None && hit >= 0) {
                out.clickHand = h;
                Press(buttons[static_cast<size_t>(hit)], &out);
            }
        }
        // The sticks: up and down move the highlight over the lit rows; A clicks it, B is Back.
        const float y = in.stickY;
        if (stickArmed_ && (y >= kStickFlick || y <= -kStickFlick)) {
            stickArmed_ = false;
            const int next = Step(buttons, y > 0.0f ? -1 : 1);
            if (next != focus_) {
                focus_ = next;
                out.changed = true;
            }
        }
        if (y < kStickRest && y > -kStickRest) stickArmed_ = true;
        const bool aClick = in.a && aArmed_;
        aArmed_ = !in.a;
        if (aClick && out.clicked == Item::None && focus_ >= 0 && focus_ < static_cast<int>(buttons.size())) {
            out.clickHand = 2;
            Press(buttons[static_cast<size_t>(focus_)], &out);
        }
        const bool bClick = in.b && bArmed_;
        bArmed_ = !in.b;
        if (bClick && autoRun_) {
            out.cancel = true;
            out.changed = true;
        } else if (bClick && out.clicked == Item::None && (page_ == Page::Load || page_ == Page::ConfirmNew)) {
            out.clicked = Item::Back;
            Go(Page::Main);
            out.changed = true;
        }
        if (focus_ >= static_cast<int>(Buttons(view()).size())) focus_ = FirstLit();
        return out;
    }

    // The pick could not be done (the game side says why): back to the main page with a line.
    void Refuse(const std::string& why) {
        page_ = Page::Main;
        status_ = why;
        focus_ = FirstLit();
    }
    // A line under the rows (Start fresh's "coming", a refusal).
    void SetStatus(const std::string& s) { status_ = s; }

    Page page() const { return page_; }
    View view() const { return View{page_, hasSave_, saves_.size(), startFresh_, yard_, autoRun_}; }
    int hover(int hand) const { return hand == 0 || hand == 1 ? hover_[hand] : -1; }
    int focus() const { return focus_; }
    bool autoLoad() const { return autoLoad_; }
    bool autoRun() const { return autoRun_; }
    const std::string& autoLine() const { return autoLine_; }
    int spin() const { return spin_; }
    const std::string& busyNote() const { return busyNote_; }
    bool hasSave() const { return hasSave_; }
    const std::vector<SaveEntry>& saves() const { return saves_; }
    const std::string& status() const { return status_; }
    bool armed(int hand) const { return armed_[hand]; }

private:
    bool Trigger(int h, float t) {
        if (t < kRelease) {
            armed_[h] = true;
            return false;
        }
        if (armed_[h] && t >= kPress) {
            armed_[h] = false;
            return true;
        }
        return false;
    }

    int FirstLit() const {
        const std::vector<Button> b = Buttons(view());
        for (size_t i = 0; i < b.size(); ++i) {
            if (b[i].enabled) return static_cast<int>(i);
        }
        return -1;
    }

    // The next lit button `way` (+1 down the list, -1 up) from the focus, wrapping.
    int Step(const std::vector<Button>& b, int way) const {
        const int n = static_cast<int>(b.size());
        if (n == 0) return -1;
        int at = focus_ < 0 ? (way > 0 ? -1 : 0) : focus_;
        for (int k = 0; k < n; ++k) {
            at = (at + way + n) % n;
            if (b[static_cast<size_t>(at)].enabled) return at;
        }
        return focus_;
    }

    void Go(Page p) {
        page_ = p;
        hover_[0] = hover_[1] = -1;
        focus_ = FirstLit();
    }

    void Press(const Button& b, Output* out) {
        out->clicked = b.item;
        out->changed = true;
        if (!b.enabled) {
            out->refused = true;
            return;
        }
        switch (b.item) {
            case Item::Continue: {
                const int i = NewestContinue(saves_);
                if (i < 0) {
                    out->refused = true;
                    return;
                }
                out->action = Action::Continue;
                out->slot = saves_[static_cast<size_t>(i)].slot;
                page_ = Page::Busy;
                status_ = "Loading " + SlotTitle(out->slot) + "...";
                break;
            }
            case Item::PracticeYard: {
                // The newest save, as Continue; the yard starts once Jin is in the world.
                const int i = NewestContinue(saves_);
                if (i < 0) {
                    out->refused = true;
                    return;
                }
                out->action = Action::PracticeYard;
                out->slot = saves_[static_cast<size_t>(i)].slot;
                page_ = Page::Busy;
                status_ = "Loading " + SlotTitle(out->slot) + " for the training yard...";
                break;
            }
            case Item::Load:
                Go(Page::Load);
                status_.clear();
                break;
            case Item::Save:
                if (b.index < 0 || b.index >= static_cast<int>(saves_.size())) {
                    out->refused = true;
                    return;
                }
                out->action = Action::LoadSlot;
                out->slot = saves_[static_cast<size_t>(b.index)].slot;
                page_ = Page::Busy;
                status_ = "Loading " + SlotTitle(out->slot) + "...";
                break;
            case Item::NewGame:
                Go(Page::ConfirmNew);
                status_.clear();
                break;
            case Item::Yes:
                out->action = Action::NewGame;
                page_ = Page::Busy;
                status_ = "Starting a new game...";
                break;
            case Item::No:
            case Item::Back:
                Go(Page::Main);
                break;
            case Item::StartFresh:
                out->action = Action::StartFresh;  // the game side answers (SetStatus)
                break;
            case Item::Recalibrate:
                // The menu stays; the prompt comes up once the game is in play.
                out->action = Action::Recalibrate;
                status_ = kRecalibrateStatus;
                break;
            case Item::Settings:
                out->action = Action::Settings;
                page_ = Page::Busy;
                status_ = "Opening the game's options...";
                break;
            case Item::Quit:
                out->action = Action::Quit;
                page_ = Page::Busy;
                status_ = "Quitting...";
                break;
            case Item::AutoLoad:
                autoLoad_ = !autoLoad_;
                out->action = autoLoad_ ? Action::AutoLoadOn : Action::AutoLoadOff;
                break;
            default:
                break;
        }
    }

    Page page_ = Page::Main;
    bool hasSave_ = false;
    bool startFresh_ = true;
    bool yard_ = false;
    bool autoLoad_ = false;
    std::vector<SaveEntry> saves_;
    bool armed_[2] = {false, false};
    bool aArmed_ = false, bArmed_ = false;
    bool stickArmed_ = false;
    int hover_[2] = {-1, -1};
    int focus_ = -1;
    std::string status_;
    bool autoRun_ = false;
    std::string autoLine_;
    int spin_ = 0;
    std::string busyNote_;
};

}  // namespace tsv::vrmainmenu
