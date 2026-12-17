// Offline checks for the game's interacts by hand (HandInteract.h): the file's words, the grab
// at the game's current interact, the gates, the push at a door, the prayer, the longest hold,
// and probe-only; with the game's exe (the pinned build), the research's places in its code.
// Run: build\bin\hand_interact_selftest.exe [the game exe]
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include "core/ModSwitches.h"
#include "core/SigScan.h"
#include "game/HandInteract.h"

namespace {
int g_checks = 0;
int g_failed = 0;
void Check(const char* name, bool ok) {
    ++g_checks;
    std::printf("%s %s\n", ok ? "ok  " : "FAIL", name);
    g_failed += ok ? 0 : 1;
}
bool Near(float a, float b, float e = 0.01f) {
    return std::fabs(a - b) <= e;
}

using namespace tsv::handinteract;

void TestParse() {
    const Config none = Parse(false, "probe press");
    Check("no file: off, no probe", !none.on && !none.probe);
    const Config empty = Parse(true, "");
    Check("an empty file: on and pressing, Y, 35 cm, all three gestures",
          empty.on && empty.press && !empty.probe && empty.button == Button::RT &&
              Near(empty.reach, 35.0f) && empty.grab && empty.push && empty.pray && !empty.pushAll);
    const Config probe = Parse(true, "probe");
    Check("probe alone: logs, presses nothing", probe.on && probe.probe && !probe.press);
    const Config both = Parse(true, "Probe PRESS");
    Check("probe press: logs and presses (any case)", both.probe && both.press);
    Check("off: nothing", !Parse(true, "off probe").on && !Parse(true, "off probe").probe);
    const Config words = Parse(true, "nograb nopush nopray pushall rt");
    Check("the gestures' words and a button", !words.grab && !words.push && !words.pray &&
                                                  words.pushAll && words.button == Button::RT);
    const Config numbers =
        Parse(true, "reach 25 pushreach 60 speed 120 prayreach 800 prayhold 1.5 most 4");
    Check("the numbers", Near(numbers.reach, 25.0f) && Near(numbers.pushReach, 60.0f) &&
                             Near(numbers.speed, 120.0f) && Near(numbers.prayReach, 800.0f) &&
                             Near(numbers.prayHold, 1.5f) && Near(numbers.most, 4.0f));
    const Config wild = Parse(true, "reach 900 speed -5 most hello probe");
    Check("out of range keeps the default; a word after a number word is still read",
          Near(wild.reach, 35.0f) && Near(wild.speed, 80.0f) && Near(wild.most, 8.0f) &&
              wild.probe);
    Check("same and different", Parse(true, "reach 30") == Parse(true, "REACH 30") &&
                                    Parse(true, "reach 30") != Parse(true, "reach 31"));
    char text[512];
    Describe(both, text, sizeof(text));
    Check("described", std::strstr(text, "probe") != nullptr && std::strstr(text, "SetState") != nullptr);
}

// One interact, the game's current, 20 cm from the right hand and 80 from the left.
Input AtLoot(uint64_t now, int state = 1) {
    Input in;
    in.now = now;
    in.scene.known = true;
    in.scene.count = 1;
    in.scene.t[0].id = 0x1000;
    in.scene.t[0].state = state;
    in.scene.t[0].hand[0] = 80.0f;
    in.scene.t[0].hand[1] = 20.0f;
    in.scene.t[0].jin = 120.0f;
    in.open[0] = in.open[1] = true;
    return in;
}

void TestGrab() {
    const Config c = Parse(true, "");
    Machine m;
    Input in = AtLoot(1000);
    Output o = m.Update(c, in);
    Check("in reach, no grip: nothing pressed; the right hand's tick", !o.press && o.inReach[1] &&
                                                                          !o.inReach[0]);
    in = AtLoot(1016);
    in.grip[1] = true;
    in.open[1] = false;
    o = m.Update(c, in);
    Check("RG pressed at the current interact: Y down, the grip taken",
          o.press && o.event == Event::Press && o.gesture == Gesture::Grab && o.side == 1 &&
              o.target == 0x1000 && Near(o.distance, 20.0f) && o.takeGrip[1] && !o.takeGrip[0] &&
              o.button == Button::RT);
    for (uint64_t t = 1032; t <= 2400; t += 16) {
        in = AtLoot(t, t > 1500 ? 4 : 1);  // the game begins it
        in.grip[1] = true;
        in.open[1] = false;
        o = m.Update(c, in);
    }
    Check("held while the grip is held, through the game's own states", o.press && o.takeGrip[1]);
    in = AtLoot(2416, 4);
    o = m.Update(c, in);
    Check("let go: Y up, with the time held", !o.press && o.event == Event::Release &&
                                                  Near(o.held, 1.4f, 0.02f) && !o.takeGrip[1]);
    in = AtLoot(2432);
    in.grip[1] = true;
    o = m.Update(c, in);
    Check("a new grip within the cooldown: nothing", !o.press && o.event == Event::None);
    in = AtLoot(2900);
    o = m.Update(c, in);
    in = AtLoot(2916);
    in.grip[1] = true;
    o = m.Update(c, in);
    Check("after it: pressed again", o.press && o.event == Event::Press);
}

void TestQuickAndMost() {
    const Config c = Parse(true, "most 2");
    Machine m;
    Input in = AtLoot(1000);
    m.Update(c, in);
    in = AtLoot(1016);
    in.grip[1] = true;
    Output o = m.Update(c, in);
    in = AtLoot(1050);  // let go at once
    o = m.Update(c, in);
    Check("a quick grip still presses kMinPressMs", o.press);
    in = AtLoot(1016 + kMinPressMs + 1);
    o = m.Update(c, in);
    Check("then lets go", !o.press && o.event == Event::Release);
    Machine m2;
    in = AtLoot(5000);
    m2.Update(c, in);
    for (uint64_t t = 5016; t < 7100; t += 16) {
        in = AtLoot(t);
        in.grip[1] = true;
        o = m2.Update(c, in);
        if (o.event == Event::Release) break;
    }
    Check("held past `most`: let go of Y", o.event == Event::Release && Near(o.held, 2.0f, 0.05f));
    in = AtLoot(7200);
    in.grip[1] = true;
    o = m2.Update(c, in);
    Check("the grip still held after that stays taken (no RB), and presses nothing new",
          !o.press && o.takeGrip[1]);
}

void TestRefused() {
    const Config c = Parse(true, "");
    struct Case {
        const char* name;
        void (*set)(Input&);
        Why why;
    };
    const Case cases[] = {
        {"the sword out: refused", [](Input& in) { in.swordOut = true; }, Why::SwordOut},
        {"the bow up: refused", [](Input& in) { in.bowUp = true; }, Why::BowUp},
        {"riding: refused", [](Input& in) { in.riding = true; }, Why::Riding},
        {"a fight: refused", [](Input& in) { in.fight = true; }, Why::Fight},
        {"a menu or the stance: refused", [](Input& in) { in.blocked = true; }, Why::Blocked},
        {"the hand holds something: refused", [](Input& in) { in.busy[1] = true; }, Why::Busy},
        {"nearer his hilt: refused", [](Input& in) { in.other[1] = 10.0f; }, Why::Elsewhere},
        {"only active, not current: refused", [](Input& in) { in.scene.t[0].state = 0; },
         Why::NotCurrent},
    };
    for (const Case& k : cases) {
        Machine m;
        Input in = AtLoot(1000);
        k.set(in);
        m.Update(c, in);
        in = AtLoot(1016);
        k.set(in);
        in.grip[1] = true;
        const Output o = m.Update(c, in);
        Check(k.name, !o.press && o.event == Event::Refused && o.why == k.why && !o.takeGrip[1]);
    }
    {
        Machine m;
        Input in = AtLoot(1000);
        in.other[1] = 30.0f;  // the hilt farther than the loot
        m.Update(c, in);
        in = AtLoot(1016);
        in.other[1] = 30.0f;
        in.grip[1] = true;
        Check("his hilt farther than the loot: pressed", m.Update(c, in).press);
    }
    {
        Machine m;
        Input in = AtLoot(1000);
        in.scene.t[0].hand[1] = 50.0f;
        m.Update(c, in);
        in.now = 1016;
        in.grip[1] = true;
        const Output o = m.Update(c, in);
        Check("out of reach: nothing, no log", !o.press && o.event == Event::None);
    }
    {
        // Two: the current one 30 cm off, another (active) 12 cm from the hand.
        Machine m;
        Input in = AtLoot(1000);
        in.scene.count = 2;
        in.scene.t[0].hand[1] = 30.0f;
        in.scene.t[1].id = 0x2000;
        in.scene.t[1].state = 0;
        in.scene.t[1].hand[1] = 12.0f;
        in.scene.t[1].hand[0] = 90.0f;
        in.scene.t[1].jin = 100.0f;
        m.Update(c, in);
        in.now = 1016;
        in.grip[1] = true;
        const Output o = m.Update(c, in);
        Check("the hand nearer another the game did not choose: refused, names that one",
              !o.press && o.why == Why::NotCurrent && o.target == 0x2000);
    }
    {
        Machine m;
        const Config probe = Parse(true, "probe");
        Input in = AtLoot(1000);
        m.Update(probe, in);
        in.now = 1016;
        in.grip[1] = true;
        const Output o = m.Update(probe, in);
        Check("probe alone: 'would press', nothing pressed, the grip left to the game",
              !o.press && o.event == Event::Dry && !o.takeGrip[1]);
    }
    {
        Machine m;
        const Config off = Parse(false, "");
        Input in = AtLoot(1000);
        m.Update(off, in);
        in.now = 1016;
        in.grip[1] = true;
        const Output o = m.Update(off, in);
        Check("no file: nothing at all", !o.press && o.event == Event::None && !o.inReach[1]);
    }
    {
        Machine m;
        Input in = AtLoot(1000);
        in.scene.count = 0;
        m.Update(c, in);
        in.now = 1016;
        in.grip[1] = true;
        Check("no interacts known: nothing", !m.Update(c, in).press);
    }
}

void TestGrabGatesWhileHeld() {
    const Config c = Parse(true, "");
    Machine m;
    Input in = AtLoot(1000);
    m.Update(c, in);
    in = AtLoot(1016);
    in.grip[1] = true;
    m.Update(c, in);
    in = AtLoot(1500);
    in.grip[1] = true;
    in.fight = true;
    const Output o = m.Update(c, in);
    Check("a fight starts while held: Y up at once", !o.press && o.event == Event::Release);
}

Input AtDoor(uint64_t now, float forward, bool door = true) {
    Input in = AtLoot(now);
    in.scene.t[0].door = door;
    in.scene.t[0].hand[1] = 40.0f;
    in.forward[1] = forward;
    return in;
}

void TestPush() {
    const Config c = Parse(true, "");
    Machine m;
    m.Update(c, AtDoor(1000, 10.0f));
    Output o = m.Update(c, AtDoor(1016, 120.0f));
    Check("an open hand pushed forward at a door's interact: a tap", o.press &&
                                                                       o.gesture == Gesture::Push &&
                                                                       o.side == 1);
    o = m.Update(c, AtDoor(1016 + kPushMs - 10, 120.0f));
    Check("held for the tap", o.press);
    o = m.Update(c, AtDoor(1016 + kPushMs + 1, 120.0f));
    Check("then up", !o.press && o.event == Event::Release);
    o = m.Update(c, AtDoor(1400, 10.0f));
    o = m.Update(c, AtDoor(1416, 120.0f));
    Check("again within the push's cooldown: nothing", !o.press);
    o = m.Update(c, AtDoor(4000, 10.0f));
    o = m.Update(c, AtDoor(4016, 120.0f));
    Check("after it: a tap", o.press);
    Machine n;
    n.Update(c, AtDoor(1000, 10.0f, false));
    Check("not a door: no push", !n.Update(c, AtDoor(1016, 120.0f, false)).press);
    Machine all;
    const Config pushAll = Parse(true, "pushall");
    all.Update(pushAll, AtDoor(1000, 10.0f, false));
    Check("pushall: any interact", all.Update(pushAll, AtDoor(1016, 120.0f, false)).press);
    Machine slow;
    slow.Update(c, AtDoor(1000, 10.0f));
    Check("too slow: no push", !slow.Update(c, AtDoor(1016, 60.0f)).press);
    Machine held;
    held.Update(c, AtDoor(1000, 10.0f));
    Input gripping = AtDoor(1016, 120.0f);
    gripping.open[1] = false;
    Check("a closed hand does not push", !held.Update(c, gripping).press);
    Machine distant;
    distant.Update(c, AtDoor(1000, 10.0f));
    Input away = AtDoor(1016, 120.0f);
    away.scene.t[0].hand[1] = 70.0f;
    Check("too far: no push", !distant.Update(c, away).press);
    Machine nopush;
    const Config np = Parse(true, "nopush");
    nopush.Update(np, AtDoor(1000, 10.0f));
    Check("nopush", !nopush.Update(np, AtDoor(1016, 120.0f)).press);
}

Input Praying(uint64_t now, bool palms, float jin = 250.0f) {
    Input in = AtLoot(now);
    in.scene.t[0].hand[0] = in.scene.t[0].hand[1] = 200.0f;
    in.scene.t[0].jin = jin;
    in.palms = palms;
    return in;
}

void TestPray() {
    const Config c = Parse(true, "");
    Machine m;
    Output o = m.Update(c, Praying(1000, true));
    Check("palms together: not yet", !o.press);
    o = m.Update(c, Praying(1400, true));
    Check("0.4 s: not yet", !o.press);
    o = m.Update(c, Praying(1510, true));
    Check("0.5 s: the prayer holds Y", o.press && o.gesture == Gesture::Pray && o.side == -1);
    o = m.Update(c, Praying(3000, true));
    Check("held while together", o.press);
    o = m.Update(c, Praying(3016, false));
    Check("apart: up", !o.press && o.event == Event::Release);
    o = m.Update(c, Praying(3600, true));
    o = m.Update(c, Praying(4200, true));
    Check("a new clasp prays again", o.press);
    Machine distant;
    distant.Update(c, Praying(1000, true, 600.0f));
    Check("the shrine too far: nothing", !distant.Update(c, Praying(1600, true, 600.0f)).press);
    Machine once;
    once.Update(c, Praying(1000, true));
    once.Update(c, Praying(1600, true));
    for (uint64_t t = 1616; t < 9800; t += 100) once.Update(c, Praying(t, true));
    Output end = once.Update(c, Praying(9800, true));
    Check("held past `most`: up, and not again in the same clasp",
          !end.press && !once.Update(c, Praying(11000, true)).press);
    Machine none;
    const Config nopray = Parse(true, "nopray");
    none.Update(nopray, Praying(1000, true));
    Check("nopray", !none.Update(nopray, Praying(1600, true)).press);
    Machine sword;
    Input s = Praying(1000, true);
    s.swordOut = true;
    sword.Update(c, s);
    s.now = 1600;
    Check("the sword out: no prayer", !sword.Update(c, s).press);
}

void TestCurrent() {
    Scene s;
    s.count = 3;
    s.t[0].state = 0;
    s.t[0].jin = 50.0f;
    s.t[1].state = 1;
    s.t[1].jin = 300.0f;
    s.t[2].state = 1;
    s.t[2].jin = 100.0f;
    Check("two current: the nearer Jin", Current(s) == 2);
    s.t[1].state = s.t[2].state = 4;
    Check("none current", Current(s) == -1);
    Check("the states' names", std::strcmp(StateName(1), "CURRENT") == 0 &&
                                   std::strcmp(StateName(-1), "off") == 0 &&
                                   std::strcmp(StateName(9), "?") == 0);
}


// --- The game's exe --------------------------------------------------------------------------------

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

bool Has(const Exe& exe, uint32_t rva, const char* pattern) {
    tsv::sigs::Pattern p;
    if (!tsv::sigs::Parse(pattern, p)) return false;
    const uint8_t* at = exe.At(rva, p.bytes.size());
    if (!at) return false;
    for (size_t i = 0; i < p.bytes.size(); ++i) {
        if (p.keep[i] && at[i] != p.bytes[i]) return false;
    }
    return true;
}

constexpr uint64_t kImageBase = 0x140000000ull;

// The rva a pointer in the image's data points to, 0 if none.
uint32_t Pointer(const Exe& exe, uint32_t rva) {
    const uint8_t* at = exe.At(rva, 8);
    if (!at) return 0;
    uint64_t v = 0;
    std::memcpy(&v, at, 8);
    return v > kImageBase && v < kImageBase + 0x10000000ull ? static_cast<uint32_t>(v - kImageBase) : 0;
}

bool NameIs(const Exe& exe, int classId, const char* name) {
    const uint32_t at = Pointer(exe, game::kClassNames + static_cast<uint32_t>(classId + game::kNameShift) * 8);
    const size_t n = std::strlen(name) + 1;
    const uint8_t* text = at ? exe.At(at, n) : nullptr;
    return text && std::memcmp(text, name, n) == 0;
}

void TestGame(const std::string& path) {
    Exe exe;
    if (!Load(path, exe)) {
        std::printf("skipped: no game exe at %s\n", path.c_str());
        return;
    }
    const Exe::Section* text = exe.Text();
    Check("exe: a .text section", text != nullptr);
    if (!text) return;
    if (exe.file.size() != tsv::modswitch::kPinnedSize) {
        std::printf("skipped: not the pinned build (%zu bytes)\n", exe.file.size());
        return;
    }
    const uint8_t* data = exe.At(text->rva, 1);
    const size_t size = text->size < text->rawSize ? text->size : text->rawSize;
    tsv::sigs::Pattern p;
    size_t where[2] = {};
    const size_t n = tsv::sigs::Parse(game::kNotifierPattern, p)
                         ? tsv::sigs::FindAll(data, size, p, where, 1)
                         : 0;
    Check("pinned: the notifier's pattern once in .text, at its place",
          n == 1 && text->rva + where[0] == game::kNotifierRva);
    Check("pinned: the notifier reads the new state at +0x5E0",
          Has(exe, game::kNotifierRva + game::kStateReadAt, "8B 83 E0 05 00 00"));
    Check("pinned: and posts InteractCurrent (0x71) for state 1",
          Has(exe, game::kNotifierRva + 0x77, "83 F8 01") &&
              Has(exe, game::kNotifierRva + 0xB3, "BA 71 00 00 00"));
    Check("pinned: SetState compares and stores +0x5E0",
          Has(exe, game::kSetStateRva, "4C 8B DC 53 56 48 83 EC 78 48 8B 05 ?? ?? ?? ?? 48 33 C4 48 89 44 24 50 8B F2 48 8B D9 39 91 E0 05 00 00") &&
              Has(exe, game::kSetStateRva + 0x19A, "89 B3 E0 05 00 00"));
    Check("pinned: CInteract's vtable slot 62 is the notifier",
          Pointer(exe, game::kInteractVtable + 62 * 8) == game::kNotifierRva);
    const uint32_t getter = Pointer(exe, game::kInteractVtable + 8 * 8);
    Check("pinned: its slot 8 gives class 0xCE", getter && Has(exe, getter, "B8 CE 00 00 00 C3"));
    Check("pinned: the class names: CInteract, CPromptSite, CDoor",
          NameIs(exe, game::kInteractClass, "CInteract") &&
              NameIs(exe, game::kPromptSiteClass, "CPromptSite") &&
              NameIs(exe, game::kDoorClass, "CDoor"));
    Check("pinned: a CInteract is 0x620 bytes (its class record)",
          Has(exe, 0x55F04, "C7 05 ?? ?? ?? ?? 20 06 00 00"));
}
}  // namespace

// 2026-12-15: the touch (fingertips on the fox) and the hand in the water, live by SetState.
void TestTouchAndWater() {
    const Config c = Parse(true, "");
    Check("live: on, the game's SetState", c.on && c.press && c.direct && c.touch && c.water);
    const Config pad = Parse(true, "pad notouch nowater touchreach 30 waterdepth 80");
    Check("live: words", !pad.direct && !pad.touch && !pad.water && pad.touchReach == 30.0f &&
                             pad.waterDepth == 80.0f);
    Machine m;
    Input in = AtLoot(1000);
    in.scene.t[0].hand[1] = 10.0f;
    Output o = m.Update(c, in);
    Check("touch: not at once", o.event == Event::None);
    in.now = 1000 + static_cast<uint64_t>(c.touchHold * 1000.0f) + 1;
    o = m.Update(c, in);
    Check("touch: held on it: starts it, by SetState", o.event == Event::Press &&
                                                         o.gesture == Gesture::Touch && o.direct && o.side == 1);
    in.now += kPushMs + 1;
    o = m.Update(c, in);
    Check("touch: a tap", o.event == Event::Release);
    in.now += kPushCooldownMs + 1000;
    o = m.Update(c, in);
    Check("touch: not again while the hand stays", o.event == Event::None);
    Machine n;
    Input w = AtLoot(5000);
    w.scene.t[0].hand[0] = w.scene.t[0].hand[1] = 150.0f;
    w.low[0] = c.waterDepth + 5.0f;
    n.Update(c, w);
    w.now += static_cast<uint64_t>(c.waterHold * 1000.0f) + 1;
    o = n.Update(c, w);
    Check("water: a hand down beside it starts it", o.event == Event::Press && o.gesture == Gesture::Water);
    Machine q;
    Input x = AtLoot(9000);
    x.scene.t[0].hand[0] = x.scene.t[0].hand[1] = 150.0f;
    x.low[0] = c.waterDepth + 5.0f;
    x.allowed = kAllowPray;  // a row that takes only the prayer
    q.Update(c, x);
    x.now += 2000;
    o = q.Update(c, x);
    Check("water: not on a prompt whose row leaves it out", o.event == Event::None);
    Machine r;
    Input y = AtLoot(12000);
    y.scene.t[0].hand[1] = 10.0f;
    y.fight = true;
    r.Update(c, y);
    y.now += 1000;
    Check("touch: never in a fight", r.Update(c, y).event == Event::None);
}

int main(int argc, char** argv) {
    TestTouchAndWater();
    TestParse();
    TestGrab();
    TestQuickAndMost();
    TestRefused();
    TestGrabGatesWhileHeld();
    TestPush();
    TestPray();
    TestCurrent();
    std::string exe = argc > 1 ? argv[1] : "";
    if (exe.empty()) {
        if (const char* env = std::getenv("TSUSHIMAVR_GAME_EXE")) exe = env;
    }
    if (exe.empty()) {
        exe = "C:\\Program Files (x86)\\Steam\\steamapps\\common\\Ghost of Tsushima DIRECTOR'S "
              "CUT\\GhostOfTsushima.exe";
    }
    TestGame(exe);
    std::printf("hand_interact_selftest: %d checks, %d failed\n", g_checks, g_failed);
    return g_failed == 0 ? 0 : 1;
}
