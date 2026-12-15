// Offline checks for the VR controllers into the game's own pad object (xr/PadInject.h):
// the bits, the frame-exact presses, the sticks, the switch, and (with the game's exe) every
// piece found at its offset and again by its signature. Run:
//   build\bin\pad_inject_selftest.exe [path\to\GhostOfTsushima.exe]
// Without an exe it looks in the Steam folder, and skips that part if the game is not there.

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <cwchar>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include "core/SigScan.h"
#include "core/ShippedDefaults.h"
#include "core/Signatures.h"
#include "xr/InputPath.h"
#include "xr/PadInject.h"

using namespace tsv;
using namespace tsv::padinject;

namespace {

int g_failures = 0;
int g_checks = 0;

void Check(const char* what, bool ok) {
    ++g_checks;
    if (!ok) {
        ++g_failures;
        std::printf("FAIL: %s\n", what);
    }
}

void TestBits() {
    input::GamepadState s;
    Check("bits: none", ButtonBits(s) == 0);
    s.a = true;
    Check("bits: A is 6 (Cross)", ButtonBits(s) == Mask(6));
    s = {};
    s.b = true;
    Check("bits: B is 8 (Circle)", ButtonBits(s) == Mask(8));
    s = {};
    s.x = true;
    Check("bits: X is 7 (Square)", ButtonBits(s) == Mask(7));
    s = {};
    s.y = true;
    Check("bits: Y is 5 (Triangle)", ButtonBits(s) == Mask(5));
    s = {};
    s.leftShoulder = true;
    s.rightShoulder = true;
    Check("bits: LB 9, RB 11", ButtonBits(s) == (Mask(9) | Mask(11)));
    s = {};
    s.dpadUp = s.dpadDown = s.dpadLeft = s.dpadRight = true;
    Check("bits: D-pad 1..4", ButtonBits(s) == (Mask(1) | Mask(2) | Mask(3) | Mask(4)));
    s = {};
    s.start = true;
    s.back = true;
    s.leftThumb = true;
    s.rightThumb = true;
    Check("bits: Start 13, Back 18, L3 14, R3 15",
          ButtonBits(s) == (Mask(13) | Mask(18) | Mask(14) | Mask(15)));
    s = {};
    s.leftTrigger = 1.0f;
    s.rightTrigger = 1.0f;
    Check("bits: the triggers are not buttons", ButtonBits(s) == 0);
    Check("mask: out of range is none", Mask(-1) == 0 && Mask(64) == 0 && Mask(63) == 1ull << 63);

    TriggerBits t;
    Check("triggers: up", t.Update(0.0f, 0.0f) == 0);
    Check("triggers: 0.4 not yet", t.Update(0.4f, 0.4f) == 0);
    Check("triggers: LT on at 0.5", t.Update(0.5f, 0.0f) == Mask(kLT));
    Check("triggers: LT stays on to 0.3", t.Update(0.35f, 0.0f) == Mask(kLT));
    Check("triggers: LT off under 0.3", t.Update(0.29f, 0.0f) == 0);
    Check("triggers: RT 12", t.Update(0.0f, 1.0f) == Mask(kRT));
}

void TestLatch() {
    FrameLatch l;
    Check("latch: up", l.Step(0, 0) == 0);
    // A tap shorter than a frame: one frame down.
    Check("latch: a short tap shows", l.Step(0, Mask(kB)) == Mask(kB));
    Check("latch: then up", l.Step(0, 0) == 0);
    // Held across frames.
    Check("latch: press", l.Step(Mask(kLB), Mask(kLB)) == Mask(kLB));
    Check("latch: held", l.Step(Mask(kLB), 0) == Mask(kLB));
    // Let go and pressed again inside one frame: up one frame, then down.
    Check("latch: a re-press is up first", l.Step(Mask(kLB), Mask(kLB)) == 0);
    Check("latch: then down", l.Step(Mask(kLB), 0) == Mask(kLB));
    Check("latch: still held", l.Step(Mask(kLB), 0) == Mask(kLB));
    Check("latch: let go", l.Step(0, 0) == 0);
    // Re-pressed and let go inside one frame while the game saw it down: up, a frame down, up.
    Check("latch: press 2", l.Step(Mask(kX), Mask(kX)) == Mask(kX));
    Check("latch: quick re-tap: up", l.Step(0, Mask(kX)) == 0);
    Check("latch: quick re-tap: one frame down", l.Step(0, 0) == Mask(kX));
    Check("latch: quick re-tap: up again", l.Step(0, 0) == 0);
    // Other bits are not held back by one's re-press.
    Check("latch: two bits", l.Step(Mask(kA) | Mask(kB), Mask(kA) | Mask(kB)) == (Mask(kA) | Mask(kB)));
    Check("latch: only A re-pressed", l.Step(Mask(kA) | Mask(kB), Mask(kA)) == Mask(kB));
    Check("latch: A back", l.Step(Mask(kA) | Mask(kB), 0) == (Mask(kA) | Mask(kB)));
    l.Reset();
    Check("latch: reset", l.pending == 0 && l.shown == 0);
}

void TestSticks() {
    const float cx[4] = {-1.0f, 1.0f, 0.0f, 255.0f};  // +0x149E6A0
    const float cy[4] = {1.0f, -1.0f, 0.0f, 255.0f};  // +0x149E6B0
    Check("curve: x left is 0", CurveByte(cx, -1.0f) == 0);
    Check("curve: x right is 255", CurveByte(cx, 1.0f) == 255);
    Check("curve: x centre is 127", CurveByte(cx, 0.0f) == 127);
    Check("curve: y up is 0", CurveByte(cy, 1.0f) == 0);
    Check("curve: y down is 255", CurveByte(cy, -1.0f) == 255);
    Check("curve: clamped", CurveByte(cx, 3.0f) == 255 && CurveByte(cx, -3.0f) == 0);
    Check("curve: NaN is the centre", CurveByte(cx, std::nanf("")) == 127);
    const float flat[4] = {0.5f, 0.5f, 10.0f, 20.0f};
    Check("curve: a step when in0 == in1", Curve(flat, 0.4f) == 10.0f && Curve(flat, 0.6f) == 20.0f);

    const StickBytes centre{127, 127};
    const StickBytes right{255, 127};
    const StickBytes up{127, 0};
    const StickBytes small{140, 127};
    Check("merge: the mod's push over a centred pad", MergeStick(centre, right).x == 255);
    Check("merge: the pad's push over a centred mod", MergeStick(up, centre).y == 0);
    Check("merge: the further wins", MergeStick(small, right).x == 255 &&
                                         MergeStick(right, small).x == 255);
    Check("merge: a tie is the pad's", MergeStick(StickBytes{0, 127}, StickBytes{255, 127}).x == 0);
    Check("trigger: max", MergeTrigger(0.2f, 0.7f) == 0.7f && MergeTrigger(0.9f, 0.1f) == 0.9f);
    Check("trigger: NaN", MergeTrigger(0.4f, std::nanf("")) == 0.4f);

    const uint64_t p = PackSticks(1.0f, -1.0f, 0.5f, 0.0f);
    Check("pack: axes", std::fabs(UnpackAxis(p, 0) - 1.0f) < 1e-4f &&
                            std::fabs(UnpackAxis(p, 1) + 1.0f) < 1e-4f &&
                            std::fabs(UnpackAxis(p, 2) - 0.5f) < 1e-4f && UnpackAxis(p, 3) == 0.0f);
    const uint64_t c = PackSticks(5.0f, -5.0f, std::nanf(""), 0.0f);
    Check("pack: clamped", UnpackAxis(c, 0) == 1.0f && UnpackAxis(c, 1) == -1.0f && UnpackAxis(c, 2) == 0.0f);
    const uint32_t t = PackTriggers(0.25f, 1.5f);
    Check("pack: triggers", std::fabs(UnpackTrigger(t, 0) - 0.25f) < 1e-4f && UnpackTrigger(t, 1) == 1.0f);

    StickLogGate g;
    Check("stick log: the first", g.Take(centre, 1000, 10));
    Check("stick log: the same, no", !g.Take(centre, 2000, 10));
    Check("stick log: too soon", !g.Take(right, 1050, 10));
    Check("stick log: after 100 ms", g.Take(right, 1100, 10));
}

void TestSettings() {
    Settings s = ParseSettings(false, "");
    Check("settings: no file", !s.exists && !s.direct && !s.vigem && !s.ignoreBlocked);
    s = ParseSettings(true, "direct\r\n");
    Check("settings: direct (the old word)", s.exists && s.direct && !s.vigem);
    s = ParseSettings(true, "Direct ignore_blocked");
    Check("settings: two words, any case", s.direct && s.ignoreBlocked);
    s = ParseSettings(true, "direct vigem");
    Check("settings: vigem wins", s.vigem && !s.direct);
    s = ParseSettings(true, "directly");
    Check("settings: whole words only", !s.direct);
    s = ParseSettings(true, "vigem off\nhorse_call_direct on\n");
    Check("settings: vigem off", !s.vigem);
    s = ParseSettings(true, "VIGEM ON");
    Check("settings: vigem on, any case", s.vigem);
    s = ParseSettings(true, "vigem 0");
    Check("settings: vigem 0", !s.vigem);
    s = ParseSettings(true, "vigem\nheal_direct on");
    Check("settings: vigem alone", s.vigem);
    s = ParseSettings(true, "vigem on\nvigem off");
    Check("settings: the last vigem wins", !s.vigem);
    s = ParseSettings(true, "novigem vigem_pad");
    Check("settings: vigem whole word only", !s.vigem);
    s = ParseSettings(true, "crouch_direct on\nblock_direct on");
    Check("settings: the direct-ask words are not `direct`", !s.direct && !s.vigem);
    // The shipped file (core/ShippedDefaults.h): the game's own pad.
    for (const tsv::shipped::Default& d : tsv::shipped::All()) {
        if (std::wcscmp(d.file, L"vr_input.txt") != 0) continue;
        const Settings shipped = ParseSettings(true, d.text);
        Check("settings: shipped vr_input.txt: the game's own pad, not ViGEm", !shipped.vigem);
        Check("settings: shipped vr_input.txt says vigem off",
              std::string(d.text).find("vigem off") != std::string::npos);
    }

    // 2026-12-15: ViGEmBus deprecated. The game's own pad whenever found; ViGEm only when asked
    // (and connected), or as the fallback when the game's pad object is not found.
    const Settings none{};
    Settings direct{};
    direct.direct = true;
    Settings vigem{};
    vigem.vigem = true;
    Check("choose: the default is the game's own pad", Choose(none, true, true) == Backend::Direct);
    Check("choose: the default, no driver", Choose(none, false, true) == Backend::Direct);
    Check("choose: direct (old word)", Choose(direct, true, true) == Backend::Direct);
    Check("choose: vigem asked and connected", Choose(vigem, true, true) == Backend::Vigem);
    Check("choose: vigem asked, no driver: the game's own pad", Choose(vigem, false, true) == Backend::Direct);
    Check("choose: pad object not found: ViGEm the fallback", Choose(none, true, false) == Backend::Vigem);
    Check("choose: nothing", Choose(none, false, false) == Backend::None);
    Check("choose: names", std::strlen(BackendName(Backend::Direct)) > 0);
    Check("try vigem: not by default", !TryVigem(none, true));
    Check("try vigem: asked", TryVigem(vigem, true));
    Check("try vigem: the pad object not found", TryVigem(none, false));
}

void TestInputPath() {
    using namespace tsv::inputpath;
    Check("path: vigem word", VigemAsked("vigem") && !VigemAsked("") && !VigemAsked("vigem off") &&
                                  VigemAsked("x\r\nVigem true\r\n") && !VigemAsked("vigem false"));
    Check("path: rises", Rises(0, 0) == 0 && Rises(0, 0b1011) == 3 && Rises(0b1011, 0b1011) == 0 &&
                             Rises(0b0011, 0b0110) == 1);
    Counter c;
    c.Note(Path::Direct);
    c.Note(Path::PadInject, 3);
    c.Note(Path::Vigem, 2);
    Counts got = c.Take();
    Check("path: counts", got.n[0] == 1 && got.n[1] == 3 && got.n[2] == 2 && got.total() == 6);
    got = c.Take();
    Check("path: taken counts are zero again", got.total() == 0);
    Every every(10000);
    Check("path: every: the first call starts it", !every.Due(1000));
    Check("path: every: not yet", !every.Due(10999));
    Check("path: every: due", every.Due(11000));
    Check("path: every: then not", !every.Due(12000) && every.Due(21000));
    Counts some;
    some.n[0] = 4;
    some.n[1] = 17;
    PadSeen seen;
    seen.steps = 1234;
    seen.stickSteps = 2468;
    seen.sticks[0] = 255;
    seen.connectedYes = 99;
    const std::string line = ReportText(Path::PadInject, some, seen);
    Check("path: the line", line.find("live PadInject") == 0 && line.find("direct 4, PadInject 17, ViGEm 0") !=
                                                                    std::string::npos &&
                                line.find("steps so far 1234, stick steps 2468") != std::string::npos &&
                                line.find("L 255 128 R 128 128") != std::string::npos &&
                                line.find("kept connected 99") != std::string::npos);
    Check("path: names", std::strlen(PathName(Path::Vigem)) > 0 && std::strlen(StallName(Stall::NoPadSteps)) > 0);

    // The stall watch: logged only, once per stall, again when it resumes.
    StallWatch w;
    Check("stall: no user yet: never", w.Update(1000, 0, 0, false) == Stall::None &&
                                           w.Update(60000, 0, 0, false) == Stall::None);
    Check("stall: user known starts", w.Update(61000, 0, 5, true) == Stall::None);
    Check("stall: other pads step, primary not, too soon", w.Update(70000, 0, 400, true) == Stall::None);
    Check("stall: other pads step, primary never", w.Update(71000, 0, 450, true) == Stall::PrimaryStopped);
    Check("stall: said once", w.Update(90000, 0, 900, true) == Stall::None && w.stalled());
    Check("stall: the primary steps again: resumed", w.Update(91000, 1, 910, true) == Stall::Resumed && !w.stalled());
    // The headset, 2026-12-15 09:45: one primary step, then none.
    StallWatch once;
    once.Update(1000, 0, 0, true);
    Check("stall: one step resets the wait", once.Update(2000, 1, 4, true) == Stall::None);
    Check("stall: then none for 10 s while others step", once.Update(11999, 1, 400, true) == Stall::None &&
                                                             once.Update(12000, 1, 404, true) == Stall::PrimaryStopped);
    StallWatch quiet;
    quiet.Update(1, 0, 0, true);
    Check("stall: nothing steps, before 30 s: no", quiet.Update(30000, 0, 0, true) == Stall::None);
    Check("stall: nothing steps for 30 s", quiet.Update(30001, 0, 0, true) == Stall::NoPadSteps);
    StallWatch good;
    good.Update(1, 0, 0, true);
    bool never = true;
    for (uint64_t t = 2; t < 100000; t += 16) never = never && good.Update(t, t, t, true) == Stall::None;
    Check("stall: stepping every frame: never", never);
    StallWatch lost;
    lost.Update(1, 0, 0, true);
    lost.Update(5000, 0, 10, false);  // the user went away (a load): starts again
    Check("stall: the user lost restarts the wait", lost.Update(6000, 0, 10, true) == Stall::None &&
                                                        lost.Update(15000, 0, 20, true) == Stall::None &&
                                                        lost.Update(16000, 0, 30, true) == Stall::PrimaryStopped);

    // The root cause's fix: IsPlayerConnected yes for the mod's player in gamepad mode.
    Check("connected: the game's yes wins", tsv::padinject::SayConnected(true, 0, -1) &&
                                                tsv::padinject::SayConnected(true, 1, 0));
    Check("connected: no mod player: the game's no", !tsv::padinject::SayConnected(false, 0, -1));
    Check("connected: the mod's player: yes", tsv::padinject::SayConnected(false, 0, 0));
    Check("connected: another player: the game's no", !tsv::padinject::SayConnected(false, 1, 0));
    const uint32_t packed = tsv::padinject::PackStickBytes(1, 2, 250, 128);
    Check("sticks: packed", tsv::padinject::StickByte(packed, 0) == 1 && tsv::padinject::StickByte(packed, 1) == 2 &&
                                tsv::padinject::StickByte(packed, 2) == 250 && tsv::padinject::StickByte(packed, 3) == 128);
}

void TestNames() {
    char out[128];
    BitNames(Mask(kLB) | Mask(kX), 0, out, sizeof(out));
    Check("names: X LB", std::strcmp(out, "X LB") == 0);
    BitNames(0, 0, out, sizeof(out));
    Check("names: none", std::strcmp(out, "none") == 0);
    BitNames(Mask(40), 1, out, sizeof(out));
    Check("names: numbers", std::strcmp(out, "bit40 bit64") == 0);
    char tiny[6];
    BitNames(Mask(kLB) | Mask(kX) | Mask(kA), 0, tiny, sizeof(tiny));
    Check("names: cut short", std::strlen(tiny) < sizeof(tiny));
    Check("btnk names: R3's", BtnkName(0x0D) && BtnkName(0x07) && BtnkName(0x50));
    Check("btnk names: crouch", BtnkName(kCrouchBtnk) != nullptr);
    Check("player fields", NxPlayerField(0, kNxForced) == 0x69C && NxPlayerField(1, kNxMainPad) == 0x6A8);
}

void TestEmptyImage() {
    std::vector<uint8_t> image(0x10000, 0);
    const auto fetch = [&](uint32_t rva, size_t n) -> const uint8_t* {
        return static_cast<uint64_t>(rva) + n <= image.size() ? image.data() + rva : nullptr;
    };
    const Found f = Locate(fetch, [](const char*) -> uint32_t { return 0; });
    Check("empty: nothing found", !f.inject() && !f.sticks() && f.padEdges == 0 && f.holder == 0);
}

// The game's exe mapped as the loader would (sections at their RVAs).
bool LoadImage(const char* path, std::vector<uint8_t>& image, uint32_t& textRva, uint32_t& textSize) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return false;
    const std::vector<uint8_t> raw((std::istreambuf_iterator<char>(in)), {});
    auto u16 = [&](size_t at) { return static_cast<uint32_t>(raw[at] | raw[at + 1] << 8); };
    auto u32 = [&](size_t at) {
        return static_cast<uint32_t>(raw[at] | raw[at + 1] << 8 | raw[at + 2] << 16 | raw[at + 3] << 24);
    };
    if (raw.size() < 0x400 || raw[0] != 'M' || raw[1] != 'Z') return false;
    const size_t nt = u32(0x3C);
    const uint32_t sections = u16(nt + 6);
    const uint32_t optSize = u16(nt + 20);
    const uint32_t sizeOfImage = u32(nt + 24 + 56);
    image.assign(sizeOfImage, 0);
    size_t sh = nt + 24 + optSize;
    for (uint32_t i = 0; i < sections; ++i, sh += 40) {
        const uint32_t vsize = u32(sh + 8), va = u32(sh + 12), rawSize = u32(sh + 16), rawAt = u32(sh + 20);
        const uint32_t n = rawSize < vsize ? rawSize : vsize;
        if (static_cast<uint64_t>(va) + n <= image.size() && static_cast<uint64_t>(rawAt) + n <= raw.size()) {
            std::memcpy(image.data() + va, raw.data() + rawAt, n);
        }
        if (std::memcmp(raw.data() + sh, ".text", 5) == 0) {
            textRva = va;
            textSize = vsize;
        }
    }
    return textSize != 0;
}

void TestGame(const char* path) {
    std::vector<uint8_t> image;
    uint32_t textRva = 0, textSize = 0;
    if (!LoadImage(path, image, textRva, textSize)) {
        std::printf("  note: the game's exe not read (%s): the offsets are not checked here\n", path);
        return;
    }
    const auto fetch = [&](uint32_t rva, size_t n) -> const uint8_t* {
        return static_cast<uint64_t>(rva) + n <= image.size() ? image.data() + rva : nullptr;
    };
    int bySignature = 0;
    const auto findSig = [&](const char* name) -> uint32_t {
        for (const sigs::Signature& s : sigs::kSignatures) {
            if (std::strcmp(s.name, name) != 0) continue;
            sigs::Pattern p;
            size_t where[2] = {};
            if (!sigs::Parse(s.pattern, p) ||
                sigs::FindAll(image.data() + textRva, textSize, p, where, 1) != 1) {
                return 0;
            }
            uint32_t rva = 0;
            ++bySignature;
            return sigs::Resolve(image.data() + textRva, textSize, textRva, where[0], s, rva) ? rva : 0;
        }
        return 0;
    };
    const Found f = Locate(fetch, findSig);
    Check("game: found at the offsets, no signature needed", bySignature == 0);
    Check("game: the edge step", f.padEdges == 0x53EE90 && f.edgesCalled);
    Check("game: the stick step", f.padStick == 0x53E790 && f.stickCalled);
    Check("game: the mapper, column, mode", f.mapper == 0x5375C0 && f.column == 0x519CF0 && f.mode == 0x51A8D0);
    Check("game: the pad manager", f.padManager == 0x1DDDB30);
    Check("game: the settings", f.settings == 0x1CF52B0);
    Check("game: NxInput's holder", f.holder == 0x19AD000);
    Check("game: SetInputMode", f.setMode == 0x44CC20);
    Check("game: ClearBtnkPressed", f.clearPressed == 0x5356B0);
    Check("game: the curves", f.curveX == 0x149E6A0 && f.curveY == 0x149E6B0);
    Check("game: the keyboard flag and the input flags", f.keyboardActive == 0x149D218 && f.inputFlags == 0x1DD4C6C);
    Check("game: XInput", f.xinputLoaded == 0x19C7378 && f.xinputEnabled == 0x149A95C && f.xinputGetState == 0x19C7388);
    Check("game: the glyph family", f.glyph == 0x149D21C);
    Check("game: inject and sticks", f.inject() && f.sticks());
    {
        // NxInput's vtable (+0x110F5A8, through the image base 0x140000000): slot 0xD0 is
        // IsPlayerConnected (+0x44AB00), the one the mod wraps for the gamepad mode with no pad.
        uint64_t slot = 0;
        std::memcpy(&slot, image.data() + 0x110F5A8 + kNxSlotConnected, sizeof(slot));
        const uint64_t rva = slot - 0x140000000ull;
        Check("game: IsPlayerConnected in NxInput's slot 0xD0", rva == 0x44AB00);
        Check("game: IsPlayerConnected's bytes", rva < image.size() && Matches(image.data() + rva, kNxConnectedBytes));
        std::memcpy(&slot, image.data() + 0x110F5A8 + kNxSlotButtonState, sizeof(slot));
        Check("game: GetButtonState's bytes (the same vtable)", Matches(image.data() + (slot - 0x140000000ull), kNxReadBytes));
    }
    float cx[4], cy[4];
    std::memcpy(cx, image.data() + f.curveX, sizeof(cx));
    std::memcpy(cy, image.data() + f.curveY, sizeof(cy));
    Check("game: the curves' values", cx[0] == -1.0f && cx[1] == 1.0f && cx[3] == 255.0f && cy[0] == 1.0f && cy[1] == -1.0f);

    // Every piece moved (its bytes not at the offset): each found again by its signature.
    std::vector<uint32_t> hidden = {kPadEdges.rva, kPadStick.rva, kPadMapCall.rva, kPadEdgesCall.rva,
                                    kStickCurves.rva, kNxGetter.rva, kSetMode.rva, kClearPressed.rva,
                                    kXInputPoll.rva, kGlyphFamily.rva};
    static const uint8_t zeros[256] = {};
    const auto moved = [&](uint32_t rva, size_t n) -> const uint8_t* {
        for (const uint32_t h : hidden) {
            if (rva == h) return zeros;
        }
        return fetch(rva, n);
    };
    // The signatures find the same places; Locate checks the bytes there again.
    const auto movedSig = [&](const char* name) -> uint32_t {
        const uint32_t at = findSig(name);
        for (uint32_t& h : hidden) {
            if (h == at) h = 0;  // shown where the signature points
        }
        return at;
    };
    bySignature = 0;
    const Found g = Locate(moved, movedSig);
    Check("signatures: the nine with one looked up", bySignature == 9);
    Check("signatures: the same places", g.padEdges == f.padEdges && g.padStick == f.padStick &&
                                             g.mapper == f.mapper && g.padManager == f.padManager &&
                                             g.settings == f.settings && g.holder == f.holder &&
                                             g.setMode == f.setMode &&
                                             g.curveX == f.curveX && g.glyph == f.glyph &&
                                             g.xinputGetState == f.xinputGetState &&
                                             g.edgesCalled && g.stickCalled);
    Check("signatures: ClearBtnkPressed has none (its siblings start the same): moved, not found",
          g.clearPressed == 0);
    // The btnk table (+0x1130200, 6 columns): crouch and dodge share B (8) in the pad columns.
    const auto column = [&](int btnk, int c) {
        int32_t v = 0;
        std::memcpy(&v, image.data() + 0x1130200 + btnk * 24 + c * 4, 4);
        return v;
    };
    Check("table: crouch is B in the pad columns", column(kCrouchBtnk, 0) == kB && column(kCrouchBtnk, 2) == kB);
    Check("table: so is the dodge", column(0x14, 0) == kB);
    Check("table: the keyboard column tells them apart", column(kCrouchBtnk, 4) == 32 && column(0x14, 4) == 40);
    Check("table: block is LB", column(0x12, 0) == kLB);
    Check("table: R3 is the bow's concentration in preset 0", column(0x0D, 0) == kR3);
    // The crouch's press (CrouchColumn): every crouch btnk is the keyboard's 32, which nothing
    // else of the dodge's is.
    bool crouch32 = true;
    for (int b = 0x06; b <= 0x09; ++b) crouch32 = crouch32 && column(b, kKeyboardColumn) == 32;
    Check("table: the crouch's btnks 6 to 9 are all 32 in the keyboard column", crouch32);
    Check("table: the dodge's are not 32 there", column(0x0A, kKeyboardColumn) != 32 &&
                                                   column(0x14, kKeyboardColumn) != 32);
    bool only = true;
    for (int b = 0; b < kBtnkCount; ++b) {
        for (int c = 0; c < 6; ++c) {
            if (column(b, c) == 32 && !(IsCrouchBtnk(b) && c == kKeyboardColumn)) only = false;
        }
    }
    Check("table: bit 32 is the crouch's alone (no btnk in any other column reads it)", only);
    // crouch_direct: the hero skill's crouch toggle reads btnk 8 through FIsBtnkPressed.
    Check("crouch_direct: the crouch toggle's read is the game's own",
          image.size() > kCrouchReadAt + 14 && CrouchReadMatches(image.data() + kCrouchReadAt));
    Check("crouch_direct: FIsBtnkPressed's first bytes",
          image.size() > kBtnkPressedRva + sizeof(kBtnkPressedBytes) &&
              std::memcmp(image.data() + kBtnkPressedRva, kBtnkPressedBytes,
                          sizeof(kBtnkPressedBytes)) == 0);
    Check("crouch_direct: btnk 8 is the crouch's in the keyboard column", column(kCrouchReadBtnk, 4) == 32);
}

}  // namespace

// The crouch's press goes in through the keyboard column (2026-12-14 16:42: bit 8 in the pad
// column became the dodge's ask, bit 32 in the keyboard column crouched).
void TestCrouchColumn() {
    Check("crouch column: the crouch's btnk in the window: the keyboard's",
          CrouchColumn(kCrouchBtnk, 0, true) == kKeyboardColumn);
    Check("crouch column: its second bindings too", CrouchColumn(0x07, 2, true) == kKeyboardColumn &&
                                                        CrouchColumn(0x08, 0, true) == kKeyboardColumn &&
                                                        CrouchColumn(0x09, 0, true) == kKeyboardColumn);
    Check("crouch column: out of the window: the game's own", CrouchColumn(kCrouchBtnk, 0, false) == 0);
    Check("crouch column: the dodge is never moved", CrouchColumn(0x14, 0, true) == 0 &&
                                                         CrouchColumn(0x0A, 2, true) == 2);
    Check("crouch column: B's other btnks never moved", CrouchColumn(0x05, 0, true) == 0 &&
                                                            CrouchColumn(0x10, 0, true) == 0);
    Check("crouch column: already the keyboard's", CrouchColumn(kCrouchBtnk, 4, true) == 4);
    Check("crouch column: the window outlasts the game's 0.25 s press", kCrouchRemapMs >= 250);
}

// crouch_direct: one ask answers the crouch toggle's read once; it lapses unanswered.
void TestCrouchAsk() {
    CrouchAsk a;
    Check("crouch ask: nothing waiting", !a.Waiting() && !a.Take(kCrouchReadBtnk, true, 1000));
    a.Ask(1000);
    Check("crouch ask: waits", a.Waiting());
    Check("crouch ask: another btnk is not it", !a.Take(0x06, true, 1010));
    Check("crouch ask: another caller of btnk 8 is not it", !a.Take(kCrouchReadBtnk, false, 1010));
    Check("crouch ask: the toggle's read: yes", a.Take(kCrouchReadBtnk, true, 1016));
    Check("crouch ask: once only", !a.Take(kCrouchReadBtnk, true, 1033) && !a.Waiting());
    Check("crouch ask: answered: never lapses", !a.Lapsed(5000));
    a.Ask(2000);
    Check("crouch ask: not yet lapsed", !a.Lapsed(2000 + kCrouchAskMs - 1));
    Check("crouch ask: too late to answer", !a.Take(kCrouchReadBtnk, true, 2000 + kCrouchAskMs));
    Check("crouch ask: lapses once", a.Lapsed(2000 + kCrouchAskMs) && !a.Lapsed(9000) && !a.Waiting());
    uint8_t code[14] = {0xBA, 0x08, 0, 0, 0, 0x49, 0x8B, 0x4F, 0x48, 0xE8, 0, 0, 0, 0};
    const int32_t rel = static_cast<int32_t>(static_cast<int64_t>(kBtnkPressedRva) -
                                             static_cast<int64_t>(kCrouchReadReturn));
    std::memcpy(code + 10, &rel, 4);
    Check("crouch read: the bytes and the call", CrouchReadMatches(code));
    code[1] = 0x06;
    Check("crouch read: another btnk is not it", !CrouchReadMatches(code));
    code[1] = 0x08;
    const int32_t other = rel + 16;
    std::memcpy(code + 10, &other, 4);
    Check("crouch read: another callee is not it", !CrouchReadMatches(code));
}

// The sticks as the game's XInput pad shapes them (PadInject.h XInputStick; the ViGEm path's).
void TestXInputStick() {
    const auto near = [](float a, float b) { return std::fabs(a - b) < 0.002f; };
    StickAxes a = XInputStick(0.0f, 0.0f, kXInputLeftDeadzone);
    Check("xinput: centre is 0", a.x == 0.0f && a.y == 0.0f);
    a = XInputStick(0.2f, 0.0f, kXInputLeftDeadzone);
    Check("xinput: a push inside the left dead zone (0.24) is 0", a.x == 0.0f && a.y == 0.0f);
    a = XInputStick(0.0f, 1.0f, kXInputLeftDeadzone);
    Check("xinput: full is full", near(a.y, 1.0f) && a.x == 0.0f);
    a = XInputStick(0.0f, -1.0f, kXInputLeftDeadzone);
    Check("xinput: full back is -1", near(a.y, -1.0f));
    // Half a push: (16383 - 7849) / 24918 = 0.342.
    a = XInputStick(0.0f, 0.5f, kXInputLeftDeadzone);
    Check("xinput: half a push is 0.34 (the virtual pad's)", near(a.y, 0.3425f));
    // Radial: a diagonal keeps its direction.
    a = XInputStick(0.6f, 0.6f, kXInputLeftDeadzone);
    Check("xinput: a diagonal keeps its direction", near(a.x, a.y) && a.x > 0.3f && a.x < 0.6f);
    // The right stick's dead zone is 8689: 0.25 is inside.
    a = XInputStick(0.25f, 0.0f, kXInputRightDeadzone);
    Check("xinput: 0.25 inside the right dead zone", a.x == 0.0f);
    a = XInputStick(NAN, 2.0f, kXInputLeftDeadzone);
    Check("xinput: not finite is 0, over 1 is 1", a.x == 0.0f && near(a.y, 1.0f));
}

// focus_on_input (InputPath.h FocusAsk): only on controller input, only when the game is not in
// front, at most once per 2 s.
void TestFocusAsk() {
    inputpath::FocusAsk f;
    Check("focus: no input, never", !f.Due(1000, true, false, false));
    Check("focus: the game in front, never", !f.Due(1000, true, true, true));
    Check("focus: off, never", !f.Due(1000, false, true, false));
    Check("focus: input with another window in front", f.Due(1000, true, true, false));
    Check("focus: not again within 2 s", !f.Due(2500, true, true, false));
    Check("focus: again after 2 s", f.Due(3000, true, true, false));
}

int main(int argc, char** argv) {
    TestXInputStick();
    TestFocusAsk();
    TestBits();
    TestCrouchAsk();
    TestCrouchColumn();
    TestLatch();
    TestSticks();
    TestSettings();
    TestInputPath();
    TestNames();
    TestEmptyImage();
    const char* exe = argc > 1 ? argv[1]
                               : "C:\\Program Files (x86)\\Steam\\steamapps\\common\\Ghost of Tsushima "
                                 "DIRECTOR'S CUT\\GhostOfTsushima.exe";
    TestGame(exe);
    std::printf("pad_inject_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
