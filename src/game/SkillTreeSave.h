#pragma once

// The skill tree's files (SkillTree.h has the text): tsushimavr_skills.json in the game folder and
// one <slot>.skills.json per game save slot beside the player's saves. Never the game's own save.
//
//   written   whole or not at all (Equipment.h WriteAtomic), the sound record that was there kept as
//             <file>.bak first; a text that would not read back is never written
//   read      strictly (FromJson). A damaged file is set aside as <file>.bad (never overwritten
//             unseen, never half used) and <file>.bak is read in its place.
//
// No game or Windows code: tests/skill_tree_selftest.cpp runs it on real files. SkillTreeGame.cpp
// is the game's side.

#include <filesystem>
#include <string>

#include "game/Equipment.h"
#include "game/SkillTree.h"

namespace tsv::skills {

inline std::filesystem::path Beside(const std::filesystem::path& path, const char* ext) {
    std::filesystem::path p = path;
    p += ext;
    return p;
}

enum class ReadHow : uint8_t {
    None,     // no file (and no backup)
    Whole,    // the file
    Backup,   // the file damaged or gone: its backup
    Damaged,  // damaged, and no sound backup: nothing read
};

inline const char* ReadHowName(ReadHow h) {
    switch (h) {
        case ReadHow::None: return "no record";
        case ReadHow::Whole: return "read";
        case ReadHow::Backup: return "read from its backup";
        case ReadHow::Damaged: return "DAMAGED, and no sound backup";
    }
    return "?";
}

// Reads a record. `*out` is changed only for Whole and Backup; `*error` says what was wrong with a
// damaged file (which is then at <file>.bad).
inline ReadHow ReadRecord(const std::filesystem::path& path, State* out, std::string* error) {
    std::string text;
    const bool there = equipment::ReadText(path, &text);
    if (there && FromJson(text, out, error)) return ReadHow::Whole;
    if (there) {
        std::error_code ec;
        std::filesystem::copy_file(path, Beside(path, ".bad"), std::filesystem::copy_options::overwrite_existing, ec);
    }
    std::string ignored;
    if (equipment::ReadText(Beside(path, ".bak"), &text) && FromJson(text, out, &ignored)) return ReadHow::Backup;
    return there ? ReadHow::Damaged : ReadHow::None;
}

// Writes a record: the sound one that is there to <file>.bak first (a damaged one to <file>.bad).
// False, with nothing changed at `path`, when the text is not sound or a file would not be written.
inline bool WriteRecord(const std::filesystem::path& path, const std::string& text, std::string* error) {
    State parsed;
    if (!FromJson(text, &parsed, error)) return false;
    std::string now;
    if (equipment::ReadText(path, &now)) {
        if (now == text) return true;
        std::string damaged;
        const bool sound = FromJson(now, &parsed, &damaged);
        if (!equipment::WriteAtomic(Beside(path, sound ? ".bak" : ".bad"), now, error)) {
            if (error) *error = "the backup: " + *error;
            return false;
        }
    }
    return equipment::WriteAtomic(path, text, error);
}

}  // namespace tsv::skills
