#pragma once

// The launcher's choices for one run (2026-12-09, the owner: "the launcher should just change
// the mod settings for that run", and only with its developer mode on). The launcher in
// developer mode writes kRunFile just before it starts the game; the mod reads it once at its
// start, takes it away, and applies it over its own switch files for that run only. A start
// without the launcher (or with developer mode off) has no such file: the mod's own files.
//
// One line a switch: "<file> on" or "<file> off" ('#' starts a note). Only the switches the
// mod reads through Find() take it; more_enemies.txt is the first (CameraProbe.cpp).
// No game or Windows code here, so it can be tested on its own (launcher_selftest).

#include <string>
#include <vector>

namespace tsv::runoverride {

inline constexpr const wchar_t* kRunFile = L"launcher_run.txt";

enum class Say { None, On, Off };

struct Line {
    std::string file;
    Say say = Say::None;
};

inline std::vector<Line> Parse(const std::string& text) {
    std::vector<Line> out;
    size_t start = 0;
    while (start < text.size()) {
        size_t end = text.find('\n', start);
        if (end == std::string::npos) end = text.size();
        std::string line = text.substr(start, end - start);
        start = end + 1;
        const size_t note = line.find('#');
        if (note != std::string::npos) line.resize(note);
        const auto space = [](char c) { return c == ' ' || c == '\t' || c == '\r'; };
        size_t a = 0;
        while (a < line.size() && space(line[a])) ++a;
        size_t b = a;
        while (b < line.size() && !space(line[b])) ++b;
        size_t c = b;
        while (c < line.size() && space(line[c])) ++c;
        size_t d = c;
        while (d < line.size() && !space(line[d])) ++d;
        if (a == b || c == d) continue;
        const std::string word = line.substr(c, d - c);
        Line l;
        l.file = line.substr(a, b - a);
        l.say = word == "on" ? Say::On : (word == "off" ? Say::Off : Say::None);
        if (l.say != Say::None) out.push_back(l);
    }
    return out;
}

// What the run says for `file` (the last line for it wins).
inline Say Find(const std::vector<Line>& lines, const std::string& file) {
    Say say = Say::None;
    for (const Line& l : lines) {
        if (l.file == file) say = l.say;
    }
    return say;
}

inline std::string Text(const std::vector<Line>& lines) {
    std::string out = "# TsushimaVR launcher (developer mode): for this run only; the mod takes it away\n";
    for (const Line& l : lines) {
        if (l.say == Say::None) continue;
        out += l.file + (l.say == Say::On ? " on\n" : " off\n");
    }
    return out;
}

inline const char* Name(Say say) { return say == Say::On ? "on" : (say == Say::Off ? "off" : "none"); }

}  // namespace tsv::runoverride
