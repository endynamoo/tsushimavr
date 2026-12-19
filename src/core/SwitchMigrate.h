#pragma once

// Switch files brought up to date after an update (2026-12-15). The mod writes its shipped
// defaults (core/ShippedDefaults.h) once a folder and never again, so a player who installed an
// older version keeps the older text: the owner's oni.txt was the 2026-12-10 text without
// `masks` (no Oni masks), his hand_signs.txt the seven-spell table (no Kanashibari).
//
// At the mod's start, for each shipped switch file that is there (a file set aside as
// <name>.txt.off is not, and stays as it is):
// - its text is exactly a text the mod shipped before (core/ShippedHistory.h, from the git
//   history; lines compared with no \r, no spaces at either end, no empty lines): the player
//   never changed it, so today's text replaces it (Replaced);
// - it is a past shipped text with only values changed (the same words, in any order; a line
//   that starts with a number is a value by its place): the player's values are kept and the
//   words today's text has that the file lacks are added at its end (Merged; Tuned when today
//   adds nothing);
// - anything else is the player's own and is left alone (Custom).
// A line of today's that would get in the way of the player's own is not added (Fits: hand_signs.txt's
// spells, JutsuArts.h SignLineFits).
// A file changed is backed up first as <name>.bak-<date> (never written over: -2, -3...). Each
// file is looked at once per text of today's: tsushimavr_migrated.txt keeps "<name> <hash>", so a
// player who changes a file back after a migration keeps that until the default changes again.
// save.txt is never migrated (where the game's saves go is the player's choice). Nothing here
// reads or writes the game's save.
//
// hand_signs.txt's own read-time migration (game/HandSigns.h Migrated) stays: it also covers a
// file this one leaves alone. No Windows code here (switch_migrate_selftest).

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <set>
#include <string>
#include <system_error>
#include <vector>

#include "core/ShippedDefaults.h"
#include "core/ShippedHistory.h"

namespace tsv::migrate {

inline constexpr const wchar_t* kLedgerFile = L"tsushimavr_migrated.txt";

enum class Outcome { Current, Replaced, Merged, Tuned, Custom };

inline const char* Name(Outcome o) {
    switch (o) {
        case Outcome::Current: return "current";
        case Outcome::Replaced: return "replaced";
        case Outcome::Merged: return "merged";
        case Outcome::Tuned: return "tuned";
        case Outcome::Custom: return "custom";
    }
    return "?";
}

struct Result {
    Outcome outcome = Outcome::Custom;
    std::string text;                // the file's new text (Replaced, Merged)
    std::vector<std::string> added;  // the lines added (Merged)
};

// The text's lines with no \r, no spaces at either end and no empty lines.
inline std::vector<std::string> Lines(const std::string& text) {
    std::vector<std::string> out;
    std::string line;
    auto flush = [&]() {
        size_t a = 0, b = line.size();
        while (a < b && (line[a] == ' ' || line[a] == '\t' || line[a] == '\r')) ++a;
        while (b > a && (line[b - 1] == ' ' || line[b - 1] == '\t' || line[b - 1] == '\r')) --b;
        if (b > a) out.push_back(line.substr(a, b - a));
        line.clear();
    };
    for (char c : text) {
        if (c == '\n') flush();
        else line += c;
    }
    flush();
    return out;
}

inline std::vector<std::string> Tokens(const std::string& line) {
    std::vector<std::string> out;
    std::string tok;
    for (char c : line) {
        if (c == ' ' || c == '\t') {
            if (!tok.empty()) out.push_back(tok);
            tok.clear();
        } else {
            tok += c;
        }
    }
    if (!tok.empty()) out.push_back(tok);
    return out;
}

inline bool Numeric(const std::string& tok) {
    if (tok.empty()) return false;
    size_t i = (tok[0] == '-' || tok[0] == '+') ? 1 : 0;
    if (i < tok.size() && tok[i] == '.') ++i;
    return i < tok.size() && tok[i] >= '0' && tok[i] <= '9';
}

inline bool Comment(const std::string& line) { return !line.empty() && line[0] == '#'; }

// The first words that start more than one line of `lines`.
inline void AddRepeated(const std::vector<std::string>& lines, std::set<std::string>& out) {
    std::map<std::string, int> count;
    for (const std::string& l : lines) {
        if (Comment(l)) continue;
        const auto t = Tokens(l);
        if (!t.empty() && !Numeric(t[0]) && ++count[t[0]] > 1) out.insert(t[0]);
    }
}

// Each line's word (comments left out): its first word; the first two when the first starts
// more than one line (`spell ghost_host`, `looks mongols_...`); `#<n>` for a line that starts
// with a number (a value by its place: `48 24 12 size 3`).
inline std::vector<std::string> Keys(const std::vector<std::string>& lines, const std::set<std::string>& repeated) {
    std::vector<std::string> out;
    int n = 0;
    for (const std::string& l : lines) {
        if (Comment(l)) continue;
        const auto t = Tokens(l);
        if (t.empty()) continue;
        if (Numeric(t[0])) out.push_back("#" + std::to_string(n));
        else if (repeated.count(t[0]) && t.size() > 1) out.push_back(t[0] + " " + t[1]);
        else out.push_back(t[0]);
        ++n;
    }
    return out;
}

// Whether today's `line` may be added to the player's text (a file whose lines can clash).
using Fits = bool (*)(const std::string& player, const std::string& line);

// What to do with a player's file: `today` is today's shipped text, `past` every text shipped
// for it (today's may be among them). `fits`: which of today's new lines may be added (nullptr: all).
inline Result Decide(const std::string& player, const std::string& today, const std::vector<std::string>& past,
                     Fits fits = nullptr) {
    Result r;
    const auto P = Lines(player);
    const auto T = Lines(today);
    if (P == T) {
        r.outcome = Outcome::Current;
        return r;
    }
    for (const std::string& p : past) {
        if (Lines(p) == P) {
            r.outcome = Outcome::Replaced;
            r.text = today;
            return r;
        }
    }
    for (const std::string& p : past) {
        const auto Q = Lines(p);
        std::set<std::string> repeated;
        AddRepeated(P, repeated);
        AddRepeated(Q, repeated);
        AddRepeated(T, repeated);
        auto kp = Keys(P, repeated);
        auto kq = Keys(Q, repeated);
        std::sort(kp.begin(), kp.end());
        std::sort(kq.begin(), kq.end());
        if (kp != kq) continue;
        // The player's file is this past text with only values changed.
        const std::set<std::string> have(kp.begin(), kp.end());
        std::set<std::string> taken;
        const auto kt = Keys(T, repeated);
        size_t k = 0;
        for (const std::string& line : T) {
            if (Comment(line) || Tokens(line).empty()) continue;
            const std::string& key = kt[k++];
            if (key[0] == '#') continue;  // a value by its place is the player's
            if (have.count(key) || (fits && !fits(player, line))) continue;
            if (taken.insert(key).second) r.added.push_back(line);
        }
        if (r.added.empty()) {
            r.outcome = Outcome::Tuned;
            return r;
        }
        r.outcome = Outcome::Merged;
        r.text = player;
        if (!r.text.empty() && r.text.back() != '\n') r.text += (r.text.find("\r\n") != std::string::npos) ? "\r\n" : "\n";
        for (const std::string& line : r.added) r.text += line + "\n";
        return r;
    }
    r.outcome = Outcome::Custom;
    return r;
}

// Every text shipped for `file` (core/ShippedHistory.h).
inline std::vector<std::string> PastTexts(const std::string& file) {
    std::vector<std::string> out;
    for (size_t i = 0; i < shipped::kPastCount; ++i) {
        if (shipped::Narrow(shipped::kPast[i].file) == file) out.push_back(shipped::kPast[i].text);
    }
    return out;
}

// FNV-1a of the text's lines (so line endings and spaces do not count).
inline uint32_t Hash(const std::string& text) {
    uint32_t h = 2166136261u;
    for (const std::string& l : Lines(text)) {
        for (char c : l + "\n") {
            h ^= static_cast<uint8_t>(c);
            h *= 16777619u;
        }
    }
    return h;
}

inline std::string HashText(const std::string& text) {
    char buf[16];
    std::snprintf(buf, sizeof(buf), "%08x", static_cast<unsigned>(Hash(text)));
    return buf;
}

// The ledger's "<name> <hash>" lines.
inline std::map<std::string, std::string> ParseLedger(const std::string& text) {
    std::map<std::string, std::string> out;
    for (const std::string& l : Lines(text)) {
        const auto t = Tokens(l);
        if (t.size() >= 2) out[t[0]] = t[1];
    }
    return out;
}

inline std::string LedgerText(const std::map<std::string, std::string>& ledger) {
    std::string out = "# The mod's switch-file migration (core/SwitchMigrate.h): each file looked at, by today's default.\n";
    for (const auto& [name, hash] : ledger) out += name + " " + hash + "\n";
    return out;
}

struct Report {
    std::string name;
    Outcome outcome = Outcome::Current;
    std::string backup;              // Replaced, Merged: the backup's name
    std::vector<std::string> added;  // Merged
    bool failed = false;             // the backup or the write failed: left as it was
};

inline bool Exists(const std::wstring& path) {
    std::error_code ec;
    return std::filesystem::exists(std::filesystem::path(path), ec);
}

inline bool WriteAll(const std::wstring& path, const std::string& text) {
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    out << text;
    out.flush();
    return static_cast<bool>(out);
}

// Writes `text` over `path` through a temporary file, so a failed write leaves the old file.
inline bool Replace(const std::wstring& path, const std::string& text) {
    const std::wstring tmp = path + L".migrate.tmp";
    if (!WriteAll(tmp, text)) {
        std::error_code ec;
        std::filesystem::remove(tmp, ec);
        return false;
    }
    std::error_code ec;
    std::filesystem::rename(tmp, path, ec);
    if (ec) std::filesystem::remove(tmp, ec);
    return !ec;
}

// The mod's start: migrates the shipped switch files in `dir` (ending in a slash). `date` names
// the backups (YYYYMMDD). `signs`: hand_signs.txt's Fits. Returns one report per file looked at this
// start.
inline std::vector<Report> Apply(const std::wstring& dir, const std::string& date, Fits signs = nullptr) {
    std::vector<Report> reports;
    const std::string ledgerBefore = shipped::ReadAll(dir + kLedgerFile);
    std::map<std::string, std::string> ledger = ParseLedger(ledgerBefore);
    for (const shipped::Default& d : shipped::All()) {
        const std::string name = shipped::Narrow(d.file);
        if (name == "save.txt") continue;  // the player's choice of where the saves are
        bool there = false;
        const std::string player = shipped::ReadAll(dir + d.file, &there);
        if (!there) continue;  // not there, or set aside as .off: left as it is
        const std::string hash = HashText(d.text);
        const auto seen = ledger.find(name);
        if (seen != ledger.end() && seen->second == hash) continue;
        Report rep;
        rep.name = name;
        const Result r = Decide(player, d.text, PastTexts(name), name == "hand_signs.txt" ? signs : nullptr);
        rep.outcome = r.outcome;
        rep.added = r.added;
        if (r.outcome == Outcome::Replaced || r.outcome == Outcome::Merged) {
            std::string backup = name + ".bak-" + date;
            for (int n = 2; Exists(dir + std::wstring(backup.begin(), backup.end())) && n < 100; ++n) {
                backup = name + ".bak-" + date + "-" + std::to_string(n);
            }
            const std::wstring backupPath = dir + std::wstring(backup.begin(), backup.end());
            if (!WriteAll(backupPath, player) || !Replace(dir + d.file, r.text)) {
                rep.failed = true;
                reports.push_back(rep);
                continue;  // not in the ledger: tried again next start
            }
            rep.backup = backup;
        }
        ledger[name] = hash;
        reports.push_back(rep);
    }
    const std::string ledgerAfter = LedgerText(ledger);
    if (!reports.empty() && ledgerAfter != ledgerBefore) WriteAll(dir + kLedgerFile, ledgerAfter);
    return reports;
}

// One log line for a report (Current: none).
inline std::string LogLine(const Report& r) {
    if (r.failed) return "settings: migrate " + r.name + ": could not back it up or write it; left as it was";
    switch (r.outcome) {
        case Outcome::Replaced:
            return "settings: migrate " + r.name + ": an older shipped default, replaced by today's (backup " + r.backup + ")";
        case Outcome::Merged: {
            std::string words;
            for (const std::string& a : r.added) words += (words.empty() ? "" : ", ") + a;
            return "settings: migrate " + r.name + ": the player's values kept, today's new words added: " + words +
                   " (backup " + r.backup + ")";
        }
        case Outcome::Tuned:
            return "settings: migrate " + r.name + ": the player's values on a shipped default, nothing new to add; left as it is";
        case Outcome::Custom:
            return "settings: migrate " + r.name + ": the player's own text; left as it is";
        case Outcome::Current: break;
    }
    return {};
}

}  // namespace tsv::migrate
