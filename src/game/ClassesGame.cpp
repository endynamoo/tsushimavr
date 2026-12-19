#include "game/ClassesGame.h"

#include <mutex>
#include <string>

#include "common/Log.h"
#include "core/SwitchFiles.h"

namespace tsv::classes {
namespace {

std::mutex g_mu;
Settings g_settings;           // g_mu
std::string g_text;            // classes.txt as last read ("\x01": none)
bool g_read = false;           // g_mu
Class g_class = Class::None;   // g_mu: the look's class (kept while off, so it comes back with the file)
std::string g_saidWords[2];    // g_mu: the ki and sneak words last logged

// "cost onibi 0.75, gain kill 0.375" from words, one line each.
std::string Joined(const std::string& words) {
    std::string out;
    size_t at = 0;
    while (at < words.size()) {
        size_t end = words.find('\n', at);
        if (end == std::string::npos) end = words.size();
        if (end > at) out += (out.empty() ? "" : ", ") + words.substr(at, end - at);
        at = end + 1;
    }
    return out;
}

void SayWords(int i, const char* file, Class c, const std::string& words) {
    const std::string say = std::string(NameOf(c)) + "|" + Joined(words);
    if (say == g_saidWords[i]) return;
    g_saidWords[i] = say;
    if (words.empty()) return;
    Log("%s: %s sets in %s: %s", kName, NameOf(c), file, Joined(words).c_str());
}

}  // namespace

void ReadSwitch(const std::wstring& dir) {
    bool present = false;
    const std::string text = switches::SwitchText(dir, kSwitchFile, &present);
    const std::string key = present ? text : std::string("\x01");
    std::lock_guard lock(g_mu);
    if (g_read && key == g_text) return;
    const bool wasOn = g_read && g_settings.on;
    g_read = true;
    g_text = key;
    g_settings = Parse(present, text);
    const Settings& s = g_settings;
    Log("%s: classes.txt %s: %s; school cost x%.2f, power x%.2f, other schools x%.2f; passives %s; a class %s%s%s",
        kName, present ? "read" : "not there", s.on ? "ON" : "off (no Class row, no class effects)",
        static_cast<double>(s.cost), static_cast<double>(s.power), static_cast<double>(s.other),
        s.passive ? "on" : "off", s.look ? "sets the look and voice" : "leaves the look and voice alone",
        s.unknown ? "; not understood: " : "", s.unknown ? s.firstBad.c_str() : "");
    if (s.on && g_class != Class::None) {
        Log("%s: %s %s: %s", kName, wasOn ? "the class stays" : "the class comes back:", NameOf(g_class),
            Summary(g_class, s).c_str());
    }
}

bool On() {
    std::lock_guard lock(g_mu);
    return g_settings.on;
}

Settings SettingsNow() {
    std::lock_guard lock(g_mu);
    return g_settings;
}

void Set(Class c) {
    std::lock_guard lock(g_mu);
    if (c == g_class) return;
    const Class was = g_class;
    g_class = c;
    if (!g_settings.on) {
        Log("%s: the look's class is %s (was %s): classes.txt is off, so it does nothing", kName, NameOf(c), NameOf(was));
        return;
    }
    const ClassInfo& info = InfoOf(c);
    Log("%s: the class is now %s%s%s%s%s%s (was %s): %s", kName, NameOf(c), c == Class::None ? "" : " (",
        info.kanji, c == Class::None ? "" : ", ", c == Class::None ? "" : jutsu::SchoolOf(info.school).name,
        c == Class::None ? "" : ")", NameOf(was), Summary(c, g_settings).c_str());
}

Class Now() {
    std::lock_guard lock(g_mu);
    return g_settings.on ? g_class : Class::None;
}

float PowerFor(jutsu::Spell spell) {
    std::lock_guard lock(g_mu);
    return classes::PowerFor(g_settings.on ? g_class : Class::None, g_settings, spell);
}

std::string KiWords(const std::string& textSoFar) {
    std::lock_guard lock(g_mu);
    const Class c = g_settings.on ? g_class : Class::None;
    const std::string words = c == Class::None ? std::string() : classes::KiWords(c, g_settings, ki::Parse(textSoFar));
    SayWords(0, "ki.txt", c, words);
    return words;
}

std::string SneakWords(const std::string& textSoFar) {
    std::lock_guard lock(g_mu);
    const Class c = g_settings.on ? g_class : Class::None;
    const std::string words =
        c == Class::None ? std::string() : classes::SneakWords(c, g_settings, sneak::Parse(textSoFar));
    SayWords(1, "sneak.txt", c, words);
    return words;
}

}  // namespace tsv::classes
