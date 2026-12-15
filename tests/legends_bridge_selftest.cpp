// Offline checks for the Legends bridge's probe (src/game/LegendsBridge.h, docs/LEGENDS-BRIDGE.md):
// the name hash, the pack table's search, the patterns, the following of ENSURE_DEFAULT_CHARACTERS'
// bytes, and oni.txt's `bridge_probe` word.
//
//   build\bin\legends_bridge_selftest.exe

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

#include "core/SigScan.h"
#include "game/LegendsBridge.h"
#include "game/OniGroups.h"

using namespace tsv;
using namespace tsv::legendsbridge;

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

void TestHash() {
    // The hashes the earlier research matched (title_background_selftest, LEGENDS-ENEMIES research).
    Check("hash: m_lm_menu", NameHash("m_lm_menu") == 0x1085E9F04A374F5DULL);
    Check("hash: m_lm_soul_link", NameHash("m_lm_soul_link") == 0x6F5D0EB465DCABA8ULL);
    Check("hash: empty", NameHash("") == 0);
    const PackName soul{"m_lm_soul_link", true, true};
    Check("pack hash: .sprig added", PackHash(soul) == NameHash("m_lm_soul_link.sprig"));
    const PackName hero{"hero", false, false};
    Check("pack hash: plain", PackHash(hero) == NameHash("hero"));
    Check("name of a pack hash", std::strcmp(PackNameOf(NameHash("m_lm_tengu.sprig")), "m_lm_tengu") == 0);
    Check("name of an unknown hash", PackNameOf(12345) == nullptr);
    char hex[24];
    Check("pack text: hex", std::strcmp(PackText(0xABCDEF, hex, sizeof(hex)), "0000000000ABCDEF") == 0);
    int legends = 0;
    for (const PackName& p : kPacks) legends += p.legends ? 1 : 0;
    Check("34 missions + sound + raid + heroine", legends == 37);
}

void TestFind() {
    // A table in the game's signed order, with hashes above 2^63 (negative) first.
    std::vector<uint64_t> t;
    for (const PackName& p : kPacks) t.push_back(PackHash(p));
    t.push_back(0x8000000000000001ULL);
    t.push_back(5);
    std::sort(t.begin(), t.end(),
              [](uint64_t a, uint64_t b) { return static_cast<int64_t>(a) < static_cast<int64_t>(b); });
    auto at = [&](int i, uint64_t* out) {
        *out = t[static_cast<size_t>(i)];
        return true;
    };
    const int n = static_cast<int>(t.size());
    bool all = true;
    for (int i = 0; i < n; ++i) all = all && FindPack(n, t[static_cast<size_t>(i)], at) == i;
    Check("find: every hash at its index", all);
    Check("find: the negative one", FindPack(n, 0x8000000000000001ULL, at) == 0);
    Check("find: not listed", FindPack(n, 6, at) == -1);
    Check("find: no table", FindPack(0, 5, at) == -1);
    Check("find: unreadable", FindPack(n, 5, [](int, uint64_t*) { return false; }) == -1);
}

void TestPatterns() {
    sigs::Pattern p;
    Check("pattern: ensure parses", sigs::Parse(kEnsurePattern, p) && p.bytes.size() == kEnsureSize);
    Check("pattern: factory parses", sigs::Parse(kFactoryPattern, p) && p.bytes.size() == kFactorySize);
    Check("pattern: mode parses", sigs::Parse(kModePattern, p) && p.bytes.size() == kModeSize);
    Check("pattern: set mode parses", sigs::Parse(kSetModePattern, p) && p.bytes.size() == kSetModeSize);
    Check("pattern: is legends parses",
          sigs::Parse(kIsLegendsPattern, p) && p.bytes.size() == kIsLegendsSize);
    // Every rel32 the probe follows is a wildcard in its pattern, and ends where an instruction does.
    sigs::Pattern e;
    sigs::Parse(kEnsurePattern, e);
    bool wild = true;
    for (Rel r : {kEnsureOwnReq, kEnsureRequests, kEnsureNewReq, kEnsureRegister, kEnsurePacks,
                  kEnsureFind, kEnsureAdd, kEnsureFlowArg, kEnsureFlow, kEnsureRelease, kEnsureRegFlag}) {
        for (int k = 0; k < 4; ++k) wild = wild && !e.keep[r.field + k];
        wild = wild && (r.end == r.field + 4 || r.end == r.field + 5);
    }
    Check("pattern: ensure's fields are wildcards", wild);
    // The opcodes before the loader's fields: lea rcx (48 8D 0D), call (E8), call (E8), mov rax (48 8B 05).
    Check("pattern: flow lea", e.bytes[kEnsureFlowArg.field - 1] == 0x0D && e.bytes[kEnsureFlowArg.field - 3] == 0x48);
    Check("pattern: flow call", e.bytes[kEnsureFlow.field - 1] == 0xE8);
    Check("pattern: release call after add [rcx+8], -1; jne",
          e.bytes[kEnsureRelease.field - 1] == 0xE8 && e.bytes[kEnsureRelease.field - 3] == 0x75 &&
              e.bytes[kEnsureRelease.field - 4] == 0xFF);
    Check("pattern: registration flag mov rax",
          e.bytes[kEnsureRegFlag.field - 1] == 0x05 && e.bytes[kEnsureRegFlag.field - 2] == 0x8B &&
              e.bytes[kEnsureRegFlag.field + 4] == 0x80);
    for (const char* q : {kNewReqPattern, kRegisterPattern, kAddPattern, kReleasePattern, kFlowPattern,
                          kReqDtorPattern}) {
        Check("pattern: a callee's parses", sigs::Parse(q, p) && p.bytes.size() >= 14);
    }
    // The deduplicating add, not the plain one (+0x91CC90: 41 8B F1 where the dedup has 41 8B E9).
    const uint8_t plain[] = {0x48, 0x89, 0x6C, 0x24, 0x10, 0x48, 0x89, 0x74, 0x24, 0x18, 0x48, 0x89, 0x7C,
                             0x24, 0x20, 0x41, 0x56, 0x48, 0x83, 0xEC, 0x20, 0x41, 0x8B, 0xF1, 0x49, 0x8B,
                             0xE8, 0x48, 0x8B, 0xFA, 0x4C, 0x8B, 0xF1, 0x49, 0x83, 0xF8, 0xFF};
    sigs::Parse(kAddPattern, p);
    size_t where = 0;
    Check("pattern: the add is not the plain one",
          sigs::FindAll(plain, sizeof(plain), p, &where, 1) == 0 && p.bytes.size() == sizeof(plain));
    // The build's own bytes of the release (+0x7E0560) and the flow test (+0x59A9F0).
    const uint8_t release[] = {0x48, 0x85, 0xC9, 0x74, 0x0C, 0x48, 0x8B, 0x01, 0xBA,
                               0x01, 0x00, 0x00, 0x00, 0x48, 0xFF, 0x60, 0x10};
    sigs::Parse(kReleasePattern, p);
    Check("pattern: release matches the build", sigs::FindAll(release, sizeof(release), p, &where, 1) == 1);
    const uint8_t flow[] = {0x48, 0x83, 0xEC, 0x28, 0x48, 0x81, 0xC1, 0x88, 0xE9, 0x01, 0x00, 0xE8,
                            0xF0, 0x58, 0xF7, 0xFF, 0x83, 0xF8, 0x03, 0x74, 0x0C, 0x83, 0xF8, 0x16};
    sigs::Parse(kFlowPattern, p);
    Check("pattern: flow matches the build", sigs::FindAll(flow, sizeof(flow), p, &where, 1) == 1);
    sigs::Pattern f;
    sigs::Parse(kFactoryPattern, f);
    Check("pattern: the factory's lea is last", kFactorySlots.end == kFactorySize && !f.keep[kFactorySlots.field]);
    Check("pattern: 60 factory slots (cmp r8d, 0x3B)", f.bytes[3] == 0x3B && kFactorySlotCount == 60);
}

void TestFollow() {
    // ENSURE's bytes as the build has them (its rel32 fields set from the build's targets).
    std::vector<uint8_t> code(kEnsureSize, 0x90);
    const uint32_t fn = 0x657EA0;
    auto put = [&](Rel r, uint32_t target) {
        const int32_t d = static_cast<int32_t>(static_cast<int64_t>(target) - (fn + r.end));
        std::memcpy(code.data() + r.field, &d, 4);
    };
    put(kEnsureOwnReq, 0x33C8B28);
    put(kEnsureRequests, 0x180BE70);
    put(kEnsureNewReq, 0x91DF40);
    put(kEnsureRegister, 0x91C5D0);
    put(kEnsurePacks, 0x149BB60);
    put(kEnsureFind, 0x4ECBE0);
    put(kEnsureAdd, 0x91CD10);
    put(kEnsureFlowArg, 0x1ED1FD0);
    put(kEnsureFlow, 0x59A9F0);
    put(kEnsureRelease, 0x7E0560);
    put(kEnsureRegFlag, 0x1EF0958);
    Found f;
    FollowEnsure(code.data(), fn, &f);
    Check("follow: requests", f.requests == 0x180BE70);
    Check("follow: own request", f.ensureReq == 0x33C8B28);
    Check("follow: NewPackReq", f.newReq == 0x91DF40);
    Check("follow: RegisterReq", f.registerReq == 0x91C5D0);
    Check("follow: pack table", f.packs == 0x149BB60);
    Check("follow: FindPack", f.findPack == 0x4ECBE0);
    Check("follow: AddPackToReq", f.addPack == 0x91CD10);
    Check("follow: packs ready", f.Packs() && !f.Mode());
    Check("follow: flow test", f.flow == 0x59A9F0 && f.flowArg == 0x1ED1FD0);
    Check("follow: release", f.release == 0x7E0560);
    Check("follow: registration flag", f.regFlag == 0x1EF0958);
    // The mode reader: the byte +0x1D865F8 and the inventory +0x1CF52B0 (+0x91348 apart).
    std::vector<uint8_t> mode(kModeSize, 0x90);
    const uint32_t at = 0x59C1BB;
    auto putm = [&](Rel r, uint32_t target) {
        const int32_t d = static_cast<int32_t>(static_cast<int64_t>(target) - (at + r.end));
        std::memcpy(mode.data() + r.field, &d, 4);
    };
    putm(kModeByte, 0x1D865F8);
    putm(kModeInventory, 0x1CF52B0);
    Check("follow: mode byte", Target(mode.data(), at, kModeByte) == 0x1D865F8);
    Check("follow: inventory", Target(mode.data(), at, kModeInventory) == 0x1CF52B0);
    Check("the byte is the inventory's +0x91348", 0x1D865F8 - 0x1CF52B0 == 0x91348);
}

void TestWord() {
    int bad = -1;
    onigroups::Settings s = onigroups::Parse(true, "bridge_probe\n", &bad);
    Check("oni.txt: bridge_probe", s.on && s.bridgeProbe && bad == 0);
    s = onigroups::Parse(true, "groups 2\n", &bad);
    Check("oni.txt: no bridge_probe by default", !s.bridgeProbe);
    s = onigroups::Parse(true, "off bridge_probe", &bad);
    Check("oni.txt: off keeps the probe word", !s.on && s.bridgeProbe);
    Check("oni.txt: the word changes Same",
          !onigroups::Same(onigroups::Parse(true, "bridge_probe"), onigroups::Parse(true, "")));
    Check("oni.txt: shipped text has no probe", !onigroups::Parse(true, onigroups::kShippedText).bridgeProbe);
}

void TestAppend() {
    char out[8];
    size_t at = 0;
    Append(out, sizeof(out), &at, "%s", "abcdefghijk");
    Check("append: clipped", at == sizeof(out) - 1 && std::strlen(out) == sizeof(out) - 1);
    Append(out, sizeof(out), &at, "%s", "more");
    Check("append: full stays full", at == sizeof(out) - 1);
    Check("mode names", std::strcmp(ModeName(0), "single player") == 0 &&
                            std::strcmp(ModeName(1), "Legends") == 0);
}

Found FullFound() {
    Found f;
    f.ensure = 0x657EA0;
    f.requests = 0x180BE70;
    f.packs = 0x149BB60;
    f.newReq = 0x91DF40;
    f.registerReq = 0x91C5D0;
    f.addPack = 0x91CD10;
    f.findPack = 0x4ECBE0;
    f.release = 0x7E0560;
    f.flow = 0x59A9F0;
    f.flowArg = 0x1ED1FD0;
    f.regFlag = 0x1EF0958;
    f.calleesChecked = true;
    f.slots = 0x33C88E0;
    f.modeByte = 0x1D865F8;
    f.inventory = 0x1CF52B0;
    f.modeField = 0x91348;
    f.isLegends = 0x59A960;
    f.isLegendsReadsMode = true;
    return f;
}

void TestGuard() {
    const char* why = "";
    Found f = FullFound();
    Check("guard: all found passes", GuardOk(f, &why));
    f.release = 0;
    Check("guard: no release fails", !GuardOk(f, &why) && std::strstr(why, "callee"));
    f = FullFound();
    f.calleesChecked = false;
    Check("guard: callee bytes differ fails", !GuardOk(f, &why) && std::strstr(why, "first bytes"));
    f = FullFound();
    f.slots = 0;
    Check("guard: no factory slots fails", !GuardOk(f, &why));
    f = FullFound();
    f.isLegendsReadsMode = false;
    Check("guard: IsLegends reading another byte fails", !GuardOk(f, &why));
    f = FullFound();
    f.modeField = 0x91340;
    Check("guard: the byte not the field fails", !GuardOk(f, &why));
    Check("guard: nothing found fails", !GuardOk(Found{}, &why) && std::strstr(why, "ENSURE"));
}

void TestPlan() {
    Plan p = PlanFor("m_lm_soul_link");
    Check("plan: soul link", p.ok && p.category == 29 && p.hash == NameHash("m_lm_soul_link.sprig"));
    p = PlanFor("M_LM_Soul_Link.sprig");
    Check("plan: case and .sprig", p.ok && std::strcmp(p.name, "m_lm_soul_link") == 0);
    Check("plan: tengu", PlanFor("m_lm_tengu").ok);
    Check("plan: never the lobby menu", !PlanFor("m_lm_menu").ok);
    Check("plan: not a mission (sound)", !PlanFor("legends_mode_sound").ok);
    Check("plan: not a mission (heroine)", !PlanFor("heroine").ok);
    Check("plan: a story pack", !PlanFor("core_common").ok);
    Check("plan: unknown", !PlanFor("m_lm_nothing").ok);
    Check("plan: empty", !PlanFor("").ok && !PlanFor(nullptr).ok);
    Check("category 29 is the warp's bit", kMissionBit == 0x20000000ull);
}

LoadInput Good() {
    LoadInput in;
    in.wanted = in.playing = in.guardOk = in.planOk = in.listed = in.modeStory = in.flowOk = true;
    in.backup = 0;
    return in;
}

void TestDecide() {
    LoadInput in = Good();
    LoadDecision d = Decide(LoadState::Off, in);
    Check("decide: off -> backup first", d.next == LoadState::Backup && d.act == LoadDo::StartBackup);
    d = Decide(LoadState::Backup, in);
    Check("decide: backup running waits", d.next == LoadState::Backup && d.act == LoadDo::WaitBackup);
    in.backup = -1;
    d = Decide(LoadState::Backup, in);
    Check("decide: backup failed refuses", d.next == LoadState::Refused && d.act == LoadDo::Refuse);
    in.backup = 1;
    d = Decide(LoadState::Backup, in);
    Check("decide: backed up -> request", d.next == LoadState::Held && d.act == LoadDo::Request);
    in.flowOk = false;
    d = Decide(LoadState::Backup, in);
    Check("decide: flow not now waits", d.next == LoadState::Backup && d.act == LoadDo::WaitFlow);
    in = Good();
    in.backup = 1;
    in.modeStory = false;
    d = Decide(LoadState::Backup, in);
    Check("decide: mode not story after backup refuses", d.next == LoadState::Refused);
    in = Good();
    in.guardOk = false;
    d = Decide(LoadState::Off, in);
    Check("decide: guard failed refuses, no backup", d.next == LoadState::Refused && d.act == LoadDo::Refuse);
    in = Good();
    in.listed = false;
    Check("decide: not listed refuses", Decide(LoadState::Off, in).act == LoadDo::Refuse);
    in = Good();
    in.planOk = false;
    Check("decide: bad word refuses", Decide(LoadState::Off, in).act == LoadDo::Refuse);
    in = Good();
    in.modeStory = false;
    Check("decide: not story refuses", Decide(LoadState::Off, in).act == LoadDo::Refuse);
    in = Good();
    in.playing = false;
    Check("decide: waits for play", Decide(LoadState::Off, in).act == LoadDo::Nothing);
    // Held.
    in = Good();
    Check("decide: held stays", Decide(LoadState::Held, in).act == LoadDo::Nothing);
    in.wanted = false;
    d = Decide(LoadState::Held, in);
    Check("decide: word gone drops", d.next == LoadState::Off && d.act == LoadDo::Drop);
    in = Good();
    in.modeStory = false;
    d = Decide(LoadState::Held, in);
    Check("decide: mode change drops for good", d.next == LoadState::Dropped && d.act == LoadDo::Drop);
    in = Good();
    in.playing = false;
    d = Decide(LoadState::Held, in);
    Check("decide: play stopped drops", d.next == LoadState::Dropped && d.act == LoadDo::Drop);
    in = Good();
    Check("decide: dropped never asks again", Decide(LoadState::Dropped, in).act == LoadDo::Nothing);
    Check("decide: refused never asks again", Decide(LoadState::Refused, in).act == LoadDo::Nothing);
    in.wanted = false;
    d = Decide(LoadState::Refused, in);
    Check("decide: word gone forgets a refusal", d.next == LoadState::Off && d.act == LoadDo::Forget);
    Check("decide: off stays off", Decide(LoadState::Off, in).act == LoadDo::Nothing);
    in = Good();
    in.wanted = false;
    in.backup = 0;
    d = Decide(LoadState::Backup, in);
    Check("decide: word gone during the backup forgets (nothing held)", d.act == LoadDo::Forget);
}

void TestStatus() {
    Check("status: first always", StatusDue(0, 0, true));
    Check("status: each second early", StatusDue(5000, 1000, false) && !StatusDue(5000, 999, false));
    Check("status: each 10 s later", !StatusDue(31000, 5000, false) && StatusDue(31000, 10000, false));
    char out[128];
    SlotChange(0, (1ull << 15) | (1ull << 46), out, sizeof(out));
    Check("slots: filled", std::strcmp(out, "slot 15 FILLED, slot 46 FILLED") == 0);
    SlotChange(1ull << 3, 0, out, sizeof(out));
    Check("slots: emptied", std::strcmp(out, "slot 3 emptied") == 0);
    SlotChange(7, 7, out, sizeof(out));
    Check("slots: none", std::strcmp(out, "none") == 0);
    Check("phase: settled", std::strncmp(CategoryPhase(0x800100, 0, kMissionBit), "settled", 7) == 0);
    Check("phase: busy A", std::strstr(CategoryPhase(kMissionBit, 0, kMissionBit), "+0x78") != nullptr);
    Check("phase: busy B", std::strstr(CategoryPhase(0, kMissionBit, kMissionBit), "+0x80") != nullptr);
}

void TestLoadWords() {
    int bad = 0;
    onigroups::Settings s = onigroups::Parse(true, "bridge_load M_LM_Soul_Link\n", &bad);
    Check("oni.txt: bridge_load takes its package", std::strcmp(s.bridgeLoad, "m_lm_soul_link") == 0 && bad == 0);
    Check("oni.txt: no unload by default", !s.bridgeUnload && !s.oniMoves);
    s = onigroups::Parse(true, "bridge_load m_lm_tengu bridge_unload oni_moves groups 3", &bad);
    Check("oni.txt: unload and oni_moves", s.bridgeUnload && s.oniMoves && s.groups == 3 && bad == 0 &&
                                               std::strcmp(s.bridgeLoad, "m_lm_tengu") == 0);
    s = onigroups::Parse(true, "bridge_load", &bad);
    Check("oni.txt: bridge_load alone is not understood", s.bridgeLoad[0] == 0 && bad == 1);
    Check("oni.txt: the package changes Same",
          !onigroups::Same(onigroups::Parse(true, "bridge_load m_lm_tengu"),
                           onigroups::Parse(true, "bridge_load m_lm_soul_link")));
    Check("oni.txt: unload changes Same",
          !onigroups::Same(onigroups::Parse(true, "bridge_unload"), onigroups::Parse(true, "")));
    const onigroups::Settings shipped = onigroups::Parse(true, onigroups::kShippedText);
    Check("oni.txt: shipped text loads nothing", shipped.bridgeLoad[0] == 0 && !shipped.oniMoves);
    s = onigroups::Parse(true, "bridge_load m_lm_a_very_long_name_that_goes_past_the_end_of_the_buffer_xx", &bad);
    Check("oni.txt: a long package word is cut", std::strlen(s.bridgeLoad) == sizeof(s.bridgeLoad) - 1);
}

// `bridge_hub` (docs/LEGENDS-HUB-MENU.md): +0x5102F0's pick, ENSURE's rule, the names, the word.
void TestHub() {
    Check("hub: ghost_title's hash", NameHash("ghost_title") == kTitleWorldHash);
    const int none[] = {5, 7, 2};
    Check("hub: no kind of 1/3/14/22 -> -1", FirstWorldKind(none, 3) == -1);
    Check("hub: nothing -> -1", FirstWorldKind(none, 0) == -1);
    const int story[] = {5, 3, 22};
    Check("hub: the first of 1/3/14/22 wins", FirstWorldKind(story, 3) == 3);
    const int title[] = {14, 3};
    Check("hub: 14 before 3 -> 14", FirstWorldKind(title, 2) == 14);
    Check("hub: 3 and 22 allow a request", PackRequestAllowed(3) && PackRequestAllowed(22));
    Check("hub: 1, 14, -1 do not", !PackRequestAllowed(1) && !PackRequestAllowed(14) && !PackRequestAllowed(-1));
    Check("hub: the title named", WorldNameOf(kTitleWorldHash) != nullptr);
    Check("hub: the island named", WorldNameOf(NameHash("tsu")) != nullptr);
    Check("hub: no world named", WorldNameOf(~0ull) != nullptr);
    Check("hub: an unknown hash not named", WorldNameOf(12345) == nullptr);
    Check("hub: the flow pattern's disp32 is at 7",
          std::strncmp(kFlowPattern + kFlowRecordField * 3, "?? ?? ?? ??", 11) == 0);
    Check("hub: due at the first look", HubDue(true, false, 0));
    Check("hub: due on a change", HubDue(false, true, 10));
    Check("hub: not due before 10 s", !HubDue(false, false, kHubEveryMs - 1));
    Check("hub: due at 10 s", HubDue(false, false, kHubEveryMs));
    int bad = -1;
    onigroups::Settings s = onigroups::Parse(true, "off bridge_hub", &bad);
    Check("oni.txt: bridge_hub", !s.on && s.bridgeHub && bad == 0);
    Check("oni.txt: no bridge_hub by default", !onigroups::Parse(true, "groups 2").bridgeHub);
    Check("oni.txt: bridge_hub changes Same",
          !onigroups::Same(onigroups::Parse(true, "bridge_hub"), onigroups::Parse(true, "")));
    Check("oni.txt: shipped text has no bridge_hub", !onigroups::Parse(true, onigroups::kShippedText).bridgeHub);
}

}  // namespace

int main() {
    TestHash();
    TestFind();
    TestPatterns();
    TestFollow();
    TestWord();
    TestAppend();
    TestGuard();
    TestPlan();
    TestDecide();
    TestStatus();
    TestLoadWords();
    TestHub();
    std::printf("legends_bridge_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
