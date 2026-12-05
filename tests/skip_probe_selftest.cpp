// Offline checks for the skip probe (src/game/SkipProbe.h): skip_probe.txt, where a native's
// function is in the script's code, the descriptor check, the table of calls and the windows.
//
//   build\bin\skip_probe_selftest.exe

#include <cstdio>
#include <cstring>
#include <string_view>

#include "game/SkipProbe.h"

using namespace tsv::skipprobe;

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

void TestFunctionPlace() {
    Check("align8: aligned stays", Align8(0x1000) == 0x1000);
    Check("align8: up", Align8(0x1001) == 0x1008 && Align8(0x1007) == 0x1008);
    // +0x7120E0: dword at Align8(ip), the function at Align8(that + 4).
    Check("count form: aligned ip", CountFormFunctionAt(0x1000) == 0x1008);
    Check("count form: odd ip", CountFormFunctionAt(0x1001) == 0x1010);
    Check("count form: ip 4 past", CountFormFunctionAt(0x1004) == 0x1010);
    // +0x711EB0: signature pointer at Align8(ip), the function 8 after it.
    Check("signature form: aligned ip", SigFormFunctionAt(0x1000) == 0x1008);
    Check("signature form: odd ip", SigFormFunctionAt(0x1003) == 0x1010);

    // As the VM lays it out: an opcode byte, padding, the count, padding, the function.
    alignas(8) uint8_t code[32] = {};
    const uintptr_t base = reinterpret_cast<uintptr_t>(code);
    const uint32_t count = 3;
    const uint64_t fn = 0x140CFA340ull;
    std::memcpy(code + 8, &count, 4);
    std::memcpy(code + 16, &fn, 8);
    uint64_t got = 0;
    std::memcpy(&got, reinterpret_cast<const void*>(CountFormFunctionAt(base + 1)), 8);
    Check("count form: reads the function after the count", got == fn);
    const uint64_t sig = 0x1411A6DB0ull;
    std::memcpy(code + 8, &sig, 8);
    std::memcpy(&got, reinterpret_cast<const void*>(SigFormFunctionAt(base + 2)), 8);
    Check("signature form: reads the function after the signature", got == fn);
}

void TestDescriptor() {
    Check("name: U_RAND", LooksLikeNativeName("U_RAND", 16));
    Check("name: WARP_TO_LOBBY", LooksLikeNativeName("WARP_TO_LOBBY", 32));
    Check("name: digits after the first", LooksLikeNativeName("AP_2D_X", 16));
    Check("name: not lower case", !LooksLikeNativeName("u_rand", 16));
    Check("name: not a digit first", !LooksLikeNativeName("1ABC", 16));
    Check("name: not one letter", !LooksLikeNativeName("A", 16));
    Check("name: not empty", !LooksLikeNativeName("", 16));
    Check("name: not null", !LooksLikeNativeName(nullptr, 16));
    Check("name: must end within the room", !LooksLikeNativeName("ABCDEFGH", 4));
    Check("name: a space ends it badly", !LooksLikeNativeName("AB CD", 16));

    Image image;
    image.textFrom = 0x140001000;
    image.textTo = 0x1410FC000;
    image.rdataFrom = 0x1410FC000;
    image.rdataTo = 0x141499000;
    // WARP_TO_LOBBY's, as the registrar writes it (+0x18A7960).
    const uint64_t warp[6] = {0x14128C650, 0x1411AC280, 0x526CE57A8925B523ull, ~0ull, 0x5555,
                              0x140CFA340};
    Check("descriptor: a native", LooksLikeNative(warp, image));
    uint64_t prop[6];
    std::memcpy(prop, warp, sizeof(prop));
    prop[5] = 0;
    Check("descriptor: a property (no function) is not a native", !LooksLikeNative(prop, image));
    std::memcpy(prop, warp, sizeof(prop));
    prop[3] = 0;
    Check("descriptor: -1 at +0x18 needed", !LooksLikeNative(prop, image));
    std::memcpy(prop, warp, sizeof(prop));
    prop[0] = 0x140CFA340;
    Check("descriptor: the name must be in .rdata", !LooksLikeNative(prop, image));
    std::memcpy(prop, warp, sizeof(prop));
    prop[5] = 0x14128C650;
    Check("descriptor: the function must be in .text", !LooksLikeNative(prop, image));
}

void TestSettings() {
    int bad = -1;
    Settings s = Parse("", &bad);
    Check("settings: none bad", bad == 0);
    Check("settings: default words", s.words.size() == 21 && s.words[0] == "SKIP");
    Check("settings: default numbers", s.afterSeconds == 10.0f && s.tailSeconds == 3.0f &&
                                           s.lines == 600 && s.recentSeconds == 8.0f && !s.all);
    s = Parse("words skip warp  # lower case is made upper\nall\nafter 4\ntail 1.5\nlines 50\n"
              "recent 12\n",
              &bad);
    Check("settings: all read", bad == 0);
    Check("settings: words upper", s.words.size() == 2 && s.words[0] == "SKIP" &&
                                       s.words[1] == "WARP");
    Check("settings: numbers", s.all && s.afterSeconds == 4.0f && s.tailSeconds == 1.5f &&
                                   s.lines == 50 && s.recentSeconds == 12.0f);
    s = Parse("after 500\nlines 3\nnonsense\nall now\ntail x\r\n\r\n", &bad);
    Check("settings: out of range and unknown are bad", bad == 5);
    Check("settings: bad lines keep the defaults",
          s.afterSeconds == 10.0f && s.lines == 600 && !s.all && s.tailSeconds == 3.0f);
    s = Parse("after 6\r\n", &bad);
    Check("settings: a CRLF line", bad == 0 && s.afterSeconds == 6.0f);
}

void TestInteresting() {
    const Settings s;
    Check("interesting: WARP_TO_LOBBY", Interesting("WARP_TO_LOBBY", s));
    Check("interesting: TRIGGER_FADE", Interesting("TRIGGER_FADE", s));
    Check("interesting: DISABLE_CAN_SKIP_CUTSCENE", Interesting("DISABLE_CAN_SKIP_CUTSCENE", s));
    Check("interesting: not U_RAND", !Interesting("U_RAND", s));
    Check("interesting: not a missing name", !Interesting("(no descriptor)", s));
    Settings all;
    all.all = true;
    Check("interesting: all", Interesting("U_RAND", all));
    Settings mine = Parse("words RAND", nullptr);
    Check("interesting: own words", Interesting("U_RAND", mine) && !Interesting("WARP", mine));
}

void TestSeen() {
    static Seen seen;  // large: not on the stack
    bool fresh = false, first = false;
    Check("seen: 0 is never a key", seen.Touch(0, &fresh) == nullptr && !fresh);
    Seen::Slot* a = seen.Call(NativeKey(0xCFA340), 1000, 0, &fresh, &first);
    Check("seen: new", a && fresh && !first && a->count.load() == 1 && a->firstMs.load() == 1000);
    Seen::Slot* again = seen.Call(NativeKey(0xCFA340), 1100, 0, &fresh, &first);
    Check("seen: again is the same slot", again == a && !fresh && a->count.load() == 2 &&
                                              a->firstMs.load() == 1000);
    again = seen.Call(NativeKey(0xCFA340), 2000, 7, &fresh, &first);
    Check("seen: first in window 7", again == a && first && a->window.load() == 7 &&
                                         a->windowStart.load() == 2 && a->windowMs.load() == 2000);
    seen.Call(NativeKey(0xCFA340), 2100, 7, &fresh, &first);
    Check("seen: not first in the window again", !first && a->count.load() == 4 &&
                                                     a->windowMs.load() == 2000);
    Check("seen: calls in the window", a->count.load() - a->windowStart.load() == 2);
    seen.Call(NativeKey(0xCFA340), 3000, 8, &fresh, &first);
    Check("seen: a later window takes it", first && a->window.load() == 8);
    Seen::Slot* b = seen.Call(LookupKey(0xAEC0D3FA174063B5ull, 0x17, 0x7E0858), 3000, 8, &fresh,
                              &first);
    Check("seen: another key, another slot", b && b != a && fresh && first);
    Check("seen: used", seen.used() == 2 && seen.missed() == 0);

    static Seen full;
    int made = 0;
    for (uint64_t k = 1; k <= Seen::kSize; ++k) {
        if (full.Touch(k * 0x10001, &fresh) && fresh) ++made;
    }
    Check("seen: fills every slot", made == Seen::kSize && full.used() == Seen::kSize);
    Check("seen: full: null and counted", full.Touch(0xDEADBEEF, &fresh) == nullptr &&
                                              full.missed() == 1);
    Check("seen: full: an old key is still found",
          full.Touch(5 * 0x10001, &fresh) != nullptr && !fresh);
}

void TestKeys() {
    Check("keys: a native's", IsNativeKey(NativeKey(0xCFA340)) && IsNativeKey(NativeKey(0)));
    bool anyNative = false;
    for (uint32_t caller = 0; caller < 4096; ++caller) {
        // An id whose top word looks like a native key's: still a lookup.
        anyNative = anyNative || IsNativeKey(LookupKey(0x4E00000000000000ull, 0, caller * 16));
        anyNative = anyNative || LookupKey(0, 0, caller) == 0;
    }
    Check("keys: a lookup's is never a native's nor 0", !anyNative);
    Check("keys: the caller counts",
          LookupKey(0x1234, 0x17, 0x71370A) != LookupKey(0x1234, 0x17, 0x7E0858));
    Check("keys: the kind counts", LookupKey(0x1234, 0x17, 0x71370A) != LookupKey(0x1234, 0x18,
                                                                                  0x71370A));
    Check("caller: the VM's member read", std::string_view(LookupCaller(0x71370A)) ==
                                              "a script reads a member by name");
    Check("caller: unknown", std::string_view(LookupCaller(0x123)) == "another caller");
}

void TestWindows() {
    Windows w;
    const float after = 10.0f, tail = 3.0f;
    uint64_t t = 1000;
    WindowEvent ev = w.Update(t, false, true, false, after, tail);
    Check("windows: play opens none", !ev.opened && !ev.closed && w.id() == 0);
    ev = w.Update(t += 33, true, false, false, after, tail);
    Check("windows: a cutscene opens one", ev.opened && ev.openedId == 1 &&
                                               ev.openedKind == Kind::Cutscene && w.id() == 1);
    for (int i = 0; i < 100; ++i) {
        ev = w.Update(t += 33, true, false, false, after, tail);
        Check("windows: the cutscene goes on", !ev.opened && !ev.closed);
    }
    // START in the cutscene: the menu camera.
    ev = w.Update(t += 33, false, false, true, after, tail);
    Check("windows: the menu closes the cutscene's", ev.closed && ev.closedId == 1 &&
                                                         ev.closedKind == Kind::Cutscene &&
                                                         std::string_view(ev.why) ==
                                                             "the pause menu opened");
    Check("windows: and opens the menu's, from a cutscene", ev.opened && ev.openedId == 2 &&
                                                                ev.openedKind == Kind::Menu &&
                                                                ev.fromCutscene);
    for (int i = 0; i < 60; ++i) {
        ev = w.Update(t += 33, false, false, true, after, tail);
    }
    Check("windows: the menu stays", !ev.closed && w.kind() == Kind::Menu);
    // The game's skip: the menu goes, black (no image), then play.
    const uint64_t closedMenu = t + 33;
    ev = w.Update(t += 33, false, false, false, after, tail);
    Check("windows: black: still open", !ev.closed);
    bool closed = false;
    uint64_t closedAt = 0;
    while (t < closedMenu + 15000 && !closed) {
        ev = w.Update(t += 100, false, t > closedMenu + 2000, false, after, tail);
        if (ev.closed) {
            closed = true;
            closedAt = t;
            Check("windows: the menu's closes", ev.closedId == 2 && ev.closedKind == Kind::Menu &&
                                                    std::string_view(ev.why) == "the menu closed");
        }
    }
    Check("windows: 10 s after the menu", closed && closedAt >= closedMenu + 10000 &&
                                              closedAt < closedMenu + 10600);
    Check("windows: none open then", w.id() == 0);

    // A scene that goes on after the menu: the menu's closes after its 10 s, then a cutscene's.
    Windows w2;
    t = 1000;
    w2.Update(t, true, false, false, after, tail);
    w2.Update(t += 33, false, false, true, after, tail);
    bool menuClosed = false, sceneOpened = false;
    for (int i = 0; i < 400; ++i) {
        ev = w2.Update(t += 33, true, false, false, after, tail);
        if (ev.closed && ev.closedKind == Kind::Menu) menuClosed = true;
        if (ev.opened && ev.openedKind == Kind::Cutscene) sceneOpened = true;
    }
    Check("windows: the menu's closes while the scene goes on", menuClosed);
    Check("windows: the scene gets its own", sceneOpened && w2.kind() == Kind::Cutscene);
    // The scene ends: the cutscene's closes `tail` s after the gameplay camera is back.
    const uint64_t back = t + 33;
    bool sceneClosed = false;
    while (t < back + 6000 && !sceneClosed) {
        ev = w2.Update(t += 33, false, true, false, after, tail);
        if (ev.closed) {
            sceneClosed = true;
            Check("windows: the cutscene's closes after its tail",
                  ev.closedKind == Kind::Cutscene && t >= back + 3000 && t < back + 3400);
        }
    }
    Check("windows: the cutscene's closed", sceneClosed && w2.id() == 0);

    // The held A: a window of its own when none is open, else nothing.
    Windows w3;
    ev = w3.HoldA(5000);
    Check("windows: held A opens one", ev.opened && ev.openedKind == Kind::HoldA && w3.id() == 1);
    ev = w3.HoldA(5100);
    Check("windows: held A again: nothing new", !ev.opened && !ev.closed && w3.id() == 1);
    // While a cutscene goes on it stays; the gameplay camera closes it after the tail.
    t = 5100;
    for (int i = 0; i < 50; ++i) ev = w3.Update(t += 33, true, false, false, after, tail);
    Check("windows: held A stays in the scene", !ev.closed && w3.kind() == Kind::HoldA);

    // A menu window never runs longer than 3 minutes.
    Windows w4;
    t = 0;
    w4.Update(t += 33, false, false, true, after, tail);
    bool tooLong = false;
    while (t < 200000 && !tooLong) {
        ev = w4.Update(t += 500, false, false, true, after, tail);
        tooLong = ev.closed && std::string_view(ev.why) == "it ran too long";
    }
    Check("windows: a menu window is capped", tooLong && t >= Windows::kMaxMenuMs);
}

void TestReported() {
    const Settings s;
    Check("reported: a menu window lists all", Reported(Kind::Menu, false, 1000, 60000, s));
    Check("reported: a held-A window lists all", Reported(Kind::HoldA, false, 1000, 60000, s));
    Check("reported: a cutscene window: NEW always", Reported(Kind::Cutscene, true, 1000, 60000, s));
    Check("reported: a cutscene window: old early ones not",
          !Reported(Kind::Cutscene, false, 1000, 60000, s));
    Check("reported: a cutscene window: old ones of its end",
          Reported(Kind::Cutscene, false, 53000, 60000, s));
}

}  // namespace

int main() {
    TestFunctionPlace();
    TestDescriptor();
    TestSettings();
    TestInteresting();
    TestSeen();
    TestKeys();
    TestWindows();
    TestReported();
    std::printf("skip_probe_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
