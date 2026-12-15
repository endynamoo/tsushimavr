#pragma once

// The one save-folder backup every task-graph writer asks for first (fortress_react's restore and
// test won, the story stamp, fast travel, walkup's bamboo repeat).
//
// The copy: <saves>\backup-<time>\<id>\ holds every file and folder of the player's folder
// <saves>\<id>\. Each file is opened with every share flag (read, write, delete) and read to its
// end; a file that cannot be opened (the game writing a save at that moment: a sharing
// violation) or that comes back shorter than its size fails the attempt. A failed attempt deletes
// its partial folder and the whole backup is tried again (kAttempts times over about 10 s, on its
// own thread, never the game's). After every attempt failed the caller's writes wait, and the
// backup is tried again kRetryLaterMs later (2026-12-15: one locked file at 12:10:38 had stopped
// every task-graph write for the whole session).
//
// After a good backup: empty backup folders are removed, and only the newest kKeep backups of
// that player's folder are kept (C: was 96% full); each one removed is logged. Only folders named
// backup-<8 digits>-<6 digits>[-n] directly under the saves base are ever touched, and never the
// player's own folder.
//
// Offline checks: tests/save_backup_selftest.cpp.

#include <windows.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cwchar>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace tsv::savebackup {

inline constexpr int kAttempts = 5;                  // the whole backup, tried this many times
inline constexpr uint32_t kRetryLaterMs = 60000;     // after all of them failed, tried again then
inline constexpr size_t kKeep = 10;                  // the newest backups kept per player's folder

// The wait before attempt `attempt` (1-based; the first has none): 1, 2, 3, 4 s (about 10 s).
inline uint32_t RetryDelayMs(int attempt) {
    if (attempt <= 1) return 0;
    return static_cast<uint32_t>((std::min)(attempt - 1, 4)) * 1000u;
}

// A backup folder's name: "backup-YYYYMMDD-hhmmss" or the same with "-n" (two in one second).
// *stamp gets the 15 characters of the time, *n the suffix (1 without one).
inline bool ParseBackupName(const std::wstring& name, std::wstring* stamp = nullptr, int* n = nullptr) {
    static const wchar_t kPrefix[] = L"backup-";
    if (name.size() < 22 || name.compare(0, 7, kPrefix) != 0) return false;
    for (size_t i = 7; i < 22; ++i) {
        const bool dash = i == 15;
        if (dash ? name[i] != L'-' : (name[i] < L'0' || name[i] > L'9')) return false;
    }
    int suffix = 1;
    if (name.size() > 22) {
        if (name[22] != L'-' || name.size() == 23 || name.size() > 26) return false;
        suffix = 0;
        for (size_t i = 23; i < name.size(); ++i) {
            if (name[i] < L'0' || name[i] > L'9') return false;
            suffix = suffix * 10 + (name[i] - L'0');
        }
        if (suffix < 2) return false;
    }
    if (stamp) *stamp = name.substr(7, 15);
    if (n) *n = suffix;
    return true;
}

// Of the backup folders' names holding this player's folder, the ones to remove: all but the
// newest `keep` (by time, then suffix). Names that are not backups are never listed.
inline std::vector<std::wstring> PruneList(const std::vector<std::wstring>& names, size_t keep) {
    struct Item {
        std::wstring stamp;
        int n;
        std::wstring name;
    };
    std::vector<Item> items;
    for (const std::wstring& name : names) {
        Item it{{}, 1, name};
        if (ParseBackupName(name, &it.stamp, &it.n)) items.push_back(it);
    }
    std::sort(items.begin(), items.end(), [](const Item& a, const Item& b) {
        return a.stamp != b.stamp ? a.stamp > b.stamp : a.n > b.n;
    });
    std::vector<std::wstring> out;
    for (size_t i = keep; i < items.size(); ++i) out.push_back(items[i].name);
    return out;
}

// --- The file system -----------------------------------------------------------------------------

using LogFn = std::function<void(const std::string&)>;

inline std::string Narrow(const std::wstring& w) {
    if (w.empty()) return {};
    const int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);
    std::string s(static_cast<size_t>(n > 0 ? n : 0), '\0');
    if (n > 0) WideCharToMultiByte(CP_UTF8, 0, w.c_str(), static_cast<int>(w.size()), s.data(), n, nullptr, nullptr);
    return s;
}

inline std::wstring Slash(std::wstring p) {
    if (!p.empty() && p.back() != L'\\' && p.back() != L'/') p += L'\\';
    return p;
}

inline std::string ErrorText(DWORD e) {
    char buf[256] = {};
    const DWORD n = FormatMessageA(FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS, nullptr, e, 0, buf,
                                   sizeof(buf), nullptr);
    std::string s(buf, n);
    while (!s.empty() && (s.back() == '\n' || s.back() == '\r' || s.back() == ' ' || s.back() == '.')) s.pop_back();
    char head[32];
    std::snprintf(head, sizeof(head), "Win32 error %lu", static_cast<unsigned long>(e));
    return s.empty() ? std::string(head) : std::string(head) + " (" + s + ")";
}

struct Failure {
    std::wstring file;  // the file or folder that failed
    DWORD error = 0;    // its Win32 error
    std::string what;   // "open", "read", "short read", ...
};

// One file: every share flag on the source, read to its end, the size checked, the times kept.
inline bool CopyOne(const std::wstring& src, const std::wstring& dst, Failure* f) {
    auto fail = [&](const char* what, DWORD e) {
        f->file = src;
        f->error = e;
        f->what = what;
        return false;
    };
    HANDLE in = CreateFileW(src.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                            nullptr, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
    if (in == INVALID_HANDLE_VALUE) return fail("open", GetLastError());
    LARGE_INTEGER size{};
    FILETIME created{}, accessed{}, written{};
    if (!GetFileSizeEx(in, &size)) {
        const DWORD e = GetLastError();
        CloseHandle(in);
        return fail("size", e);
    }
    GetFileTime(in, &created, &accessed, &written);
    HANDLE out = CreateFileW(dst.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (out == INVALID_HANDLE_VALUE) {
        const DWORD e = GetLastError();
        CloseHandle(in);
        f->file = dst;
        f->error = e;
        f->what = "create the copy";
        return false;
    }
    std::vector<char> buf(1 << 20);
    long long total = 0;
    bool ok = true;
    for (;;) {
        DWORD got = 0;
        if (!ReadFile(in, buf.data(), static_cast<DWORD>(buf.size()), &got, nullptr)) {
            ok = fail("read", GetLastError());
            break;
        }
        if (got == 0) break;
        DWORD put = 0;
        if (!WriteFile(out, buf.data(), got, &put, nullptr) || put != got) {
            const DWORD e = GetLastError();
            f->file = dst;
            f->error = e;
            f->what = "write the copy";
            ok = false;
            break;
        }
        total += got;
    }
    if (ok && total != size.QuadPart) ok = fail("short read (the file changed while copied)", ERROR_HANDLE_EOF);
    if (ok) SetFileTime(out, &created, &accessed, &written);
    CloseHandle(out);
    CloseHandle(in);
    return ok;
}

// Every file and folder under src into dst (made here). *files and *bytes count what was copied.
inline bool CopyTree(const std::wstring& src, const std::wstring& dst, Failure* f, int* files, long long* bytes) {
    const std::wstring s = Slash(src), d = Slash(dst);
    if (!CreateDirectoryW(d.c_str(), nullptr) && GetLastError() != ERROR_ALREADY_EXISTS) {
        f->file = d;
        f->error = GetLastError();
        f->what = "make the folder";
        return false;
    }
    WIN32_FIND_DATAW fd{};
    HANDLE h = FindFirstFileW((s + L"*").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) {
        const DWORD e = GetLastError();
        if (e == ERROR_FILE_NOT_FOUND) return true;
        f->file = s;
        f->error = e;
        f->what = "list";
        return false;
    }
    bool ok = true;
    do {
        const std::wstring name = fd.cFileName;
        if (name == L"." || name == L"..") continue;
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
            if (fd.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) continue;  // never follow links
            ok = CopyTree(s + name, d + name, f, files, bytes);
        } else {
            ok = CopyOne(s + name, d + name, f);
            if (ok) {
                ++*files;
                *bytes += (static_cast<long long>(fd.nFileSizeHigh) << 32) | fd.nFileSizeLow;
            }
        }
    } while (ok && FindNextFileW(h, &fd));
    FindClose(h);
    return ok;
}

// Removes a folder and everything in it (never following links). True when it is gone.
inline bool RemoveTree(const std::wstring& dir) {
    const std::wstring d = Slash(dir);
    WIN32_FIND_DATAW fd{};
    HANDLE h = FindFirstFileW((d + L"*").c_str(), &fd);
    if (h != INVALID_HANDLE_VALUE) {
        do {
            const std::wstring name = fd.cFileName;
            if (name == L"." || name == L"..") continue;
            const std::wstring p = d + name;
            if ((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && !(fd.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT)) {
                RemoveTree(p);
            } else if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
                RemoveDirectoryW(p.c_str());
            } else {
                if (fd.dwFileAttributes & FILE_ATTRIBUTE_READONLY) SetFileAttributesW(p.c_str(), FILE_ATTRIBUTE_NORMAL);
                DeleteFileW(p.c_str());
            }
        } while (FindNextFileW(h, &fd));
        FindClose(h);
    }
    RemoveDirectoryW(d.c_str());
    return GetFileAttributesW(d.c_str()) == INVALID_FILE_ATTRIBUTES;
}

inline bool HasAnyFile(const std::wstring& dir) {
    const std::wstring d = Slash(dir);
    WIN32_FIND_DATAW fd{};
    HANDLE h = FindFirstFileW((d + L"*").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return false;
    bool any = false;
    do {
        const std::wstring name = fd.cFileName;
        if (name == L"." || name == L"..") continue;
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
            if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) && HasAnyFile(d + name)) any = true;
        } else {
            any = true;
        }
    } while (!any && FindNextFileW(h, &fd));
    FindClose(h);
    return any;
}

// The backup folders' names directly under the saves base.
inline std::vector<std::wstring> ListBackups(const std::wstring& base) {
    std::vector<std::wstring> out;
    WIN32_FIND_DATAW fd{};
    HANDLE h = FindFirstFileW((Slash(base) + L"backup-*").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return out;
    do {
        if ((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && !(fd.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) &&
            ParseBackupName(fd.cFileName)) {
            out.push_back(fd.cFileName);
        }
    } while (FindNextFileW(h, &fd));
    FindClose(h);
    return out;
}

// The player's folder's name (its Steam id) under the base, or empty when it is not directly
// under it.
inline std::wstring PlayerId(const std::wstring& base, const std::wstring& player) {
    const std::wstring b = Slash(base);
    if (b.size() <= 1 || player.size() <= b.size() || _wcsnicmp(player.c_str(), b.c_str(), b.size()) != 0) return {};
    std::wstring id = player.substr(b.size());
    while (!id.empty() && (id.back() == L'\\' || id.back() == L'/')) id.pop_back();
    if (id.empty() || id.find_first_of(L"\\/") != std::wstring::npos || ParseBackupName(id)) return {};
    return id;
}

// The tidy-up after a good backup: backup folders with no file in them are removed, then all
// but the newest `keep` backups of this player's folder. Returns how many were removed.
inline int Prune(const std::wstring& base, const std::wstring& id, size_t keep, const LogFn& log,
                 const char* tag) {
    if (id.empty()) return 0;
    const std::wstring b = Slash(base);
    int removed = 0;
    std::vector<std::wstring> mine;
    for (const std::wstring& name : ListBackups(b)) {
        const std::wstring dir = b + name;
        if (!HasAnyFile(dir)) {
            const bool gone = RemoveTree(dir);
            removed += gone ? 1 : 0;
            if (log) log(std::string(tag) + ": save backup: an empty backup folder " + Narrow(dir) +
                         (gone ? " removed" : " could NOT be removed"));
            continue;
        }
        if (GetFileAttributesW((dir + L"\\" + id).c_str()) != INVALID_FILE_ATTRIBUTES) mine.push_back(name);
    }
    for (const std::wstring& name : PruneList(mine, keep)) {
        const std::wstring dir = b + name;
        const bool gone = RemoveTree(dir + L"\\" + id);
        // The backup-<time> folder itself goes too once nothing else is in it.
        if (gone && !HasAnyFile(dir)) RemoveTree(dir);
        removed += gone ? 1 : 0;
        char line[64];
        std::snprintf(line, sizeof(line), " (only the newest %zu are kept)", keep);
        if (log) log(std::string(tag) + ": save backup: an old backup " + Narrow(dir + L"\\" + id) +
                     (gone ? " removed" : " could NOT be removed") + line);
    }
    return removed;
}

// Where an attempt goes: <base>\<name>\<id>\, with "-2", "-3"... when <base>\<name> is there.
inline std::wstring FreeBackupDir(const std::wstring& base, const std::wstring& name) {
    const std::wstring b = Slash(base);
    std::wstring dir = b + name;
    for (int n = 2; GetFileAttributesW(dir.c_str()) != INVALID_FILE_ATTRIBUTES && n < 100; ++n) {
        dir = b + name + L"-" + std::to_wstring(n);
    }
    return dir;
}

struct Result {
    bool ok = false;
    std::wstring folder;  // the good backup's <base>\backup-<time>\<id>\ (or the last one tried)
    int attempts = 0;
};

// The whole backup with its retries (this thread waits between them: never call it on the
// game's). `nameNow` gives the backup-<time> name for the moment of each attempt; `sleepMs` waits.
inline Result Run(const std::wstring& base, const std::wstring& player, const char* tag, const LogFn& log,
                  const std::function<std::wstring()>& nameNow,
                  const std::function<void(uint32_t)>& sleepMs, int attempts = kAttempts, size_t keep = kKeep) {
    static std::mutex one;  // two writers asking in the same second share nothing
    std::lock_guard lock(one);
    Result r;
    const std::wstring id = PlayerId(base, player);
    if (id.empty()) {
        if (log) log(std::string(tag) + ": save backup: the player's folder " + Narrow(player) +
                     " is not under the saves " + Narrow(base) + ": NOT backed up");
        return r;
    }
    for (int a = 1; a <= attempts; ++a) {
        if (const uint32_t wait = RetryDelayMs(a)) sleepMs(wait);
        r.attempts = a;
        const std::wstring top = FreeBackupDir(base, nameNow());
        r.folder = top + L"\\" + id + L"\\";
        Failure f;
        int files = 0;
        long long bytes = 0;
        bool ok = CreateDirectoryW(top.c_str(), nullptr) != 0;
        if (!ok) {
            f.file = top;
            f.error = GetLastError();
            f.what = "make the folder";
        } else {
            ok = CopyTree(player, r.folder, &f, &files, &bytes);
        }
        char line[160];
        if (ok) {
            std::snprintf(line, sizeof(line), ": %d file(s), %.1f MB", files, bytes / 1048576.0);
            if (log) log(std::string(tag) + ": save backup: attempt " + std::to_string(a) + " of " +
                         std::to_string(attempts) + ": good" + line);
            r.ok = true;
            Prune(base, id, keep, log, tag);
            return r;
        }
        const bool removed = RemoveTree(top);
        if (log) log(std::string(tag) + ": save backup: attempt " + std::to_string(a) + " of " +
                     std::to_string(attempts) + " FAILED: could not " + f.what + " " + Narrow(f.file) + ": " +
                     ErrorText(f.error) + "; the partial folder " + Narrow(top) +
                     (removed ? " removed" : " could NOT be removed") +
                     (a < attempts ? "; trying again" : "; giving up for now"));
    }
    return r;
}

inline std::wstring NameForNow() {
    SYSTEMTIME t{};
    GetLocalTime(&t);
    wchar_t b[48];
    std::swprintf(b, sizeof(b) / sizeof(b[0]), L"backup-%04d%02d%02d-%02d%02d%02d", t.wYear, t.wMonth, t.wDay,
                  t.wHour, t.wMinute, t.wSecond);
    return b;
}

// One writer's backup, run on its own thread. Step() starts it when wanted and nothing runs,
// and after a failure starts it again kRetryLaterMs later; it returns 0 (not done yet, or
// waiting to try again: see Failed()), 1 (backed up) or -1 (all attempts failed, waiting).
class Job {
public:
    enum : int { kIdle = 0, kRunning = 1, kDone = 2, kFailed = 3 };

    int Step(bool wanted, const std::wstring& base, const std::wstring& player, uint64_t nowMs, const char* tag,
             const LogFn& log) {
        int s = state_->load(std::memory_order_acquire);
        if (s == kFailed && wanted && nowMs >= failedAt_ + kRetryLaterMs) {
            if (log) log(std::string(tag) + ": save backup: trying again (the last one failed " +
                         std::to_string((nowMs - failedAt_) / 1000) + " s ago)");
            s = kIdle;
        }
        if (s == kIdle && wanted && !player.empty()) {
            state_->store(kRunning, std::memory_order_release);
            failedAt_ = 0;
            auto state = state_;
            auto folder = folder_;
            LogFn l = log;
            std::string t = tag;
            std::thread([state, folder, base, player, l, t] {
                const Result r = Run(base, player, t.c_str(), l, NameForNow,
                                     [](uint32_t ms) { Sleep(ms); });
                {
                    std::lock_guard lock(folder->m);
                    folder->path = r.folder;
                }
                state->store(r.ok ? kDone : kFailed, std::memory_order_release);
            }).detach();
            return 0;
        }
        if (s == kFailed && failedAt_ == 0) failedAt_ = nowMs ? nowMs : 1;
        if (s == kDone) failedAt_ = 0;
        return s == kDone ? 1 : s == kFailed ? -1 : 0;
    }
    // Clears a finished backup so the next Step(true) makes a new one.
    void Reset() {
        int s = state_->load(std::memory_order_acquire);
        if (s == kDone || s == kFailed) state_->store(kIdle, std::memory_order_release);
        failedAt_ = 0;
    }
    std::wstring Folder() const {
        std::lock_guard lock(folder_->m);
        return folder_->path;
    }

private:
    struct Path {
        std::mutex m;
        std::wstring path;
    };
    std::shared_ptr<std::atomic<int>> state_ = std::make_shared<std::atomic<int>>(kIdle);
    std::shared_ptr<Path> folder_ = std::make_shared<Path>();
    uint64_t failedAt_ = 0;
};

}  // namespace tsv::savebackup
