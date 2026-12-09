#pragma once

// The one reader of the mod's switch files (2026-12-09). Every "<name>.txt in the game folder
// turns it on / holds its numbers" read goes through here, so the launcher's developer-mode
// choices for one run (launcher_run.txt, core/RunOverride.h) apply to all of them the same
// way: the run override first, then the mod's own file. The launcher never writes these files.
//
//   SwitchOn(dir, name)    the file is there, or the run says "on" (never if it says "off")
//   SwitchText(dir, name)  the file's text; empty if the run says "off" (or there is no file)
//   ...At(path)           the same for a helper given the whole path (dir + name)
//   Stream(dir, name)      a drop-in for std::ifstream(dir + name): false when the switch is
//                          off, empty but true when the run says "on" and there is no file
//
// launcher_run.txt is read from the first directory asked about (the mod's folder), once, and
// taken away (Load). Header only and no Windows code, so any selftest can use it (switch_files
// in launcher_selftest); SetRunForTest is the seam.

#include <atomic>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <mutex>
#include <sstream>
#include <string>
#include <system_error>
#include <vector>

#include "core/RunOverride.h"

namespace tsv::switches {

struct RunState {
    std::mutex mutex;
    std::atomic<bool> loaded{false};
    bool fromFile = false;  // launcher_run.txt was there
    std::wstring dir;
    std::vector<runoverride::Line> lines;
};

inline RunState& Run() {
    static RunState state;
    return state;
}

inline std::string NarrowName(const std::wstring& name) {
    std::string out;
    out.reserve(name.size());
    for (wchar_t c : name) out += static_cast<char>(c);
    return out;
}

inline bool Exists(const std::wstring& path) {
    std::error_code ec;
    return std::filesystem::exists(std::filesystem::path(path), ec);
}

inline std::string ReadFile(const std::wstring& path, bool* there) {
    std::ifstream file(path, std::ios::binary);
    if (there) *there = static_cast<bool>(file);
    return file ? std::string(std::istreambuf_iterator<char>(file), {}) : std::string();
}

// Reads `dir` + launcher_run.txt once (the first call wins) and takes it away. The lines for
// this run; empty without the launcher's developer mode.
inline const std::vector<runoverride::Line>& Load(const std::wstring& dir) {
    RunState& run = Run();
    if (!run.loaded.load(std::memory_order_acquire)) {
        std::lock_guard<std::mutex> lock(run.mutex);
        if (!run.loaded.load(std::memory_order_relaxed)) {
            const std::wstring path = dir + runoverride::kRunFile;
            bool there = false;
            const std::string text = ReadFile(path, &there);
            if (there) {
                run.lines = runoverride::Parse(text);
                std::error_code ec;
                std::filesystem::remove(std::filesystem::path(path), ec);
            }
            run.fromFile = there;
            run.dir = dir;
            run.loaded.store(true, std::memory_order_release);
        }
    }
    return run.lines;
}

// The test seam: these lines for the run, as if launcher_run.txt had said them.
inline void SetRunForTest(const std::vector<runoverride::Line>& lines, const std::wstring& dir = L"") {
    RunState& run = Run();
    std::lock_guard<std::mutex> lock(run.mutex);
    run.lines = lines;
    run.fromFile = !lines.empty();
    run.dir = dir;
    run.loaded.store(true, std::memory_order_release);
}

// What the run says for `name` (None: the mod's own file decides).
inline runoverride::Say Override(const std::wstring& dir, const std::wstring& name) {
    return runoverride::Find(Load(dir), NarrowName(name));
}

inline bool SwitchOn(const std::wstring& dir, const std::wstring& name) {
    const runoverride::Say say = Override(dir, name);
    if (say != runoverride::Say::None) return say == runoverride::Say::On;
    return Exists(dir + name);
}

// The file's text, or empty if the run says off. `on` (optional): SwitchOn's answer.
inline std::string SwitchText(const std::wstring& dir, const std::wstring& name, bool* on = nullptr) {
    const runoverride::Say say = Override(dir, name);
    if (say == runoverride::Say::Off) {
        if (on) *on = false;
        return std::string();
    }
    bool there = false;
    std::string text = ReadFile(dir + name, &there);
    if (on) *on = there || say == runoverride::Say::On;
    return text;
}

// The same for a whole path (a helper given dir + name): split after the last slash.
inline std::wstring DirOf(const std::wstring& path) {
    const size_t slash = path.find_last_of(L"\\/");
    return slash == std::wstring::npos ? std::wstring() : path.substr(0, slash + 1);
}
inline std::wstring NameOf(const std::wstring& path) {
    const size_t slash = path.find_last_of(L"\\/");
    return slash == std::wstring::npos ? path : path.substr(slash + 1);
}
inline bool SwitchOnAt(const std::wstring& path) { return SwitchOn(DirOf(path), NameOf(path)); }
inline std::string SwitchTextAt(const std::wstring& path, bool* on = nullptr) {
    return SwitchText(DirOf(path), NameOf(path), on);
}

// std::ifstream(dir + name[, mode]) through the run override. Without std::ios::binary,
// "\r\n" reads as "\n", as a text-mode ifstream does.
class Stream : public std::istringstream {
public:
    Stream(const std::wstring& dir, const std::wstring& name, std::ios::openmode mode = std::ios::in) {
        Fill(dir, name, mode);
    }
    // std::ifstream(path[, mode]): a helper given dir + name.
    explicit Stream(const std::wstring& path, std::ios::openmode mode = std::ios::in) {
        Fill(DirOf(path), NameOf(path), mode);
    }

private:
    void Fill(const std::wstring& dir, const std::wstring& name, std::ios::openmode mode) {
        bool on = false;
        std::string text = SwitchText(dir, name, &on);
        if (!(mode & std::ios::binary)) {
            std::string plain;
            plain.reserve(text.size());
            for (size_t i = 0; i < text.size(); ++i) {
                if (text[i] == '\r' && i + 1 < text.size() && text[i + 1] == '\n') continue;
                plain += text[i];
            }
            text.swap(plain);
        }
        str(text);
        if (!on) setstate(std::ios::failbit);
    }
};

}  // namespace tsv::switches
