// Offline checks for the sword on a roof's ridge (src/game/RidgeDraw.h, ridge_draw.txt).
//
//   build\bin\ridge_draw_selftest.exe

#include <cstdio>
#include <cstring>
#include <string>

#include "game/RidgeDraw.h"

using namespace tsv::ridgedraw;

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
    const Settings none = Parse(false, "");
    Check("parse: on without the file", none.on && none.answer && none.hold && !none.anyRefusal && none.probe);
    const Settings empty = Parse(true, "");
    Check("parse: an empty file is the defaults", empty.on && empty.answer && empty.hold && !empty.anyRefusal);
    const Settings shipped = Parse(true, "on\n");
    Check("parse: the shipped text", shipped.on && shipped.answer && shipped.hold && !shipped.anyRefusal);
    Check("parse: off", !Parse(true, "off\n").on);
    Check("parse: off after spaces", !Parse(true, "  off\r\n").on);
    Check("parse: off on a later line", !Parse(true, "probe on\noff\n").on);
    const Settings noAnswer = Parse(true, "answer off\n");
    Check("parse: answer off keeps the rest", noAnswer.on && !noAnswer.answer && noAnswer.hold);
    const Settings noHold = Parse(true, "hold off\r\nany_refusal on\r\n");
    Check("parse: hold off", noHold.on && !noHold.hold && noHold.anyRefusal && noHold.answer);
    Check("parse: probe 0", !Parse(true, "probe 0\n").probe);
    Check("parse: any_refusal 1", Parse(true, "any_refusal 1\n").anyRefusal);
    Check("parse: a flag's off is not the switch's", Parse(true, "answer off\n").on);
    Check("parse: words inside others are not words", Parse(true, "offset 2\nanswered off\n").on &&
                                                          Parse(true, "answered off\n").answer);
    char text[400];
    Describe(Parse(true, "any_refusal on\n"), text, sizeof(text));
    Check("describe: names any_refusal", std::strstr(text, "any_refusal on") != nullptr);
    Describe(Parse(true, "off\n"), text, sizeof(text));
    Check("describe: off", std::strncmp(text, "off", 3) == 0);
}

Where Ridge() {
    Where w;
    w.onFoot = true;
    w.tagged = true;
    return w;
}

void TestGates() {
    const Settings s;
    Check("keep out: on the ridge", KeepOut(s, Ridge()));
    Check("hold on refusal: on the ridge", HoldOnRefusal(s, Ridge()));
    Where w = Ridge();
    w.tagged = false;
    Check("keep out: not without the key", !KeepOut(s, w));
    Check("hold on refusal: not without the key", !HoldOnRefusal(s, w));
    Settings any;
    any.anyRefusal = true;
    Check("hold on refusal: any_refusal without the key", HoldOnRefusal(any, w));
    Check("keep out: any_refusal is not keep out", !KeepOut(any, w));
    const auto none = [&](const char* name, Where v) {
        Check(name, !KeepOut(s, v) && !HoldOnRefusal(s, v) && !HoldOnRefusal(any, v));
    };
    w = Ridge();
    w.onFoot = false;
    none("gates: not in the saddle", w);
    w = Ridge();
    w.cutscene = true;
    none("gates: not in a cutscene", w);
    w = Ridge();
    w.climbing = true;
    none("gates: not while the game climbs with him", w);
    w = Ridge();
    w.down = true;
    none("gates: not downed", w);
    w = Ridge();
    w.bowBusy = true;
    none("gates: not with the bow up", w);
    w = Ridge();
    w.standoff = true;
    none("gates: not in a standoff", w);
    Settings off;
    off.on = false;
    Check("gates: off", !KeepOut(off, Ridge()) && !HoldOnRefusal(off, Ridge()));
    Settings noHold;
    noHold.hold = false;
    noHold.anyRefusal = true;
    Check("gates: hold off", !KeepOut(noHold, Ridge()) && !HoldOnRefusal(noHold, Ridge()));
    Check("allowed: on foot", Allowed(Ridge()));
    w = Ridge();
    w.climbing = true;
    Check("allowed: a climb does not stop the answer", Allowed(w));
}

void TestAnswer() {
    const Settings s;
    Check("answer: Jin, the key, wanted", AnswerNo(s, true, kNoWeaponKey, true, true));
    Check("answer: only Jin", !AnswerNo(s, false, kNoWeaponKey, true, true));
    Check("answer: only the no-weapon key", !AnswerNo(s, true, kNoAttackKey, true, true) &&
                                                !AnswerNo(s, true, kThirdKey, true, true) &&
                                                !AnswerNo(s, true, 0, true, true));
    Check("answer: only when wanted", !AnswerNo(s, true, kNoWeaponKey, false, true));
    Check("answer: only where allowed", !AnswerNo(s, true, kNoWeaponKey, true, false));
    Settings noAnswer;
    noAnswer.answer = false;
    Check("answer: answer off", !AnswerNo(noAnswer, true, kNoWeaponKey, true, true));
    Settings off;
    off.on = false;
    Check("answer: off", !AnswerNo(off, true, kNoWeaponKey, true, true));
    Check("want: held", Want(true, false, 1000, 0, false));
    Check("want: drawing", Want(false, true, 1000, 0, false));
    Check("want: nothing", !Want(false, false, 1000, 0, true));
    Check("want: lost a moment ago, the grip down", Want(false, false, 2000, 1000, true));
    Check("want: lost, the grip up", !Want(false, false, 2000, 1000, false));
    Check("want: lost too long ago", !Want(false, false, 1000 + kRestoreMs + 1, 1000, true));
    Check("want: lost at the edge", Want(false, false, 1000 + kRestoreMs, 1000, true));
    Check("want: a clock before the loss", !Want(false, false, 500, 1000, true));
}

void TestSteady() {
    Steady st;
    Check("steady: starts off", !st.value());
    Check("steady: one read is not enough", !st.Update(true) && !st.value());
    Check("steady: two are", st.Update(true) && st.value());
    Check("steady: stays", !st.Update(true) && st.value());
    Check("steady: a single miss is ignored", !st.Update(false) && st.value());
    Check("steady: and forgotten", !st.Update(true) && !st.Update(false) && st.value());
    Check("steady: two misses flip it", st.Update(false) && !st.value());
}

void TestTracker() {
    Tracker t;
    Check("tracker: nothing", t.Update(100, false) == Tracker::Event::None && !t.in());
    Check("tracker: enters", t.Update(200, true) == Tracker::Event::Enter && t.in());
    t.stay().asked = 3;
    t.stay().modHeld = 2;
    Check("tracker: stays", t.Update(300, true) == Tracker::Event::None);
    Check("tracker: leaves", t.Update(5200, false) == Tracker::Event::Leave && !t.in());
    Check("tracker: the stay's time", t.lastMs() == 5000);
    Check("tracker: the stay's counts", t.last().asked == 3 && t.last().modHeld == 2);
    Check("tracker: a new stay starts clean", t.Update(6000, true) == Tracker::Event::Enter &&
                                                  t.stay().asked == 0 && t.stay().since == 6000);
}

void TestKeys() {
    const uint64_t keys[] = {0x1ull, kNoWeaponKey, kNoAttackKey, kThirdKey};
    char text[400];
    KeysText(keys, 4, 24, text, sizeof(text));
    Check("keys: the no-weapon key named", std::strstr(text, "711675E5039B1A39 (no weapons)") != nullptr);
    Check("keys: the no-attack key named", std::strstr(text, "9DDC823E7BF3C58C (no attacks)") != nullptr);
    Check("keys: the third named", std::strstr(text, "00000000075E1415 (with them)") != nullptr);
    Check("keys: plain", std::strncmp(text, "0000000000000001, ", 18) == 0);
    KeysText(keys, 4, 2, text, sizeof(text));
    Check("keys: the rest counted", std::strstr(text, ", +2") != nullptr &&
                                        std::strstr(text, "9DDC") == nullptr);
    char tiny[30];
    KeysText(keys, 4, 24, tiny, sizeof(tiny));
    Check("keys: a short buffer stays a string", std::strlen(tiny) < sizeof(tiny));
    KeysText(keys, 0, 24, text, sizeof(text));
    Check("keys: none", text[0] == 0);
    Check("has key: yes", HasKey(keys, 4, kNoWeaponKey));
    Check("has key: no", !HasKey(keys, 4, 0x2ull) && !HasKey(keys, 1, kNoWeaponKey));
    const uint64_t other[] = {0x1ull, kNoWeaponKey, kNoAttackKey};
    Check("hash: a key less is another list", KeysHash(keys, 4) != KeysHash(other, 3));
    Check("hash: the same list is the same", KeysHash(keys, 3) == KeysHash(other, 3));
}

}  // namespace

int main() {
    TestParse();
    TestGates();
    TestAnswer();
    TestSteady();
    TestTracker();
    TestKeys();
    std::printf("ridge_draw: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
