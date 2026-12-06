#pragma once

#include <cctype>
#include <cstdint>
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
// stays, see the doc), a label drawn smaller. This header is the pure part: the settings, the
// label rules and what is done to one label. MainMenuGame.cpp has the hook.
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
// Iki Island, New Game+, Sign in to PlayStation and Play Credits are blanked. Load Game and Quit Game are kept. Options is drawn at
// 70% (it cannot be moved to a corner here: see the doc).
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
        } else if (word == "DEFAULTS") {
            ok = Key(rest) == "OFF" || Key(rest) == "ON";
            if (ok) s.rules = Key(rest) == "OFF" ? std::vector<Rule>{} : Defaults().rules;
        } else if (word == "LOG") {
            ok = rest == "0" || rest == "1";
            if (ok) s.log = rest == "1";
        } else if (word == "PROBE") {
            ok = rest.empty() || rest == "0" || rest == "1";
            if (ok) s.probe = rest != "0";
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

struct AutoSettings {
    uint64_t delayMs = 2500;  // after Continue is first laid out: the menu's intro has played
    int presses = 2;          // tries while still on the title (the first may come too early)
    uint64_t gapMs = 3000;    // between tries
    ConfirmKey key = ConfirmKey::Enter;  // flat; in VR the virtual pad's A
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
// "gap 3" (s, 1 to 20), "key enter|space|e"; '#' starts a comment. `bad` counts the lines not
// understood.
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
inline AutoStep AutoNext(const AutoSettings& s, AutoState* st, uint64_t now, bool inTitle,
                         bool gameplaySeen, uint64_t lastInput) {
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

}  // namespace tsv::mainmenu
