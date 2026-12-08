// Offline checks for the walk-through traversals (AutoTraverse.h): the file's words, which
// interacts are traversals, the gates, walking into it, the dwell, once per approach, the
// cooldown, the tap, probe and setstate; with the game's exe (the pinned build), the fields and
// functions it reads and calls.
// Run: build\bin\auto_traverse_selftest.exe [the game exe]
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
#include "game/AutoTraverse.h"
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

using namespace tsv::autotraverse;

void TestParse() {
    const Config none = Parse(false, "off");
    Check("no file: on, takes, by Y, by the navigation flag",
          none.on && !none.probe && !none.setState && !none.hide && none.byNavigation);
    Check("an empty file: on", Parse(true, "").on);
    Check("off: nothing", !Parse(true, "off").on && !Parse(true, "OFF probe hide").probe &&
                              !Parse(true, "off hide").hide);
    const Config probe = Parse(true, "Probe");
    Check("probe: on, logs only", probe.on && probe.probe);
    const Config words = Parse(true, "setstate hide nonav");
    Check("setstate, hide, nonav", words.setState && words.hide && !words.byNavigation);
    const Config numbers =
        Parse(true, "speed 60 dwell 0.5 reach 200 angle 45 cooldown 5 rearm 2");
    Check("the numbers", Near(numbers.speed, 60.0f) && Near(numbers.dwell, 0.5f) &&
                             Near(numbers.reach, 200.0f) && Near(numbers.angle, 45.0f) &&
                             Near(numbers.cooldown, 5.0f) && Near(numbers.rearm, 2.0f));
    const Config wild = Parse(true, "speed 9000 dwell -1 angle probe");
    Check("out of range keeps the default; a word after a number word is still read",
          Near(wild.speed, 40.0f) && Near(wild.dwell, 0.2f) && Near(wild.angle, 60.0f) &&
              wild.probe);
    const Config ids = Parse(true, "text 6990F9189C3A3FD8 text 0x1A icon 7 icon 0x10 text zz");
    Check("text ids (hex) and icons", ids.texts == 2 && ids.text[0] == 0x6990F9189C3A3FD8ull &&
                                          ids.text[1] == 0x1A && ids.icons == 2 &&
                                          ids.icon[0] == 7 && ids.icon[1] == 16);
    Check("at most 8 text ids",
          Parse(true, "text 1 text 2 text 3 text 4 text 5 text 6 text 7 text 8 text 9").texts == 8);
    Check("same and different", Parse(true, "text 1A") == Parse(true, "TEXT 1a") &&
                                    Parse(true, "text 1A") != Parse(true, "text 1B") &&
                                    Parse(true, "") == Parse(false, ""));
    char text[400];
    Describe(Parse(true, "probe setstate"), text, sizeof(text));
    Check("described", std::strstr(text, "probe") != nullptr &&
                           std::strstr(text, "SetState") != nullptr);
    Describe(Parse(true, "off"), text, sizeof(text));
    Check("described off", std::strstr(text, "off") != nullptr);
}

void TestClassify() {
    const Config c;
    Reason why = Reason::None;
    Facts squeeze;
    squeeze.navigation = 1;
    Check("the navigation flag: a traversal",
          Classify(c, squeeze, &why) == Kind::Traversal && why == Reason::Navigation);
    Facts loot;
    loot.navigation = 0;
    loot.icon = 3;
    loot.text = 0x1234;
    Check("no flag, no chain, nothing listed: not one",
          Classify(c, loot, &why) == Kind::Other && why == Reason::None);
    Facts unread;  // the data not as expected: -1
    Check("the flag not read: not one", Classify(c, unread, nullptr) == Kind::Other);
    Facts crawl;
    crawl.crawlspace = true;
    Check("a crawlspace's: a traversal",
          Classify(c, crawl, &why) == Kind::Traversal && why == Reason::Crawlspace);
    Facts door = squeeze;
    door.door = true;
    Check("a door's never, even with the flag",
          Classify(c, door, &why) == Kind::Other && why == Reason::Door);
    Facts box = squeeze;
    box.container = true;
    Check("a container's (loot) never, even with the flag",
          Classify(c, box, &why) == Kind::Other && why == Reason::Container);
    const Config nonav = Parse(true, "nonav");
    Check("nonav: the flag alone is not enough", Classify(nonav, squeeze, nullptr) == Kind::Other);
    Check("nonav: a crawlspace still is", Classify(nonav, crawl, nullptr) == Kind::Traversal);
    const Config listed = Parse(true, "text 1234 icon 9");
    Check("a listed text id", Classify(listed, loot, &why) == Kind::Traversal && why == Reason::Text);
    Facts iconed;
    iconed.icon = 9;
    Check("a listed icon", Classify(listed, iconed, &why) == Kind::Traversal && why == Reason::Icon);
    Facts other;
    other.icon = 8;
    other.text = 0x999;
    Check("an unlisted icon and text", Classify(listed, other, nullptr) == Kind::Other);
    Facts zero;
    zero.text = 0;
    Check("a text id of 0 never matches", Classify(Parse(true, "text 0"), zero, nullptr) == Kind::Other);
    Check("every reason has its words", std::strlen(ReasonText(Reason::Navigation)) > 0 &&
                                            std::strlen(ReasonText(Reason::None)) > 0);
}

// Jin walking at 120 cm/s the way he faces (+X), a squeeze CURRENT 100 cm ahead.
Input Walking(uint64_t now, uintptr_t current = 0x5000) {
    Input in;
    in.now = now;
    in.current = current;
    in.traversal = true;
    in.placed = true;
    in.distance = 100.0f;
    in.toward[0] = 1.0f;
    in.toward[1] = 0.0f;
    in.jinKnown = true;
    in.facing[0] = 1.0f;
    in.facing[1] = 0.0f;
    in.velocity[0] = 120.0f;
    in.velocity[1] = 0.0f;
    return in;
}

void TestGates() {
    const Config c;
    Check("walking into it: take", Gate(c, Walking(0)) == Why::Take);
    Input in = Walking(0);
    in.current = 0;
    Check("no prompt", Gate(c, in) == Why::NoCurrent);
    in = Walking(0);
    in.traversal = false;
    Check("not a traversal (loot, a door, a shrine)", Gate(c, in) == Why::NotTraversal);
    in = Walking(0);
    in.blocked = true;
    Check("a menu or a cutscene", Gate(c, in) == Why::Blocked);
    in = Walking(0);
    in.fight = true;
    Check("a fight", Gate(c, in) == Why::Fight);
    in = Walking(0);
    in.swordOut = true;
    Check("the sword out", Gate(c, in) == Why::SwordOut);
    in = Walking(0);
    in.bowUp = true;
    Check("the bow up", Gate(c, in) == Why::BowUp);
    in = Walking(0);
    in.riding = true;
    Check("riding", Gate(c, in) == Why::Riding);
    in = Walking(0);
    in.velocity[0] = 0.0f;
    Check("standing at it: not taken", Gate(c, in) == Why::Still);
    in.stick = 0.8f;
    Check("pushing the stick into it (blocked by the gap): taken", Gate(c, in) == Why::Take);
    in.stick = 0.3f;
    Check("a light touch of the stick: not", Gate(c, in) == Why::Still);
    in = Walking(0);
    in.velocity[0] = -120.0f;
    Check("backing away: not", Gate(c, in) == Why::Still);
    in = Walking(0);
    in.velocity[0] = 0.0f;
    in.velocity[1] = 120.0f;
    Check("walking sideways past it: not", Gate(c, in) == Why::Still);
    in = Walking(0);
    in.toward[0] = 0.0f;
    in.toward[1] = 1.0f;
    Check("its place to his side (90 degrees): not", Gate(c, in) == Why::Away);
    in.toward[0] = 0.8f;
    in.toward[1] = 0.6f;  // 37 degrees
    Check("its place 37 degrees off his facing: taken", Gate(c, in) == Why::Take);
    in = Walking(0);
    in.distance = 500.0f;
    Check("its place out of reach: not", Gate(c, in) == Why::Away);
    in.placed = false;
    Check("no place known: the game's own reach and angle (CURRENT) are enough",
          Gate(c, in) == Why::Take);
    in = Walking(0);
    in.jinKnown = false;
    Check("his move not known and no stick: not", Gate(c, in) == Why::Still);
    in.stick = 1.0f;
    Check("his move not known, the stick pushed: taken", Gate(c, in) == Why::Take);
    Check("every why has its words",
          std::strlen(WhyText(Why::Take)) > 0 && std::strlen(WhyText(Why::Dwell)) > 0);
}

void TestTake() {
    const Config c;  // dwell 0.2 s, cooldown 3 s, rearm 1 s
    Machine m;
    Output o = m.Update(c, Walking(1000));
    Check("the first image walking into it: the dwell", o.event == Event::None &&
                                                           o.why == Why::Dwell && !o.press);
    o = m.Update(c, Walking(1100));
    Check("0.1 s: still the dwell", o.event == Event::None && !o.press);
    o = m.Update(c, Walking(1200));
    Check("0.2 s: taken, Y down", o.event == Event::Take && o.press && o.target == 0x5000);
    o = m.Update(c, Walking(1300));
    Check("Y held for the tap", o.press && o.event == Event::None);
    o = m.Update(c, Walking(1360));
    Check("then Y up after kTapMs", !o.press && o.event == Event::TapEnd);
    o = m.Update(c, Walking(1500));
    Check("still its prompt: not again", o.event == Event::None && !o.press && o.why == Why::Taken);
    // The game's flicker (CURRENT -> off -> CURRENT within 250 ms, bout 232): still this approach.
    m.Update(c, Walking(1600, 0));
    o = m.Update(c, Walking(1850));
    Check("a flicker off the prompt: not taken again", o.event == Event::None && o.why == Why::Taken);
    // Off the prompt for 1 s (the rearm), then past the cooldown: a new approach.
    m.Update(c, Walking(2000, 0));
    m.Update(c, Walking(3100, 0));
    Check("rearmed after 1 s off the prompt", m.taken() == 0);
    o = m.Update(c, Walking(3150));
    Check("within the cooldown (3 s): not", o.event == Event::None && o.why == Why::Cooldown);
    o = m.Update(c, Walking(4300));
    o = m.Update(c, Walking(4600));
    Check("after the cooldown and the dwell: taken again (the way back)", o.event == Event::Take);
}

void TestDwellBroken() {
    const Config c;
    Machine m;
    m.Update(c, Walking(1000));
    Input stop = Walking(1100);
    stop.velocity[0] = 0.0f;
    m.Update(c, stop);
    Output o = m.Update(c, Walking(1250));
    Check("stopping restarts the dwell", o.event == Event::None && o.why == Why::Dwell);
    o = m.Update(c, Walking(1450));
    Check("then 0.2 s more: taken", o.event == Event::Take);
    Machine other;
    other.Update(c, Walking(1000, 0x5000));
    o = other.Update(c, Walking(1250, 0x6000));
    Check("another prompt restarts the dwell", o.event == Event::None && o.why == Why::Dwell);
    const Config none = Parse(true, "dwell 0");
    Machine at;
    Check("dwell 0: the first image", at.Update(none, Walking(1000)).event == Event::Take);
}

void TestGatesStopIt() {
    const Config c;
    Machine m;
    Input in = Walking(1000);
    in.fight = true;
    m.Update(c, in);
    in.now = 2000;
    const Output o = m.Update(c, in);
    Check("a fight: never taken", o.event == Event::None && !o.press && o.why == Why::Fight);
    Machine loot;
    Input notOne = Walking(1000);
    notOne.traversal = false;
    loot.Update(c, notOne);
    notOne.now = 3000;
    Check("loot walked into: never", loot.Update(c, notOne).event == Event::None);
}

void TestProbeAndSetState() {
    Machine m;
    const Config probe = Parse(true, "probe");
    m.Update(probe, Walking(1000));
    Output o = m.Update(probe, Walking(1200));
    Check("probe: WOULD, and no Y", o.event == Event::Would && !o.press && o.target == 0x5000);
    o = m.Update(probe, Walking(1400));
    Check("probe: said once per approach", o.event == Event::None && !o.press);
    Machine s;
    const Config set = Parse(true, "setstate");
    s.Update(set, Walking(1000));
    o = s.Update(set, Walking(1200));
    Check("setstate: taken without Y", o.event == Event::Take && !o.press);
    o = s.Update(set, Walking(1300));
    Check("setstate: no tap after", !o.press && o.event == Event::None);
    Machine off;
    const Config no = Parse(true, "off");
    off.Update(no, Walking(1000));
    o = off.Update(no, Walking(2000));
    Check("off: nothing", o.event == Event::None && !o.press);
}

void TestTapOutlivesTheGate() {
    const Config c;
    Machine m;
    m.Update(c, Walking(1000));
    m.Update(c, Walking(1200));  // taken
    Input in = Walking(1250);
    in.blocked = true;  // a cutscene starts mid-tap
    const Output o = m.Update(c, in);
    Check("a tap in progress is finished (no Y stuck down)", o.press);
    in.now = 1400;
    Check("and let go", !m.Update(c, in).press);
}

// The scene's ordering: a CURRENT one with no readable place is still the current one.
void TestSceneCurrent() {
    using tsv::handinteract::Current;
    using tsv::handinteract::Scene;
    Scene s;
    s.count = 2;
    s.t[0].id = 1;
    s.t[0].state = 0;
    s.t[0].jin = 100.0f;
    s.t[1].id = 2;
    s.t[1].state = 1;
    s.t[1].jin = -1.0f;
    Check("the CURRENT one with no place is found", Current(s) == 1);
    Check("its facts travel with it", (s.t[1].facts.navigation = 1, s.t[1].facts.navigation == 1));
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

// The rva a rip-relative operand at `rva` (its disp32 at rva + dispAt, the instruction `size`
// bytes long) points to.
uint32_t RipTarget(const Exe& exe, uint32_t rva, uint32_t dispAt, uint32_t size) {
    const uint8_t* at = exe.At(rva + dispAt, 4);
    if (!at) return 0;
    int32_t disp = 0;
    std::memcpy(&disp, at, 4);
    return static_cast<uint32_t>(static_cast<int64_t>(rva) + size + disp);
}

bool TextAt(const Exe& exe, uint32_t rva, const char* text) {
    const size_t n = std::strlen(text) + 1;
    const uint8_t* at = exe.At(rva, n);
    return at && std::memcmp(at, text, n) == 0;
}

void TestGame(const std::string& path) {
    namespace hg = tsv::handinteract::game;
    Exe exe;
    if (!Load(path, exe)) {
        std::printf("skipped: no game exe at %s\n", path.c_str());
        return;
    }
    if (exe.file.size() != tsv::modswitch::kPinnedSize) {
        std::printf("skipped: not the pinned build (%zu bytes)\n", exe.file.size());
        return;
    }
    Check("pinned: the SInteractData accessor hands +0x2D0 (and marks +0x5FC)",
          Has(exe, game::kDataAccessorRva, game::kDataAccessorPattern));
    Check("pinned: SetState's start, as auto_traverse.txt `setstate` checks it",
          Has(exe, hg::kSetStateRva, game::kSetStatePattern));
    Check("pinned: IS_HIDDEN's setter compares and stores +0x5F7, then refreshes the prompt (+0x5C0)",
          Has(exe, game::kSetHiddenRva, game::kSetHiddenPattern));
    // The script's field list for SInteractData (the big initializer): LOCK_FLAGS's block stores
    // the offset 0x14, and its descriptor's name, 0x50 bytes on, is IS_NAVIGATION.
    const bool offsetStore = Has(exe, 0x1FE96F, "C7 05 ?? ?? ?? ?? 14 00 00 00");
    const uint32_t offsetAt = RipTarget(exe, 0x1FE96F, 2, 10);
    const bool nameLea = Has(exe, 0x1FEA6A, "48 8D 05 ?? ?? ?? ?? 48 89 05");
    const uint32_t name = RipTarget(exe, 0x1FEA6A, 3, 7);
    const uint32_t nameAt = RipTarget(exe, 0x1FEA71, 3, 7);
    Check("pinned: IS_NAVIGATION is the data's +0x14 (CInteract +0x2E4)",
          offsetStore && nameLea && TextAt(exe, name, "IS_NAVIGATION") &&
              nameAt == offsetAt + 0x50 && game::kNavigation == game::kData + 0x14);
    Check("pinned: the data's copy reads the byte at +0x2E4, +0x2D0 first",
          Has(exe, 0x6AF6C6, "8B 83 D0 02 00 00") && Has(exe, 0x6AF6F8, "0F B6 83 E4 02 00 00") &&
              Has(exe, 0x6AF703, "48 8B 83 E8 02 00 00"));
    const uint32_t names = hg::kClassNames;
    auto classIs = [&](int id, const char* text) {
        const uint8_t* p = exe.At(names + static_cast<uint32_t>(id + hg::kNameShift) * 8, 8);
        if (!p) return false;
        uint64_t v = 0;
        std::memcpy(&v, p, 8);
        return v > 0x140000000ull && TextAt(exe, static_cast<uint32_t>(v - 0x140000000ull), text);
    };
    Check("pinned: the class names: CCrawlspaceExit, CItemContainer",
          classIs(game::kCrawlspaceExitClass, "CCrawlspaceExit") &&
              classIs(game::kItemContainerClass, "CItemContainer"));
}
}  // namespace

int main(int argc, char** argv) {
    TestParse();
    TestClassify();
    TestGates();
    TestTake();
    TestDwellBroken();
    TestGatesStopIt();
    TestProbeAndSetState();
    TestTapOutlivesTheGate();
    TestSceneCurrent();
    std::string exe = argc > 1 ? argv[1] : "";
    if (exe.empty()) {
        if (const char* env = std::getenv("TSUSHIMAVR_GAME_EXE")) exe = env;
    }
    if (exe.empty()) {
        exe = "C:\\Program Files (x86)\\Steam\\steamapps\\common\\Ghost of Tsushima DIRECTOR'S "
              "CUT\\GhostOfTsushima.exe";
    }
    TestGame(exe);
    std::printf("auto_traverse_selftest: %d checks, %d failed\n", g_checks, g_failed);
    return g_failed == 0 ? 0 : 1;
}
