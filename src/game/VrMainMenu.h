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

// main_menu.txt's `yard on|off` (the practice yard, PracticeYard.h): OFF unless a `yard on` line
// (the last `yard` line wins). Not shipped on: the dummies' hold is untested in the headset (the
// ship-on rule's exception until a test passes: with it off the menu is as before).
inline bool YardFromText(const std::string& text) {
    bool on = false;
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

// --- The boot's decision ----------------------------------------------------------------

struct Boot {
    bool menu = false;     // the realm and the menu panel; nothing loads until a pick
    bool autoLoad = false; // the newest save loads in the realm (hold B: the menu)
    const char* why = "";
};

// `vr`: main_menu.txt's switch; `hasSave`: the scan found a save to go on with.
inline Boot Decide(bool vr, AutoLoad autoLoad, bool hasSave) {
    if (!vr) return {false, false, "the VR main menu is off (main_menu.txt: vr off): the seamless boot as before"};
    if (!hasSave) return {true, false, "no save: the menu (New game)"};
    if (autoLoad == AutoLoad::Unset) return {true, false, "the first launch (no menu_auto_load= yet): the menu"};
    if (autoLoad == AutoLoad::Off) return {true, false, "Auto load is off: the menu"};
    return {false, true, "Auto load is on: the newest save loads in the realm; hold B for the menu"};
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

enum class Item { None, Continue, Load, NewGame, StartFresh, PracticeYard, Settings, Quit, AutoLoad, Save, Back, Yes, No };

inline const char* ItemName(Item i) {
    switch (i) {
        case Item::None: return "none";
        case Item::Continue: return "Continue";
        case Item::Load: return "Load";
        case Item::NewGame: return "New game";
        case Item::StartFresh: return "Start fresh";
        case Item::PracticeYard: return "Practice yard";
        case Item::Settings: return "Settings";
        case Item::Quit: return "Quit";
        case Item::AutoLoad: return "Auto load";
        case Item::Save: return "a save";
        case Item::Back: return "Back";
        case Item::Yes: return "Yes";
        case Item::No: return "No";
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
    bool yard = false;        // Practice yard lit (main_menu.txt `yard on`, and a save to load)
};

inline std::vector<Button> Buttons(const View& v) {
    std::vector<Button> out;
    switch (v.page) {
        case Page::Main:
            out.push_back({Item::Continue, -1, 40, 96, 600, 196, v.hasSave});
            out.push_back({Item::Load, -1, 40, 212, 600, 272, v.hasSave});
            out.push_back({Item::NewGame, -1, 40, 288, 600, 348, true});
            out.push_back({Item::StartFresh, -1, 40, 364, 600, 424, v.startFresh});
            out.push_back({Item::PracticeYard, -1, 40, 440, 600, 500, v.yard && v.hasSave});
            out.push_back({Item::Settings, -1, 640, 96, 920, 156, true});
            out.push_back({Item::Quit, -1, 640, 172, 920, 232, true});
            out.push_back({Item::AutoLoad, -1, 40, 548, 920, 616, true});
            break;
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

enum class Action { None, Continue, LoadSlot, NewGame, StartFresh, Settings, Quit, AutoLoadOn, AutoLoadOff, PracticeYard };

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
        case Action::PracticeYard: return "Practice yard";
    }
    return "?";
}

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
    Item clicked = Item::None;
    bool changed = false;      // the panel's image changed (redraw)
};

class Machine {
public:
    // Opened (at the boot, or by holding B): the main page; the triggers must be let go first.
    // `startFresh`: Start fresh is offered (the mod's own save is in use this launch).
    // `yard`: Practice yard is offered (main_menu.txt `yard on`; lit only with a save).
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
    }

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
        if (bClick && out.clicked == Item::None && (page_ == Page::Load || page_ == Page::ConfirmNew)) {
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
    View view() const { return View{page_, hasSave_, saves_.size(), startFresh_, yard_}; }
    int hover(int hand) const { return hand == 0 || hand == 1 ? hover_[hand] : -1; }
    int focus() const { return focus_; }
    bool autoLoad() const { return autoLoad_; }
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
                status_ = "Loading " + SlotTitle(out->slot) + " for the practice yard...";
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
};

}  // namespace tsv::vrmainmenu
