// Offline checks for what takes a dead person out of the game's world (src/game/CorpseProbe.h,
// docs/CORPSE-LIFETIME.md):
// 1. corpse_probe.txt's words and ranges (off without the file).
// 2. Why a body is still there, in the order the game's own test asks (+0x70F950).
// 3. What changed, in order, and that the first changes are never lost.
// 4. Who took him, from the functions on the game's stack.
// 5. When a line is due (never twice in a second), and lines that are cut, not overrun.
// 6. With the game's exe (argv[1], TSUSHIMAVR_GAME_EXE or the Steam folder; skipped without):
//    the bytes the offsets were read from, and that each known function does call an end.

#include <cfloat>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include "core/ModSwitches.h"
#include "debug/AllFoes.h"
#include "game/CorpseProbe.h"

using namespace tsv::corpseprobe;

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

void TestParse() {
    Check("words: off without the file", !Parse(false, "").on);
    const Config d = Parse(true, "");
    Check("words: on with an empty file, the defaults", d.on && d.range == 3000.0f && d.every == 5.0f);
    const Config c = Parse(true, "range 60 every 1 # a note");
    Check("words: range and every", c.on && c.range == 6000.0f && c.every == 1.0f);
    const Config bad = Parse(true, "range 9999 every 0.1 nonsense");
    Check("words: out of range is left as it was", bad.on && bad.range == 3000.0f && bad.every == 5.0f);
    Check("words: off in the file", !Parse(true, "off").on);
}

// A body lying 50 m from the camera, in a live encounter with no timeouts, at clock 100 s.
World At100() {
    World w;
    w.clock = 144000;
    w.people = 20;
    w.camera = true;
    return w;
}
Fields Lying() {
    Fields f;
    f.life = kDead;
    f.palette = true;
    f.at[0] = 5000.0f;
    f.member = true;
    f.memberState = 3;
    f.state = 2;
    f.director = 1;
    f.deferAfter = f.forceAfter = FLT_MAX;
    return f;
}
Fields Queued() {
    Fields f = Lying();
    f.list = 2;
    f.deadline = 144000 - 1440;
    f.distance = 7000.0f;
    return f;
}

void TestJudge() {
    const World w = At100();
    Check("stay: not queued", Judge(w, Lying()) == Stay::NotQueued);
    Fields f = Queued();
    Check("stay: queued at 50 m of 70", Judge(w, f) == Stay::Near);
    f.at[0] = 7000.0f;
    Check("stay: at 70 m only the view keeps him", Judge(w, f) == Stay::InView);
    f.rule = 2;
    Check("stay: rule 2 never", Judge(w, f) == Stay::Kept);
    f.flags = 1;
    Check("stay: hidden comes before the rule", Judge(w, f) == Stay::Hidden);
    f.deadline = w.clock + 1;
    Check("stay: before his time nothing takes him", Judge(w, f) == Stay::Early);
    f.flags = 8;
    Check("stay: ended", Judge(w, f) == Stay::Leaving);
    World paused = w;
    paused.paused = 1;
    Check("stay: paused", Judge(paused, Queued()) == Stay::Paused);
    // Rule 1: near and in view, but only in a crowd and 3 s past his time.
    f = Queued();
    f.rule = 1;
    World crowd = w;
    crowd.people = kCrowd + 1;
    Check("stay: rule 1, 1 s past: near", Judge(crowd, f) == Stay::Near);
    f.deadline = w.clock - 4 * 1440;
    Check("stay: rule 1, a crowd, 4 s past: any moment", Judge(crowd, f) == Stay::Crowded);
    crowd.people = kCrowd;
    Check("stay: rule 1, no crowd: near", Judge(crowd, f) == Stay::Near);
    World blind = w;
    blind.camera = false;
    Check("stay: no camera read: not called near", Judge(blind, Queued()) == Stay::InView);
    Check("time: the clock runs 1440 a second", SecondsBetween(0, 1440) == 1.0f && SecondsBetween(1440, 0) == -1.0f);
    Check("timeouts: FLT_MAX is never", !HasTimeout(FLT_MAX) && !HasTimeout(NAN) && HasTimeout(0.0f) && HasTimeout(30.0f));
}

void TestHistory() {
    const World w = At100();
    History h;
    Check("changes: the same fields change nothing", Compare(w, Lying(), w, Lying(), 1.0f, &h) == 0 && h.Count() == 0);
    // The place put away: the state and the queue in one look: the state is the cause.
    Fields b = Queued();
    b.state = 0;
    Check("changes: two", Compare(w, Lying(), w, b, 12.0f, &h) == 2);
    Check("changes: the encounter before the queue", h.At(0).what == What::State && h.At(1).what == What::Queued);
    Check("changes: from and to", h.At(0).from == 2 && h.At(0).to == 0 && h.At(1).to == 2);
    Fields far = b;
    far.at[0] = 7100.0f;
    Check("changes: far enough, once", Compare(w, b, w, far, 40.0f, &h) == 1 && h.Last().what == What::Far);
    Fields out = far;
    out.list = 0;
    out.flags = 8;
    Compare(w, far, w, out, 41.0f, &h);
    Check("changes: out of the queue, then ending", h.At(3).what == What::Unqueued && h.At(4).what == What::Ending);
    char text[512];
    DescribeHistory(h, text, sizeof(text));
    Check("changes: said in order",
          std::strstr(text, "changed first: his encounter's state at 12.0 s (2 to 0), then queued") == text);
    for (int i = 0; i < 20; ++i) h.Note(What::Rule, 50.0f + static_cast<float>(i), i, i + 1);
    Check("changes: the first is never lost", h.At(0).what == What::State && h.Kept() == History::kFirst && h.Count() == 25);
    DescribeHistory(h, text, sizeof(text));
    Check("changes: the rest counted, the newest said",
          std::strstr(text, "then 18 more, the last his own rule at 69.0 s") != nullptr);
    DescribeHistory(History{}, text, sizeof(text));
    Check("changes: none", std::strcmp(text, "nothing changed first") == 0);
    // Without a group its fields are not compared (they are not read).
    Fields alone = Lying();
    alone.member = false;
    alone.state = 9;
    History g;
    Check("changes: the group lost, not its state too", Compare(w, Lying(), w, alone, 3.0f, &g) == 1 && g.Last().what == What::Member);
}

void TestCause() {
    const auto cause = [](std::vector<uint32_t> fn) { return CauseOf(fn.data(), static_cast<int>(fn.size())); };
    Check("cause: the cleanup", cause({0x849E30, 0x9D5FD0, 0x710F60, 0x59C830}) == Cause::Cleanup);
    Check("cause: the forced timeout", cause({0x849E30, 0xB94810, 0xB4D710, 0x8CAD00, 0x8CD420}) == Cause::ForcedTimeout);
    Check("cause: the encounter", cause({0x849E30, 0xB94810, 0xB4D710, 0xB4D7E0, 0x8C0F10}) == Cause::Encounter);
    Check("cause: an unload wins over the group it ends",
          cause({0x849E30, 0xB94810, 0xB4D710, 0xB4D7E0, 0xB4AE80, 0x849E30, 0x9A0450}) == Cause::Unload);
    Check("cause: the group", cause({0x849E30, 0xB4AE80, 0x849E30, 0x123456}) == Cause::Group);
    Check("cause: the mod (the stack leaves the game at the end's caller)", cause({0x849E30}) == Cause::Mod);
    Check("cause: another caller is not guessed", cause({0x849E30, 0x123456}) == Cause::Unknown);
    Check("cause: no stack", CauseOf(nullptr, 0) == Cause::Unknown);
}

void TestLines() {
    Check("line: never twice in a second", !LineDue(10.9, 10.0, true, 5.0f));
    Check("line: a change after a second", LineDue(11.0, 10.0, true, 5.0f));
    Check("line: nothing new waits", !LineDue(14.0, 10.0, false, 5.0f) && LineDue(15.0, 10.0, false, 5.0f));
    char text[512];
    DescribeFields(At100(), Queued(), text, sizeof(text));
    Check("line: a queued body", std::strstr(text, "50.0 m from the camera; queued, too near the camera to go "
                                                   "(list 2, due 1.0 s ago, goes past 70 m)") == text);
    Check("line: its encounter", std::strstr(text, "encounter state 2, director 1, its dead queued after never, "
                                                   "forced after never, member state 3") != nullptr);
    char small[24];
    std::memset(small, 'x', sizeof(small));
    DescribeFields(At100(), Queued(), small, sizeof(small) - 1);
    Check("line: cut, not overrun", small[sizeof(small) - 1] == 'x' && std::strlen(small) < sizeof(small) - 1);
    for (int i = 0; i <= static_cast<int>(What::Far); ++i) Check("text: every change", WhatText(static_cast<What>(i))[0] != '?');
    for (int i = 0; i <= static_cast<int>(Stay::Crowded); ++i) Check("text: every reason", StayText(static_cast<Stay>(i))[0] != '?');
    for (int i = 0; i <= static_cast<int>(Cause::Mod); ++i) Check("text: every cause", CauseText(static_cast<Cause>(i))[0] != '?');
}

// --- The game's exe -----------------------------------------------------------------------------

struct Exe {
    std::vector<uint8_t> file;
    struct Section {
        char name[9];
        uint32_t rva, size, raw, rawSize;
    };
    std::vector<Section> sections;
    const uint8_t* At(uint32_t rva, size_t size) const {
        for (const Section& s : sections) {
            const uint32_t n = s.size < s.rawSize ? s.size : s.rawSize;
            if (rva >= s.rva && rva + size <= s.rva + n) return file.data() + s.raw + (rva - s.rva);
        }
        return nullptr;
    }
    const Section* Text() const {
        for (const Section& s : sections) {
            if (std::strcmp(s.name, ".text") == 0) return &s;
        }
        return nullptr;
    }
};

bool Load(const std::string& path, Exe& e) {
    std::ifstream f(path, std::ios::binary);
    e.file.assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
    auto u16 = [&](size_t o) { uint16_t v; std::memcpy(&v, &e.file[o], 2); return v; };
    auto u32 = [&](size_t o) { uint32_t v; std::memcpy(&v, &e.file[o], 4); return v; };
    if (e.file.size() < 0x400 || e.file[0] != 'M' || e.file[1] != 'Z') return false;
    const size_t pe = u32(0x3C);
    if (pe + 24 > e.file.size() || u32(pe) != 0x00004550) return false;
    const uint16_t count = u16(pe + 6);
    const size_t first = pe + 24 + u16(pe + 20);
    for (uint16_t i = 0; i < count; ++i) {
        const size_t s = first + i * 40;
        if (s + 40 > e.file.size()) return false;
        Exe::Section sec{};
        std::memcpy(sec.name, &e.file[s], 8);
        sec.size = u32(s + 8);
        sec.rva = u32(s + 12);
        sec.rawSize = u32(s + 16);
        sec.raw = u32(s + 20);
        e.sections.push_back(sec);
    }
    return true;
}

// `call to` at `rva`.
bool Calls(const Exe& exe, uint32_t rva, uint32_t to) {
    const uint8_t* c = exe.At(rva, 5);
    int32_t rel = 0;
    if (!c || c[0] != 0xE8) return false;
    std::memcpy(&rel, c + 1, 4);
    return rva + 5 + static_cast<uint32_t>(rel) == to;
}
bool Is(const Exe& exe, uint32_t rva, std::vector<uint8_t> bytes) {
    const uint8_t* c = exe.At(rva, bytes.size());
    return c && std::memcmp(c, bytes.data(), bytes.size()) == 0;
}

void TestGame(const std::string& path) {
    Exe exe;
    if (!Load(path, exe)) {
        std::printf("skipped: no game exe at %s\n", path.c_str());
        return;
    }
    if (exe.file.size() != tsv::modswitch::kPinnedSize) {
        std::printf("skipped: not the pinned build (%zu bytes)\n", exe.file.size());
        return;
    }
    for (const Code& code : kCode) {
        const uint8_t* c = exe.At(code.rva, static_cast<size_t>(code.size));
        Check(code.what, c && std::memcmp(c, code.bytes, static_cast<size_t>(code.size)) == 0);
    }
    const uint8_t* take = exe.At(static_cast<uint32_t>(tsv::allfoes::kTakeFromWorld), sizeof(tsv::allfoes::kTakeCode));
    Check("exe: the notice's function", take && std::memcmp(take, tsv::allfoes::kTakeCode, sizeof(tsv::allfoes::kTakeCode)) == 0);
    Check("exe: the end sets flag 8",
          Is(exe, 0x84A161, {0x0C, 0x08}));
    // Each cause's function does reach the end, by the call its stack will show.
    Check("exe: the unload ends the world's roots", Calls(exe, 0x9A0AA4, kEndEntity));
    Check("exe: the cleanup ends the first list's", Calls(exe, 0x71124E, kEndEntity));
    Check("exe: and the second list's through his source", Calls(exe, 0x7111A7, 0x9D5FD0));
    Check("exe: the dead timeouts go to the member's unspawn", Calls(exe, 0x8CAE5E, 0xB4D710));
    Check("exe: the group's end unspawns everyone", Calls(exe, 0xB4AE97, 0xB4D7E0));
    Check("exe: the encounter's state does too", Calls(exe, 0x8C10F1, 0xB4D7E0) && Calls(exe, 0x8C118D, 0xB4D7E0));
    Check("exe: the one unspawn ends or queues", Calls(exe, 0xB948A4, kEndEntity));
    // His rule's default: the constructor's esi, and the script's INHIBIT_DEFER_UNSPAWN.
    Check("exe: the rule's setter for never", Is(exe, 0xCF1280, {0xC7, 0x81, 0x90, 0x06, 0x00, 0x00, 0x02}));
}

}  // namespace

int main(int argc, char** argv) {
    TestParse();
    TestJudge();
    TestHistory();
    TestCause();
    TestLines();
    std::string exe = argc > 1 ? argv[1] : "";
    if (exe.empty()) {
        if (const char* env = std::getenv("TSUSHIMAVR_GAME_EXE")) exe = env;
    }
    if (exe.empty()) {
        exe = "C:\\Program Files (x86)\\Steam\\steamapps\\common\\Ghost of Tsushima DIRECTOR'S "
              "CUT\\GhostOfTsushima.exe";
    }
    TestGame(exe);
    std::printf("corpse_probe_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
