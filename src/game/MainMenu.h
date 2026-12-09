#pragma once

#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <string_view>
#include <vector>

// The title menu cut down for the 0.2 Big Crunch (docs/MAIN-MENU.md): Start, Load, Quit, and
// Options small. Switch: main_menu.txt in the game folder (a dev switch, off with no file).
//
// What the game has [static, build v1053.9.1110.1020]: the title menu is a script-driven UI
// screen (TitleMenu); its rows are text boxes whose text comes from the language package by a
// text id (tbid). Every text box lays its text out in one place (+0x97AA30, the call at
// +0x97AC57 gets the UTF-8 text in r8 and the font size in xmm6). The mod changes the text
// there, only while the menu camera is up: a label renamed, a label blanked (the row itself
// is then taken out by Settings::collapse and skip), a label drawn smaller. This header is
// the pure part: the settings, the label rules, what is done to one label, the rows' places,
// the cursor's skip and the save slots. MainMenuGame.cpp has the hooks.
namespace tsv::mainmenu {

enum class Action { Keep, Rename, Hide, Small };

inline const char* ActionText(Action a) {
    switch (a) {
        case Action::Keep: return "kept";
        case Action::Rename: return "renamed";
        case Action::Hide: return "blanked";
        case Action::Small: return "made small";
    }
    return "?";
}

struct Rule {
    std::string label;   // the game's text, compared without case and outer spaces
    Action action = Action::Keep;
    std::string to;      // Rename: the new text
    float scale = 1.0f;  // Small: the font size times this
    // Rename only: "unless <label>": not renamed but blanked when that label was seen in the
    // same menu (New Game is blanked when Continue is there: Start is Continue then).
    std::string unless;
};

struct Settings {
    std::vector<Rule> rules;
    bool log = true;     // every label seen in the menu, once a menu, with what was done to it
    bool probe = false;  // "probe": the title rows' memory and their parents, in the log
    // The rows themselves (docs/MAIN-MENU.md, "The rows, decoded from bout 190"):
    bool collapse = true;  // "collapse": the kept rows moved up into the blanked rows' places,
                           // the blanked rows moved off the screen (no gaps, nothing to hover)
    bool skip = true;      // "skip": the cursor stepped past a blanked row the way it went
    bool corner = true;    // "options corner": Options moved to a corner ("options in place": not)
    float cornerX = 1690.0f;  // "options at X Y": where Options' text starts, in pixels of a
    float cornerY = 1020.0f;  // 1920 x 1080 screen from its top left (the left end, mid height)
};

// Upper-cased, outer spaces off: the key a label is compared by.
inline std::string Key(std::string_view text) {
    size_t a = 0, b = text.size();
    while (a < b && std::isspace(static_cast<unsigned char>(text[a]))) ++a;
    while (b > a && std::isspace(static_cast<unsigned char>(text[b - 1]))) --b;
    std::string out(text.substr(a, b - a));
    for (char& c : out) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return out;
}

// The defaults (an empty file): the game's English labels [the language package, static].
// Start is Continue when there is a save (the Big Crunch goes on), else New Game. Legends,
// Iki Island, New Game+, Sign in to PlayStation and Play Credits are blanked. Load Game and
// Quit Game are kept. Options is drawn at 70%; its row goes to a corner (Settings::corner).
inline Settings Defaults() {
    Settings s;
    s.rules.push_back({"Continue", Action::Rename, "Start", 1.0f, ""});
    s.rules.push_back({"New Game", Action::Rename, "Start", 1.0f, "Continue"});
    s.rules.push_back({"Legends", Action::Hide, "", 1.0f, ""});
    s.rules.push_back({"Enter Legends Mode", Action::Hide, "", 1.0f, ""});
    s.rules.push_back({"Iki Island", Action::Hide, "", 1.0f, ""});
    s.rules.push_back({"New Game+", Action::Hide, "", 1.0f, ""});
    // Bout 188 showed these on the title too; the owner wants them gone.
    s.rules.push_back({"Sign in to PlayStation", Action::Hide, "", 1.0f, ""});
    s.rules.push_back({"Play Credits", Action::Hide, "", 1.0f, ""});
    s.rules.push_back({"Options", Action::Small, "", 0.7f, ""});
    return s;
}

inline const Rule* FindRule(const Settings& s, std::string_view label) {
    const std::string key = Key(label);
    if (key.empty()) return nullptr;
    for (const Rule& r : s.rules) {
        if (Key(r.label) == key) return &r;
    }
    return nullptr;
}

// Adds or replaces the rule for its label.
inline void PutRule(Settings* s, const Rule& rule) {
    for (Rule& r : s->rules) {
        if (Key(r.label) == Key(rule.label)) {
            r = rule;
            return;
        }
    }
    s->rules.push_back(rule);
}

inline void DropRule(Settings* s, std::string_view label) {
    const std::string key = Key(label);
    for (size_t i = 0; i < s->rules.size(); ++i) {
        if (Key(s->rules[i].label) == key) {
            s->rules.erase(s->rules.begin() + static_cast<long long>(i));
            return;
        }
    }
}

// main_menu.txt. One rule a line, '#' starts a comment; an empty file is the defaults.
//   rename Continue = Start          the label's text becomes the other
//   rename New Game = Start unless Continue
//   hide Legends                     the label is blanked
//   small Options 0.7                the label's font size times 0.7 (0.3 to 1)
//   keep Options                     no rule for that label (a default taken away)
//   defaults off                     start from no rules at all
//   log 0                            no line for each label seen (1: the default)
//   probe                            the title rows' memory and parent chain in the log, and
//                                    what changes in it while the menu is up (probe 0: off)
//   collapse 0                       the blanked rows stay where they are (1: the default)
//   skip 0                           the cursor may land on a blanked row (1: the default)
//   options in place                 Options stays in its row ("options corner": the default)
//   options at 1690 1020             Options' corner: its text's left end, in pixels of a
//                                    1920 x 1080 screen from the top left (0..1920, 0..1080)
//   vr on|off                        the VR main menu in the boot's realm (game/VrMainMenu.h;
//                                    on with no such line): read there, not here
//   yard on|off                      the VR main menu's Practice yard (game/PracticeYard.h;
//                                    off with no such line): read there, not here
// `bad` counts the lines not understood.
inline Settings Parse(std::string_view text, int* bad) {
    Settings s = Defaults();
    *bad = 0;
    size_t pos = 0;
    while (pos <= text.size()) {
        size_t end = text.find('\n', pos);
        if (end == std::string_view::npos) end = text.size();
        std::string line(text.substr(pos, end - pos));
        pos = end + 1;
        const size_t hash = line.find('#');
        if (hash != std::string::npos) line.erase(hash);
        const std::string trimmed = Key(line).empty() ? std::string() : line;
        if (trimmed.empty()) {
            if (end == text.size()) break;
            continue;
        }
        // The first word, then the rest (the label keeps its case and inner spaces).
        size_t a = 0;
        while (a < line.size() && std::isspace(static_cast<unsigned char>(line[a]))) ++a;
        size_t b = a;
        while (b < line.size() && !std::isspace(static_cast<unsigned char>(line[b]))) ++b;
        const std::string word = Key(line.substr(a, b - a));
        std::string rest = line.substr(b);
        auto trim = [](std::string v) {
            size_t x = 0, y = v.size();
            while (x < y && std::isspace(static_cast<unsigned char>(v[x]))) ++x;
            while (y > x && std::isspace(static_cast<unsigned char>(v[y - 1]))) --y;
            return v.substr(x, y - x);
        };
        rest = trim(rest);
        bool ok = false;
        if (word == "RENAME") {
            const size_t eq = rest.find('=');
            if (eq != std::string::npos) {
                Rule r;
                r.label = trim(rest.substr(0, eq));
                std::string to = trim(rest.substr(eq + 1));
                // "... unless <label>" at the end of the new text.
                const std::string upper = Key(to);
                const size_t un = upper.rfind(" UNLESS ");
                if (un != std::string::npos) {
                    r.unless = trim(to.substr(un + 8));
                    to = trim(to.substr(0, un));
                }
                r.to = to;
                r.action = Action::Rename;
                ok = !r.label.empty() && !r.to.empty() && r.to.size() <= 64;
                if (ok) PutRule(&s, r);
            }
        } else if (word == "HIDE") {
            ok = !rest.empty();
            if (ok) PutRule(&s, Rule{rest, Action::Hide, "", 1.0f, ""});
        } else if (word == "SMALL") {
            const size_t sp = rest.find_last_of(" \t");
            float scale = 0.0f;
            char* after = nullptr;
            if (sp != std::string::npos) scale = std::strtof(rest.c_str() + sp + 1, &after);
            if (sp != std::string::npos && after && after != rest.c_str() + sp + 1 && *after == '\0' &&
                scale >= 0.3f && scale <= 1.0f) {
                const std::string label = trim(rest.substr(0, sp));
                ok = !label.empty();
                if (ok) PutRule(&s, Rule{label, Action::Small, "", scale, ""});
            }
        } else if (word == "KEEP") {
            ok = !rest.empty();
            if (ok) DropRule(&s, rest);
        } else if (word == "VR" || word == "YARD") {
            // The VR main menu's switch and its practice yard's (game/VrMainMenu.h VrFromText,
            // YardFromText read them): on or off.
            ok = Key(rest) == "ON" || Key(rest) == "OFF";
        } else if (word == "DEFAULTS") {
            ok = Key(rest) == "OFF" || Key(rest) == "ON";
            if (ok) s.rules = Key(rest) == "OFF" ? std::vector<Rule>{} : Defaults().rules;
        } else if (word == "LOG") {
            ok = rest == "0" || rest == "1";
            if (ok) s.log = rest == "1";
        } else if (word == "PROBE") {
            ok = rest.empty() || rest == "0" || rest == "1";
            if (ok) s.probe = rest != "0";
        } else if (word == "COLLAPSE" || word == "SKIP") {
            ok = rest.empty() || rest == "0" || rest == "1";
            if (ok) (word == "COLLAPSE" ? s.collapse : s.skip) = rest != "0";
        } else if (word == "OPTIONS") {
            const std::string k = Key(rest);
            if (k == "CORNER" || k == "IN PLACE") {
                ok = true;
                s.corner = k == "CORNER";
            } else if (k.rfind("AT ", 0) == 0) {
                const std::string nums = k.substr(3);
                char* after = nullptr;
                const float x = std::strtof(nums.c_str(), &after);
                const char* mid = after;
                const float y = std::strtof(mid, &after);
                const char* end = after;
                while (*end && std::isspace(static_cast<unsigned char>(*end))) ++end;
                ok = mid != nums.c_str() && after != mid && *end == '\0' && x >= 0.0f &&
                     x <= 1920.0f && y >= 0.0f && y <= 1080.0f;
                if (ok) {
                    s.corner = true;
                    s.cornerX = x;
                    s.cornerY = y;
                }
            }
        }
        if (!ok) ++*bad;
        if (end == text.size()) break;
    }
    return s;
}

// What is done to one label. `seen` holds the keys (Key) of the labels already laid out in
// this menu; `to` gets the new text for Rename, `scale` the size factor for Small.
struct Decision {
    Action action = Action::Keep;
    std::string to;
    float scale = 1.0f;
    const char* why = "no rule";
};

inline Decision Decide(const Settings& s, std::string_view label,
                       const std::vector<std::string>& seen) {
    Decision d;
    const Rule* r = FindRule(s, label);
    if (!r) return d;
    d.why = "its rule";
    if (r->action == Action::Rename && !r->unless.empty()) {
        const std::string other = Key(r->unless);
        for (const std::string& k : seen) {
            if (k == other) {
                d.action = Action::Hide;
                d.why = "the other label is in this menu";
                return d;
            }
        }
    }
    d.action = r->action;
    d.to = r->to;
    d.scale = r->scale;
    return d;
}

// A blanked label is laid out as one space: the game skips the layout of an empty text
// (+0x97AB66), so an empty one is not given to it.
inline constexpr const char* kBlank = " ";


// --- The title menu's rows, by text id [live, bout 188, English] --------------------------
// Top to bottom: Continue (shown as Start), New Game, Enter Legends Mode, Load Game, Sign in
// to PlayStation, Options, Play Credits, Quit Game. The pause menu's labels (Play, Feats, Map,
// ...) go through the same layout; they are left alone (the rules act on the title world only).
inline constexpr uint64_t kTbidContinue = 0xFE3E47F90C9918E1ull;
inline constexpr uint64_t kTbidNewGame = 0xFE426F039473C467ull;
inline constexpr uint64_t kTbidLegends = 0xD82C163F416324FFull;
inline constexpr uint64_t kTbidLoadGame = 0x898B69045E7B4ED8ull;
inline constexpr uint64_t kTbidSignIn = 0x0A6145634473DCF3ull;
inline constexpr uint64_t kTbidOptions = 0x2DC8A40FEEBA5FF2ull;
inline constexpr uint64_t kTbidCredits = 0x6C24860C73B6803Full;
inline constexpr uint64_t kTbidQuitGame = 0x91801F22B4022E71ull;

// A row of the title menu (any of the eight above).
inline bool IsTitleRow(uint64_t tbid) {
    switch (tbid) {
        case kTbidContinue:
        case kTbidNewGame:
        case kTbidLegends:
        case kTbidLoadGame:
        case kTbidSignIn:
        case kTbidOptions:
        case kTbidCredits:
        case kTbidQuitGame:
            return true;
        default:
            return false;
    }
}

// A row only the title has (Options, Load Game and Quit Game may have twins elsewhere): when
// one is laid out, the title menu is being built.
inline bool IsTitleOnlyRow(uint64_t tbid) {
    return tbid == kTbidContinue || tbid == kTbidNewGame || tbid == kTbidLegends ||
           tbid == kTbidSignIn || tbid == kTbidCredits;
}

// The title world [static]: the game object (+0x1ED1FD0) holds at +0x1E9C8 the hash of the
// world loaded; +0x50FD50 compares it with "ghost_title"'s. The hash is +0x4E0870's: lower
// case, h = h * 101 + c. The title menu's background (the katana in the pampas grass) is
// that world, a level of its own (docs/MAIN-MENU.md, "The background").
inline uint64_t NameHash(std::string_view name) {
    uint64_t h = 0;
    for (char c : name) {
        h = h * 101 + static_cast<unsigned char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return h;
}
inline constexpr uint64_t kTitleWorldHash = 0x0362F519A3D60AEAull;

// --- The probe (main_menu.txt "probe") -----------------------------------------------------

// A type id function: "mov eax, imm32; ret" (B8 xx xx xx xx C3), as a UI object's vtable slot
// +0x20 has it (CTextBox's returns 0xFD). False for anything else (it is read, never called).
inline bool TypeIdOf(const uint8_t code[6], uint32_t* id) {
    if (code[0] != 0xB8 || code[5] != 0xC3) return false;
    *id = static_cast<uint32_t>(code[1]) | (static_cast<uint32_t>(code[2]) << 8) |
          (static_cast<uint32_t>(code[3]) << 16) | (static_cast<uint32_t>(code[4]) << 24);
    return true;
}

// The bytes that differ between two snapshots, as [from, to) ranges; ranges `join` bytes or
// less apart are one.
struct Span {
    size_t from = 0;
    size_t to = 0;
};
inline std::vector<Span> Changed(const uint8_t* was, const uint8_t* now, size_t n, size_t join) {
    std::vector<Span> out;
    for (size_t i = 0; i < n; ++i) {
        if (was[i] == now[i]) continue;
        if (!out.empty() && i - out.back().to <= join) {
            out.back().to = i + 1;
        } else {
            out.push_back({i, i + 1});
        }
    }
    return out;
}

// "aa bb cc" for n bytes.
inline std::string Hex(const uint8_t* p, size_t n) {
    static const char* digits = "0123456789abcdef";
    std::string out;
    out.reserve(n * 3);
    for (size_t i = 0; i < n; ++i) {
        if (i) out += ' ';
        out += digits[p[i] >> 4];
        out += digits[p[i] & 15];
    }
    return out;
}

// --- Auto-continue (auto_continue.txt, off with no file) -------------------------------------
// When the title menu shows a Continue row (a save to go on with), the mod confirms it, so the
// game goes from the launcher straight to Jin. Once a launch, and never after gameplay has been
// seen (a player back at the title from the pause menu picks for himself).
enum class ConfirmKey { Enter, Space, E };

// How Continue is taken: Native queues the game's own load of the newest save (what the
// script's UserLoadSlot does, docs/MAIN-MENU.md "The game's load, called directly"); Input
// presses the confirm; Auto is Native when its checks pass and the newest save is known, else
// Input.
enum class AutoHow { Auto, Native, Input };

inline const char* HowText(AutoHow h) {
    switch (h) {
        case AutoHow::Auto: return "auto";
        case AutoHow::Native: return "native";
        case AutoHow::Input: return "input";
    }
    return "?";
}

struct AutoSettings {
    uint64_t delayMs = 2500;  // after Continue is first laid out: the menu's intro has played
    int presses = 2;          // tries while still on the title (the first may come too early)
    uint64_t gapMs = 3000;    // between tries
    ConfirmKey key = ConfirmKey::Enter;  // flat; in VR the virtual pad's A
    AutoHow how = AutoHow::Auto;         // the game's own load, or a press
};

inline const char* KeyText(ConfirmKey k) {
    switch (k) {
        case ConfirmKey::Enter: return "Enter";
        case ConfirmKey::Space: return "Space";
        case ConfirmKey::E: return "E";
    }
    return "?";
}

// auto_continue.txt: empty is the defaults. "delay 2.5" (s, 0.5 to 20), "presses 2" (1 to 5),
// "gap 3" (s, 1 to 20), "key enter|space|e", "how auto|native|input"; '#' starts a comment.
// `bad` counts the lines not understood.
inline AutoSettings ParseAuto(std::string_view text, int* bad) {
    AutoSettings s;
    *bad = 0;
    size_t pos = 0;
    while (pos < text.size()) {
        size_t end = text.find('\n', pos);
        if (end == std::string_view::npos) end = text.size();
        std::string line(text.substr(pos, end - pos));
        pos = end + 1;
        const size_t hash = line.find('#');
        if (hash != std::string::npos) line.erase(hash);
        const std::string k = Key(line);
        if (k.empty()) continue;
        const size_t sp = k.find_first_of(" \t");
        const std::string word = k.substr(0, sp);
        const std::string rest = sp == std::string::npos ? std::string() : Key(k.substr(sp));
        char* after = nullptr;
        const double v = rest.empty() ? 0.0 : std::strtod(rest.c_str(), &after);
        const bool number = !rest.empty() && after && *after == '\0';
        bool ok = false;
        if (word == "DELAY" && number && v >= 0.5 && v <= 20.0) {
            s.delayMs = static_cast<uint64_t>(v * 1000.0 + 0.5);
            ok = true;
        } else if (word == "GAP" && number && v >= 1.0 && v <= 20.0) {
            s.gapMs = static_cast<uint64_t>(v * 1000.0 + 0.5);
            ok = true;
        } else if (word == "PRESSES" && number && v >= 1.0 && v <= 5.0 &&
                   v == static_cast<double>(static_cast<int>(v))) {
            s.presses = static_cast<int>(v);
            ok = true;
        } else if (word == "HOW") {
            ok = rest == "AUTO" || rest == "NATIVE" || rest == "INPUT";
            if (ok) {
                s.how = rest == "AUTO"     ? AutoHow::Auto
                        : rest == "NATIVE" ? AutoHow::Native
                                           : AutoHow::Input;
            }
        } else if (word == "KEY") {
            ok = rest == "ENTER" || rest == "SPACE" || rest == "E";
            if (ok) {
                s.key = rest == "ENTER"   ? ConfirmKey::Enter
                        : rest == "SPACE" ? ConfirmKey::Space
                                          : ConfirmKey::E;
            }
        }
        if (!ok) ++*bad;
    }
    return s;
}

struct AutoState {
    uint64_t continueAt = 0;  // Continue first laid out on the title (0: not yet)
    uint64_t lastPress = 0;
    int pressed = 0;
    bool finished = false;
    const char* why = "";  // why it finished
};

enum class AutoStep { Wait, Press, Done };

// One step, every image. `inTitle`: the title world is loaded; `gameplaySeen`: the gameplay
// camera since this start; `lastInput`: the player's last key or mouse input (GetLastInputInfo,
// 0 none). Input of his own before the press cancels it: he is using the menu himself.
// `loadQueued`: the game's flow holds a load or new game request (its own, or ours). After a
// press it means the press was taken, and no second one follows (bout 191 pressed twice: the
// title world stays loaded while the save loads).
inline AutoStep AutoNext(const AutoSettings& s, AutoState* st, uint64_t now, bool inTitle,
                         bool gameplaySeen, uint64_t lastInput, bool loadQueued = false) {
    auto finish = [&](const char* why) {
        st->finished = true;
        st->why = why;
        return AutoStep::Done;
    };
    if (st->finished) return AutoStep::Done;
    if (gameplaySeen) {
        return finish(st->pressed ? "Jin is playing"
                                  : "gameplay came first: never after a return to the title");
    }
    if (!st->continueAt) return AutoStep::Wait;
    if (!inTitle) return st->pressed ? finish("the title is gone: loading") : AutoStep::Wait;
    if (st->pressed > 0 && loadQueued) return finish("the game took it: a load is queued");
    if (st->pressed == 0 && lastInput > st->continueAt) {
        return finish("the player used the keyboard or mouse first");
    }
    if (st->pressed > 0 && lastInput > st->lastPress + 500) {
        return finish("the player used the keyboard or mouse");
    }
    if (st->pressed >= s.presses) return finish("no more tries");
    if (now < st->continueAt + s.delayMs) return AutoStep::Wait;
    if (st->pressed > 0 && now < st->lastPress + s.gapMs) return AutoStep::Wait;
    ++st->pressed;
    st->lastPress = now;
    return AutoStep::Press;
}

// --- The game's saves and its load request (docs/MAIN-MENU.md, "The game's load") ----------
// The save slot is an int [static: +0x531060 names it, +0x517BC0 maps the names back]:
// 0 = auto, 1..10 = backup_00..09, 11 + N = manual_NNNN (N < 10000), then debug_N. The file
// is the name + ".sav" in Documents\Ghost of Tsushima DIRECTOR'S CUT\<steam id>\.
inline constexpr int kSlotAuto = 0;
inline constexpr int kSlotFirstManual = 11;

inline std::string SaveNameOfSlot(int slot) {
    char b[32];
    if (slot < 0) {
        std::snprintf(b, sizeof(b), "unknown_%i", slot);
    } else if (slot < 1) {
        return "auto";
    } else if (slot < 11) {
        std::snprintf(b, sizeof(b), "backup_%02i", slot - 1);
    } else if (slot < 0x271B) {
        std::snprintf(b, sizeof(b), "manual_%04i", slot - 11);
    } else {
        std::snprintf(b, sizeof(b), "debug_%i", slot - 0x271B);
    }
    return b;
}

// The slot a save file is, for Continue: "auto.sav" or "manual_NNNN.sav" (any case). -1 for
// anything else: the game's own backups (backup_NN), the player's copies ("auto_old.sav"),
// user.sav (the settings).
inline int SlotOfSaveFile(std::string_view file) {
    std::string k = Key(file);
    if (k.size() < 5 || k.compare(k.size() - 4, 4, ".SAV") != 0) return -1;
    k.resize(k.size() - 4);
    if (k == "AUTO") return kSlotAuto;
    if (k.size() != 11 || k.compare(0, 7, "MANUAL_") != 0) return -1;
    int n = 0;
    for (size_t i = 7; i < 11; ++i) {
        if (!std::isdigit(static_cast<unsigned char>(k[i]))) return -1;
        n = n * 10 + (k[i] - '0');
    }
    return kSlotFirstManual + n;
}

struct SaveFile {
    std::string name;        // "manual_0012.sav"
    uint64_t writeTime = 0;  // its last write (FILETIME)
};

// Continue's save: the newest game slot by its last write. -1 when there is none. `name` gets
// the file's name.
inline int NewestSlot(const std::vector<SaveFile>& files, std::string* name = nullptr) {
    int best = -1;
    uint64_t bestTime = 0;
    for (const SaveFile& f : files) {
        const int slot = SlotOfSaveFile(f.name);
        if (slot < 0) continue;
        if (best < 0 || f.writeTime > bestTime) {
            best = slot;
            bestTime = f.writeTime;
            if (name) *name = f.name;
        }
    }
    return best;
}

// The game's flow (+0x1CF52B0) keeps requests of 0x70 bytes, the kind at +0x28 [static,
// +0x523630]: 2 new game, 3 new game+, 4 save, 5 load a slot (UserLoadSlot), 6 another slot
// load. +0x51BB00 asks "is one of 2..6 queued"; the mod asks the same before it queues a load.
inline bool IsLoadKind(int kind) { return kind >= 2 && kind <= 6; }
inline constexpr int kKindLoadSlot = 5;

// --- The title's rows (docs/MAIN-MENU.md, "The rows, decoded from bout 190") ----------------
// Each label's box is the child of a row object (type 0x2D, vtable +0x1142260); all eight rows
// are children of one list (the same class), whose parent is type 0x46 (vtable +0x11602F0).
// Rows link to their siblings: next +0x40, previous +0x48. A row's local position is +0x120
// (x) and +0x124 (y, up): 287, 205, ..., -287, a step of 82 (the layout's slots, centered on
// the list). The highlighted row's text colour (its box +0x1FC, ARGB) differs from the others'.
inline constexpr uint64_t kRowOrder[8] = {kTbidContinue, kTbidNewGame, kTbidLegends, kTbidLoadGame,
                                          kTbidSignIn,   kTbidOptions, kTbidCredits, kTbidQuitGame};
inline int RowRank(uint64_t tbid) {
    for (int i = 0; i < 8; ++i) {
        if (kRowOrder[i] == tbid) return i;
    }
    return -1;
}

// The rows' y, top to bottom, with the blanked ones out: the k-th row that stays takes the
// k-th slot (the game's own spacing, from the top). Rows that do not stay keep their y.
inline std::vector<float> CompactYs(const std::vector<float>& ys, const std::vector<bool>& stays) {
    std::vector<float> out = ys;
    size_t k = 0;
    for (size_t i = 0; i < ys.size() && i < stays.size(); ++i) {
        if (stays[i]) out[i] = ys[k++];
    }
    return out;
}

// A title row as the rows' plan knows it: the row object, its text id (0: Options found between
// its neighbours, its box not seen) and whether its label is blanked.
struct RowKey {
    uint64_t row = 0;
    uint64_t tbid = 0;
    bool blanked = false;
};

// The title's rows laid out again just as the last plan had them (bout 251: backing out of the
// game's Options re-lays the title's rows): every row the plan saw is seen again, the same row
// object, text id and blanked, and no other row. Then the last plan is kept at once, with no
// settle in which the game's own places would show for a moment before the collapse.
inline bool RelaidAsBefore(const std::vector<RowKey>& plan, const std::vector<RowKey>& seen) {
    size_t planned = 0;
    for (const RowKey& p : plan) {
        if (!p.tbid) continue;
        ++planned;
        bool found = false;
        for (const RowKey& s : seen) {
            found = found || (s.row == p.row && s.tbid == p.tbid && s.blanked == p.blanked);
        }
        if (!found) return false;
    }
    return planned >= 3 && seen.size() == planned;
}

// The slots are the layout's: evenly spaced, top to bottom (a step of 20 to 400, within 0.5).
inline bool EvenSlots(const std::vector<float>& ys) {
    if (ys.size() < 2) return false;
    const float step = ys[0] - ys[1];
    if (!(step >= 20.0f && step <= 400.0f)) return false;
    for (size_t i = 1; i < ys.size(); ++i) {
        const float d = ys[i - 1] - ys[i];
        if (!(d > step - 0.5f && d < step + 0.5f)) return false;
    }
    return true;
}

// Which of the boxes' text colours (ARGB) is the highlighted row: the one whose RGB differs
// from all the others, which share one. -1 when none differs (the highlight is on a row not
// in the list), -2 when it is not one clear row.
inline int HighlightOf(const std::vector<uint32_t>& colours) {
    const size_t n = colours.size();
    if (n < 3) return -2;
    // The common colour: the one at least two of the first three share.
    const uint32_t a = colours[0] & 0xFFFFFF, b = colours[1] & 0xFFFFFF, c = colours[2] & 0xFFFFFF;
    if (a != b && a != c && b != c) return -2;
    const uint32_t common = (a == b || a == c) ? a : b;
    int odd = -1;
    for (size_t i = 0; i < n; ++i) {
        if ((colours[i] & 0xFFFFFF) == common) continue;
        if (odd >= 0) return -2;
        odd = static_cast<int>(i);
    }
    return odd;
}

// The way the cursor went from row `from` to row `to` of `n` (it wraps): +1 down, -1 up, 0
// unknown (no `from`, or a jump of more than one row: the mouse).
inline int StepWay(int from, int to, int n) {
    if (from < 0 || to < 0 || from >= n || to >= n || n < 2 || from == to) return 0;
    if (to == (from + 1) % n) return 1;
    if (to == (from + n - 1) % n) return -1;
    return 0;
}

// The row `steps` rows from `from` going `way` (+1 down, -1 up), wrapping over `n` rows.
inline int StepRow(int from, int way, int n) {
    if (n <= 0) return -1;
    return ((from + way) % n + n) % n;
}

// The first row that is not blanked going `way` from `from` (not `from` itself), wrapping, and
// how many presses reach it (`*presses`). -1 when every other row is blanked.
inline int NextShown(const std::vector<bool>& blanked, int from, int way, int* presses) {
    const int n = static_cast<int>(blanked.size());
    if (presses) *presses = 0;
    if (n < 2 || from < 0 || from >= n || (way != 1 && way != -1)) return -1;
    int at = from;
    for (int k = 1; k < n; ++k) {
        at = StepRow(at, way, n);
        if (!blanked[static_cast<size_t>(at)]) {
            if (presses) *presses = k;
            return at;
        }
    }
    return -1;
}

// --- The cursor past the blanked rows (bout 193, docs/MAIN-MENU.md "The skip, fourth pass") ---
// Bout 193 (VR, the controller's stick): each of the mod's five presses came 14 to 28 ms after
// the player's own push of the stick crossed 0.5, while that push was still held: the menu
// moves on a new push of a direction (the stick and the D-pad as one), so a D-pad press under
// a stick already pushed that way is no new push and did nothing. The cursor stayed on the
// blanked row until the player's next push (1.3 to 2.7 s later). The highlight follows an input
// within 3 to 19 ms (the stick's log against the box colours).
//
// So a press now waits until the player's stick and D-pad have been let go for `neutralMs`,
// is held `holdMs`, let go `gapMs` before the next, and is checked: the highlight must move one
// row the way it went within `verifyMs`. A press that did not move it is sent again (the D-pad
// twice, then the stick pushed); after `tries` misses on one row it stops. As many presses as
// there are blanked rows in a row: one at a time, each checked. When the highlight goes
// anywhere else, the player moved it: the skip starts over from there.
struct SkipTiming {
    uint64_t neutralMs = 60;   // the player's stick and D-pad let go this long first
    uint64_t holdMs = 100;     // a press held (the virtual pad updates every 14 ms; the game
                               // reads it every frame: at least 3 frames even at 30 fps)
    uint64_t gapMs = 80;       // let go this long before the next press
    uint64_t verifyMs = 300;   // the highlight moved by then (seen: 3 to 19 ms)
    uint64_t maxWaitMs = 1500; // the longest wait for the player's stick to be let go
    int tries = 4;             // presses that did not move it, on one row, before giving up
    int dpadTries = 2;         // the first ones on the D-pad, then the stick
};

enum class PressKind { None, Dpad, Stick };

enum class SkipEvent {
    None,
    Landed,       // the highlight came to a blanked row: `presses` presses to `target`
    Jumped,       // to a blanked row by more than one row (the mouse): which way is not known
    Pressed,      // a press sent (`waitedMs`: waited for the player's stick that long)
    Stepped,      // our press moved it one row, to another blanked row (`latencyMs`)
    Arrived,      // our press moved it to the row that is shown: done (`latencyMs`)
    Missed,       // a press did not move it within verifyMs: again
    GaveUp,       // `tries` presses did not move it: no more on this row
    PlayerMoved,  // it went somewhere else: the player's own press
};

struct SkipOut {
    int press = 0;  // +1 Down, -1 Up: send this press now
    PressKind kind = PressKind::None;
    SkipEvent event = SkipEvent::None;
    bool onBlank = false;  // the highlight is on a blanked row now: hold the confirm back
    int row = -1;          // the row the event is about
    int target = -1;       // Landed: the shown row it goes to
    int presses = 0;       // Landed: presses needed; Pressed: this one's number in the skip
    uint64_t latencyMs = 0;  // Stepped, Arrived: from the press to the highlight's move
    uint64_t waitedMs = 0;   // Pressed: waited for the player's stick to be let go
};

class SkipMachine {
public:
    // Every image while the title is up. `high`: the highlighted row (-1: not clear this image,
    // nothing happens), `blanked`: each row's (the rows Up and Down pass over), `playerNavAt`:
    // when the player's own stick or D-pad was last pushed (0: never), `on`: main_menu.txt's
    // "skip". `rest`: a row Up and Down pass over (it is in `blanked`) but the cursor may stay
    // on when it is brought there another way: Options in the corner (CornerMachine). The
    // confirm is held back there only while the skip passes over it.
    SkipOut Tick(uint64_t now, int high, const std::vector<bool>& blanked, uint64_t playerNavAt, bool on,
                 const SkipTiming& t = SkipTiming{}, int rest = -1) {
        SkipOut out;
        const int n = static_cast<int>(blanked.size());
        auto holdsA = [&](int row) {
            return on && row >= 0 && row < n && blanked[static_cast<size_t>(row)] &&
                   (row != rest || active_);
        };
        if (high < 0 || high >= n) {
            out.onBlank = holdsA(last_);
            return out;
        }
        out.onBlank = holdsA(high);
        if (!active_) {
            if (high == last_) return out;
            const int prev = last_;
            last_ = high;
            if (!on || !blanked[static_cast<size_t>(high)]) return out;
            int way = StepWay(prev, high, n);
            if (way == 0 && prev >= 0) {
                out.event = SkipEvent::Jumped;
                out.row = high;
                return out;
            }
            if (way == 0) way = 1;  // the menu opened on a blanked row
            int presses = 0;
            const int target = NextShown(blanked, high, way, &presses);
            if (target < 0) return out;
            active_ = true;
            way_ = way;
            from_ = high;
            pressedAt_ = 0;
            misses_ = 0;
            count_ = 0;
            nextAt_ = now;
            waitFrom_ = now;
            out.onBlank = holdsA(high);  // `rest` too, now that the skip passes over it
            out.event = SkipEvent::Landed;
            out.row = high;
            out.target = target;
            out.presses = presses;
            return out;  // the press, from the next image on
        }
        if (high != from_) {
            if (pressedAt_ && high == StepRow(from_, way_, n)) {
                out.latencyMs = now - pressedAt_;
                out.row = high;
                last_ = high;
                if (!blanked[static_cast<size_t>(high)]) {
                    active_ = false;
                    out.event = SkipEvent::Arrived;
                    return out;
                }
                out.event = SkipEvent::Stepped;
                from_ = high;
                misses_ = 0;
                nextAt_ = pressedAt_ + t.holdMs + t.gapMs;
                pressedAt_ = 0;
                waitFrom_ = now;
                return out;
            }
            // Not where our press goes: the player's own. Start over from there.
            active_ = false;
            last_ = from_;
            SkipOut again = Tick(now, high, blanked, playerNavAt, on, t);
            if (again.event == SkipEvent::None) {
                again.event = SkipEvent::PlayerMoved;
                again.row = high;
            }
            return again;
        }
        // Still on the blanked row `from_`.
        if (pressedAt_) {
            if (now - pressedAt_ < t.verifyMs) return out;
            pressedAt_ = 0;
            ++misses_;
            out.row = from_;
            if (misses_ >= t.tries) {
                active_ = false;  // last_ stays: nothing more until the highlight moves
                out.event = SkipEvent::GaveUp;
                return out;
            }
            out.event = SkipEvent::Missed;
            waitFrom_ = now;
            return out;  // again from the next image
        }
        if (now < nextAt_) return out;
        // The player's stick still pushed, or just let go. A push held this long that does not
        // move the menu (its own repeat would have) is a stick resting off centre: press anyway.
        if (playerNavAt && now < playerNavAt + t.neutralMs && now - waitFrom_ < t.maxWaitMs) return out;
        out.press = way_;
        out.kind = misses_ < t.dpadTries ? PressKind::Dpad : PressKind::Stick;
        out.event = SkipEvent::Pressed;
        out.row = from_;
        out.presses = ++count_;
        out.waitedMs = now - waitFrom_;
        pressedAt_ = now;
        return out;
    }

    bool Active() const { return active_; }
    int Last() const { return last_; }
    int Way() const { return way_; }
    // Another mover (CornerMachine) has the cursor: it is on `row` (-1: not clear, kept), and
    // the skip does nothing about how it got there.
    void Sync(int row) {
        active_ = false;
        if (row >= 0) last_ = row;
    }

private:
    int last_ = -1;  // the highlighted row last seen
    bool active_ = false;
    int way_ = 0;
    int from_ = -1;           // the blanked row the highlight is on
    uint64_t pressedAt_ = 0;  // our press on it, not yet seen to move it (0: none)
    uint64_t nextAt_ = 0;     // no press before this (our last one let go)
    uint64_t waitFrom_ = 0;   // since when the next press is due
    int misses_ = 0;          // presses on `from_` that did not move it
    int count_ = 0;           // presses in this skip
};

// --- Options in the corner: Right to it, Left back (the owner, after bout 195) -------------
// Bout 195 (VR) showed every skip press verified, but Down from Load Game took two pushes to
// Quit Game: Options, drawn in the bottom right corner, was still between them in the menu's
// order. The owner's decision: Up and Down visit only Start, Load Game and Quit Game (Options is
// passed over like the blanked rows: in the skip's `blanked`, as its `rest` row); Right jumps
// the cursor to Options from any of the three; Left, Up or Down on Options brings it back to
// the row it came from; A there opens it, as the game does.
//
// The jump is the skip's way of moving: presses Down or Up through the menu's own order (the
// siblings), one at a time, each checked against the highlight, again on a miss. It goes the
// way that does not wrap (Start: 5 presses down; Load Game: 2 down; Quit Game: 2 up), since
// the wrap is only a guess (bout 190). While it runs, and while the cursor stays on Options,
// the skip waits and the player's own stick and D-pad are kept from the game (in VR), so that
// a push of the player's is never a second mover; the confirm is held back while it moves.
// On the three rows the player's Left and Right are kept from the game: what the title's
// script does with them is not known (no bout pressed them there), and the mod uses them.
enum class NavPush { None, Up, Down, Left, Right };

enum class CornerEvent {
    None,
    Started,      // Right on a row: `presses` presses from `row` to Options (`target`)
    Queued,       // Right while the skip moves the cursor (or it is not clear): it goes after
    Ignored,      // Right where it cannot go from (`row`: not one of the three rows)
    Pressed,      // a press sent (`presses`: its number)
    Stepped,      // the press moved it one row on (`latencyMs`)
    Arrived,      // at Options (`backHome` false), or back on the row it came from (true)
    Returning,    // Left, Up or Down on Options: `presses` presses back to `target`
    Missed,       // a press did not move it within verifyMs: again
    GaveUp,       // `tries` presses did not move it: the corner lets go (the cursor on `row`)
    PlayerMoved,  // it went somewhere the presses do not go: the corner lets go
    Opened,       // the player's confirm on Options: the Options screen has the pad
    Closed,       // a row next to Options lit again after the Options screen: the title's own
};

enum class CornerState { Idle, Going, AtOptions, Returning, Opened };

struct CornerOut {
    int press = 0;  // +1 Down, -1 Up: send this press now
    PressKind kind = PressKind::None;
    CornerEvent event = CornerEvent::None;
    bool busy = false;       // the corner has the cursor: the skip waits; all the player's
                             // moves are kept from the game
    bool holdA = false;      // the cursor is moving: the confirm held back
    bool holdSides = false;  // the title's list has the pad: the player's Left and Right kept
                             // from the game (the corner uses them)
    bool backHome = false;   // Arrived: back on the row it came from (else at Options)
    int row = -1;
    int target = -1;
    int presses = 0;
    uint64_t latencyMs = 0;
};

class CornerMachine {
public:
    // Every image while the title is up, before the skip. `high`: the highlighted row (-1: not
    // clear), `blanked`: the rows taken out (not Options), `options`: Options' row when it is
    // in the corner (-1: no corner, nothing happens), `push`: the player's new push this image,
    // `confirm`: the player's confirm went down this image, `skipBusy`: the skip moves the
    // cursor, `padHeld`: the player's moves are kept from the game while busy (VR; flat the
    // game gets the arrow keys too, so Up and Down on Options are left to it and the skip).
    CornerOut Tick(uint64_t now, int high, const std::vector<bool>& blanked, int options, NavPush push,
                   bool confirm, bool skipBusy, bool padHeld, const SkipTiming& t = SkipTiming{}) {
        CornerOut out;
        const int n = static_cast<int>(blanked.size());
        if (options < 0 || options >= n) {
            state_ = CornerState::Idle;
            pendingAt_ = 0;
            return out;
        }
        const bool clear = high >= 0 && high < n;
        auto isRow = [&](int r) {
            return r >= 0 && r < n && r != options && !blanked[static_cast<size_t>(r)];
        };
        switch (state_) {
            case CornerState::Idle: {
                if (push == NavPush::Right) {
                    pendingAt_ = now;
                    if (skipBusy || !clear) {
                        out.event = CornerEvent::Queued;
                        out.row = high;
                    }
                }
                if (pendingAt_ && now - pendingAt_ > kPendingMs) pendingAt_ = 0;
                if (pendingAt_ && !skipBusy && clear) {
                    pendingAt_ = 0;
                    if (!isRow(high)) {
                        out.event = CornerEvent::Ignored;
                        out.row = high;
                    } else {
                        origin_ = high;
                        Begin(CornerState::Going, high, options, now, t);
                        out.event = CornerEvent::Started;
                        out.row = high;
                        out.target = options;
                        out.presses = std::abs(options - high);
                    }
                }
                break;
            }
            case CornerState::AtOptions: {
                if (clear && high != options) {  // not ours: the mouse, or the game (flat)
                    state_ = CornerState::Idle;
                    out.event = CornerEvent::PlayerMoved;
                    out.row = high;
                    break;
                }
                if (confirm) {
                    state_ = CornerState::Opened;
                    out.event = CornerEvent::Opened;
                    out.row = options;
                    break;
                }
                const bool back = push == NavPush::Left ||
                                  (padHeld && (push == NavPush::Up || push == NavPush::Down));
                // Back from Options goes to Start, never to Quit Game (the owner, bout 198:
                // landing on Quit from Options was a way to quit by accident). Start is the
                // first row; if it is not a row here, the row Right was pushed on.
                const int home = isRow(0) ? 0 : origin_;
                if (back && isRow(home)) {
                    Begin(CornerState::Returning, options, home, now, t);
                    out.event = CornerEvent::Returning;
                    out.row = options;
                    out.target = home;
                    out.presses = std::abs(options - home);
                }
                break;
            }
            case CornerState::Opened:
                // The Options screen has the pad until a row next to Options lights: the
                // player is back on the title and moved the cursor (the skip takes it on).
                if (clear && high != options && StepWay(options, high, n) != 0) {
                    state_ = CornerState::Idle;
                    out.event = CornerEvent::Closed;
                    out.row = high;
                }
                break;
            case CornerState::Going:
            case CornerState::Returning:
                Walk(now, high, n, options, t, &out);
                break;
        }
        out.busy = state_ == CornerState::Going || state_ == CornerState::AtOptions ||
                   state_ == CornerState::Returning;
        out.holdA = state_ == CornerState::Going || state_ == CornerState::Returning;
        out.holdSides = state_ != CornerState::Opened;
        return out;
    }

    CornerState State() const { return state_; }
    int Origin() const { return origin_; }
    int Way() const { return way_; }

private:
    static constexpr uint64_t kPendingMs = 1500;  // a Right waits this long for the skip

    void Begin(CornerState s, int from, int to, uint64_t now, const SkipTiming& t) {
        state_ = s;
        at_ = from;
        target_ = to;
        way_ = to > from ? 1 : -1;  // through the order, never over the wrap
        pressedAt_ = 0;
        misses_ = 0;
        count_ = 0;
        // The player's push is kept from the game from now on: the game sees the stick at
        // rest a moment before the first press, so that the press is a new push.
        nextAt_ = now + t.gapMs;
    }

    void Walk(uint64_t now, int high, int n, int options, const SkipTiming& t, CornerOut* out) {
        if (high >= 0 && high < n && high != at_) {
            if (pressedAt_ && high == at_ + way_) {
                out->latencyMs = now - pressedAt_;
                out->row = high;
                at_ = high;
                misses_ = 0;
                if (high == target_) {
                    out->event = CornerEvent::Arrived;
                    out->backHome = state_ == CornerState::Returning;
                    state_ = target_ == options ? CornerState::AtOptions : CornerState::Idle;
                    pressedAt_ = 0;
                    return;
                }
                out->event = CornerEvent::Stepped;
                nextAt_ = pressedAt_ + t.holdMs + t.gapMs;
                pressedAt_ = 0;
                return;
            }
            state_ = CornerState::Idle;
            out->event = CornerEvent::PlayerMoved;
            out->row = high;
            return;
        }
        if (pressedAt_) {
            if (now - pressedAt_ < t.verifyMs) return;
            pressedAt_ = 0;
            ++misses_;
            out->row = at_;
            if (misses_ >= t.tries) {
                state_ = CornerState::Idle;
                out->event = CornerEvent::GaveUp;
                return;
            }
            out->event = CornerEvent::Missed;
            nextAt_ = now;
            return;
        }
        if (now < nextAt_) return;
        out->press = way_;
        out->kind = misses_ < t.dpadTries ? PressKind::Dpad : PressKind::Stick;
        out->event = CornerEvent::Pressed;
        out->row = at_;
        out->target = target_;
        out->presses = ++count_;
        pressedAt_ = now;
    }

    CornerState state_ = CornerState::Idle;
    int origin_ = -1;         // the row Right was pushed on
    int at_ = -1;             // the row the cursor is on while it moves
    int target_ = -1;
    int way_ = 0;
    uint64_t pendingAt_ = 0;  // a Right not yet acted on (0: none)
    uint64_t pressedAt_ = 0;  // our press, not yet seen to move it (0: none)
    uint64_t nextAt_ = 0;
    int misses_ = 0;
    int count_ = 0;
};

// The title's cursor, every image: the corner first, then the skip (which waits while the
// corner has the cursor). MainMenuGame.cpp's SkipTick feeds it and sends what it says.
struct NavOut {
    SkipOut skip;
    CornerOut corner;
    int press = 0;  // +1 Down, -1 Up: send this press now (the corner's or the skip's)
    PressKind kind = PressKind::None;
    bool holdA = false;      // the confirm kept from the game
    bool holdSides = false;  // the player's Left and Right kept from the game
    bool holdAll = false;    // all the player's moves kept from the game
};

class MenuNav {
public:
    // `blanked`: the rows taken out (not Options); `options`: Options' row in the corner (-1:
    // none, and Up and Down visit it as before); `skipOn`: main_menu.txt's "skip".
    NavOut Tick(uint64_t now, int high, const std::vector<bool>& blanked, int options, NavPush push,
                bool confirm, uint64_t playerNavAt, bool padHeld, bool skipOn,
                const SkipTiming& t = SkipTiming{}) {
        NavOut o;
        if (!skipOn) options = -1;
        o.corner = corner_.Tick(now, high, blanked, options, push, confirm, skip_.Active(), padHeld, t);
        if (o.corner.busy || o.corner.event == CornerEvent::Arrived) {
            skip_.Sync(high);  // the corner has the cursor
        } else {
            std::vector<bool> passed = blanked;  // the rows Up and Down pass over
            if (options >= 0 && options < static_cast<int>(passed.size())) {
                passed[static_cast<size_t>(options)] = true;
            }
            o.skip = skip_.Tick(now, high, passed, playerNavAt, skipOn, t, options);
        }
        if (o.corner.press != 0) {
            o.press = o.corner.press;
            o.kind = o.corner.kind;
        } else {
            o.press = o.skip.press;
            o.kind = o.skip.kind;
        }
        o.holdA = o.skip.onBlank || o.corner.holdA;
        o.holdSides = options >= 0 && o.corner.holdSides;
        o.holdAll = o.corner.busy;
        return o;
    }

    const SkipMachine& Skip() const { return skip_; }
    const CornerMachine& Corner() const { return corner_; }

private:
    SkipMachine skip_;
    CornerMachine corner_;
};

// The local position (x, y) of a row whose text box is `halfWidth` wide each side of the row
// and left-aligned, so that the text starts at pixel (px, py) of a 1920 x 1080 screen (from the
// top left). The UI's canvas is 1920 x 1080 with its origin at the centre, y up [live, bout
// 190: the title's rows at world (-332, 438 - 82 k), boxes 512 each side, start at pixel
// (116, 102 + 82 k)]. `listX`, `listY`: the list's world position.
inline void CornerLocal(float px, float py, float halfWidth, float listX, float listY, float* x,
                        float* y) {
    const float canvasX = px - 960.0f;
    const float canvasY = 540.0f - py;
    *x = canvasX + halfWidth - listX;
    *y = canvasY - listY;
}

// --- The boot menu (boot_menu.txt, off with no file; docs/MAIN-MENU.md "The boot menu") ------
// The owner's menu scene: auto-continue loads a save; on the first gameplay image after that
// load the mod opens the game's pause menu once, over the live scene, cut down to Start, Load
// Game, Options and Quit Game. Start closes it (the game goes on: no load, no cut). Later
// pauses are the game's own, untouched.
//
// What is known [live, bouts 188, 189, 197 to 199; static, the language package and the exe]:
// - START opens the pause menu in play: the game's time scale is 0.00 within 10 ms and the menu
//   camera (SetPose returning to +0xA38D31, scripted, fov 1.92) is up within 120 ms. B closes it
//   (bout 197: the time scale back to 1.00 0.8 s after B).
// - An options menu pauses the game through the game object (+0x1ED1FD0): CMenu's SetActive
//   (+0x7D7D10) calls Pause(game, 4) (+0x59B390) when the menu's IS_OPTIONS_MENU (+0x7FB) is
//   set, and Unpause(game, 4) (+0x59AE50) when it goes; reason 4 counts at game +0x80F40.
// - Its tab labels are laid out once at boot, on the title (Map, Journal, Gear, Techniques,
//   Collections, and the Legends ones), not when it opens; the shown tab's own labels are laid
//   out when it opens (bout 189: the Map tab's).
// - The rows the owner wants are labels of the language package: "Save Game", "Load Game",
//   "Quit Game" (a second text id, beside Save Game's), "Options". Which tab holds them, and in
//   what order, has not been seen (no bout opened it): the boot menu's probe logs it.
inline constexpr uint64_t kTbidPlay = 0x105B1A3C2ECCF631ull;     // the tabs [live, bout 188]
inline constexpr uint64_t kTbidFeats = 0xD88FC7A84A16A3C1ull;
inline constexpr uint64_t kTbidLegend = 0x1FDE31EF928F2DCEull;
inline constexpr uint64_t kTbidSocial = 0xCDFC7200E8E5DA70ull;
inline constexpr uint64_t kTbidStats = 0x8817E24295D48521ull;
inline constexpr uint64_t kTbidMap = 0x493A7ABD1845E903ull;
inline constexpr uint64_t kTbidJournal = 0xC83EE0348AC55DD8ull;
inline constexpr uint64_t kTbidGear = 0xFD3923112661BFF4ull;
inline constexpr uint64_t kTbidTechniques = 0x113439B29E483399ull;
inline constexpr uint64_t kTbidCollections = 0xCB06802232AB2FD8ull;
inline constexpr uint64_t kTbidRewards = 0xD4B4D13338C497EEull;
inline constexpr uint64_t kTbidSaveGame = 0xEC0B512B66B3B6D1ull;  // the package [static]
inline constexpr uint64_t kTbidPauseQuitGame = 0xEC0AA155D92562F9ull;
inline constexpr uint64_t kTbidExitToTitle = 0x2C63B5DAB4AFAE93ull;
inline constexpr uint64_t kTbidRestartCheckpoint = 0xD2F3B957738403D9ull;

// A tab of the pause menu's tab bar (the story's and the Legends').
inline bool IsPauseTab(uint64_t tbid) {
    switch (tbid) {
        case kTbidPlay:
        case kTbidFeats:
        case kTbidLegend:
        case kTbidSocial:
        case kTbidStats:
        case kTbidMap:
        case kTbidJournal:
        case kTbidGear:
        case kTbidTechniques:
        case kTbidCollections:
        case kTbidRewards:
            return true;
        default:
            return false;
    }
}

struct BootSettings {
    bool afterAny = false;   // "after any": the first gameplay of any launch, not only after
                             // auto-continue's load
    uint64_t delayMs = 400;  // after the first gameplay image
    int tries = 3;           // START presses while the menu does not open
    uint64_t openWaitMs = 1500;  // the menu up by then, else the next press (seen: 10 to 120 ms)
    bool trim = true;        // "trim 0": it opens, but its rows are the game's
    bool tabs = true;        // the tab bar's labels blanked, but Options ("tabs keep": not)
    bool probe = false;      // the pause menu's boxes, rows and lists in the log
    bool log = true;
    std::string start = "Save Game";  // the row shown as Start ("start none": no Start row)
    std::vector<std::string> show = {"Load Game", "Options", "Quit Game"};
};

// boot_menu.txt, one setting a line ('#' starts a comment; an empty file is the defaults):
//   after auto | after any     open it after auto-continue's load only (the default), or after
//                              the first gameplay image of any launch (a manual Continue)
//   delay 0.4                  s after the first gameplay image (0 to 10)
//   tries 3                    START presses while it does not open (1 to 5)
//   trim 0                     it opens, but the rows and tabs are the game's
//   tabs keep | tabs hide      the tab bar's labels (IsPauseTab) kept, or blanked (the default)
//   start Save Game            the row shown as Start: A on it closes the menu ("start none")
//   show Quit Game             a row kept besides Start (the defaults: Load Game, Options,
//                              Quit Game); "show none" first to keep only the ones named after
//   probe                      the boxes, rows, lists and the highlight in the log ("probe 0")
//   log 0                      only the labels that were changed
// `bad` counts the lines not understood.
inline BootSettings ParseBoot(std::string_view text, int* bad) {
    BootSettings s;
    *bad = 0;
    size_t pos = 0;
    while (pos < text.size()) {
        size_t end = text.find('\n', pos);
        if (end == std::string_view::npos) end = text.size();
        std::string line(text.substr(pos, end - pos));
        pos = end + 1;
        const size_t hash = line.find('#');
        if (hash != std::string::npos) line.erase(hash);
        const std::string k = Key(line);
        if (k.empty()) continue;
        const size_t sp = k.find_first_of(" \t");
        const std::string word = k.substr(0, sp);
        const std::string rest = sp == std::string::npos ? std::string() : Key(k.substr(sp));
        // The label as written (its case kept), for start and show.
        std::string label;
        {
            size_t a = 0;
            while (a < line.size() && std::isspace(static_cast<unsigned char>(line[a]))) ++a;
            while (a < line.size() && !std::isspace(static_cast<unsigned char>(line[a]))) ++a;
            size_t b = line.size();
            while (a < b && std::isspace(static_cast<unsigned char>(line[a]))) ++a;
            while (b > a && std::isspace(static_cast<unsigned char>(line[b - 1]))) --b;
            label = line.substr(a, b - a);
        }
        char* after = nullptr;
        const double v = rest.empty() ? 0.0 : std::strtod(rest.c_str(), &after);
        const bool number = !rest.empty() && after && *after == '\0';
        bool ok = false;
        if (word == "AFTER") {
            ok = rest == "AUTO" || rest == "ANY";
            if (ok) s.afterAny = rest == "ANY";
        } else if (word == "DELAY" && number && v >= 0.0 && v <= 10.0) {
            s.delayMs = static_cast<uint64_t>(v * 1000.0 + 0.5);
            ok = true;
        } else if (word == "TRIES" && number && v >= 1.0 && v <= 5.0 &&
                   v == static_cast<double>(static_cast<int>(v))) {
            s.tries = static_cast<int>(v);
            ok = true;
        } else if (word == "TRIM" || word == "PROBE" || word == "LOG") {
            ok = (rest.empty() && word != "LOG") || rest == "0" || rest == "1";
            if (ok) (word == "TRIM" ? s.trim : word == "PROBE" ? s.probe : s.log) = rest != "0";
        } else if (word == "TABS") {
            ok = rest == "KEEP" || rest == "HIDE";
            if (ok) s.tabs = rest == "HIDE";
        } else if (word == "START") {
            ok = !label.empty() && label.size() <= 64;
            if (ok) s.start = rest == "NONE" ? std::string() : label;
        } else if (word == "SHOW") {
            ok = !label.empty() && label.size() <= 64;
            if (ok && rest == "NONE") {
                s.show.clear();
            } else if (ok) {
                bool there = false;
                for (const std::string& x : s.show) there = there || Key(x) == rest;
                if (!there) s.show.push_back(label);
            }
        }
        if (!ok) ++*bad;
    }
    return s;
}

// What a label is in the boot menu: the row shown as Start, a row kept, or another.
enum class BootRowKind { Start, Shown, Other };

inline BootRowKind BootKind(const BootSettings& s, std::string_view label) {
    const std::string k = Key(label);
    if (!k.empty() && !s.start.empty() && k == Key(s.start)) return BootRowKind::Start;
    for (const std::string& x : s.show) {
        if (!k.empty() && k == Key(x)) return BootRowKind::Shown;
    }
    return BootRowKind::Other;
}

// The rows of one list, in its siblings' order, as the boot menu found them.
struct BootRowIn {
    bool seen = false;  // its label was laid out while the menu was open (else not known)
    BootRowKind kind = BootRowKind::Other;
    float y = 0.0f;     // its local y (the layout's slot)
};

struct BootPlanOut {
    bool ok = false;
    const char* why = "";
    std::vector<bool> blanked;  // taken out: blanked and moved off the screen
    std::vector<float> ys;      // each row's y: the kept rows moved up into the free slots
    bool compact = false;       // the ys were changed (every row seen, on even slots)
    int start = -1;             // the Start row, -1 none
    int shown = 0;              // the rows that stay (Start among them)
};

// The boot menu's plan for one list: the rows seen that are neither Start nor kept are taken
// out; the kept ones move up into the free slots when every row of the list was seen and the
// slots are the layout's even ones (a row never seen may be anything: then nothing moves, and
// the blanked rows only leave the screen). The list must hold at least one kept row and one
// that is not: a list of Map's labels is no menu of ours.
inline BootPlanOut PlanBootRows(const std::vector<BootRowIn>& rows, bool collapse) {
    BootPlanOut out;
    const size_t n = rows.size();
    out.blanked.assign(n, false);
    out.ys.resize(n);
    bool allSeen = true;
    std::vector<float> ys;
    std::vector<bool> stays;
    for (size_t i = 0; i < n; ++i) {
        const BootRowIn& r = rows[i];
        out.ys[i] = r.y;
        ys.push_back(r.y);
        allSeen = allSeen && r.seen;
        out.blanked[i] = r.seen && r.kind == BootRowKind::Other;
        stays.push_back(!out.blanked[i]);
        if (r.seen && r.kind != BootRowKind::Other) ++out.shown;
        if (r.seen && r.kind == BootRowKind::Start && out.start < 0) out.start = static_cast<int>(i);
    }
    if (n < 2) {
        out.why = "fewer than 2 rows";
        return out;
    }
    if (out.shown == 0) {
        out.why = "no row of Start, Load Game, Options or Quit Game in it";
        return out;
    }
    out.ok = true;
    if (collapse && allSeen && EvenSlots(ys)) {
        out.ys = CompactYs(ys, stays);
        out.compact = true;
    }
    out.why = out.compact ? "the kept rows moved up" : (allSeen ? "the rows are not on even slots: none moved"
                                                                : "a row was not seen: none moved");
    return out;
}

// The boot menu, once a launch (MainMenuGame.cpp feeds it every image and does what it says).
enum class BootPhase { Waiting, Delay, Opening, Open, Closing, Done };

enum class BootEvent {
    None,
    Armed,          // the first gameplay image after the load: START in `delayMs`
    NotArmed,       // gameplay came, but not after auto-continue's load: nothing this launch
    PlayerOpened,   // the menu came up before the mod's press: the player's own, left alone
    MenuBusy,       // a menu stayed up from the first gameplay image on (kBusyMs): no press
    Pressed,        // START sent (`tries`: this one's number)
    Opened,         // the menu is up (`ms` after the press): the boot menu's session starts
    GaveUp,         // `tries` presses did not open it
    ClosePressed,   // Start picked: the close sent (`tries`: this one's number)
    Closed,         // closed after Start (`ms` after the first close)
    ClosedByPlayer, // closed another way (B, START, or a row of the game's): the session ends
    CloseGaveUp,    // the close did not take: the menu is the game's from here
    Cancelled,      // the title came back first
};

struct BootOut {
    BootEvent event = BootEvent::None;
    bool pressOpen = false;   // send START now
    bool pressClose = false;  // send the close now (START, then B)
    bool session = false;     // the pause menu is the boot menu now: trim it
    int tries = 0;
    uint64_t ms = 0;
};

class BootMachine {
public:
    // Every image. `armed`: auto-continue's load was taken this launch (or "after any");
    // `gameplay`: this image is the gameplay camera's; `menuUp`: the pause menu is open (the
    // game's options pause, else the menu camera); `title`: the title world is loaded;
    // `closeAsked`: the player picked Start.
    BootOut Tick(const BootSettings& s, uint64_t now, bool armed, bool gameplay, bool menuUp, bool title,
                 bool closeAsked) {
        BootOut o;
        auto done = [&](BootEvent e) {
            phase_ = BootPhase::Done;
            o.event = e;
            o.session = false;
            return o;
        };
        switch (phase_) {
            case BootPhase::Waiting:
                if (title || !gameplay) return o;
                if (!armed && !s.afterAny) return done(BootEvent::NotArmed);
                phase_ = BootPhase::Delay;
                at_ = now;
                sawDown_ = !menuUp;
                o.event = BootEvent::Armed;
                return o;
            case BootPhase::Delay:
                if (title) return done(BootEvent::Cancelled);
                // Never a press while a menu is up: START would close it. One that came up
                // after the first gameplay image is the player's; one up since then (a menu
                // of the load's, if any) is waited out.
                if (menuUp && sawDown_) return done(BootEvent::PlayerOpened);
                if (menuUp) return now - at_ >= kBusyMs ? done(BootEvent::MenuBusy) : o;
                if (!sawDown_) at_ = now;  // the delay from when it went
                sawDown_ = true;
                if (now < at_ + s.delayMs) return o;
                return Press(now, &o);
            case BootPhase::Opening:
                if (title) return done(BootEvent::Cancelled);
                if (menuUp) {
                    phase_ = BootPhase::Open;
                    o.event = BootEvent::Opened;
                    o.ms = now - at_;
                    o.session = true;
                    downSince_ = 0;
                    return o;
                }
                if (now - at_ < s.openWaitMs) return o;
                if (tries_ >= s.tries) return done(BootEvent::GaveUp);
                return Press(now, &o);
            case BootPhase::Open:
                if (title) return done(BootEvent::Cancelled);
                o.session = true;
                if (closeAsked) {
                    phase_ = BootPhase::Closing;
                    closeFirst_ = now;
                    closeTries_ = 0;
                    return Close(now, &o);
                }
                if (Down(now, menuUp)) return done(BootEvent::ClosedByPlayer);
                return o;
            case BootPhase::Closing:
                if (title) return done(BootEvent::Cancelled);
                o.session = true;
                if (Down(now, menuUp)) {
                    done(BootEvent::Closed);
                    o.ms = now - closeFirst_;
                    return o;
                }
                // The menu's close plays for about 0.8 s (bout 197): a second press only well after.
                if (!menuUp || now - at_ < kCloseWaitMs) return o;
                if (closeTries_ >= kCloseTries) return done(BootEvent::CloseGaveUp);
                return Close(now, &o);
            case BootPhase::Done:
                return o;
        }
        return o;
    }

    BootPhase Phase() const { return phase_; }
    int CloseTries() const { return closeTries_; }

private:
    BootOut Press(uint64_t now, BootOut* o) {
        phase_ = BootPhase::Opening;
        at_ = now;
        o->pressOpen = true;
        o->tries = ++tries_;
        o->event = BootEvent::Pressed;
        return *o;
    }
    BootOut Close(uint64_t now, BootOut* o) {
        at_ = now;
        downSince_ = 0;
        o->pressClose = true;
        o->tries = ++closeTries_;
        o->event = BootEvent::ClosePressed;
        return *o;
    }
    // The menu gone for kDownMs: closed (a single image between two is not).
    bool Down(uint64_t now, bool menuUp) {
        if (menuUp) {
            downSince_ = 0;
            return false;
        }
        if (!downSince_) downSince_ = now;
        return now - downSince_ >= kDownMs;
    }

    static constexpr uint64_t kDownMs = 300;
    static constexpr uint64_t kCloseWaitMs = 2500;
    static constexpr int kCloseTries = 3;
    static constexpr uint64_t kBusyMs = 10000;
    BootPhase phase_ = BootPhase::Waiting;
    uint64_t at_ = 0;         // the delay's start, or the last press
    uint64_t closeFirst_ = 0;
    uint64_t downSince_ = 0;
    int tries_ = 0;
    int closeTries_ = 0;
    bool sawDown_ = false;  // the menu seen down since the first gameplay image
};

}  // namespace tsv::mainmenu
