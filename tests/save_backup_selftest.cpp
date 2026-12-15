// Offline checks for the shared save-folder backup (src/game/SaveBackup.h): the retry waits, the
// backup names, the prune list, a locked file failing an attempt (its partial folder removed), the
// retries succeeding once the file is free, every attempt failing, the pruning to the newest N with
// the live save and other folders untouched, empty backup folders removed, and the Job's thread and
// its try-again 60 s after a failure.
//
//   build\bin\save_backup_selftest.exe

#include <cstdio>
#include <string>
#include <vector>

#include "game/SaveBackup.h"

using namespace tsv::savebackup;

namespace {

int g_checks = 0;
int g_failures = 0;

void Check(const char* name, bool ok) {
    ++g_checks;
    if (!ok) {
        ++g_failures;
        std::printf("FAIL %s\n", name);
    }
}

bool Exists(const std::wstring& p) { return GetFileAttributesW(p.c_str()) != INVALID_FILE_ATTRIBUTES; }

void MakeFile(const std::wstring& p, size_t bytes) {
    HANDLE h = CreateFileW(p.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    std::vector<char> data(bytes, 'x');
    DWORD put = 0;
    ::WriteFile(h, data.data(), static_cast<DWORD>(data.size()), &put, nullptr);
    CloseHandle(h);
}

long long SizeOf(const std::wstring& p) {
    WIN32_FILE_ATTRIBUTE_DATA a{};
    if (!GetFileAttributesExW(p.c_str(), GetFileExInfoStandard, &a)) return -1;
    return (static_cast<long long>(a.nFileSizeHigh) << 32) | a.nFileSizeLow;
}

void PureChecks() {
    Check("first attempt waits nothing", RetryDelayMs(1) == 0);
    uint32_t total = 0;
    for (int a = 1; a <= kAttempts; ++a) total += RetryDelayMs(a);
    Check("the retries span about 10 s", total >= 8000 && total <= 12000);

    std::wstring stamp;
    int n = 0;
    Check("a backup name", ParseBackupName(L"backup-20261215-121038", &stamp, &n) && stamp == L"20261215-121038" && n == 1);
    Check("a backup name with a suffix", ParseBackupName(L"backup-20261215-121038-3", &stamp, &n) && n == 3);
    Check("not: suffix 1", !ParseBackupName(L"backup-20261215-121038-1"));
    Check("not: short", !ParseBackupName(L"backup-2026121-121038"));
    Check("not: letters", !ParseBackupName(L"backup-2026121a-121038"));
    Check("not: a Steam id", !ParseBackupName(L"76561198003847023"));
    Check("not: trailing words", !ParseBackupName(L"backup-20261215-121038-old"));

    std::vector<std::wstring> names;
    for (int i = 0; i < 13; ++i) {
        wchar_t b[40];
        std::swprintf(b, 40, L"backup-202612%02d-120000", 1 + i);
        names.push_back(b);
    }
    names.push_back(L"backup-20261213-120000-2");  // newer than backup-20261213-120000
    names.push_back(L"76561198003847023");          // the live save: never listed
    names.push_back(L"notes");
    const std::vector<std::wstring> drop = PruneList(names, 10);
    Check("prune: 14 backups, 10 kept, 4 dropped", drop.size() == 4);
    bool oldest = true, noLive = true;
    for (const std::wstring& d : drop) {
        if (d > L"backup-20261204-120000" ) oldest = false;
        if (!ParseBackupName(d)) noLive = false;
    }
    Check("prune: the oldest are dropped", oldest);
    Check("prune: only backup folders are listed", noLive);
    Check("prune: fewer than keep drops nothing", PruneList({L"backup-20261201-120000"}, 10).empty());
}

struct Sandbox {
    std::wstring root, base, player, id = L"76561198003847023";
    Sandbox() {
        wchar_t tmp[MAX_PATH];
        GetTempPathW(MAX_PATH, tmp);
        root = std::wstring(tmp) + L"tsv_save_backup_selftest_" + std::to_wstring(GetCurrentProcessId()) + L"\\";
        RemoveTree(root);
        CreateDirectoryW(root.c_str(), nullptr);
        base = root + L"TsushimaVR Save\\";
        CreateDirectoryW(base.c_str(), nullptr);
        player = base + id + L"\\";
        CreateDirectoryW(player.c_str(), nullptr);
        CreateDirectoryW((player + L"sub").c_str(), nullptr);
        MakeFile(player + L"slot0.sav", 3 << 20);
        MakeFile(player + L"slot1.sav", 1000);
        MakeFile(player + L"sub\\profile.sav", 12345);
    }
    ~Sandbox() { RemoveTree(root); }
};

void CopyChecks() {
    Sandbox sb;
    std::vector<std::string> log;
    LogFn l = [&](const std::string& s) { log.push_back(s); };
    int names = 0;
    auto nameNow = [&] {
        wchar_t b[40];
        std::swprintf(b, 40, L"backup-20261215-1210%02d", names++);
        return std::wstring(b);
    };
    std::vector<uint32_t> waits;

    // A file the game holds with no sharing at all: every attempt fails, every partial folder goes.
    HANDLE lock = CreateFileW((sb.player + L"slot1.sav").c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr,
                              OPEN_EXISTING, 0, nullptr);
    Check("the lock is held", lock != INVALID_HANDLE_VALUE);
    Result r = Run(sb.base, sb.player, "test", l, nameNow, [&](uint32_t ms) { waits.push_back(ms); });
    Check("locked: the backup fails", !r.ok);
    Check("locked: all attempts tried", r.attempts == kAttempts && waits.size() == static_cast<size_t>(kAttempts - 1));
    Check("locked: no backup folder left behind", ListBackups(sb.base).empty());
    bool named = false, sharing = false;
    for (const std::string& s : log) {
        if (s.find("slot1.sav") != std::string::npos) named = true;
        if (s.find("Win32 error 32") != std::string::npos) sharing = true;
    }
    Check("locked: the failing file is logged", named);
    Check("locked: the sharing violation is logged", sharing);
    Check("locked: the live save is untouched", SizeOf(sb.player + L"slot0.sav") == (3 << 20));

    // A file open for writing by someone who shares it: our share flags read it.
    CloseHandle(lock);
    lock = CreateFileW((sb.player + L"slot1.sav").c_str(), GENERIC_READ | GENERIC_WRITE,
                       FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
    log.clear();
    waits.clear();
    r = Run(sb.base, sb.player, "test", l, nameNow, [&](uint32_t ms) { waits.push_back(ms); });
    CloseHandle(lock);
    Check("shared writer: backed up on the first attempt", r.ok && r.attempts == 1 && waits.empty());
    Check("shared writer: every file copied", SizeOf(r.folder + L"slot0.sav") == (3 << 20) &&
                                                  SizeOf(r.folder + L"slot1.sav") == 1000 &&
                                                  SizeOf(r.folder + L"sub\\profile.sav") == 12345);
    Check("the backup is <base>\\backup-<time>\\<id>\\", r.folder.find(sb.base + L"backup-") == 0 &&
                                                         r.folder.size() > sb.id.size() &&
                                                         r.folder.compare(r.folder.size() - sb.id.size() - 1,
                                                                          sb.id.size(), sb.id) == 0);

    // Locked for the first two attempts, then free: the third attempt is good.
    lock = CreateFileW((sb.player + L"slot1.sav").c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING,
                       0, nullptr);
    int slept = 0;
    r = Run(sb.base, sb.player, "test", l, nameNow, [&](uint32_t) {
        if (++slept == 2 && lock != INVALID_HANDLE_VALUE) {
            CloseHandle(lock);
            lock = INVALID_HANDLE_VALUE;
        }
    });
    if (lock != INVALID_HANDLE_VALUE) CloseHandle(lock);
    Check("freed later: good on attempt 3", r.ok && r.attempts == 3);
    Check("freed later: only the two good backups remain", ListBackups(sb.base).size() == 2);

    // Two in one second: the second gets "-2".
    names = 50;
    auto same = [] { return std::wstring(L"backup-20261215-130000"); };
    Result a = Run(sb.base, sb.player, "test", l, same, [](uint32_t) {});
    Result b = Run(sb.base, sb.player, "test", l, same, [](uint32_t) {});
    Check("same second: both good", a.ok && b.ok);
    Check("same second: the second is -2", b.folder.find(L"backup-20261215-130000-2\\") != std::wstring::npos);

    // Pruning: 12 more good backups leave the newest kKeep; an empty one and other folders.
    CreateDirectoryW((sb.base + L"backup-20261101-000000").c_str(), nullptr);  // empty: removed
    CreateDirectoryW((sb.base + L"keepme").c_str(), nullptr);                  // not a backup: kept
    CreateDirectoryW((sb.base + L"backup-20261102-000000").c_str(), nullptr);  // another player's
    CreateDirectoryW((sb.base + L"backup-20261102-000000\\111").c_str(), nullptr);
    MakeFile(sb.base + L"backup-20261102-000000\\111\\x.sav", 10);
    int k = 0;
    auto later = [&] {
        wchar_t s[40];
        std::swprintf(s, 40, L"backup-20261216-1400%02d", k++);
        return std::wstring(s);
    };
    log.clear();
    for (int i = 0; i < 12; ++i) Run(sb.base, sb.player, "test", l, later, [](uint32_t) {});
    int mine = 0;
    for (const std::wstring& n : ListBackups(sb.base)) {
        if (Exists(sb.base + n + L"\\" + sb.id)) ++mine;
    }
    Check("prune: the newest 10 of this player's are kept", mine == static_cast<int>(kKeep));
    Check("prune: the newest is kept", Exists(sb.base + L"backup-20261216-140011\\" + sb.id));
    Check("prune: an old one is gone", !Exists(sb.base + L"backup-20261215-121005"));
    Check("prune: the empty backup folder is gone", !Exists(sb.base + L"backup-20261101-000000"));
    Check("prune: another player's backup is kept", Exists(sb.base + L"backup-20261102-000000\\111\\x.sav"));
    Check("prune: a folder not named as a backup is kept", Exists(sb.base + L"keepme"));
    Check("prune: the live save is untouched", SizeOf(sb.player + L"slot0.sav") == (3 << 20) &&
                                                   SizeOf(sb.player + L"sub\\profile.sav") == 12345);
    bool prunedLogged = false;
    for (const std::string& s : log) {
        if (s.find("an old backup") != std::string::npos && s.find("removed") != std::string::npos) prunedLogged = true;
    }
    Check("prune: what goes is logged", prunedLogged);

    // A player's folder not under the base: nothing happens.
    Result o = Run(sb.base, sb.root + L"elsewhere\\", "test", l, later, [](uint32_t) {});
    Check("not under the saves: not backed up, no attempt", !o.ok && o.attempts == 0);
    Check("PlayerId refuses a backup folder as the player", PlayerId(sb.base, sb.base + L"backup-20261216-140011\\").empty());
}

void JobChecks() {
    Sandbox sb;
    LogFn quiet = [](const std::string&) {};
    Job job;
    uint64_t now = 1000;
    Check("job: nothing wanted, nothing runs", job.Step(false, sb.base, sb.player, now, "t", quiet) == 0);
    Check("job: started", job.Step(true, sb.base, sb.player, now, "t", quiet) == 0);
    int r = 0;
    for (int i = 0; i < 500 && r == 0; ++i) {
        Sleep(10);
        r = job.Step(true, sb.base, sb.player, now, "t", quiet);
    }
    Check("job: done", r == 1);
    Check("job: its folder holds the save", SizeOf(job.Folder() + L"slot0.sav") == (3 << 20));
    Check("job: done stays done", job.Step(true, sb.base, sb.player, now + 100000, "t", quiet) == 1);

    // A failure (the player's folder not under the saves fails at once), then 60 s later again.
    Job bad;
    const std::wstring outside = sb.root + L"elsewhere\\";
    bad.Step(true, sb.base, outside, now, "t", quiet);
    r = 0;
    for (int i = 0; i < 500 && r == 0; ++i) {
        Sleep(10);
        r = bad.Step(true, sb.base, outside, now, "t", quiet);
    }
    Check("job: failed", r == -1);
    Check("job: still failed before 60 s", bad.Step(true, sb.base, outside, now + kRetryLaterMs - 1, "t", quiet) == -1);
    Check("job: tried again after 60 s", bad.Step(true, sb.base, sb.player, now + kRetryLaterMs, "t", quiet) == 0);
    r = 0;
    for (int i = 0; i < 500 && r == 0; ++i) {
        Sleep(10);
        r = bad.Step(true, sb.base, sb.player, now + kRetryLaterMs, "t", quiet);
    }
    Check("job: the try again is good", r == 1);
}

}  // namespace

int main() {
    PureChecks();
    CopyChecks();
    JobChecks();
    std::printf("save_backup_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
