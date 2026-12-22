#pragma once

// A developer's one-shot ask through a word in a switch file (the craft bank's probe in economy.txt,
// the follower probe's in followers_probe.txt; docs/MACRO-PROBES.md). Pure: tested by
// tests/craft_bank_selftest.cpp.
//
// The rule: a probe runs once each time its word COMES INTO the file while the game runs. A word
// already there when the game starts asks nothing (a file forgotten in the folder must never start
// a probe on its own), and saving the file again with the word still in it asks nothing either. To
// ask again: take the word out, save, put it back, save.

#include <cstddef>
#include <string>

namespace tsv::probeask {

// The words of a switch file, lower case, '#' to the end of the line left out, one space between.
inline std::string Words(const std::string& text) {
    std::string out;
    bool comment = false;
    for (const char ch : text) {
        if (ch == '\n' || ch == '\r') comment = false;
        if (ch == '#') comment = true;
        const bool gap = comment || static_cast<unsigned char>(ch) <= ' ' || ch == ',' || ch == ';';
        if (gap) {
            if (!out.empty() && out.back() != ' ') out += ' ';
        } else {
            out += ch >= 'A' && ch <= 'Z' ? static_cast<char>(ch - 'A' + 'a') : ch;
        }
    }
    while (!out.empty() && out.back() == ' ') out.pop_back();
    return out;
}

// Whether `word` (lower case) is one of the file's words, whole.
inline bool Has(const std::string& text, const std::string& word) {
    return !word.empty() && (" " + Words(text) + " ").find(" " + word + " ") != std::string::npos;
}

// One word's edge.
class Latch {
public:
    enum class Said { Nothing, Asked, StaleAtStart, TakenOut };
    Said See(bool there) {
        const bool first = !seen_;
        const bool was = there_;
        seen_ = true;
        there_ = there;
        if (first) return there ? Said::StaleAtStart : Said::Nothing;
        if (there == was) return Said::Nothing;
        return there ? Said::Asked : Said::TakenOut;
    }
    bool there() const { return there_; }

private:
    bool seen_ = false;
    bool there_ = false;
};

}  // namespace tsv::probeask
