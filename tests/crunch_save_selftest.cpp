// Offline checks for the mod's own save for 0.2 (src/crunch/, docs/CRUNCH-SAVE.md):
// serialisation round trips, corruption recovery, the atomic replace with its backup,
// migrations, the game's slot names, the load tracker and the API's thread safety.
// Files go to a fresh folder under %TEMP%, removed at the end.
//
//   build\bin\crunch_save_selftest.exe

#include <windows.h>

#include <cstdio>
#include <string>
#include <thread>
#include <vector>

#include "crunch/CrunchSave.h"
#include "crunch/SaveFile.h"
#include "crunch/SaveFormat.h"
#include "crunch/SlotTracker.h"

using namespace tsv::crunch::save;

namespace {

int g_checks = 0;
int g_failures = 0;
std::vector<std::string> g_log;

void Check(const char* name, bool ok) {
    ++g_checks;
    if (!ok) {
        ++g_failures;
        std::printf("FAIL %s\n", name);
    }
}

void Catch(const char* line) { g_log.push_back(line); }

bool LogHas(const char* text) {
    for (const std::string& l : g_log) {
        if (l.find(text) != std::string::npos) return true;
    }
    return false;
}

std::wstring TempDir() {
    wchar_t base[MAX_PATH]{};
    GetTempPathW(MAX_PATH, base);
    std::wstring dir = std::wstring(base) + L"tsv_crunch_save_selftest_" +
                       std::to_wstring(GetCurrentProcessId()) + L"\\";
    CreateDirectoryW(dir.c_str(), nullptr);
    return dir;
}

void Put(const std::wstring& path, const std::string& bytes) {
    std::string error;
    SimulateCrashBeforeReplaceForTests(false);
    if (!WriteAtomic(path, bytes, &error)) std::printf("setup write failed: %s\n", error.c_str());
}

bool Exists(const std::wstring& path) {
    return GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES;
}

void RemoveDir(const std::wstring& dir) {
    WIN32_FIND_DATAW f;
    HANDLE h = FindFirstFileW((dir + L"*").c_str(), &f);
    if (h != INVALID_HANDLE_VALUE) {
        do {
            if (!(f.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) DeleteFileW((dir + f.cFileName).c_str());
        } while (FindNextFileW(h, &f));
        FindClose(h);
    }
    RemoveDirectoryW(dir.c_str());
}

State Sample() {
    State s;
    s.slot = "manual_0003";
    s.playClock = 5400.25;
    s.zones["komatsu_forge"] = {ZoneState::Freed, 4100.5, 9000.0};
    s.zones["izuhara/kin"] = {ZoneState::Contested, 12.125, kNoRaid};
    s.zones["yarikawa \"fort\""] = {ZoneState::Retaken, 0.1, 1e9};
    s.zones["empty"] = {};
    s.flags["unlock.fast_travel"] = "true";
    s.flags["loadout"] = "ronin";
    s.flags["note"] = "line\nbreak\ttab \\ slash, ünïcode";
    return s;
}

void FormatTests() {
    // Round trips.
    const State a = Sample();
    const std::string text = Serialize(a);
    State b;
    ParseResult r = Parse(text, &b);
    Check("round trip parses", r.status == ParseStatus::Ok);
    Check("round trip equal", a == b);
    Check("round trip is stable", Serialize(b) == text);
    State empty;
    State e2;
    Check("empty round trip", Parse(Serialize(empty), &e2).status == ParseStatus::Ok && e2 == empty);
    State odd;
    odd.playClock = 0.1 + 0.2;  // not short in binary
    odd.zones["z"] = {ZoneState::Occupied, 1.0 / 3.0, -1.0};
    State odd2;
    Check("doubles round trip exactly", Parse(Serialize(odd), &odd2).status == ParseStatus::Ok && odd2 == odd);
    Check("self-describing", text.find("\"format\": \"tsushimavr-crunch-save\"") != std::string::npos &&
                                 text.find("\"schema\": 1") != std::string::npos);

    // Corruption.
    State c;
    std::string flipped = text;
    flipped[flipped.find("freed")] = 'F';
    Check("a changed byte fails the checksum", Parse(flipped, &c).status == ParseStatus::Corrupt);
    Check("torn file is corrupt", Parse(text.substr(0, text.size() / 2), &c).status == ParseStatus::Corrupt);
    Check("empty file is corrupt", Parse("", &c).status == ParseStatus::Corrupt);
    Check("zeros are corrupt", Parse(std::string(64, '\0'), &c).status == ParseStatus::Corrupt);
    Check("other JSON is corrupt", Parse("{\"schema\": 1}", &c).status == ParseStatus::Corrupt);
    Check("unknown state is corrupt",
          Parse("{\"format\":\"tsushimavr-crunch-save\",\"schema\":1,\"zones\":{\"a\":{\"state\":\"burnt\"}}}", &c)
                  .status == ParseStatus::Corrupt);
    // Written by hand: no checksum, any order, bool and number flags.
    State hand;
    r = Parse("{\"zones\":{\"a\":{\"state\":\"freed\"}},\"schema\":1,\"format\":\"tsushimavr-crunch-save\","
              "\"flags\":{\"x\":true,\"n\":2}}",
              &hand);
    Check("hand-written file reads", r.status == ParseStatus::Ok && hand.zones["a"].state == ZoneState::Freed &&
                                         hand.zones["a"].raidAt == kNoRaid && hand.flags["x"] == "true" &&
                                         hand.flags["n"] == "2");
    // Newer schema.
    r = Parse("{\"format\":\"tsushimavr-crunch-save\",\"schema\":7}", &c);
    Check("newer schema is TooNew", r.status == ParseStatus::TooNew && r.schema == 7);

    // Migrations: the shipped 0 -> 1 step.
    State m;
    r = Parse("{\"format\":\"tsushimavr-crunch-save\",\"schema\":0,\"villages\":{\"komatsu\":\"freed\","
              "\"toyotama\":\"occupied\"},\"unlocks\":[\"fast_travel\",\"ronin\"]}",
              &m);
    Check("schema 0 migrates", r.status == ParseStatus::Migrated && r.schema == 0);
    Check("schema 0 villages become zones", m.zones.size() == 2 && m.zones["komatsu"].state == ZoneState::Freed &&
                                                m.zones["toyotama"].raidAt == kNoRaid);
    Check("schema 0 unlocks become flags", m.flags["fast_travel"] == "true" && m.flags["ronin"] == "true");
    // A chain of steps, as a later schema would add (a hypothetical schema 2 renames a flag).
    std::vector<Migration> chain = DefaultMigrations();
    chain.push_back([](Json& doc, std::string*) {
        if (Json* flags = doc.Find("flags")) {
            if (Json* old = flags->Find("ronin")) {
                Json v = *old;
                flags->Erase("ronin");
                flags->Set("loadout", Json::Str("ronin"));
                (void)v;
            }
        }
        doc.Set("schema", Json::Num(2));
        return true;
    });
    State m2;
    r = Parse("{\"format\":\"tsushimavr-crunch-save\",\"schema\":0,\"unlocks\":[\"ronin\"]}", &m2, &chain, 2);
    Check("two steps chain", r.status == ParseStatus::Migrated && m2.flags.count("ronin") == 0 &&
                                 m2.flags["loadout"] == "ronin");
    std::vector<Migration> broken = {[](Json&, std::string* e) {
        *e = "nope";
        return false;
    }};
    Check("a failed migration is not read",
          Parse("{\"format\":\"tsushimavr-crunch-save\",\"schema\":0}", &m2, &broken, 1).status ==
              ParseStatus::Corrupt);
    std::vector<Migration> none;
    Check("a missing migration is not read",
          Parse("{\"format\":\"tsushimavr-crunch-save\",\"schema\":0}", &m2, &none, 1).status ==
              ParseStatus::Corrupt);

    // The game's file names.
    Check("slot auto", SlotFromGameFile("auto.sav") == "auto");
    Check("slot manual", SlotFromGameFile("manual_0003.sav") == "manual_0003");
    Check("slot with folder", SlotFromGameFile("C:\\x\\76561198000000000\\Manual_0012.SAV") == "manual_0012");
    Check("slot without .sav", SlotFromGameFile("manual_0001") == "manual_0001");
    Check("not a slot: user", SlotFromGameFile("user.sav").empty());
    Check("not a slot: backup", SlotFromGameFile("backup_03.sav").empty());
    Check("not a slot: other", SlotFromGameFile("auto_before_intro_test.sav").empty());
    Check("not a slot: manual_x", SlotFromGameFile("manual_00a1.sav").empty());
    Check("slot id valid", SlotIdValid("manual_0003") && SlotIdValid("current"));
    Check("slot id invalid", !SlotIdValid("") && !SlotIdValid("..\\x") && !SlotIdValid("A"));
}

void FileTests(const std::wstring& dir) {
    const std::wstring main = SlotPath(dir, "manual_0001");
    const std::wstring bak = main + L".bak";
    State a = Sample(), b = Sample(), got;
    b.zones["komatsu_forge"].state = ZoneState::Retaken;
    std::string error;

    // Missing: the defaults.
    LoadResult r = LoadSlot(dir, "manual_0001", &got);
    Check("missing file gives defaults", r.source == Source::Defaults && got.zones.empty() &&
                                             got.slot == "manual_0001");

    // The atomic replace and the rolling backup.
    Check("first save", SaveSlot(dir, "manual_0001", a, &error));
    Check("no backup after the first save", !Exists(bak));
    Check("second save", SaveSlot(dir, "manual_0001", b, &error));
    Check("no temp left", !Exists(main + L".tmp") && !Exists(bak + L".tmp"));
    r = LoadSlot(dir, "manual_0001", &got);
    Check("reads the newest", r.source == Source::Main && got.zones["komatsu_forge"].state == ZoneState::Retaken);
    std::string bakText;
    State fromBak;
    Check("backup is the one before",
          ReadWholeFile(bak, &bakText) && Parse(bakText, &fromBak).status == ParseStatus::Ok &&
              fromBak.zones["komatsu_forge"].state == ZoneState::Freed);

    // A crash before the replace: the old save stays whole, the temp is ignored.
    State c = b;
    c.flags["after_crash"] = "true";
    SimulateCrashBeforeReplaceForTests(true);
    Check("crashed save reports failure", !SaveSlot(dir, "manual_0001", c, &error));
    SimulateCrashBeforeReplaceForTests(false);
    Check("crash leaves a temp", Exists(main + L".tmp"));
    r = LoadSlot(dir, "manual_0001", &got);
    Check("after a crash the last save reads", r.source == Source::Main && got.flags.count("after_crash") == 0 &&
                                                   got.zones["komatsu_forge"].state == ZoneState::Retaken);
    Check("the next save works over a leftover temp", SaveSlot(dir, "manual_0001", c, &error));
    r = LoadSlot(dir, "manual_0001", &got);
    Check("and reads back", r.source == Source::Main && got.flags["after_crash"] == "true");

    // Corrupt main: the backup.
    g_log.clear();
    Put(main, "{\"format\":\"tsushimavr-crunch-save\",\"sche");  // torn
    r = LoadSlot(dir, "manual_0001", &got);
    Check("torn save falls back to the backup", r.source == Source::Backup &&
                                                    got.zones["komatsu_forge"].state == ZoneState::Retaken);
    Check("the fallback is logged", LogHas("corrupt") && LogHas("its backup"));
    // A save over a corrupt main keeps the good backup.
    Check("save over a corrupt one", SaveSlot(dir, "manual_0001", a, &error));
    Check("good backup kept", ReadWholeFile(bak, &bakText) && Parse(bakText, &fromBak).status == ParseStatus::Ok &&
                                  fromBak.zones["komatsu_forge"].state == ZoneState::Retaken);
    // Main missing (between two renames of another writer): the backup.
    DeleteFileW(main.c_str());
    r = LoadSlot(dir, "manual_0001", &got);
    Check("missing save falls back to the backup", r.source == Source::Backup);
    // Both bad: the defaults, logged.
    g_log.clear();
    Put(main, std::string(100, '\0'));
    Put(bak, "garbage");
    r = LoadSlot(dir, "manual_0001", &got);
    Check("both corrupt give defaults", r.source == Source::Defaults && got.zones.empty());
    Check("defaults are logged", LogHas("the defaults"));

    // A save from a newer mod is never read past or overwritten.
    const std::string newer = "{\"format\":\"tsushimavr-crunch-save\",\"schema\":99,\"zones\":{}}";
    Put(main, newer);
    Put(bak, Serialize(a));
    r = LoadSlot(dir, "manual_0001", &got);
    Check("newer save: defaults, not the backup", r.tooNew && r.source == Source::Defaults);
    Check("newer save is not overwritten", !SaveSlot(dir, "manual_0001", b, &error));
    std::string still;
    Check("newer save unchanged", ReadWholeFile(main, &still) && still == newer);

    // Slot ids that are not file-safe are refused.
    Check("bad slot id refused", !SaveSlot(dir, "../evil", a, &error));
}

void TrackerTests() {
    SlotTracker t;
    SlotTracker::Tick k = t.OnClock(1000, 0);
    Check("first clock: nothing", !k.restarted && k.played == 0.0);
    k = t.OnClock(1000 + 1440, 1000);
    Check("a second of play", k.played == 1.0 && !k.restarted);
    k = t.OnClock(1000 + 1440 + 1440 * 60, 2000);
    Check("a big jump is not play", k.played == 0.0);
    t.OnRead("manual_0002", 3000);
    k = t.OnClock(5, 4000);
    Check("restart after a read is a load", k.restarted && k.loaded == "manual_0002");
    k = t.OnClock(2, 5000);
    Check("restart without a read keeps the slot", k.restarted && k.loaded.empty());
    t.OnRead("auto", 6000);
    k = t.OnClock(-14400, 6000 + SlotTracker::kWindowMs + 1);
    Check("a read too long ago is not a load", k.restarted && k.loaded.empty());
    k = t.OnClock(100, 7000);
    Check("from not set is not play", k.played == 0.0);
    t.OnRead("manual_0001", 8000);
    t.OnRead("manual_0004", 8100);
    k = t.OnClock(0, 9000);
    Check("the last read wins", k.loaded == "manual_0004");
}

void ApiTests(const std::wstring& dir) {
    ResetForTests();
    Check("not ready before Init", !Ready() && !OnGameSaved("auto"));
    Init(dir);
    Check("ready", Ready() && CurrentSlot() == kFallbackSlot);
    Check("unknown zone is occupied", Get("komatsu").state == ZoneState::Occupied && !Has("komatsu"));
    AdvancePlayClock(100.0);
    Set("komatsu", ZoneState::Freed);
    SetRaidIn("komatsu", 600.0);
    SetFlag("unlock.fast_travel", true);
    SetValue("loadout", "ronin");
    Check("set and get", Get("komatsu").state == ZoneState::Freed && Get("komatsu").changedAt == 100.0 &&
                             Get("komatsu").raidAt == 700.0);
    Check("flags", Flag("unlock.fast_travel") && !Flag("loadout") && Value("loadout") == "ronin" &&
                       Value("missing", "x") == "x");
    Check("dirty", Dirty());
    int saved = 0, loaded = 0;
    std::string lastSlot;
    const int savedId = OnSavedListener([&](std::string_view s) { ++saved; lastSlot = std::string(s); });
    const int id = OnLoadedListener([&](std::string_view s) { ++loaded; lastSlot = std::string(s); });
    Check("game saved", OnGameSaved("manual_0005") && saved == 1 && lastSlot == "manual_0005");
    Check("clean after save", !Dirty() && CurrentSlot() == "manual_0005");
    Set("komatsu", ZoneState::Contested);
    ClearFlag("loadout");
    LoadResult r = OnGameLoaded("manual_0005");
    Check("game loaded", r.source == Source::Main && loaded == 1 && Get("komatsu").state == ZoneState::Freed &&
                             Value("loadout") == "ronin" && PlayClock() == 100.0);
    r = OnGameLoaded("manual_0009");
    Check("a slot with no save: defaults", r.source == Source::Defaults && !Has("komatsu") &&
                                               CurrentSlot() == "manual_0009");
    r = OnGameLoaded("not a slot!");
    Check("an invalid slot is the fallback", CurrentSlot() == kFallbackSlot);
    RemoveListener(id);
    RemoveListener(savedId);
    OnGameLoaded("manual_0005");
    Check("listener removed", loaded == 3);

    // Threads: writers, readers and saves at once.
    std::vector<std::thread> threads;
    for (int t = 0; t < 4; ++t) {
        threads.emplace_back([t] {
            for (int i = 0; i < 300; ++i) {
                const std::string zone = "z" + std::to_string(t) + "_" + std::to_string(i % 10);
                Set(zone, (i & 1) ? ZoneState::Freed : ZoneState::Contested);
                SetValue("thread" + std::to_string(t), std::to_string(i));
                AdvancePlayClock(0.5);
                (void)Get(zone);
                (void)Snapshot();
            }
        });
    }
    threads.emplace_back([] {
        for (int i = 0; i < 20; ++i) OnGameSaved("auto");
    });
    for (auto& th : threads) th.join();
    Check("threads: every write kept", Value("thread0") == "299" && Value("thread3") == "299" &&
                                           Zones().size() >= 41);
    Check("threads: the clock adds up", PlayClock() == 100.0 + 4 * 300 * 0.5);
    Check("threads: a final save reads back", OnGameSaved("auto") && OnGameLoaded("auto").source == Source::Main &&
                                                  Value("thread2") == "299");
    ResetForTests();
}

}  // namespace

int main() {
    SetLogSink(&Catch);
    const std::wstring dir = TempDir();
    FormatTests();
    FileTests(dir);
    TrackerTests();
    ApiTests(dir);
    RemoveDir(dir);
    std::printf("crunchsave: self-test %s checks=%d failures=%d\n", g_failures ? "FAILED" : "PASSED",
                g_checks, g_failures);
    return g_failures ? 1 : 0;
}
