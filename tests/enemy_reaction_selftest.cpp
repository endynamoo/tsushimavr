// Offline checks for an enemy playing his own reaction (src/game/EnemyReaction.h): the first
// segment of the timing sequence as the game appends one, a sequence the game can play, who may
// play a reaction, the guard's skip, the switch files and the gap per enemy.
//
//   build\bin\enemy_reaction_selftest.exe

#include <cstdio>
#include <cstring>

#include "game/EnemyReaction.h"

using namespace tsv::enemyreaction;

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

// As the game's init leaves one (+0xA1FC20): no segments, the sync and timing fields -1.
void Init(uint8_t* seq) {
    std::memset(seq, 0, kSequenceSize);
    Put<int32_t>(seq + 0x430, -1);
    Put<int32_t>(seq + 0x438, -1);
    Put<int64_t>(seq + 0x448, -1);
    Put<int64_t>(seq + 0x450, -1);
    Put<int32_t>(seq + 0x458, -1);
    Put<int64_t>(seq + 0x468, -1);
    Put<int32_t>(seq + 0x470, -1);
}

void TestFirstSegment() {
    alignas(16) uint8_t seq[kSequenceSize];
    Init(seq);
    std::memset(seq, 0xCD, kSegmentSize);  // what was there before is gone
    FirstSegment(seq, 3, 4, 77);
    Check("segment: state", Get<int32_t>(seq + kSegState) == 3);
    Check("segment: first weight 1", Get<float>(seq + kSegWeights) == 1.0f);
    Check("segment: other weights 0", Get<float>(seq + kSegWeights + 4) == 0.0f &&
                                          Get<float>(seq + kSegWeights + 12) == 0.0f);
    Check("segment: one weight per clip", Get<int32_t>(seq + kSegWeightCount) == 4);
    Check("segment: time 0", Get<float>(seq + kSegTime) == 0.0f);
    Check("segment: timing", Get<int32_t>(seq + kSegTiming) == 77);
    Check("segment: rate 1", Get<float>(seq + kSegRate) == 1.0f);
    Check("segment: tail 0", Get<int64_t>(seq + kSegTail) == 0 && Get<int64_t>(seq + kSegTail + 8) == 0);
    Check("sequence: one segment", SegmentCount(seq) == 1);
    Check("sequence: at 0", Get<int32_t>(seq + kSequenceAt) == 0);
    Check("sequence: from 0", Get<float>(seq + kSequenceTime) == 0.0f);
    Check("sequence: no sync group", Get<int32_t>(seq + kSequenceSync) == -1);
    Check("sequence: the init's other fields kept", Get<int32_t>(seq + 0x470) == -1 &&
                                                        Get<int64_t>(seq + 0x448) == -1);
    Check("sequence: the second segment untouched", Get<int32_t>(seq + kSegmentSize) == 0);

    // One clip: no weights at all, as the game does (cmp [state+0xA0], 1; jle).
    Init(seq);
    FirstSegment(seq, 0, 1, 5);
    Check("one clip: no weights", Get<int32_t>(seq + kSegWeightCount) == 0 &&
                                      Get<float>(seq + kSegWeights) == 0.0f);
    Init(seq);
    FirstSegment(seq, 0, 0, 5);
    Check("no clip: no weights", Get<int32_t>(seq + kSegWeightCount) == 0);
    // More clips than the segment holds: capped.
    Init(seq);
    FirstSegment(seq, 2, 1000, 5);
    Check("many clips: capped", Get<int32_t>(seq + kSegWeightCount) == kMostWeights);
    Check("many clips: the next field kept", Get<float>(seq + kSegTime) == 0.0f &&
                                                 Get<int32_t>(seq + kSegTiming) == 5);
}

void TestUsable() {
    alignas(16) uint8_t seq[kSequenceSize];
    Init(seq);
    Check("usable: none", !SequenceUsable(seq, 4));
    FirstSegment(seq, 1, 2, 0);
    Check("usable: one", SequenceUsable(seq, 4));
    Check("usable: its state past the resource's", !SequenceUsable(seq, 1));
    Put<int32_t>(seq + kSegmentCount, 3);
    Put<int32_t>(seq + kSegmentSize + kSegState, 2);
    Put<int32_t>(seq + 2 * kSegmentSize + kSegState, 3);
    Check("usable: three", SequenceUsable(seq, 4));
    Put<int32_t>(seq + 2 * kSegmentSize + kSegState, -1);
    Check("usable: a segment on no state", !SequenceUsable(seq, 4));
    Put<int32_t>(seq + 2 * kSegmentSize + kSegState, 0);
    Put<int32_t>(seq + kSegmentCount, 7);
    Check("usable: more than six", !SequenceUsable(seq, 8));
    Put<int32_t>(seq + kSegmentCount, 1);
    Put<int32_t>(seq + kSequenceSync, 4);
    Check("usable: a sync group", !SequenceUsable(seq, 4));
}

void TestKinds() {
    Check("kind: sequence class 0x13E", TakesSequence(0x13E));
    Check("kind: sequence class 0x13F", TakesSequence(0x13F));
    Check("kind: other class", !TakesSequence(0x13D) && !TakesSequence(0x140));
    Check("kind: in range", KindFits(0x404, kActionKind, 0x410));
    Check("kind: the kind itself", KindFits(kActionKind, kActionKind, 0x410));
    Check("kind: below", !KindFits(0x3E8, kActionKind, 0x410));
    Check("kind: above", !KindFits(0x411, kActionKind, 0x410));
    Check("kind: an empty table takes nothing", !KindFits(0x404, kActionKind, 0));
}

Person Idle() {
    Person p;
    p.person = p.animator = p.set = p.alive = p.comp = true;
    return p;
}

void TestRefused() {
    Check("refused: idle may block", Refused(Idle(), kBlocked) == nullptr);
    Check("refused: idle may be killed", Refused(Idle(), kKill) == nullptr);
    Person p = Idle();
    p.person = false;
    Check("refused: not a person", Refused(p, kBlocked) != nullptr);
    p = Idle();
    p.removing = true;
    Check("refused: removed", Refused(p, kBlocked) != nullptr);
    p = Idle();
    p.animator = false;
    Check("refused: no animator", Refused(p, kKill) != nullptr);
    p = Idle();
    p.set = false;
    Check("refused: no reactions", Refused(p, kBlocked) != nullptr);
    p = Idle();
    p.alive = false;
    Check("refused: dead", Refused(p, kKill) != nullptr);
    p = Idle();
    p.comp = false;
    Check("refused: no comp", Refused(p, kBlocked) != nullptr);
    p = Idle();
    p.pairState = 0;
    Check("refused: a pair, block", Refused(p, kBlocked) != nullptr);
    Check("refused: a pair, kill", Refused(p, kKill) != nullptr);
    p = Idle();
    p.moveState = 2;
    Check("refused: his own move, block", Refused(p, kBlocked) != nullptr);
    Check("refused: his own move, kill goes on", Refused(p, kKill) == nullptr);
    Check("refused: his own move, another code", Refused(p, 5) != nullptr);
}

void TestGuardSkip() {
    Check("skip: nothing else", GuardSkip(false, false, false) == nullptr);
    Check("skip: paired deflect", GuardSkip(true, false, false) != nullptr);
    Check("skip: stagger or break", GuardSkip(false, true, false) != nullptr);
    Check("skip: both", GuardSkip(true, true, false) != nullptr);
    Check("skip: Mushin", GuardSkip(false, false, true) != nullptr);
}

void TestSwitches() {
    Switch s = ParseBlock("", false);
    Check("block: on with no file", s.on && s.code == kBlocked);
    s = ParseBlock("", true);
    Check("block: on when empty", s.on && s.code == kBlocked);
    s = ParseBlock("off", true);
    Check("block: off", !s.on);
    s = ParseBlock("  OFF\r\n", true);
    Check("block: OFF, any case and spaces", !s.on);
    s = ParseBlock("5", true);
    Check("block: another code", s.on && s.code == 5);
    s = ParseBlock("40", true);
    Check("block: a code too high is ignored", s.on && s.code == kBlocked);
    s = ParseBlock("# off", true);
    Check("block: a comment", s.on);
    s = ParseKill("", false);
    Check("kill: OFF with no file", !s.on && s.code == kKill);
    s = ParseKill("", true);
    Check("kill: on when there", s.on && s.code == kKill);
    s = ParseKill("off", true);
    Check("kill: off in it", !s.on);
    s = ParseKill("on 3", true);
    Check("kill: on with a code", s.on && s.code == 3);
}

void TestRecent() {
    Recent r;
    Check("recent: first", r.May(0x1000, 10000));
    r.Note(0x1000, 10000);
    Check("recent: again at once", !r.May(0x1000, 10000 + kGapMs - 1));
    Check("recent: again later", r.May(0x1000, 10000 + kGapMs));
    Check("recent: another man", r.May(0x2000, 10001));
    for (int i = 0; i < kRemembered; ++i) {
        r.Note(0x3000 + i * 0x100, 20000 + i);
    }
    Check("recent: the oldest is forgotten", r.May(0x1000, 10001));
    Check("recent: the newest kept", !r.May(0x3000 + (kRemembered - 1) * 0x100, 20000 + kRemembered));
    r.Note(0x3000, 30000);
    Check("recent: noted again in its own slot", !r.May(0x3000, 30001) &&
                                                     !r.May(0x3100, 20001 + 1));
}

}  // namespace

int main() {
    TestFirstSegment();
    TestUsable();
    TestKinds();
    TestRefused();
    TestGuardSkip();
    TestSwitches();
    TestRecent();
    std::printf("enemy_reaction_selftest: %d checks, %d failure(s)\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
