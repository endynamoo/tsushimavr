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
    bool log = true;  // every label seen in the menu, once a menu, with what was done to it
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
// Iki Island and New Game+ are blanked. Load Game and Quit Game are kept. Options is drawn at
// 70% (it cannot be moved to a corner here: see the doc).
inline Settings Defaults() {
    Settings s;
    s.rules.push_back({"Continue", Action::Rename, "Start", 1.0f, ""});
    s.rules.push_back({"New Game", Action::Rename, "Start", 1.0f, "Continue"});
    s.rules.push_back({"Legends", Action::Hide, "", 1.0f, ""});
    s.rules.push_back({"Enter Legends Mode", Action::Hide, "", 1.0f, ""});
    s.rules.push_back({"Iki Island", Action::Hide, "", 1.0f, ""});
    s.rules.push_back({"New Game+", Action::Hide, "", 1.0f, ""});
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

}  // namespace tsv::mainmenu
