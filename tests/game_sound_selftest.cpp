// Offline checks for the game's own sounds (src/game/GameSoundLogic.h): the settings in
// mushin_sound.txt, the sound probe's window around the game's slow motion, and the focus's
// start and end steps, and the block list of the events the mod mutes (sound_block.txt).
// docs/GAME-SOUND.md.
//
//   build\bin\game_sound_selftest.exe

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "game/GameSoundLogic.h"
#include "game/VoicePitchLogic.h"
#include "game/VoiceSlowLogic.h"

using namespace tsv::gamesound;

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

void TestIds() {
    Check("id: Wwise's None is FNV-1 of none", WwiseId("none") == kStateNone);
    Check("id: lower case", WwiseId("None") == kStateNone);
    Check("id: the empty name", WwiseId("") == 2166136261u);
}

void TestSettings() {
    const Settings none = ParseSettings("");
    Check("settings: on by default", none.enabled);
    Check("settings: no events by default", none.startEvent == 0 && none.endEvent == 0);
    Check("settings: the parry's state by default",
          none.stateCount == 1 && none.states[0].group == kParryStateGroup &&
              none.states[0].state == kParryState && none.states[0].priority == 0x50);
    Check("settings: the global object by default", none.object == 4);
    Check("settings: no rtpc by default", none.rtpcCount == 0);
    Check("settings: 15 s at most by default", none.maxMs == 15000);

    const Settings s = ParseSettings(
        "# the probe bout's IDs\r\n"
        "start 0x1A2B3C4D\r\n"
        "end 305419896   # decimal\r\n"
        "rtpc 0xDEADBEEF 1.5\r\n"
        "rtpc @Slowmo_Amount -2\r\n"
        "object 0\r\n"
        "max_ms 8000\r\n");
    Check("settings: start in hex", s.startEvent == 0x1A2B3C4Du);
    Check("settings: end in decimal", s.endEvent == 305419896u);
    Check("settings: two rtpcs", s.rtpcCount == 2);
    Check("settings: the first rtpc", s.rtpcs[0].id == 0xDEADBEEFu && s.rtpcs[0].value == 1.5f);
    Check("settings: an rtpc by name",
          s.rtpcs[1].id == WwiseId("slowmo_amount") && s.rtpcs[1].value == -2.0f);
    Check("settings: object", s.object == 0);
    Check("settings: max_ms", s.maxMs == 8000);
    Check("settings: the default state kept", s.stateCount == 1 &&
                                                   s.states[0].group == kParryStateGroup);
    Check("settings: every line understood", s.errors == 0);

    const Settings st = ParseSettings("state 0x11 0x22\nstate 0x33 0x44 7\n");
    Check("settings: a state line replaces the default",
          st.stateCount == 2 && st.states[0].group == 0x11 && st.states[0].state == 0x22 &&
              st.states[0].priority == 0x50);
    Check("settings: a state's priority", st.states[1].group == 0x33 && st.states[1].priority == 7);

    const Settings ns = ParseSettings("nostate\nstart 9");
    Check("settings: nostate", ns.stateCount == 0 && ns.startEvent == 9 && ns.errors == 0);

    const Settings off = ParseSettings("off\n");
    Check("settings: off", !off.enabled);

    const Settings bad = ParseSettings(
        "start\nstart xyz\nend 0x100000000\nrtpc 5\nrtpc 0 1\nstate 0 1\nmax_ms 5\nfoo 1\n"
        "start 0x10\n");
    Check("settings: bad lines counted", bad.errors == 8);
    Check("settings: a good line after bad ones", bad.startEvent == 0x10);
    Check("settings: a bad state keeps the default", bad.stateCount == 1);

    const Settings many = ParseSettings("rtpc 1 1\nrtpc 2 1\nrtpc 3 1\nrtpc 4 1\nrtpc 5 1\n");
    Check("settings: four rtpcs at most", many.rtpcCount == kMaxRtpcs && many.errors == 1);
}

void TestDrop() {
    DropDetector d;
    Check("drop: normal speed", !d.Update(1.0f));
    Check("drop: a pause is not a drop", !d.Update(0.0f));
    Check("drop: unreadable", !d.Update(NAN));
    Check("drop: still above", !d.Update(0.6f));
    Check("drop: below 0.5", d.Update(0.1f));
    Check("drop: once", !d.Update(0.1f));
    Check("drop: a pause in the slow motion", !d.Update(0.0f));
    Check("drop: still slow after the pause", !d.Update(0.2f));
    Check("drop: climbing back", !d.Update(0.45f));
    Check("drop: back to normal", !d.Update(1.0f));
    Check("drop: a second one", d.Update(0.1f));

    DropDetector fromPause;
    Check("drop: a pause first", !fromPause.Update(0.0f));
    Check("drop: slow right after the start counts", fromPause.Update(0.1f));
}

void TestWindow() {
    Check("window: the drop itself", InWindow(10000, 10000));
    Check("window: 0.5 s before", InWindow(9500, 10000));
    Check("window: 0.5 s after", InWindow(10500, 10000));
    Check("window: too early", !InWindow(9499, 10000));
    Check("window: too late", !InWindow(10501, 10000));
    Check("window: near the clock's start", InWindow(100, 300));

    std::vector<Call> calls;
    auto add = [&](uint64_t ms, CallKind kind, uint32_t id, uint32_t value = 0,
                   float number = 0.0f, uint32_t extra = 0) {
        Call c;
        c.ms = ms;
        c.kind = kind;
        c.id = id;
        c.value = value;
        c.number = number;
        c.extra = extra;
        calls.push_back(c);
    };
    add(9000, CallKind::Event, 0xAAA);                // too early
    add(9600, CallKind::Event, 0xBBB);
    add(9700, CallKind::Rtpc, 0x77, 0, 0.0f);
    add(9800, CallKind::Event, 0xBBB);                // the same event again
    add(10000, CallKind::Push, kParryStateGroup, kParryState, 0.0f, 0x50);
    add(10001, CallKind::State, kParryStateGroup, kParryState);
    add(10050, CallKind::Rtpc, 0x77, 0, 1.0f);        // the RTPC's last value
    add(10100, CallKind::EventName, 0xCCC);
    add(10400, CallKind::Switch, 0x5, 0x6);
    add(11000, CallKind::Event, 0xDDD);               // too late
    const Summary s = Summarize(calls, 10000);
    Check("summary: the calls in the window", s.calls == 8);
    Check("summary: distinct events in order",
          s.events.size() == 2 && s.events[0] == 0xBBB && s.events[1] == 0xCCC);
    Check("summary: an RTPC's last value",
          s.rtpcs.size() == 1 && s.rtpcs[0].id == 0x77 && s.rtpcs[0].value == 1.0f);
    Check("summary: the state", s.states.size() == 1 && s.states[0].group == kParryStateGroup &&
                                    s.states[0].state == kParryState);
    Check("summary: the game's push",
          s.pushes.size() == 1 && s.pushes[0].state == kParryState && s.pushes[0].priority == 0x50);

    CallLog log(4, 2000);
    for (uint64_t t = 1000; t <= 1600; t += 100) {
        Call c;
        c.ms = t;
        log.Add(c);
    }
    Check("log: at most cap calls", log.calls().size() == 4 && log.calls().front().ms == 1300);
    CallLog timed(100, 2000);
    for (uint64_t t = 0; t <= 5000; t += 500) {
        Call c;
        c.ms = t;
        timed.Add(c);
    }
    Check("log: the last two seconds", timed.calls().front().ms == 3000 &&
                                           timed.calls().back().ms == 5000);

    PendingDrops pending;
    pending.Add(10000);
    pending.Add(10300);
    Check("pending: not before the window closes", pending.Ready(10500).empty());
    const auto first = pending.Ready(10501);
    Check("pending: the first once closed", first.size() == 1 && first[0] == 10000);
    Check("pending: the second waits", pending.size() == 1);
    const auto second = pending.Ready(20000);
    Check("pending: the second later", second.size() == 1 && second[0] == 10300);
    Check("pending: none left", pending.size() == 0);
}

void TestFocus() {
    Focus f;
    Check("focus: nothing asked", f.Next(0, 15000) == Step::None);
    f.AskEnd();
    Check("focus: an end without a start does nothing", f.Next(10, 15000) == Step::None);
    f.AskStart(100);
    Check("focus: started", f.Next(110, 15000) == Step::Start && f.active());
    f.AskStart(120);
    Check("focus: a second start does nothing", f.Next(130, 15000) == Step::None);
    Check("focus: still on", f.Next(5000, 15000) == Step::None && f.active());
    f.AskEnd();
    Check("focus: ended", f.Next(5010, 15000) == Step::End && !f.active() && !f.timedOut());
    Check("focus: ended once", f.Next(5020, 15000) == Step::None);

    f.AskStart(6000);
    Check("focus: again", f.Next(6000, 1000) == Step::Start);
    Check("focus: not timed out yet", f.Next(7000, 1000) == Step::None);
    Check("focus: timed out", f.Next(7001, 1000) == Step::End && f.timedOut());
    Check("focus: no restart after a timeout", f.Next(8000, 1000) == Step::None);
    f.AskEnd();
    Check("focus: the late end does nothing", f.Next(8100, 1000) == Step::None);
    f.AskStart(9000);
    Check("focus: a new start after a timeout", f.Next(9000, 1000) == Step::Start &&
                                                    !f.timedOut());

    Focus quick;
    quick.AskStart(0);
    quick.AskEnd();
    Check("focus: a start and end between two images play nothing",
          quick.Next(10, 15000) == Step::None);

    // The state is pushed only while the focus runs, and always popped (bout 160).
    Focus owned;
    owned.AskStart(1000);
    Check("focus: the owner's flag may lag the ask", owned.Next(1010, 15000, false) == Step::Start);
    Check("focus: still within the grace", owned.Next(1000 + kOwnerGraceMs, 15000, false) == Step::None &&
                                               owned.active());
    Check("focus: owner gone, popped", owned.Next(1001 + kOwnerGraceMs, 15000, false) == Step::End &&
                                           !owned.active() && owned.ownerGone());
    Check("focus: no restart while the owner is gone", owned.Next(2000, 15000, false) == Step::None);
    Focus lagging;
    lagging.AskStart(0);
    Check("focus: a start asked long ago with no focus never pushes",
          lagging.Next(5000, 15000, false) == Step::None && !lagging.active());
    Focus kept;
    kept.AskStart(0);
    kept.Next(10, 15000, true);
    Check("focus: kept while the owner runs", kept.Next(5000, 15000, true) == Step::None &&
                                                  kept.active() && !kept.ownerGone());
}

void TestBlockList() {
    const BlockList none = DefaultBlockList();
    Check("block: on by default", none.enabled);
    Check("block: the defaults are what the mod mutes with no file",
          none.ids.size() == kDefaultBlocked.size());
    Check("block: nothing muted with no file while the defaults are empty",
          !kDefaultBlocked.empty() || !Blocked(none, 0x12345678u));
    Check("block: no hooks without the file while the defaults are empty",
          BlockHooksWanted(false));  // always, for QuietFor (bout 197)
    Check("block: hooks with the file", BlockHooksWanted(true));

    const BlockList b = ParseBlockList(
        "# the red attack's warning\r\n"
        "0x1A2B3C4D\n"
        "305419896   # decimal\n"
        "@Play_Unblockable_Warning\n"
        "0xDEADBEEF 0xCAFEF00D\n"
        "0x1A2B3C4D\n"
        "\n");
    Check("block: hex", Blocked(b, 0x1A2B3C4Du));
    Check("block: decimal", Blocked(b, 0x12345678u));
    Check("block: a name is its Wwise ID",
          Blocked(b, WwiseId("play_unblockable_warning")));
    Check("block: two on a line", Blocked(b, 0xDEADBEEFu) && Blocked(b, 0xCAFEF00Du));
    Check("block: a repeat once", b.ids.size() == 5 + kDefaultBlocked.size());
    Check("block: sorted", std::is_sorted(b.ids.begin(), b.ids.end()));
    Check("block: no errors", b.errors == 0);
    Check("block: another event plays", !Blocked(b, 0x1A2B3C4Eu));
    Check("block: event 0 is never dropped", !Blocked(b, 0));

    const BlockList bad = ParseBlockList("0x\n0\nzz\n0x100000000\n@\n0x11\n");
    Check("block: bad words are errors", bad.errors == 5);
    Check("block: the good one stays", Blocked(bad, 0x11u));

    const BlockList off = ParseBlockList("0x11\noff\n");
    Check("block: off mutes nothing", !Blocked(off, 0x11u) && !off.enabled);
    const BlockList on = ParseBlockList("off\non 0x11\n");
    Check("block: on after off", Blocked(on, 0x11u));

    const BlockList own = ParseBlockList("nodefaults 0x11");
    Check("block: nodefaults keeps only the file's", own.ids.size() == 1 && !own.defaults);

    std::string many;
    for (uint32_t i = 1; i <= kMaxBlocked + 3; ++i) many += std::to_string(i) + "\n";
    const BlockList full = ParseBlockList(many);
    Check("block: at most kMaxBlocked from the file",
          full.ids.size() >= kMaxBlocked && full.errors == 3);

    Check("block: a wide name hashes as the narrow one",
          WwiseIdWide(L"Play_Unblockable_Warning") == WwiseId("play_unblockable_warning"));
    Check("block: the wide None", WwiseIdWide(L"None") == kStateNone);
}

// A stand-in for safetyhook's x64 context: the registers ReturnAtEntry touches.
struct FakeContext {
    uint64_t rax = 0x55, rcx = 0x1A2B3C4D, rsp = 0x7FF000, trampoline_rsp = 0x7FEFF8,
             rip = 0x1234;
};

void TestReturnAtEntry() {
    FakeContext ctx;
    ReturnAtEntry(ctx, 0);
    Check("skip: the result is 0 (AK_INVALID_PLAYING_ID)", ctx.rax == 0);
    Check("skip: the stub's ret pops the caller's return address",
          ctx.trampoline_rsp == ctx.rsp);
    Check("skip: the arguments and rsp untouched", ctx.rcx == 0x1A2B3C4D && ctx.rsp == 0x7FF000);
}

void TestFirstSeen() {
    FirstSeen seen(3);
    Check("first: new", seen.Add(7));
    Check("first: again is not new", !seen.Add(7));
    Check("first: another", seen.Add(3) && seen.Add(9));
    Check("first: full: nothing more", !seen.Add(11) && seen.size() == 3);
    Check("first: old ones still known", !seen.Add(3) && !seen.Add(9));
}

}  // namespace

// The voice probe's pure part (src/game/VoicePitchLogic.h, docs/VOICE-SLOWDOWN-RESEARCH.md).
void TestVoices() {
    // Wwise's resampler: 16.16 steps, at least 1.
    Check("voices: pitch 0 is step 65536", ResamplerStep(0.0f) == 65536u);
    Check("voices: -1200 cents is half speed", ResamplerStep(-1200.0f) == 32768u);
    Check("voices: -2400 cents is a quarter", ResamplerStep(-2400.0f) == 16384u);
    Check("voices: the rate ratio multiplies", ResamplerStep(0.0f, 0.5f) == 32768u);
    Check("voices: a huge drop stops at step 1", ResamplerStep(-40000.0f) == 1u);
    Check("voices: a huge rise stops at INT_MAX", ResamplerStep(40000.0f) == 0x7FFFFFFFu);
    Check("voices: x0.1 is reachable within 1%",
          std::fabs(ResamplerRate(CentsForScale(0.1f)) - 0.1) < 0.001);
    Check("voices: 0.1 -> about -3986 cents", std::fabs(CentsForScale(0.1f) + 3986.3f) < 0.5f);
    Check("voices: scale 1 is 0 cents", CentsForScale(1.0f) == 0.0f);
    Check("voices: never faster", CentsForScale(2.0f) == 0.0f);
    Check("voices: NaN is 0", CentsForScale(NAN) == 0.0f);
    Check("voices: the floor is 1/65536", std::fabs(CentsForScale(0.0f) + 19200.0f) < 0.5f);

    // The table.
    static VoiceTable<64> table;
    table.Touch(0x1000, 0xA000, -10.0f, 100);
    table.Touch(0x2000, 0xB000, 0.0f, 100);
    table.Touch(0x1000, 0xA000, -20.0f, 150);
    auto snap = table.Snapshot(200);
    Check("voices: two voices", snap.size() == 2);
    bool updated = false;
    for (const auto& v : snap) {
        if (v.node == 0x1000) updated = v.cents == -20.0f && v.firstMs == 100 && v.lastMs == 150;
    }
    Check("voices: the pitch updates in place", updated);
    table.Touch(0x1000, 0xC000, 5.0f, 300);  // the node plays another voice
    snap = table.Snapshot(300, 50);
    Check("voices: only the recent ones", snap.size() == 1);
    Check("voices: a new PBI restarts the voice",
          snap.size() == 1 && snap[0].pbi == 0xC000 && snap[0].firstMs == 300);
    table.Touch(0x3000, 0xD000, 0.0f, 5000);  // old slots are stale: reusable
    for (uintptr_t n = 1; n <= 64; ++n) table.Touch(n * 0x10000, n, 0.0f, 5000);
    Check("voices: a full table counts what it misses", table.missed() > 0);
    Check("voices: a null node is ignored", (table.Touch(0, 1, 0.0f, 5000), true));

    // The split at the drop.
    std::vector<VoiceView> before = {{0x1, 0xA, 0.0f, 0, 0}, {0x2, 0xB, 0.0f, 0, 0}};
    std::vector<VoiceView> now = {{0x1, 0xA, -1200.0f, 0, 0}, {0x2, 0xB, -10.0f, 0, 0},
                                  {0x3, 0xC, 0.0f, 0, 0}, {0x2, 0xE, -2000.0f, 0, 0}};
    const DropSplit split = SplitByDrop(before, now);
    Check("voices: one lowered by the state, one new and lowered",
          split.lowered.size() == 2 && split.lowered[0] == -1200.0f);
    Check("voices: two not lowered", split.unchanged.size() == 2);
    Check("voices: two started during it", split.startedDuring == 2);
    const PitchStats st = StatsOf({-3.0f, -1.0f, -2.0f});
    Check("voices: stats", st.count == 3 && st.min == -3.0f && st.median == -2.0f &&
                               st.max == -1.0f);
    Check("voices: empty stats", StatsOf({}).count == 0);

    // Finding values.
    uint8_t buf[32]{};
    const uint32_t pid = 12345;
    const uint64_t obj = 0x123456789ull;
    std::memcpy(buf + 8, &pid, 4);
    std::memcpy(buf + 16, &obj, 8);
    const auto pids = FindValue(buf, sizeof(buf), pid, 4, 4);
    const auto objs = FindValue(buf, sizeof(buf), obj, 8, 8);
    Check("voices: a dword found", pids.size() == 1 && pids[0] == 8);
    Check("voices: a qword found", objs.size() == 1 && objs[0] == 16);
    Check("voices: pointers", LooksLikePointer(0x7FF612340000ull) && !LooksLikePointer(4) &&
                                  !LooksLikePointer(0x10003) &&
                                  !LooksLikePointer(0xFFFF800000000000ull));
}

void TestVoiceSlow() {
    namespace vs = tsv::gamesound::voiceslow;

    // voice_slow.txt.
    const vs::Settings none = vs::ParseSettings("");
    Check("vslow: empty file measures live", !none.hasCents && none.errors == 0 &&
                                                 none.settleMs == vs::kDefaultSettleMs &&
                                                 none.rampMs == vs::kDefaultRampMs &&
                                                 !none.keepPlayer);
    const vs::Settings some =
        vs::ParseSettings("# comment\r\ncents -2400  # a quarter\nsettle 400\nramp 0\nkeep_player\n");
    Check("vslow: cents", some.hasCents && some.cents == -2400.0f);
    Check("vslow: settle and ramp", some.settleMs == 400 && some.rampMs == 0);
    Check("vslow: keep_player", some.keepPlayer && some.errors == 0);
    const vs::Settings bad = vs::ParseSettings("cents 100\ncents -20000\nsettle 10\nramp x\nfast\n");
    Check("vslow: bad lines counted, none taken", bad.errors == 5 && !bad.hasCents &&
                                                      bad.settleMs == vs::kDefaultSettleMs);

    // The drop's source.
    vs::Source src{};
    Check("vslow: the file's cents first",
          vs::TargetCents(some, 3, -800.0f, true, -900.0f, &src) == -2400.0f &&
              src == vs::Source::File);
    Check("vslow: measured next", vs::TargetCents(none, 3, -800.0f, true, -900.0f, &src) == -800.0f &&
                                      src == vs::Source::Measured);
    Check("vslow: then the last measured",
          vs::TargetCents(none, 0, 0.0f, true, -900.0f, &src) == -900.0f && src == vs::Source::Last);
    Check("vslow: else -1200", vs::TargetCents(none, 0, 0.0f, false, 0.0f, &src) == -1200.0f &&
                                   src == vs::Source::Fallback);
    Check("vslow: clamped", vs::TargetCents(none, 1, -50000.0f, false, 0.0f, nullptr) == vs::kMinCents);

    // The choice.
    using K = vs::Kind;
    Check("vslow: unchanged voice is chosen",
          vs::Classify(true, -30.0f, -30.0f, -1200.0f, false, K::Undecided) == K::Chosen);
    Check("vslow: small wobble is chosen",
          vs::Classify(true, 0.0f, -40.0f, -1200.0f, false, K::Undecided) == K::Chosen);
    Check("vslow: dropped voice is lowered",
          vs::Classify(true, 0.0f, -1200.0f, -1200.0f, false, K::Undecided) == K::Lowered);
    Check("vslow: lowered stays lowered (the state's ramp)",
          vs::Classify(true, 0.0f, 0.0f, -1200.0f, false, K::Lowered) == K::Lowered);
    Check("vslow: chosen becomes lowered when the state reaches it",
          vs::Classify(true, 0.0f, -700.0f, -1200.0f, false, K::Chosen) == K::Lowered);
    Check("vslow: new voice at its pitch is chosen",
          vs::Classify(false, 0.0f, 100.0f, -1200.0f, false, K::Undecided) == K::Chosen);
    Check("vslow: new voice already low is lowered",
          vs::Classify(false, 0.0f, -1100.0f, -1200.0f, false, K::Undecided) == K::Lowered);
    Check("vslow: new voice slightly low is chosen",
          vs::Classify(false, 0.0f, -300.0f, -1200.0f, false, K::Undecided) == K::Chosen);
    Check("vslow: a small drop still needs 50 cents",
          vs::NewVoiceLoweredBelow(-60.0f) == kLoweredCents);
    Check("vslow: excluded is skipped",
          vs::Classify(true, 0.0f, 0.0f, -1200.0f, true, K::Lowered) == K::Skipped);
    Check("vslow: object 4 and invalid skipped", vs::ExcludedObject(4, 0, false) &&
                                                     vs::ExcludedObject(~0ull, 0, false));
    Check("vslow: the player's object skipped", vs::ExcludedObject(777, 777, false) &&
                                                    !vs::ExcludedObject(777, 777, true) &&
                                                    !vs::ExcludedObject(778, 777, false));
    Check("vslow: unknown object not skipped", !vs::ExcludedObject(0, 0, false));

    // Marks.
    const uint32_t m = vs::MarkOf(5, K::Chosen);
    Check("vslow: marks", vs::EpisodeOf(m) == 5 && vs::KindOf(m) == K::Chosen &&
                              vs::MarkOf(5, K::Lowered) != m && vs::MarkOf(6, K::Chosen) != m);

    // The table's marks: set by (node, pbi), read by slot, reset for a new PBI.
    static VoiceTable<64> table;
    const int at = table.Touch(0x1000, 0xA0, 0.0f, 100);
    Check("vslow: touch gives a slot", at >= 0 && table.MarkAt(at) == 0);
    Check("vslow: mark set", table.SetMark(0x1000, 0xA0, m) && table.MarkAt(at) == m &&
                                 table.MarkOf(0x1000, 0xA0) == m);
    Check("vslow: mark refused for another pbi", !table.SetMark(0x1000, 0xB0, 1));
    Check("vslow: same voice keeps its mark", table.Touch(0x1000, 0xA0, -5.0f, 110) == at &&
                                                  table.MarkAt(at) == m);
    Check("vslow: a new PBI clears the mark", table.Touch(0x1000, 0xB0, 0.0f, 120) == at &&
                                                  table.MarkAt(at) == 0 &&
                                                  table.MarkOf(0x1000, 0xA0) == 0);
    Check("vslow: unknown node", !table.SetMark(0x9990, 0xA0, 1) && table.MarkAt(-1) == 0);

    // The timeline: start, sort after settle, ease in, end, ease out, restored.
    vs::Timeline t;
    Check("vslow: idle", t.Update(false, 1000, 250, 100) == vs::Event::None && !t.active());
    Check("vslow: starts", t.Update(true, 1010, 250, 100) == vs::Event::Started && t.active() &&
                               t.episode() == 1 && t.level() == 0.0f && !t.sorting());
    t.Update(true, 1100, 250, 100);
    Check("vslow: not sorted before settle", !t.sorting() && t.level() == 0.0f);
    Check("vslow: sorting after settle", t.Update(true, 1260, 250, 100) == vs::Event::Sorting &&
                                             t.sorting());
    t.Update(true, 1310, 250, 100);
    Check("vslow: easing in", t.level() > 0.4f && t.level() < 0.6f);
    t.Update(true, 1400, 250, 100);
    Check("vslow: fully in", t.level() == 1.0f);
    Check("vslow: ending", t.Update(false, 1450, 250, 100) == vs::Event::Ending && t.active() &&
                               t.level() > 0.4f && t.level() < 0.6f);
    Check("vslow: ended at 0", t.Update(false, 1500, 250, 100) == vs::Event::Ended &&
                                   !t.active() && t.level() == 0.0f);
    Check("vslow: a new episode", t.Update(true, 2000, 250, 100) == vs::Event::Started &&
                                      t.episode() == 2);
    t.Update(false, 2050, 250, 100);
    Check("vslow: short slow-mo never sorted", !t.sorting() && t.level() == 0.0f && !t.active());
    vs::Timeline r;
    r.Update(true, 0, 100, 0);
    r.Update(true, 100, 100, 0);
    Check("vslow: no ramp: full at once", r.level() == 1.0f);
    r.Update(false, 110, 100, 200);
    Check("vslow: back to slow while easing out: same episode", r.active());
    r.Update(true, 120, 100, 200);
    Check("vslow: same episode", r.episode() == 1 && r.slow());

    // The player's object.
    Check("vslow: busiest object", vs::BusiestObject({{100, 30}, {200, 10}, {4, 90}}, 0) == 100);
    Check("vslow: no clear lead keeps the old", vs::BusiestObject({{100, 12}, {200, 10}}, 55) == 55);
    Check("vslow: too few keeps the old", vs::BusiestObject({{100, 5}}, 0) == 0);
}

int main() {
    TestIds();
    TestSettings();
    TestDrop();
    TestWindow();
    TestFocus();
    TestBlockList();
    TestReturnAtEntry();
    TestFirstSeen();
    TestVoices();
    TestVoiceSlow();
    std::printf("game_sound_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
