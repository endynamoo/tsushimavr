#pragma once

// The mod's own save folder (docs/MOD-SAVE.md; the owner, 2026-12-09: "put our save in a
// different location so we don't overwrite the default save ... in the root game folder ...
// 'TsushimaVR Save' ... Make it a toggle: carry your save over, or start a brand new blank
// save").
//
// The game builds its save root once at boot (NxSave's init, +0x472A90): Documents\Ghost of
// Tsushima DIRECTOR'S CUT\<steam id>\. With save.txt's `carry` (the default, and no file) or
// `fresh`, the mod sends that root to <game folder>\TsushimaVR Save\<steam id>\ instead;
// `original` (or `off`) leaves the game's own. The first time the mod folder has no save
// slots: `carry` copies the original folder's .sav files into it (never over a file that is
// there; the originals are only read), `fresh` copies only user.sav (the game's options) and
// leaves the rest empty, so that the game starts a new game.
//
// No game or Windows code here, so it can be tested on its own (mod_save_selftest); the
// launcher reads save.txt with the same Parse.

#include <cctype>
#include <cwctype>
#include <filesystem>
#include <string>
#include <system_error>
#include <vector>

namespace tsv::modsave {

inline constexpr const wchar_t* kSaveFile = L"save.txt";
// In the game folder; one folder per player (the Steam id) inside it, as the game's own.
inline constexpr const wchar_t* kFolderName = L"TsushimaVR Save";
// The game's folder in Documents (its version info's product name, +0x427730).
inline constexpr const wchar_t* kGameFolderName = L"Ghost of Tsushima DIRECTOR'S CUT";
// The game's options (not progress): `fresh` takes it along, so a new game keeps them.
inline constexpr const wchar_t* kOptionsFile = L"user.sav";

enum class Where { Mod, Original };
enum class Start { Carry, Fresh };

struct Settings {
    Where where = Where::Mod;
    Start start = Start::Carry;
    int unknown = 0;  // words not understood (logged)
};

// save.txt's words, any case, any order: `carry` (the default), `fresh`, `original` or `off`
// (the game's own folder), `mod` (the mod's folder; with no carry or fresh, carry). No file,
// or an empty one, is the default: the mod's folder, carried over.
inline Settings Parse(const std::string& text) {
    Settings s;
    std::string word;
    auto take = [&] {
        if (word.empty()) return;
        if (word == "carry" || word == "mod") {
            if (word == "carry") s.start = Start::Carry;
        } else if (word == "fresh" || word == "new") {
            s.start = Start::Fresh;
        } else if (word == "original" || word == "off" || word == "game") {
            s.where = Where::Original;
        } else if (word[0] != '#') {
            ++s.unknown;
        }
        word.clear();
    };
    bool comment = false;
    for (const char c : text) {
        if (c == '\n' || c == '\r') {
            take();
            comment = false;
            continue;
        }
        if (comment) continue;
        if (c == '#') {
            take();
            comment = true;
            continue;
        }
        if (c == ' ' || c == '\t' || c == ',') {
            take();
            continue;
        }
        word += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    take();
    return s;
}

// The three choices the launcher and the menu offer, in their order.
enum class Choice { Carry, Fresh, Original };

inline Choice ChoiceOf(const Settings& s) {
    if (s.where == Where::Original) return Choice::Original;
    return s.start == Start::Fresh ? Choice::Fresh : Choice::Carry;
}

// save.txt's text for a choice (written by the launcher, or the menu through ChooseSave).
inline const char* ChoiceText(Choice c) {
    switch (c) {
        case Choice::Fresh: return "fresh\n";
        case Choice::Original: return "original\n";
        default: return "carry\n";
    }
}

inline const wchar_t* ChoiceLabel(Choice c) {
    switch (c) {
        case Choice::Fresh: return L"Start fresh";
        case Choice::Original: return L"Use my original save";
        default: return L"Carry my save over";
    }
}

inline const char* ChoiceName(Choice c) {
    switch (c) {
        case Choice::Fresh: return "fresh";
        case Choice::Original: return "original";
        default: return "carry";
    }
}

// --- Paths --------------------------------------------------------------------------------

// A path as compared: lower case, '/' as '\', no doubled slashes, one '\' at the end.
inline std::wstring Normal(const std::wstring& path) {
    std::wstring out;
    out.reserve(path.size() + 1);
    for (wchar_t c : path) {
        if (c == L'/') c = L'\\';
        if (c == L'\\' && !out.empty() && out.back() == L'\\' && out.size() > 1) continue;
        out += static_cast<wchar_t>(std::towlower(c));
    }
    if (!out.empty() && out.back() != L'\\') out += L'\\';
    return out;
}

// `dir` with one '\' at the end, as it was written otherwise.
inline std::wstring WithSlash(std::wstring dir) {
    for (wchar_t& c : dir) {
        if (c == L'/') c = L'\\';
    }
    if (!dir.empty() && dir.back() != L'\\') dir += L'\\';
    return dir;
}

// The game's save root (`root`, as NxSave built it) moved from `originalBase` (Documents\Ghost
// of Tsushima DIRECTOR'S CUT\) to `modBase` (<game>\TsushimaVR Save\): only when `root` is
// the original base and one folder in it (the player's: the Steam id), whatever its case and
// slashes. `out` gets modBase + that folder + '\', `player` the folder's name. Anything else
// (another folder, a deeper path, the game's "Saves\" fallback without Steam) is left alone.
inline bool Redirect(const std::wstring& root, const std::wstring& originalBase, const std::wstring& modBase,
                     std::wstring* out, std::wstring* player = nullptr) {
    if (root.empty() || originalBase.empty() || modBase.empty()) return false;
    const std::wstring base = Normal(originalBase);
    const std::wstring path = Normal(root);
    if (path.size() <= base.size() || path.compare(0, base.size(), base) != 0) return false;
    // The rest: one folder name, then the '\' Normal put at the end.
    const size_t restAt = base.size();
    const size_t slash = path.find(L'\\', restAt);
    if (slash != path.size() - 1) return false;
    // The name as the game wrote it (its case), from the same place in `root`: Normal only
    // drops doubled slashes, which a name has none of, so count from the end.
    std::wstring name;
    {
        std::wstring trimmed = WithSlash(root);
        trimmed.pop_back();
        const size_t at = trimmed.find_last_of(L'\\');
        name = at == std::wstring::npos ? trimmed : trimmed.substr(at + 1);
    }
    if (name.empty() || name == L"." || name == L"..") return false;
    if (out) *out = WithSlash(modBase) + name + L"\\";
    if (player) *player = name;
    return true;
}

// --- The first run ------------------------------------------------------------------------

inline bool EndsWithSav(const std::wstring& name) {
    if (name.size() < 4) return false;
    std::wstring tail = name.substr(name.size() - 4);
    for (wchar_t& c : tail) c = static_cast<wchar_t>(std::towlower(c));
    return tail == L".sav";
}

inline bool SameName(const std::wstring& a, const std::wstring& b) { return Normal(a) == Normal(b); }

// A save slot or the player's own copy of one: any .sav but the options (user.sav).
inline bool IsGameSave(const std::wstring& name) { return EndsWithSav(name) && !SameName(name, kOptionsFile); }

inline bool HasGameSaves(const std::vector<std::wstring>& names) {
    for (const std::wstring& n : names) {
        if (IsGameSave(n)) return true;
    }
    return false;
}

enum class FirstRun {
    Existing,  // the mod folder has saves: played as it is
    Carry,     // empty: the original saves copied in
    Fresh,     // empty, `fresh`: a new game (the options copied in)
    Nothing,   // empty, `carry`, but the original folder has no saves: a new game
};

inline const char* FirstRunName(FirstRun f) {
    switch (f) {
        case FirstRun::Existing: return "existing";
        case FirstRun::Carry: return "carry";
        case FirstRun::Fresh: return "fresh";
        default: return "nothing to carry";
    }
}

inline FirstRun Decide(const std::vector<std::wstring>& modFiles, const std::vector<std::wstring>& originalFiles,
                       Start start) {
    if (HasGameSaves(modFiles)) return FirstRun::Existing;
    if (start == Start::Fresh) return FirstRun::Fresh;
    return HasGameSaves(originalFiles) ? FirstRun::Carry : FirstRun::Nothing;
}

// The files to copy from the original folder for `f`: .sav files only (not Steam's
// steam_autocloud.vdf), `fresh` only user.sav, never one the mod folder already has.
inline std::vector<std::wstring> ToCopy(const std::vector<std::wstring>& originalFiles,
                                        const std::vector<std::wstring>& modFiles, FirstRun f) {
    std::vector<std::wstring> out;
    if (f == FirstRun::Existing) return out;
    for (const std::wstring& name : originalFiles) {
        if (!EndsWithSav(name)) continue;
        if (f != FirstRun::Carry && !SameName(name, kOptionsFile)) continue;
        bool there = false;
        for (const std::wstring& m : modFiles) there = there || SameName(m, name);
        if (!there) out.push_back(name);
    }
    return out;
}

// The files (not folders) in `dir`; empty when it is not there.
inline std::vector<std::wstring> FilesIn(const std::wstring& dir) {
    std::vector<std::wstring> out;
    std::error_code ec;
    for (std::filesystem::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec)) {
        std::error_code fileEc;
        if (it->is_regular_file(fileEc)) out.push_back(it->path().filename().wstring());
    }
    return out;
}

struct CopyResult {
    FirstRun firstRun = FirstRun::Existing;
    int copied = 0;
    int kept = 0;    // there by the copy's time (made meanwhile): skipped, not copied over
    int failed = 0;
    bool folderMade = true;
};

// The first run's work, from `original` (only read) into `mod` (made when missing). A file
// already in `mod` is never written.
inline CopyResult FirstRunCopy(const std::wstring& original, const std::wstring& mod, Start start) {
    CopyResult r;
    std::error_code ec;
    std::filesystem::create_directories(mod, ec);
    if (ec && !std::filesystem::is_directory(mod, ec)) {
        r.folderMade = false;
        return r;
    }
    const std::vector<std::wstring> modFiles = FilesIn(mod);
    const std::vector<std::wstring> originalFiles = FilesIn(original);
    r.firstRun = Decide(modFiles, originalFiles, start);
    if (r.firstRun == FirstRun::Existing) return r;
    for (const std::wstring& name : ToCopy(originalFiles, modFiles, r.firstRun)) {
        std::error_code copyEc;
        const bool ok = std::filesystem::copy_file(WithSlash(original) + name, WithSlash(mod) + name,
                                                   std::filesystem::copy_options::skip_existing, copyEc);
        if (ok && !copyEc) ++r.copied;
        else if (copyEc) ++r.failed;
        else ++r.kept;  // appeared meanwhile: skipped, not overwritten
    }
    return r;
}

}  // namespace tsv::modsave
