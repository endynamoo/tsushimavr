#include "crunch/SaveFile.h"

#include <windows.h>

#include <atomic>
#include <cstdarg>
#include <cstdio>

namespace tsv::crunch::save {
namespace {

std::atomic<LogSink> g_sink{nullptr};
std::atomic<bool> g_crashBeforeReplace{false};

void Say(_Printf_format_string_ const char* fmt, ...) {
    const LogSink sink = g_sink.load();
    if (!sink) {
        return;
    }
    char line[768];
    va_list args;
    va_start(args, fmt);
    std::vsnprintf(line, sizeof(line), fmt, args);
    va_end(args);
    sink(line);
}

std::wstring Widen(std::string_view s) {
    std::wstring out;
    out.reserve(s.size());
    for (const char c : s) {
        out += static_cast<wchar_t>(static_cast<unsigned char>(c));
    }
    return out;
}

std::string Narrow(const std::wstring& s) {
    std::string out;
    if (s.empty()) {
        return out;
    }
    const int n = WideCharToMultiByte(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()), nullptr,
                                      0, nullptr, nullptr);
    out.resize(static_cast<size_t>(n));
    WideCharToMultiByte(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()), out.data(), n,
                        nullptr, nullptr);
    return out;
}

std::string LastError(const char* what) {
    return std::string(what) + " (error " + std::to_string(GetLastError()) + ")";
}

void EnsureDir(const std::wstring& dir) {
    if (dir.empty()) {
        return;
    }
    std::wstring path = dir;
    while (!path.empty() && (path.back() == L'\\' || path.back() == L'/')) {
        path.pop_back();
    }
    CreateDirectoryW(path.c_str(), nullptr);  // one level: the mod's folder exists
}

}  // namespace

void SetLogSink(LogSink sink) { g_sink.store(sink); }

void SimulateCrashBeforeReplaceForTests(bool on) { g_crashBeforeReplace.store(on); }

std::wstring SlotPath(const std::wstring& dir, std::string_view slot) {
    return dir + L"slot_" + Widen(slot) + L".json";
}

bool ReadWholeFile(const std::wstring& path, std::string* out) {
    out->clear();
    HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING,
                              FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        return false;
    }
    LARGE_INTEGER size{};
    bool ok = GetFileSizeEx(file, &size) && size.QuadPart >= 0 && size.QuadPart < (16 << 20);
    if (ok) {
        out->resize(static_cast<size_t>(size.QuadPart));
        DWORD read = 0;
        ok = size.QuadPart == 0 ||
             (ReadFile(file, out->data(), static_cast<DWORD>(size.QuadPart), &read, nullptr) &&
              read == static_cast<DWORD>(size.QuadPart));
    }
    CloseHandle(file);
    return ok;
}

bool WriteAtomic(const std::wstring& path, std::string_view bytes, std::string* error) {
    const std::wstring temp = path + L".tmp";
    HANDLE file = CreateFileW(temp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
                              FILE_ATTRIBUTE_NORMAL | FILE_FLAG_WRITE_THROUGH, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        *error = LastError("cannot create the temp file");
        return false;
    }
    DWORD written = 0;
    const bool wrote =
        bytes.empty() || (WriteFile(file, bytes.data(), static_cast<DWORD>(bytes.size()),
                                    &written, nullptr) &&
                          written == bytes.size());
    const bool flushed = wrote && FlushFileBuffers(file);
    if (!wrote || !flushed) {
        *error = LastError(wrote ? "cannot flush the temp file" : "cannot write the temp file");
        CloseHandle(file);
        DeleteFileW(temp.c_str());
        return false;
    }
    CloseHandle(file);
    if (g_crashBeforeReplace.load()) {
        *error = "simulated crash before the replace";
        return false;  // the temp file stays, as after a power loss
    }
    if (!MoveFileExW(temp.c_str(), path.c_str(),
                     MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        *error = LastError("cannot move the temp file into place");
        DeleteFileW(temp.c_str());
        return false;
    }
    return true;
}

LoadResult LoadSlot(const std::wstring& dir, std::string_view slot, State* out) {
    LoadResult result;
    const std::wstring main = SlotPath(dir, slot);
    const std::wstring backup = main + L".bak";
    std::string note;
    for (const Source source : {Source::Main, Source::Backup}) {
        const std::wstring& path = source == Source::Main ? main : backup;
        std::string text;
        if (!ReadWholeFile(path, &text)) {
            note += std::string(source == Source::Main ? "no save" : "no backup") + "; ";
            continue;
        }
        State state;
        const ParseResult parsed = Parse(text, &state);
        if (parsed.status == ParseStatus::TooNew) {
            // Never read past it to an older backup: the newer save is the player's.
            result.tooNew = true;
            note += std::string(SourceName(source)) + " is " + parsed.error +
                    ": defaults, and this slot is not written; ";
            break;
        }
        if (parsed.status == ParseStatus::Corrupt) {
            note += std::string(SourceName(source)) + " is corrupt (" + parsed.error + "); ";
            Say("crunch save: slot %.*s: %s is corrupt (%s)", static_cast<int>(slot.size()),
                slot.data(), Narrow(path).c_str(), parsed.error.c_str());
            continue;
        }
        state.slot = std::string(slot);
        *out = std::move(state);
        result.source = source;
        result.status = parsed.status;
        note += std::string("read ") + SourceName(source);
        if (parsed.status == ParseStatus::Migrated) {
            note += " (migrated from schema " + std::to_string(parsed.schema) + ")";
        }
        result.note = note;
        Say("crunch save: slot %.*s: %s", static_cast<int>(slot.size()), slot.data(),
            result.note.c_str());
        return result;
    }
    *out = State{};
    out->slot = std::string(slot);
    result.source = Source::Defaults;
    result.status = ParseStatus::Ok;
    result.note = note + "the defaults";
    Say("crunch save: slot %.*s: %s", static_cast<int>(slot.size()), slot.data(),
        result.note.c_str());
    return result;
}

bool SaveSlot(const std::wstring& dir, std::string_view slot, const State& state,
              std::string* error) {
    if (!SlotIdValid(slot)) {
        *error = "not a valid slot id";
        return false;
    }
    EnsureDir(dir);
    const std::wstring main = SlotPath(dir, slot);
    std::string old;
    if (ReadWholeFile(main, &old)) {
        State previous;
        const ParseResult parsed = Parse(old, &previous);
        if (parsed.status == ParseStatus::TooNew) {
            *error = "the save there is from a newer mod (" + parsed.error + "): not overwritten";
            Say("crunch save: slot %.*s: NOT written: %s", static_cast<int>(slot.size()),
                slot.data(), error->c_str());
            return false;
        }
        if (parsed.status != ParseStatus::Corrupt) {
            // The rolling backup: only a save that reads back whole replaces the last one.
            std::string backupError;
            if (!WriteAtomic(main + L".bak", old, &backupError)) {
                Say("crunch save: slot %.*s: the backup was not written (%s)",
                    static_cast<int>(slot.size()), slot.data(), backupError.c_str());
            }
        } else {
            Say("crunch save: slot %.*s: the old save is corrupt; the backup is kept as it is",
                static_cast<int>(slot.size()), slot.data());
        }
    }
    State copy = state;
    copy.slot = std::string(slot);
    if (!WriteAtomic(main, Serialize(copy), error)) {
        Say("crunch save: slot %.*s: NOT written (%s)", static_cast<int>(slot.size()),
            slot.data(), error->c_str());
        return false;
    }
    Say("crunch save: slot %.*s written (%zu zones, %zu flags, play clock %.1f s)",
        static_cast<int>(slot.size()), slot.data(), copy.zones.size(), copy.flags.size(),
        copy.playClock);
    return true;
}

}  // namespace tsv::crunch::save
