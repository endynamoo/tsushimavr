// Offline checks for the hand signs (src/game/HandSigns.h): a sign's text, the spell table
// (hand_signs.txt and the built-in ghost_host = R+90), the angle about each controller's X axis
// (swing-twist from the stance's baseline), the 45-degree bins and their hysteresis, and the
// seal stance: entering it (the clap with empty hands, held 0.3 s; the presses kept from the
// game from the first one), holding a sign, re-arming, a sign passed on the way, chains,
// auto-cast and the cast on the triggers' release, fizzles and cancels, the fists muted after.

#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "core/ShippedDefaults.h"
#include "game/HandSigns.h"
#include "game/JutsuArts.h"

#include "jutsu_registries.h"
#include "owner_signs.h"

using namespace tsv;
namespace hs = tsv::handsigns;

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

bool Near(float a, float b, float tolerance = 0.05f) { return std::fabs(a - b) <= tolerance; }

constexpr float kFrame = 1.0f / 90.0f;
constexpr float kRad = 0.0174532925f;

// A turn of `degrees` about the unit axis (x, y, z).
void AxisAngle(float x, float y, float z, float degrees, float q[4]) {
    const float h = 0.5f * degrees * kRad;
    q[0] = x * std::sin(h);
    q[1] = y * std::sin(h);
    q[2] = z * std::sin(h);
    q[3] = std::cos(h);
}

// Each controller's baseline in the clap: rotated somewhat, as real controllers are.
void Base(int side, float q[4]) {
    float a[4], b[4];
    AxisAngle(0.0f, 1.0f, 0.0f, side == 0 ? 80.0f : -80.0f, a);
    AxisAngle(1.0f, 0.0f, 0.0f, 20.0f, b);
    hs::Multiply(a, b, q);
}

// The baseline tipped to sign angle `degrees` (about the hand's own X: angle = -twist) and
// turned `swing` degrees off the axis (about its own Y).
void Tipped(int side, float degrees, float swing, float q[4]) {
    float base[4], tip[4], off[4], t[4];
    Base(side, base);
    AxisAngle(1.0f, 0.0f, 0.0f, -degrees, tip);
    AxisAngle(0.0f, 1.0f, 0.0f, swing, off);
    hs::Multiply(base, tip, t);
    hs::Multiply(t, off, q);
}

hs::Input Clap() {
    hs::Input in;
    in.inPlay = true;
    vrmenu::Hands& h = in.hands;
    h.valid[0] = h.valid[1] = true;
    h.headValid = true;
    h.head[1] = 1.6f;
    const float at[2][3] = {{-0.04f, 1.30f, -0.20f}, {0.04f, 1.30f, -0.20f}};
    std::memcpy(h.at, at, sizeof(at));
    h.grip[0] = h.grip[1] = h.trigger[0] = h.trigger[1] = 1.0f;
    for (int side = 0; side < 2; ++side) {
        in.turnValid[side] = true;
        Base(side, in.turn[side]);
    }
    return in;
}

hs::Input Let(hs::Input in) {
    in.hands.grip[0] = in.hands.grip[1] = in.hands.trigger[0] = in.hands.trigger[1] = 0.0f;
    return in;
}

hs::Input Sign(hs::Input in, float left, float right, float swing = 0.0f) {
    Tipped(0, left, swing, in.turn[0]);
    Tipped(1, right, swing, in.turn[1]);
    return in;
}

struct Seen {
    bool entered = false;
    int accepted = 0;  // how many accepts
    int lastN = 0;
    bool replaced = false;
    int hand = -1;
    int cast = -1;
    hs::Fizzle fizzled = hs::Fizzle::None;
    hs::Cancel cancelled = hs::Cancel::None;
    hs::Output last;
    hs::Output ended;  // the frame the stance ended on (a cancel or a cast), if it did
};

Seen Run(hs::Recognizer* r, const hs::Input& in, float seconds) {
    Seen seen;
    hs::Input step = in;
    step.dt = kFrame;
    const int frames = static_cast<int>(seconds / kFrame + 0.5f);
    for (int i = 0; i < frames; ++i) {
        const hs::Output out = r->Update(step);
        seen.entered = seen.entered || out.entered;
        if (out.accepted > 0) {
            ++seen.accepted;
            seen.lastN = out.accepted;
            seen.hand = out.acceptHand;
        }
        seen.replaced = seen.replaced || out.replaced;
        if (out.cast >= 0) seen.cast = out.cast;
        if (out.fizzled != hs::Fizzle::None) seen.fizzled = out.fizzled;
        if (out.cancelled != hs::Cancel::None) seen.cancelled = out.cancelled;
        seen.last = out;
        if (out.cancelled != hs::Cancel::None || out.cast >= 0) seen.ended = out;
    }
    return seen;
}

hs::Recognizer Make(const std::string& text) {
    hs::Recognizer r;
    r.SetConfig(hs::Parse(true, text));
    return r;
}

// The shipped table as it is in use with `arts` registered (JutsuArts.h ActiveTable).
hs::Recognizer Shipped(const jutsu::Registry& arts, const std::string& more = "") {
    hs::Recognizer r;
    r.SetConfig(jutsu::ActiveTable(hs::Parse(true, hs::kBetaTable + more), arts));
    return r;
}
// ... today: the four old spells' stand-ins, none of the new arts.
hs::Recognizer Now() { return Shipped(testarts::Today()); }

// The spell `cast` casts ("" none): its effect, or the old spell's id while one stands in for it.
std::string Id(const hs::Recognizer& r, int cast, const jutsu::Registry& arts = testarts::Today()) {
    if (cast < 0 || cast >= static_cast<int>(r.config().spells.size())) return "";
    const std::string effect = r.config().spells[static_cast<size_t>(cast)].effect;
    jutsu::Spell s = jutsu::Spell::Count;
    if (jutsu::SpellOfId(effect, &s)) {
        if (const jutsu::OldSpell* o = jutsu::StandsFor(arts, s)) return o->id;
        return jutsu::SpellId(s);
    }
    return effect;
}

// Into the stance (0.35 s of the clap).
bool Enter(hs::Recognizer* r) {
    return Run(r, Clap(), 0.35f).entered && r->state() == hs::State::Stance;
}

void TestSignText() {
    hs::Sign s;
    Check("sign: R+90", hs::ParseSign("R+90", &s) && s.l == 0 && s.r == 2);
    Check("sign: both hands", hs::ParseSign("L-45R+90", &s) && s.l == -1 && s.r == 2);
    Check("sign: no plus is plus", hs::ParseSign("L90", &s) && s.l == 2 && s.r == 0);
    Check("sign: 180 is bin 4", hs::ParseSign("L+180", &s) && s.l == 4);
    Check("sign: -180 is the same bin", hs::ParseSign("L-180", &s) && s.l == 4);
    Check("sign: lower case", hs::ParseSign("r-135", &s) && s.r == -3);
    Check("sign: R0 is upright", hs::ParseSign("L+45R0", &s) && s.l == 1 && s.r == 0);
    Check("sign: not a step of 45", !hs::ParseSign("R+30", &s));
    Check("sign: past 180", !hs::ParseSign("R+225", &s));
    Check("sign: neutral is no sign", !hs::ParseSign("L0", &s) && !hs::ParseSign("L0R0", &s));
    Check("sign: a hand twice", !hs::ParseSign("L+45L+90", &s));
    Check("sign: not a hand", !hs::ParseSign("X+90", &s) && !hs::ParseSign("", &s) &&
                                  !hs::ParseSign("R+", &s) && !hs::ParseSign("R+9x", &s));
    Check("text: R+90", hs::SignText({0, 2}) == "R+90");
    Check("text: both", hs::SignText({-1, 2}) == "L-45R+90");
    Check("text: 180", hs::SignText({4, 0}) == "L+180");
    Check("text: neutral", hs::SignText({0, 0}) == "0");
    for (int l = -3; l <= 4; ++l) {
        for (int r = -3; r <= 4; ++r) {
            if (l == 0 && r == 0) continue;
            hs::Sign back;
            const hs::Sign sign{l, r};
            Check("text: round trip", hs::ParseSign(hs::SignText(sign), &back) && back == sign);
        }
    }
}

void TestTable() {
    hs::Config none = hs::Parse(false, "");
    Check("table: no file, off", !none.on);
    Check("table: still the built-in table", none.builtIn && none.spells.size() == 1);
    hs::Config empty = hs::Parse(true, "");
    Check("table: an empty file is on", empty.on);
    Check("table: built-in ghost_host = R+90",
          empty.builtIn && empty.spells.size() == 1 && empty.spells[0].id == "ghost_host" &&
              empty.spells[0].signs.size() == 1 && empty.spells[0].signs[0] == hs::Sign{0, 2});
    Check("table: defaults", Near(empty.hold, 0.19f) && Near(empty.tolerance, 20.0f) &&
                                 Near(empty.timeout, 2.7f) && Near(empty.purity, 47.0f) &&
                                 empty.autocast && !empty.probe && empty.badLines == 0);
    const char* doc =
        "# hand_signs.txt\n"
        "spell ghost_host   R+90\r\n"
        "spell guide        L-90R-90        # opens the motion controls guide\n"
        "# spell example    L+45 R+45 L+90R+90\n"
        "spell example L+45 R+45 L+90R+90\n"
        "hold 0.3          # s to accept a sign\n"
        "tolerance 12\n"
        "timeout 2.5\n"
        "purity 30\n"
        "idle 10\n"
        "noautocast\n"
        "probe\n";
    hs::Config c = hs::Parse(true, doc);
    Check("table: the doc's example", c.on && !c.builtIn && c.spells.size() == 3 && c.badLines == 0);
    Check("table: spell order kept", c.spells[1].id == "guide" &&
                                         c.spells[1].signs[0] == hs::Sign{-2, -2});
    Check("table: a chain", c.spells[2].signs.size() == 3 && c.spells[2].signs[2] == hs::Sign{2, 2});
    Check("table: words", Near(c.hold, 0.3f) && Near(c.tolerance, 12.0f) && Near(c.timeout, 2.5f) &&
                              Near(c.purity, 30.0f) && Near(c.idle, 10.0f) && !c.autocast && c.probe);
    hs::Config bad = hs::Parse(true,
                               "spell a R+90\n"
                               "spell a L+90\n"            // the same id
                               "spell b R+90\n"            // the same signs
                               "spell c R+30\n"            // no step
                               "spell d\n"                 // no sign
                               "spell e L+45 L+45 L+45 L+45 L+45 L+45 L+45\n"  // 7 signs
                               "hold 9\n"                  // out of range
                               "wobble\n");
    Check("table: bad lines skipped", bad.spells.size() == 1 && bad.badLines == 7 &&
                                          bad.firstBad == "spell a L+90");
    Check("table: a good spell keeps the table its own", !bad.builtIn);
    Check("table: six signs is a spell",
          hs::Parse(true, "spell six L+45 R+45 L+45 R+45 L+45 R+45\n").spells[0].signs.size() == 6);
    Check("table: off", !hs::Parse(true, "off\n").on);
    Check("table: only bad lines: the built-in table",
          hs::Parse(true, "spell x R+31\n").builtIn);
    Check("table: spell of", hs::SpellOf(c, {{-2, -2}}) == 1 && hs::SpellOf(c, {{1, 0}}) == -1);
    Check("table: longer starts",
          hs::LongerStarts(c, {{1, 0}}) && !hs::LongerStarts(c, {{0, 2}}));
}

void TestAngle() {
    float a = 9.0f, s = 9.0f;
    float base[4];
    Base(1, base);
    Check("angle: the baseline is 0", hs::Angle(base, base, &a, &s) && Near(a, 0.0f) && Near(s, 0.0f));
    for (float deg : {-135.0f, -90.0f, -45.0f, 30.0f, 45.0f, 90.0f, 135.0f, 179.0f}) {
        float q[4];
        Tipped(1, deg, 0.0f, q);
        Check("angle: tipped by the sign's angle", hs::Angle(base, q, &a, &s) && Near(a, deg, 0.1f) &&
                                                         Near(s, 0.0f, 0.1f));
    }
    float q[4];
    Tipped(1, 0.0f, 40.0f, q);
    Check("angle: a turn off the axis is swing", hs::Angle(base, q, &a, &s) && Near(a, 0.0f, 0.1f) &&
                                                     Near(s, 40.0f, 0.1f));
    Tipped(1, 90.0f, 20.0f, q);
    Check("angle: both", hs::Angle(base, q, &a, &s) && Near(a, 90.0f, 0.5f) && Near(s, 20.0f, 0.5f));
    // +90 is fingertips forward: the fingers (-Y) of a hand whose X points right go to -Z?
    // With the identity baseline, x right, y down... the hand frame: fingers along -Y. A sign
    // of +90 is a twist of -90 about X: -Y goes to +Z in the hand's frame (research doc 4).
    float ident[4] = {0, 0, 0, 1}, plus[4];
    AxisAngle(1.0f, 0.0f, 0.0f, -90.0f, plus);
    Check("angle: identity baseline, -90 about X is +90", hs::Angle(ident, plus, &a, &s) && Near(a, 90.0f, 0.1f));
    float minus[4] = {-plus[0], -plus[1], -plus[2], -plus[3]};
    Check("angle: q and -q are the same turn", hs::Angle(ident, minus, &a, &s) && Near(a, 90.0f, 0.1f));
    float bad[4] = {0, 0, 0, 0};
    Check("angle: no turn, no angle", !hs::Angle(ident, bad, &a, &s));
}

void TestQuantize() {
    Check("bins: 0", hs::Quantize(0.0f, 0, 15.0f) == 0);
    Check("bins: 44 is 45", hs::Quantize(44.0f, 0, 15.0f) == 1);
    Check("bins: 31 is 45 (14 off)", hs::Quantize(31.0f, 0, 15.0f) == 1);
    Check("bins: 25 keeps the last", hs::Quantize(25.0f, 0, 15.0f) == 0 && hs::Quantize(25.0f, 1, 15.0f) == 1);
    Check("bins: 14 is 0", hs::Quantize(14.0f, 1, 15.0f) == 0);
    Check("bins: -90", hs::Quantize(-92.0f, 0, 15.0f) == -2);
    Check("bins: 180 and -180 the same", hs::Quantize(178.0f, 0, 15.0f) == 4 && hs::Quantize(-176.0f, 0, 15.0f) == 4);
    Check("bins: -135", hs::Quantize(-130.0f, 0, 15.0f) == -3);
    Check("bins: not a number keeps the last", hs::Quantize(NAN, 2, 15.0f) == 2);
}

void TestEntry() {
    hs::Recognizer r = Make("");
    // One trigger pressed, hands together at the chest: kept from the game from the first press.
    hs::Input one = Let(Clap());
    one.hands.trigger[0] = one.hands.trigger[1] = 1.0f;  // both triggers first (the charge's arm)
    Seen s = Run(&r, one, 0.5f);
    Check("entry: triggers first at the chest are kept from the game", s.last.blockHands && s.last.muteFists);
    Check("entry: but no stance without the grips", !s.entered && !s.last.stance);
    // Let go: the game has them again; the fists stay muted a moment.
    s = Run(&r, Let(Clap()), kFrame);
    Check("entry: let go, nothing kept", !s.last.blockHands && s.last.muteFists);
    s = Run(&r, Let(Clap()), 0.35f);
    Check("entry: the fists back after 0.3 s", !s.last.muteFists);
    // The clap: 0.3 s.
    s = Run(&r, Clap(), 0.25f);
    Check("entry: not yet at 0.25 s", !s.entered && s.last.blockHands);
    s = Run(&r, Clap(), 0.07f);
    Check("entry: in at 0.3 s", s.entered && s.last.stance && s.last.blockHands);
    Check("entry: the baseline is neutral", s.last.hand[0].bin == 0 && s.last.hand[1].bin == 0);
    // The triggers may relax.
    hs::Input relaxed = Clap();
    relaxed.hands.trigger[0] = relaxed.hands.trigger[1] = 0.0f;
    s = Run(&r, relaxed, 0.5f);
    Check("entry: the triggers may relax", s.last.stance && s.cancelled == hs::Cancel::None);

    // Busy: a sword, a tanto, riding: no stance and nothing kept.
    const char* names[] = {"sword", "weapon", "riding", "down", "cutscene", "menu", "bow", "gadget"};
    for (int k = 0; k < 8; ++k) {
        hs::Recognizer b = Make("");
        hs::Input in = Clap();
        switch (k) {
            case 0: in.busy.hands.sword = true; break;
            case 1: in.busy.weapon = true; break;
            case 2: in.busy.riding = true; break;
            case 3: in.busy.down = true; break;
            case 4: in.busy.cutscene = true; break;
            case 5: in.busy.menu = true; break;
            case 6: in.busy.hands.bow = true; break;
            default: in.busy.hands.gadget = true; break;
        }
        s = Run(&b, in, 1.0f);
        Check(names[k], !s.entered && !s.last.blockHands && !s.last.muteFists);
    }
    // Off (no file) or out of play: nothing.
    hs::Recognizer off;
    off.SetConfig(hs::Parse(false, ""));
    s = Run(&off, Clap(), 1.0f);
    Check("entry: off, nothing", !s.entered && !s.last.blockHands);
    hs::Recognizer away = Make("");
    hs::Input out = Clap();
    out.inPlay = false;
    s = Run(&away, out, 1.0f);
    Check("entry: out of play, nothing", !s.entered && !s.last.blockHands);
    // Hands apart: no stance, nothing kept.
    hs::Recognizer apart = Make("");
    hs::Input far = Clap();
    far.hands.at[0][0] = -0.15f;
    far.hands.at[1][0] = 0.15f;
    s = Run(&apart, far, 1.0f);
    Check("entry: hands apart, nothing kept", !s.entered && !s.last.blockHands);
    // Orientations not tracked: no stance (the presses are still kept: the hands are together).
    hs::Recognizer untracked = Make("");
    hs::Input lost = Clap();
    lost.turnValid[1] = false;
    s = Run(&untracked, lost, 1.0f);
    Check("entry: no orientation, no stance", !s.entered && s.last.blockHands);
}

void TestGhostHost() {
    hs::Recognizer r = Make("");
    Check("cast: entered", Enter(&r));
    Seen s = Run(&r, Sign(Clap(), 0.0f, 90.0f), 0.2f);
    Check("cast: not before the hold", s.accepted == 0 && s.cast < 0);
    s = Run(&r, Sign(Clap(), 0.0f, 90.0f), 0.1f);
    Check("cast: R+90 held 0.25 s is accepted", s.accepted == 1 && s.lastN == 1 && s.hand == 1);
    Check("cast: and casts ghost_host at once", s.cast == 0 && r.config().spells[0].id == "ghost_host");
    Check("cast: the stance ends", !s.last.stance && r.state() == hs::State::After);
    Check("cast: the hands stay kept until let go", s.last.blockHands && s.last.muteFists);
    s = Run(&r, Sign(Clap(), 0.0f, 90.0f), 1.0f);
    Check("cast: held on, no second cast", s.cast < 0 && !s.entered);
    s = Run(&r, Let(Clap()), kFrame);
    Check("cast: let go, the game has them", !s.last.blockHands && s.last.muteFists);
    s = Run(&r, Let(Clap()), 0.35f);
    Check("cast: the fists back", !s.last.muteFists);

    // The left hand's +90 is not ghost_host (the built-in table is the right's).
    hs::Recognizer left = Make("");
    Enter(&left);
    s = Run(&left, Sign(Clap(), 90.0f, 0.0f), 0.4f);
    Check("cast: L+90 is accepted, no cast", s.accepted == 1 && s.cast < 0 && s.hand == 0);
    s = Run(&left, Sign(Clap(), 90.0f, 0.0f), 2.8f);
    Check("cast: and fizzles after the timeout", s.fizzled == hs::Fizzle::Timeout);
    Check("cast: the stance stays after a fizzle", s.last.stance && s.last.chain == 0);

    // A quick pass through 90 is nothing.
    hs::Recognizer quick = Make("");
    Enter(&quick);
    s = Run(&quick, Sign(Clap(), 0.0f, 90.0f), 0.15f);
    s = Run(&quick, Sign(Clap(), 0.0f, 0.0f), 0.3f);
    Check("cast: a pass shorter than the hold is nothing", s.accepted == 0 && s.cast < 0);

    // Tipping slowly: 45 held, then 90: the 45 is replaced, ghost_host casts.
    hs::Recognizer slow = Make("");
    Enter(&slow);
    s = Run(&slow, Sign(Clap(), 0.0f, 45.0f), 0.4f);
    Check("pass: 45 held is accepted", s.accepted == 1 && s.cast < 0);
    s = Run(&slow, Sign(Clap(), 0.0f, 90.0f), 0.4f);
    Check("pass: 90 replaces it", s.replaced && s.lastN == 1);
    Check("pass: and casts", s.cast == 0);

    // Hysteresis: 70 degrees after 90 stays 90; 20 after 0 stays 0.
    hs::Recognizer hyst = Make("noautocast");
    Enter(&hyst);
    s = Run(&hyst, Sign(Clap(), 0.0f, 20.0f), 0.1f);
    Check("bins: 20 from neutral stays neutral", s.last.hand[1].bin == 0);
    s = Run(&hyst, Sign(Clap(), 0.0f, 88.0f), 0.1f);
    s = Run(&hyst, Sign(Clap(), 0.0f, 68.0f), 0.1f);
    Check("bins: 68 after 90 stays 90", s.last.hand[1].bin == 2);
    Check("bins: the angle is reported", Near(s.last.hand[1].angle, 68.0f, 0.5f) &&
                                             Near(s.last.relative, 68.0f, 0.5f));

    // Off the axis: nothing accepted.
    hs::Recognizer twisted = Make("");
    Enter(&twisted);
    s = Run(&twisted, Sign(Clap(), 0.0f, 90.0f, 50.0f), 0.6f);
    Check("purity: twisted 50 deg off the axis, nothing", s.accepted == 0 && !s.last.hand[1].clear);
}

void TestChains() {
    const char* table =
        "spell ab L+45 R+45\n"
        "spell a L+45\n"
        "spell both L-90R-90\n";
    hs::Recognizer r = Make(table);
    Enter(&r);
    Seen s = Run(&r, Sign(Clap(), 45.0f, 0.0f), 0.4f);
    Check("chain: L+45 accepted, waits (a longer spell starts with it)", s.accepted == 1 && s.cast < 0);
    s = Run(&r, Sign(Clap(), 45.0f, 0.0f), 1.0f);
    Check("chain: held on, counted once", s.accepted == 0);
    s = Run(&r, Sign(Clap(), 0.0f, 0.0f), 0.2f);
    s = Run(&r, Sign(Clap(), 0.0f, 45.0f), 0.4f);
    Check("chain: R+45 second, ab cast", s.accepted == 1 && s.lastN == 2 && s.cast == 0);

    // `alone` counts at the clasp only: a sign held a long while, then the hands back, waits the whole
    // `alone` there before the shorter spell casts (the owner's 0.6 s, 2026-12-18).
    hs::Recognizer held = Make(table);
    Enter(&held);
    Run(&held, Sign(Clap(), 45.0f, 0.0f), 0.4f);
    s = Run(&held, Sign(Clap(), 45.0f, 0.0f), 1.5f);
    Check("alone: a held sign never casts", s.cast < 0);
    s = Run(&held, Sign(Clap(), 0.0f, 0.0f), 0.4f);
    Check("alone: back at the clasp, not yet", s.cast < 0);
    s = Run(&held, Sign(Clap(), 0.0f, 0.0f), 0.4f);
    Check("alone: then the shorter one casts", s.cast == 1);

    // The shorter one on the triggers' release.
    hs::Recognizer r2 = Make(table);
    Enter(&r2);
    Run(&r2, Sign(Clap(), 45.0f, 0.0f), 0.4f);
    hs::Input release = Sign(Clap(), 45.0f, 0.0f);
    release.hands.trigger[0] = release.hands.trigger[1] = 0.0f;
    s = Run(&r2, release, 0.5f);  // after the let-go grace
    Check("chain: released after L+45, a cast", s.cast == 1);
    Check("chain: and the stance ends", r2.state() == hs::State::After);

    // Released with no match: a fizzle, the stance stays.
    hs::Recognizer r3 = Make(table);
    Enter(&r3);
    Run(&r3, Sign(Clap(), 0.0f, 90.0f), 0.4f);
    hs::Input release3 = Sign(Clap(), 0.0f, 90.0f);
    release3.hands.trigger[0] = release3.hands.trigger[1] = 0.0f;
    s = Run(&r3, release3, 0.5f);
    Check("chain: released with no match, a fizzle", s.fizzled == hs::Fizzle::NoMatch && s.cast < 0 &&
                                                         s.last.stance && s.last.chain == 0);
    // The triggers relaxed with an empty chain: nothing.
    hs::Recognizer r4 = Make(table);
    Enter(&r4);
    hs::Input relaxed = Clap();
    relaxed.hands.trigger[0] = relaxed.hands.trigger[1] = 0.0f;
    s = Run(&r4, relaxed, 0.3f);
    Check("chain: relaxing with no sign is nothing", s.fizzled == hs::Fizzle::None && s.last.stance);
    // Both hands at once.
    s = Run(&r4, Sign(relaxed, -90.0f, -90.0f), 0.4f);
    Check("chain: both hands, both cast (no trigger needed)", s.cast == 2 && s.hand == 2);

    // The same sign again only after neutral.
    hs::Recognizer r5 = Make("spell twice R+45 R+45\nspell other L+90\n");
    Enter(&r5);
    Run(&r5, Sign(Clap(), 0.0f, 45.0f), 0.4f);
    s = Run(&r5, Sign(Clap(), 0.0f, 0.0f), 0.2f);
    s = Run(&r5, Sign(Clap(), 0.0f, 45.0f), 0.4f);
    Check("chain: the same sign after neutral counts again", s.lastN == 2 && s.cast == 0);

    // Seven signs: too long.
    hs::Recognizer r6 = Make("spell z R+90\nnoautocast\n");
    Enter(&r6);
    bool tooLong = false;
    int longest = 0;
    for (int i = 0; i < 7; ++i) {
        s = Run(&r6, Sign(Clap(), 45.0f, 0.0f), 0.3f);
        tooLong = tooLong || s.fizzled == hs::Fizzle::TooLong;
        longest = s.lastN > longest ? s.lastN : longest;
        Run(&r6, Sign(Clap(), 0.0f, 0.0f), 0.1f);
    }
    Check("chain: six at most, the seventh starts again", tooLong && longest == 6 && r6.chain().size() == 1);

    // noautocast: R+90 only casts on the release.
    hs::Recognizer r7 = Make("noautocast");
    Enter(&r7);
    s = Run(&r7, Sign(Clap(), 0.0f, 90.0f), 0.5f);
    Check("noautocast: accepted, not cast", s.accepted == 1 && s.cast < 0);
    hs::Input release7 = Sign(Clap(), 0.0f, 90.0f);
    release7.hands.trigger[0] = release7.hands.trigger[1] = 0.0f;
    s = Run(&r7, release7, 0.5f);
    Check("noautocast: cast on the release", s.cast == 0);
}

void TestCancels() {
    {
        hs::Recognizer r = Make("");
        Enter(&r);
        hs::Input in = Clap();
        in.hands.grip[0] = in.hands.grip[1] = 0.1f;  // both: one alone never ends it (kLetGoGraceS)
        Seen s = Run(&r, in, 0.45f);
        Check("cancel: a grip let go", s.cancelled == hs::Cancel::Grip && !s.last.stance && s.last.blockHands);
    }
    {
        hs::Recognizer r = Make("");
        Enter(&r);
        hs::Input in = Clap();
        in.hands.at[0][0] = -0.15f;
        in.hands.at[1][0] = 0.15f;
        Seen s = Run(&r, in, 0.2f);
        Check("cancel: apart 0.2 s is not yet", s.cancelled == hs::Cancel::None && s.last.stance);
        s = Run(&r, in, 0.15f);
        Check("cancel: apart 0.3 s", s.cancelled == hs::Cancel::Apart);
    }
    {
        hs::Recognizer r = Make("");
        Enter(&r);
        hs::Input in = Clap();
        in.busy.weapon = true;
        Seen s = Run(&r, in, kFrame);
        Check("cancel: a weapon taken", s.cancelled == hs::Cancel::Busy &&
                                            std::strcmp(s.last.busyWhy, "a weapon in hand") == 0);
    }
    {
        hs::Recognizer r = Make("");
        Enter(&r);
        Seen s = Run(&r, Clap(), 10.6f);
        Check("cancel: idle 10.6 s is not yet", s.cancelled == hs::Cancel::None);
        s = Run(&r, Clap(), 0.2f);
        Check("cancel: 10.7 s with no sign", s.cancelled == hs::Cancel::Idle);
    }
    {
        hs::Recognizer r = Make("");
        Enter(&r);
        hs::Input in = Clap();
        in.inPlay = false;
        Seen s = Run(&r, in, kFrame);
        Check("cancel: out of play", s.cancelled == hs::Cancel::Off);
    }
    {
        // After a cancel the clap must be let go before a new stance.
        hs::Recognizer r = Make("");
        Enter(&r);
        hs::Input in = Clap();
        in.busy.hands.sword = true;
        Run(&r, in, kFrame);
        Seen s = Run(&r, Clap(), 1.0f);
        Check("cancel: held on, no new stance", !s.entered && s.last.blockHands);
        Run(&r, Let(Clap()), 0.1f);
        s = Run(&r, Clap(), 0.35f);
        Check("cancel: let go and clap again, a new stance", s.entered);
    }
}

// --- The second form: axes, diagonals, steps, `as` ------------------------------------------

// The baseline turned by `degrees` about the hand's own unit axis (x, y, z), in the sign's
// convention (+ is the negative turn, as Tipped's x).
void Turned(int side, float x, float y, float z, float degrees, float q[4]) {
    float base[4], turn[4];
    Base(side, base);
    AxisAngle(x, y, z, -degrees, turn);
    hs::Multiply(base, turn, q);
}

void TestAxesText() {
    hs::Sign s;
    Check("axes: Rx+90 is R+90", hs::ParseSign("Rx+90", &s) && s == hs::Sign{0, 2});
    Check("axes: Ry-45", hs::ParseSign("Ry-45", &s) && s.ry == -1 && s.r == 0 && s.OffAxis());
    Check("axes: a diagonal", hs::ParseSign("Rx+45y+45", &s) && s.r == 1 && s.ry == 1 && s.rz == 0);
    Check("axes: both hands, z", hs::ParseSign("Lz+90R+90", &s) && s.lz == 2 && s.r == 2 && s.l == 0);
    Check("axes: upper case axes", hs::ParseSign("LY+45Z-45", &s) && s.ly == 1 && s.lz == -1);
    Check("axes: an axis twice", !hs::ParseSign("Ry+45y+90", &s));
    Check("axes: a second angle names its axis", !hs::ParseSign("R+45+45", &s));
    Check("axes: a hand with no angle", !hs::ParseSign("LR+90", &s) && !hs::ParseSign("Rx", &s));
    Check("axes: all upright is no sign", !hs::ParseSign("Rx0y0", &s));
    Check("axes: text", hs::SignText(hs::Sign{0, 1, 0, 0, 1, 0}) == "Rx+45y+45" &&
                            hs::SignText(hs::Sign{0, 0, 0, 2, 0, 0}) == "Lz+90" &&
                            hs::SignText(hs::Sign{2, 0}) == "L+90");
    const char* texts[] = {"Rx+45y+45", "Ly-90", "Lz+180R-45", "Lx-135z+45Ry+90"};
    for (const char* t : texts) {
        hs::Sign a, b;
        Check("axes: round trip", hs::ParseSign(t, &a) && hs::ParseSign(hs::SignText(a), &b) && a == b);
    }
    // Steps.
    Check("step: 30 takes R+30", hs::ParseSign("R+30", &s, 30.0f) && s.r == 1);
    Check("step: 30 refuses R+45", !hs::ParseSign("R+45", &s, 30.0f));
    Check("step: 30's 180 is bin 6", hs::ParseSign("L-180", &s, 30.0f) && s.l == 6);
    Check("step: 30's text", hs::SignText(hs::Sign{0, -5}, 30.0f) == "R-150");
    Check("step: 90", hs::ParseSign("R+90", &s, 90.0f) && s.r == 1 && !hs::ParseSign("R+45", &s, 90.0f));
    Check("step: not 20", !hs::ParseSign("R+40", &s, 20.0f) && !hs::StepOk(20.0f));
    Check("step: bins of 30", hs::Quantize(62.0f, 0, 7.0f, 30.0f) == 2 && hs::Quantize(45.0f, 1, 7.0f, 30.0f) == 1 &&
                                  hs::Quantize(-179.0f, 0, 7.0f, 30.0f) == 6);
    Check("step: NormalBin of 15", hs::NormalBin(13, 15.0f) == -11 && hs::NormalBin(-12, 15.0f) == 12);
}

void TestAxesTable() {
    const hs::Config c = hs::Parse(true,
                                   "spell left_host as ghost_host L+90\n"
                                   "spell ghost_host R+90\n"
                                   "spell sweep Ry+45 Ry+90\n");
    Check("as: three spells, none bad", c.spells.size() == 3 && c.badLines == 0);
    Check("as: the effect", c.spells[0].id == "left_host" && c.spells[0].effect == "ghost_host" &&
                                c.spells[1].effect == "ghost_host" && c.spells[2].effect == "sweep");
    Check("as: a y angle turns the axes on", c.axes);
    Check("as: x only keeps the first form", !hs::Parse(true, "spell a R+90 L+45\n").axes &&
                                                 !hs::Parse(true, "").axes);
    Check("as: `as` with no sign is bad", hs::Parse(true, "spell a as b\n").badLines == 1);
    const hs::Config st = hs::Parse(true, "spell a R+30\nstep 30\n");
    Check("step: read first, wherever it is", st.step == 30.0f && st.spells.size() == 1 && st.badLines == 0 &&
                                                  st.spells[0].signs[0].r == 1);
    Check("step: the tolerance stays under half a step", st.tolerance < 15.0f &&
                                                             hs::Parse(true, "step 15\n").tolerance <= 7.0f);
    Check("step: bad steps", hs::Parse(true, "step 20\n").badLines == 1 && hs::Parse(true, "step 20\n").step == 45.0f);
    const hs::Config built = hs::Parse(true, "step 30\n");
    Check("step: the built-in table in another step", built.builtIn && built.spells.size() == 1 &&
                                                          built.spells[0].signs[0].r == 3);
}

void TestAxesRecognizer() {
    float v[3];
    float q0[4], q[4];
    Base(1, q0);
    Turned(1, 0.0f, 1.0f, 0.0f, 45.0f, q);
    Check("axes: a y turn's vector", hs::AxisAngles(q0, q, v) && Near(v[0], 0.0f, 0.2f) && Near(v[1], 45.0f, 0.2f) &&
                                         Near(v[2], 0.0f, 0.2f));
    Turned(1, 1.0f, 0.0f, 0.0f, 90.0f, q);
    float angle = 0.0f, swing = 0.0f;
    Check("axes: x agrees with the first form", hs::AxisAngles(q0, q, v) && hs::Angle(q0, q, &angle, &swing) &&
                                                     Near(v[0], angle, 0.2f) && Near(v[0], 90.0f, 0.2f));
    // A y sign casts.
    hs::Recognizer r = Make("spell sweep Ry+45\nspell host R+90\n");
    Check("axes: enter", Enter(&r));
    hs::Input in = Clap();
    Turned(1, 0.0f, 1.0f, 0.0f, 45.0f, in.turn[1]);
    Seen s = Run(&r, in, 0.4f);
    Check("axes: Ry+45 casts sweep", s.cast == 0 && s.hand == 1);
    // A diagonal (x and y at once, as one turn about the diagonal axis): Rx+45y+45 is a turn of
    // 63.6 degrees about (1, 1, 0) / sqrt 2.
    hs::Recognizer d = Make("spell diag Rx+45y+45\nspell host R+90\n");
    Check("diagonal: enter", Enter(&d));
    in = Clap();
    Turned(1, 0.70710678f, 0.70710678f, 0.0f, 63.6396f, in.turn[1]);
    s = Run(&d, in, 0.4f);
    Check("diagonal: casts", s.cast == 0);
    // Between steps on an axis: unclear, nothing.
    hs::Recognizer u = Make("spell sweep Ry+45\nspell host R+90\n");
    Enter(&u);
    in = Clap();
    Turned(1, 0.0f, 1.0f, 0.0f, 22.5f, in.turn[1]);
    s = Run(&u, in, 0.5f);
    Check("axes: between steps, nothing", s.accepted == 0 && s.cast < 0 && !s.last.hand[1].clear);
    // The x-only sign still works in the axes form.
    hs::Recognizer x = Make("spell sweep Ry+45\nspell host R+90\n");
    Enter(&x);
    s = Run(&x, Sign(Clap(), 0.0f, 90.0f), 0.4f);
    Check("axes: R+90 still casts", s.cast == 1);
    // Passed on the way about y: Ry+45 on the way to Ry+90 is replaced (no spell is Ry+45 alone).
    hs::Recognizer w = Make("spell far Ry+90\nspell host R+90\n");
    Enter(&w);
    in = Clap();
    Turned(1, 0.0f, 1.0f, 0.0f, 45.0f, in.turn[1]);
    s = Run(&w, in, 0.35f);
    const bool first = s.accepted == 1;
    Turned(1, 0.0f, 1.0f, 0.0f, 90.0f, in.turn[1]);
    s = Run(&w, in, 0.35f);
    Check("axes: passed on the way, replaced, cast", first && s.replaced && s.cast == 0);
    // A sequence: two signs on different axes.
    hs::Recognizer q2 = Make("spell two Ry+45 Lz-45\nspell host R+90\n");
    Enter(&q2);
    in = Clap();
    Turned(1, 0.0f, 1.0f, 0.0f, 45.0f, in.turn[1]);
    s = Run(&q2, in, 0.35f);
    const bool one = s.accepted == 1 && s.cast < 0;
    s = Run(&q2, Clap(), 0.35f);  // back to neutral
    in = Clap();
    Turned(0, 0.0f, 0.0f, 1.0f, -45.0f, in.turn[0]);
    s = Run(&q2, in, 0.35f);
    Check("axes: a sequence of two axes casts", one && s.cast == 0 && s.hand == 0);
}

// 2026-12-09 (docs/JUTSU.md): a stance with no sign says how far the hands turned; `menutap`
// opens the menu on a quick clap with no sign.
void TestNoSignAndMenuTap() {
    {
        hs::Recognizer r = Make("");
        Enter(&r);
        Run(&r, Sign(Clap(), 10.0f, 22.0f), 0.3f);  // short of a sign (45 +- 20)
        Seen s = Run(&r, Let(Sign(Clap(), 10.0f, 22.0f)), 0.45f);  // the let-go grace
        Check("no sign: said on the cancel", s.cancelled == hs::Cancel::Grip && s.ended.noSign);
        Check("no sign: the peaks", Near(s.ended.peak[0][0], 10.0f, 0.5f) &&
                                        Near(s.ended.peak[1][0], 22.0f, 0.5f));
        Check("no sign: the stance's time", s.ended.stanceS > 0.65f && s.ended.stanceS < 0.8f);
        Check("no sign: no menu without menutap", !s.ended.menuTap);
        Check("table: menutap off by default", r.config().menuTap == 0.0f);
    }
    {
        hs::Recognizer r = Make("menutap 1\n");
        Check("table: menutap 1", r.config().menuTap == 1.0f && r.config().badLines == 0);
        Enter(&r);
        Run(&r, Clap(), 0.3f);
        Seen s = Run(&r, Let(Clap()), 0.45f);
        Check("menutap: a quick clap opens the menu", s.ended.menuTap && s.ended.noSign);
    }
    {
        hs::Recognizer r = Make("menutap 0.5\n");
        Enter(&r);
        Run(&r, Clap(), 0.8f);
        Seen s = Run(&r, Let(Clap()), 0.45f);
        Check("menutap: too long a clap does not", !s.ended.menuTap && s.ended.noSign);
    }
    {
        hs::Recognizer r = Make("menutap 3\nnoautocast\n");
        Enter(&r);
        Run(&r, Sign(Clap(), 0.0f, 90.0f), 0.4f);  // a sign accepted, not cast
        Seen s = Run(&r, Let(Sign(Clap(), 0.0f, 90.0f)), 0.45f);
        Check("menutap: not after a sign", s.cancelled == hs::Cancel::Grip && !s.ended.menuTap && !s.ended.noSign);
    }
    {
        hs::Recognizer r = Make("menutap 3\n");
        Enter(&r);
        Seen s = Run(&r, Sign(Clap(), 0.0f, 90.0f), 0.4f);  // the built-in R+90 casts
        Check("menutap: a cast is no tap", s.cast == 0 && !s.last.menuTap && !s.last.noSign);
    }
    Check("table: menutap out of range", hs::Parse(true, "menutap 9\n").badLines == 1);
}

// 2026-12-09 (docs/JUTSU.md): the beta's shipped table, and the one shipped before read as it.
void TestBetaTable() {
    std::string shipped;
    for (const tsv::shipped::Default& d : tsv::shipped::All()) {
        if (std::wstring(d.file) == L"hand_signs.txt") shipped = d.text;
    }
    Check("beta: shipped is kBetaTable", shipped == hs::kBetaTable);
    const hs::Config c = hs::Parse(true, hs::kBetaTable);
    Check("beta: fifteen spells, none bad", c.on && !c.builtIn && c.spells.size() == 15 && c.badLines == 0);
    Check("beta: x only (the simple recognizer)", !c.axes);
    Check("beta: hold 0.15, menutap 1, step 90, tolerance 29, timeout 2.7, purity 47, settle 0.1",
          Near(c.hold, 0.15f) && Near(c.menuTap, 1.0f) && Near(c.step, 90.0f) && Near(c.tolerance, 29.0f) &&
              Near(c.timeout, 2.7f) && Near(c.purity, 47.0f) && Near(c.settle, 0.1f, 1e-4f));
    std::string clash;
    Check("beta: no chain is another's or starts another's", hs::Collisions(c, &clash) == 0 && clash.empty());
    // Each single sign casts from its tip: 65 degrees is enough (90 - 29 = 61), held 0.15 s. Today's
    // four, and the full table's two.
    const struct {
        const char* id;
        float left, right;
    } tips[] = {{"ghost_host", 0.0f, 65.0f}, {"guide", -65.0f, 0.0f}, {"chi_homura", 65.0f, 0.0f}, {"kemuri", 0.0f, -65.0f}};
    for (const auto& t : tips) {
        hs::Recognizer r = Now();
        Enter(&r);
        Seen s = Run(&r, Sign(Clap(), t.left, t.right), 0.12f);
        const bool early = s.cast < 0;
        s = Run(&r, Sign(Clap(), t.left, t.right), 0.06f);
        Check((std::string("beta today: a 65-degree tip held 0.15 s casts ") + t.id).c_str(),
              early && Id(r, s.cast) == t.id);
    }
    bool migrated = false;
    Check("migrate: the old shipped text is read as the beta's",
          hs::Migrated(hs::kShippedBefore, &migrated) == hs::kBetaTable && migrated);
    std::string crlf;
    for (const char* p = hs::kShippedBefore; *p; ++p) {
        if (*p == '\n') crlf += "  \r";
        crlf += *p;
    }
    Check("migrate: with CRLF and spaces too", hs::Migrated(crlf + "\n\n", &migrated) == hs::kBetaTable && migrated);
    const std::string own = std::string(hs::kShippedBefore) + "hold 0.3\n";
    Check("migrate: the player's own text is kept", hs::Migrated(own, &migrated) == own && !migrated);
    Check("migrate: the beta's is kept", hs::Migrated(hs::kBetaTable, &migrated) == hs::kBetaTable && !migrated);
    Check("migrate: empty is kept", hs::Migrated("", &migrated).empty() && !migrated);
    {
        // 2026-12-15: the seven spells as shipped with the player's menutap 0.2 (the owner's file):
        // today's spells, the player's settings kept.
        std::string tuned = hs::kBetaSeven;
        tuned.replace(tuned.find("menutap 1"), 9, "menutap 0.2");
        const std::string got = hs::Migrated(tuned, &migrated);
        const hs::Config c = hs::Parse(true, got);
        Check("migrate: tuned seven gets the secret, keeps menutap 0.2",
              migrated && c.spells.size() == 15 && jutsu::IsShippedTable(c) && Near(c.menuTap, 0.2f, 1e-4f) &&
                  c.badLines == 0 && c.probe);
        std::string own2 = tuned + "spell mine L+90R+90 R+90\n";
        Check("migrate: a tuned table with the player's own spell is kept", hs::Migrated(own2, &migrated) == own2 &&
                                                                               !migrated);
        std::string tunedNow = hs::kBetaTable;
        tunedNow.replace(tunedNow.find("hold 0.15"), 9, "hold 0.3");
        Check("migrate: a tuned table of today is kept", hs::Migrated(tunedNow, &migrated) == tunedNow && !migrated);
    }
    Check("migrate: the four-spell beta is read as the seven",
          hs::Migrated(hs::kBetaFour, &migrated) == hs::kBetaTable && migrated);
    Check("migrate: the Legends copies' table (v0.3.5's) is read as today's",
          hs::Migrated(hs::kBetaLegends, &migrated) == hs::kBetaTable && migrated);
    Check("migrate: the five-spell beta is read as the seven",
          hs::Migrated(hs::kBetaFive, &migrated) == hs::kBetaTable && migrated);
    Check("migrate: the six-spell beta is read as the eight",
          hs::Migrated(hs::kBetaSix, &migrated) == hs::kBetaTable && migrated);
    Check("migrate: the seven-spell beta is read as the eight",
          hs::Migrated(hs::kBetaSeven, &migrated) == hs::kBetaTable && migrated);
    Check("migrate: the eight-spell beta is read as today's",
          hs::Migrated(hs::kBetaEight, &migrated) == hs::kBetaTable && migrated);
    // 2026-12-15: the four-sign Kanashibari (L+90R-90 L-90R+90 out in), as shipped or tuned,
    // gets the three-sign one.
    Check("migrate: the four-sign kanashibari is read as today's",
          hs::Migrated(hs::kBetaNine, &migrated) == hs::kBetaTable && migrated);
    {
        std::string tuned = hs::kBetaNine;
        tuned.replace(tuned.find("hold 0.15"), 9, "hold 0.3");
        const hs::Config c9 = hs::Parse(true, hs::Migrated(tuned, &migrated));
        Check("migrate: a tuned four-sign table gets the three signs, keeps hold 0.3",
              migrated && c9.spells.size() == 15 && jutsu::ChainOf(c9, jutsu::Spell::Kanashibari) == "L+90R-90 out in" &&
                  Near(c9.hold, 0.3f, 1e-4f) && c9.badLines == 0);
    }
    // Today: the one- and two-hand signs that cast at once, and Hachiman's chain.
    {
        hs::Recognizer r = Now();
        Enter(&r);
        Seen s = Run(&r, Sign(Clap(), 80.0f, 80.0f), 0.3f);
        Check("beta: both forward casts genjutsu", Id(r, s.cast) == "genjutsu");
    }
    {
        hs::Recognizer r = Now();
        Enter(&r);
        Seen s = Run(&r, Sign(Clap(), -80.0f, 80.0f), 0.3f);
        Check("beta today: left back, right forward casts the spirit dog", Id(r, s.cast) == "spirit_dog");
    }
    {
        hs::Recognizer r = Now();
        Enter(&r);
        Seen s = Run(&r, Sign(Clap(), -80.0f, -80.0f), 0.3f);
        const bool waits = s.cast < 0;
        s = Run(&r, Sign(Clap(), 80.0f, 80.0f), 0.17f);
        Check("beta today: back then forward casts hachiman, no clasp between", waits && Id(r, s.cast) == "hachiman");
    }
    {
        hs::Recognizer r = Now();
        Enter(&r);
        Seen s = Run(&r, Sign(Clap(), -80.0f, -80.0f), 0.3f);
        s = Run(&r, Sign(Clap(), 80.0f, 0.0f), 0.3f);
        Check("beta: back then only the left forward is not hachiman", s.cast < 0);
    }
}

// Both hands tipped to the side in the world (the head looks down -Z, so its forward is -Z):
// `outDeg` each away from the middle (negative: in), the one-hand seal's measure; and the
// controllers `half` m from the middle (tipped hands part a little).
hs::Input Tipped2(hs::Input in, float outDeg, float half = 0.08f) {
    for (int side = 0; side < 2; ++side) {
        float base[4], d[4];
        Base(side, base);
        // About the head's forward (-Z) by +a takes the fingertips to the right (side +).
        AxisAngle(0.0f, 0.0f, -1.0f, side == 1 ? outDeg : -outDeg, d);
        hs::Multiply(d, base, in.turn[side]);
    }
    in.hands.at[0][0] = -half;
    in.hands.at[1][0] = half;
    return in;
}

// 2026-12-14, Shuradō: Kanashibari (Kanashibari.h): `out` and `in` as both hands' standard tips
// (the owner: out is each hand pointing out from the centre, in pointing into it), and the
// secret chain L+90R-90 out in (2026-12-15: the L-90R+90 double flip dropped, "too hard").
void TestTips() {
    hs::Sign s;
    Check("tip: out", hs::ParseSign("out", &s) && s.tip == 1 && s.Tip() && !s.Neutral() && hs::SignText(s) == "out");
    Check("tip: IN", hs::ParseSign("IN", &s) && s.tip == -1 && hs::SignText(s) == "in");
    Check("tip: not a hand's angle", !hs::ParseSign("Lout", &s) && !hs::ParseSign("outR+90", &s));
    Check("tip: out is not in", !(hs::Sign{0, 0, 0, 0, 0, 0, 1} == hs::Sign{0, 0, 0, 0, 0, 0, -1}));
    // The measure: the one-hand seal's (out is away from the middle for either hand).
    Check("tip of: left to the left is out", hs::TipOf(0.0f, -90.0f, 0) == 1 && hs::TipOf(0.0f, 90.0f, 0) == -1);
    Check("tip of: right to the right is out", hs::TipOf(0.0f, 90.0f, 1) == 1 && hs::TipOf(0.0f, -90.0f, 1) == -1);
    Check("tip of: 46 counts, 40 does not", hs::TipOf(0.0f, 46.0f, 1) == 1 && hs::TipOf(0.0f, 40.0f, 1) == 0);
    Check("tip of: tipped forward too is none", hs::TipOf(65.0f, 90.0f, 1) == 0);
    {
        float fwd = 0.0f, sd = 0.0f, q0[4], q[4], d[4];
        Base(1, q0);
        AxisAngle(0.0f, 0.0f, -1.0f, 90.0f, d);
        hs::Multiply(d, q0, q);
        const float forward[3] = {0.0f, 0.0f, -1.0f}, right[3] = {1.0f, 0.0f, 0.0f};
        Check("world tip: 90 to the right", hs::WorldTip(q0, q, forward, right, &fwd, &sd) && Near(sd, 90.0f, 0.5f) &&
                                                 Near(fwd, 0.0f, 0.5f));
    }
    const hs::Config c = hs::Parse(true, hs::kBetaTable);
    const hs::Spell& k = c.spells[3];
    Check("kanashibari: its three signs", k.id == "kanashibari" && k.signs.size() == 3 &&
                                              k.signs[0] == (hs::Sign{1, -1}) && k.signs[1].tip == 1 &&
                                              k.signs[2].tip == -1);
    Check("kanashibari: its first sign starts no other spell", [&] {
        for (const hs::Spell& other : c.spells)
            if (other.id != "kanashibari" && other.signs[0] == k.signs[0]) return false;
        return true;
    }());
    std::string pair;
    Check("table: no chain is another's or starts another's", hs::Collisions(c, &pair) == 0 && pair.empty());
    Check("collisions: found when there is one",
          hs::Collisions(hs::Parse(true, "spell a R+90\nspell b R+90 L+90\n"), &pair) == 1 && pair == "a / b");
    Check("kanashibari: x only still", !c.axes);
    std::vector<hs::Sign> chain;
    Check("next tip: none at the start", hs::NextTip(c, chain) == 0);
    chain.push_back(k.signs[0]);
    Check("next tip: out after the first", hs::NextTip(c, chain) == 1);
    chain.push_back(k.signs[1]);
    Check("next tip: in after out", hs::NextTip(c, chain) == -1);
    {
        hs::Recognizer r = Now();
        Check("kanashibari: enter", Enter(&r));
        Seen a = Run(&r, Sign(Clap(), 80.0f, -80.0f), 0.3f);
        Check("kanashibari: the first sign casts nothing", a.accepted == 1 && a.lastN == 1 && a.cast < 0);
        Seen o = Run(&r, Tipped2(Clap(), 85.0f, 0.15f), 0.3f);
        Check("kanashibari: both out, the stance kept", o.accepted == 1 && o.lastN == 2 && o.cast < 0 &&
                                                          o.cancelled == hs::Cancel::None &&
                                                          r.state() == hs::State::Stance && o.hand == 2);
        Seen i = Run(&r, Tipped2(Clap(), -80.0f, 0.08f), 0.3f);
        Check("kanashibari: both in casts it", Id(r, i.cast) == "kanashibari" && i.cancelled == hs::Cancel::None);
    }
    {
        // Only one hand out: no sign.
        hs::Recognizer r = Now();
        Enter(&r);
        Run(&r, Sign(Clap(), 80.0f, -80.0f), 0.3f);
        hs::Input in = Tipped2(Clap(), 85.0f);
        Base(0, in.turn[0]);  // the left still upright
        Seen o = Run(&r, in, 0.4f);
        Check("tip: one hand out is no out", o.accepted == 0);
    }
    {
        // Both tipped in where out is wanted: no sign.
        hs::Recognizer r = Now();
        Enter(&r);
        Run(&r, Sign(Clap(), 80.0f, -80.0f), 0.3f);
        Seen o = Run(&r, Tipped2(Clap(), -85.0f), 0.4f);
        Check("tip: in when out is wanted is nothing", o.accepted == 0);
    }
    {
        // Without the chain, no tip is looked for: whatever the hands' angles make, never `out`.
        hs::Recognizer r = Make("spell kanashibari L+90R-90 out in\n");
        Enter(&r);
        Seen o = Run(&r, Tipped2(Clap(), 85.0f), 0.4f);
        bool tip = false;
        for (const hs::Sign& sign : r.chain()) tip = tip || sign.Tip();
        Check("tip: no chain, no tip sign", !tip && o.cast < 0);
    }
    {
        // Hands apart past the clap's 20 cm with no tip wanted: cancelled, as before.
        hs::Recognizer r = Now();
        Enter(&r);
        Seen o = Run(&r, Tipped2(Clap(), 0.0f, 0.15f), 0.5f);
        Check("tip: apart with no chain still cancels", o.cancelled == hs::Cancel::Apart);
    }
    {
        // Out, then nothing: the chain times out (a fizzle), the stance stays.
        hs::Recognizer r = Now();
        Enter(&r);
        Run(&r, Sign(Clap(), 80.0f, -80.0f), 0.3f);
        Run(&r, Tipped2(Clap(), 85.0f), 0.3f);
        Seen o = Run(&r, Clap(), 3.0f);
        Check("tip: out with no in in time fizzles", o.fizzled == hs::Fizzle::Timeout && o.cast < 0);
    }
    {
        // The triggers let go while the chain waits for its tip: no fizzle.
        hs::Recognizer r = Now();
        Enter(&r);
        Run(&r, Sign(Clap(), 80.0f, -80.0f), 0.3f);
        hs::Input in = Tipped2(Clap(), 85.0f);
        in.hands.trigger[0] = in.hands.trigger[1] = 0.0f;
        Seen o = Run(&r, in, 0.3f);
        Seen i = Run(&r, Tipped2(Clap(), -85.0f), 0.3f);
        Check("tip: the triggers let go do not fizzle it", o.fizzled == hs::Fizzle::None && o.lastN == 2 && Id(r, i.cast) == "kanashibari");
    }
    {
        hs::Recognizer r = Now();
        Enter(&r);
        Seen s2 = Run(&r, Sign(Clap(), -80.0f, 80.0f), 0.3f);
        Check("tip: the spirit dog still casts by itself", Id(r, s2.cast) == "spirit_dog");
    }
    // 2026-12-15: after L+90R-90 only the tips go on with the chain: see TestOwnerKanashibari
    // (the owner's controllers; this file's own base holds the hands sideways, where a turn about
    // the palm is a side tip).
    {
        // A single sign is never locked: R-90 alone is still Kemuri.
        hs::Recognizer r = Now();
        Enter(&r);
        Seen k = Run(&r, Sign(Clap(), 0.0f, -80.0f), 0.3f);
        Check("lock: no chain, Kemuri casts", Id(r, k.cast) == "kemuri");
    }
    {
        const hs::Config c2 = hs::Parse(true, hs::kBetaTable);
        std::vector<hs::Sign> ch{hs::Sign{1, -1}};
        Check("passed over: R-90 after L+90R-90", hs::PassedOver(c2, ch, hs::Sign{0, -1}));
        hs::Sign out;
        out.tip = 1;
        Check("passed over: not the next sign", !hs::PassedOver(c2, ch, out));
        Check("passed over: never on an empty chain", !hs::PassedOver(c2, {}, hs::Sign{0, -1}));
        Check("toward: kanashibari", hs::Toward(c2, ch) == 3 && hs::Toward(c2, {}) == -1 &&
                                         hs::Toward(c2, {hs::Sign{0, 1}}) == 0);
        Check("tip score: 90 out is 1", Near(hs::TipScore(0.0f, 90.0f, 1, 1), 1.0f, 1e-4f) &&
                                            Near(hs::TipScore(0.0f, -90.0f, 0, 1), 1.0f, 1e-4f));
        Check("tip score: the wrong way is 0", hs::TipScore(0.0f, 90.0f, 1, -1) == 0.0f);
        Check("tip score: 67.5 is half", Near(hs::TipScore(0.0f, 67.5f, 1, 1), 0.5f, 1e-4f));
        Check("tip score: at the edge 0", hs::TipScore(0.0f, 45.0f, 1, 1) == 0.0f &&
                                              hs::TipScore(60.0f, 90.0f, 1, 1) == 0.0f);
    }
}

// A world turn of `degrees` about the unit axis applied to `q` (q' = turn q).
void WorldTurn(const float axis[3], float degrees, const float q[4], float out[4]) {
    float t[4];
    AxisAngle(axis[0], axis[1], axis[2], degrees, t);
    hs::Multiply(t, q, out);
}

// The owner's controllers at the stance of 13:46:22.446 (the log's raw turns), turned 180 degrees
// about up so the head looks down -Z as Clap()'s does (the log's frame faced +Z).
void OwnerBase(int side, float q[4]) {
    const float raw[2][4] = {{-0.314f, -0.765f, 0.562f, 0.003f}, {-0.116f, 0.570f, -0.803f, 0.135f}};
    const float yaw[4] = {0.0f, 1.0f, 0.0f, 0.0f};
    float n[4];
    hs::Normalized(raw[side], n);
    hs::Multiply(yaw, n, q);
}

hs::Input OwnerClap() {
    hs::Input in = Clap();
    for (int side = 0; side < 2; ++side) OwnerBase(side, in.turn[side]);
    return in;
}

// The owner's hand at a probe line's sign angle and swing (about its own X, then its own Y).
hs::Input OwnerSign(float left, float swingL, float right, float swingR) {
    hs::Input in = OwnerClap();
    const float a[2] = {left, right}, w[2] = {swingL, swingR};
    for (int side = 0; side < 2; ++side) {
        float base[4], tip[4], off[4], t[4];
        OwnerBase(side, base);
        AxisAngle(1.0f, 0.0f, 0.0f, -a[side], tip);
        AxisAngle(0.0f, 1.0f, 0.0f, w[side], off);
        hs::Multiply(base, tip, t);
        hs::Multiply(t, off, in.turn[side]);
    }
    return in;
}

// Both hands tipped `outDeg` out (negative: in) in the world, from the owner's base.
hs::Input OwnerTip(float outDeg) {
    hs::Input in = OwnerClap();
    const float forward[3] = {0.0f, 0.0f, -1.0f};
    float base[4];
    OwnerBase(0, base);
    WorldTurn(forward, -outDeg, base, in.turn[0]);  // the left out is to the left
    OwnerBase(1, base);
    WorldTurn(forward, outDeg, base, in.turn[1]);
    in.hands.at[0][0] = -0.10f;
    in.hands.at[1][0] = 0.10f;
    return in;
}

// 2026-12-15, the owner's second test (13:45-13:47): "up/down, out, in", and it did not work.
void TestOwnerKanashibari() {
    // The measures: the owner's fingertips point up at the stance, so the world pitch is there,
    // and the sign angle's + is the fingertips forward.
    {
        const float forward[3] = {0.0f, 0.0f, -1.0f}, right[3] = {1.0f, 0.0f, 0.0f};
        float q0[4], q[4], pitch = 0.0f;
        OwnerBase(1, q0);
        const float r[3] = {1.0f, 0.0f, 0.0f};
        WorldTurn(r, -60.0f, q0, q);  // about right by -60: the top goes forward
        Check("finger pitch: the owner's hand tipped forward 60 in the world",
              hs::FingerPitch(q0, q, forward, right, &pitch) && Near(pitch, 60.0f, 1.0f));
        float angle = 0.0f, swing = 0.0f;
        hs::Angle(q0, q, &angle, &swing);
        Check("finger pitch: the twist reads it forward too", angle > 30.0f);
        float b0[4];
        Base(1, b0);  // the selftest's sideways base: no pitch
        Check("finger pitch: fingertips not up at the stance: none", !hs::FingerPitch(b0, b0, forward, right, &pitch));
    }
    bool forming = false;
    Check("pair: +33 and -72 is L+R-", hs::OppositePair(33.0f, -72.0f, 5.0f, 50.0f, &forming) == 1 && forming);
    Check("pair: +28 and -52 is on its way", hs::OppositePair(28.0f, -52.0f, 7.0f, 42.0f, &forming) == 0 && !forming);
    Check("pair: +33 and -52 forms, too little", hs::OppositePair(33.0f, -52.0f, 7.0f, 42.0f, &forming) == 0 && forming);
    Check("pair: the same way is none", hs::OppositePair(60.0f, 70.0f, 0.0f, 0.0f, &forming) == 0 && !forming);
    Check("pair: too much swing is none", hs::OppositePair(60.0f, -70.0f, 85.0f, 0.0f, &forming) == 0);
    Check("pair: L-R+ is -1", hs::OppositePair(-40.0f, 80.0f, 0.0f, 0.0f, &forming) == -1);
    Check("whole tip: the bigger pitch the same way", Near(hs::WholeTip(-72.0f, true, -85.0f), -85.0f) &&
                                                         Near(hs::WholeTip(-72.0f, true, 85.0f), -72.0f) &&
                                                         Near(hs::WholeTip(-72.0f, false, -85.0f), -72.0f) &&
                                                         Near(hs::WholeTip(-72.0f, true, -60.0f), -72.0f));
    // The replay: the probe lines of 13:46:22.446-22.885, each held ~0.11 s, then out and in.
    {
        hs::Recognizer r = Now();
        bool in = false;
        hs::Input clap = OwnerClap();
        clap.dt = kFrame;
        for (int i = 0; i < 40 && !in; ++i) in = r.Update(clap).entered;
        Check("owner: into the stance", in && r.state() == hs::State::Stance);
        Seen s1 = Run(&r, OwnerSign(27.9f, 6.9f, -51.7f, 42.4f), 0.11f);
        Seen s2 = Run(&r, OwnerSign(33.2f, 4.3f, -72.2f, 50.6f), 0.11f);
        Seen s3 = Run(&r, OwnerSign(33.4f, 5.6f, -63.9f, 50.7f), 0.11f);
        Seen s4 = Run(&r, OwnerSign(5.4f, 16.8f, 6.7f, 9.6f), 0.11f);
        const bool pair = s2.last.pair || s3.last.pair || s4.last.pair || s3.accepted || s4.accepted;
        Check("owner: +33 / -72 (swing 50) is L+90R-90, not Kemuri",
              s1.accepted == 0 && s1.cast < 0 && s2.cast < 0 && s3.cast < 0 && s4.cast < 0 && pair &&
                  r.chain().size() == 1 && r.chain()[0] == (hs::Sign{1, -1}));
        Seen o = Run(&r, OwnerTip(85.0f), 0.3f);
        Seen i = Run(&r, OwnerTip(-80.0f), 0.3f);
        Check("owner: then out and in cast Kanashibari", o.lastN == 2 && Id(r, i.cast) == "kanashibari");
    }
    {
        // After L+90R-90 no angle sign is taken: the owner's log made Kemuri's R-90, Genjutsu's
        // L+90R+90 and Chi-Homura's L+90 on the way. None is taken, and the tips still cast.
        hs::Recognizer r = Now();
        hs::Input clap = OwnerClap();
        clap.dt = kFrame;
        for (int i = 0; i < 40; ++i) r.Update(clap);
        Run(&r, OwnerSign(80.0f, 0.0f, -80.0f, 0.0f), 0.3f);
        bool cast = false, tip = false;
        for (const hs::Input& way : {OwnerSign(0.0f, 0.0f, -80.0f, 0.0f), OwnerSign(80.0f, 0.0f, 80.0f, 0.0f),
                                     OwnerSign(80.0f, 0.0f, 0.0f, 0.0f), OwnerSign(-80.0f, 0.0f, 80.0f, 0.0f)}) {
            Seen w = Run(&r, way, 0.4f);
            cast = cast || w.cast >= 0;
            tip = tip || w.accepted > 0;
        }
        Check("lock: no angle sign on the way to the tips", !cast && !tip && r.chain().size() == 1 &&
                                                               r.state() == hs::State::Stance);
        Run(&r, OwnerTip(85.0f), 0.3f);
        Seen i = Run(&r, OwnerTip(-80.0f), 0.3f);
        Check("lock: and it casts", Id(r, i.cast) == "kanashibari");
    }
    {
        // The right hand alone back is still Kemuri; with the left 35 forward at once, the pair.
        hs::Recognizer r = Now();
        Enter(&r);
        Seen k = Run(&r, Sign(Clap(), 10.0f, -80.0f), 0.3f);
        Check("pair: the right back, the left 10: Kemuri", Id(r, k.cast) == "kemuri");
        hs::Recognizer r2 = Now();
        Enter(&r2);
        Seen p = Run(&r2, Sign(Clap(), 35.0f, -80.0f), 0.3f);
        Check("pair: the right back, the left 35 forward: L+90R-90, nothing cast",
              p.cast < 0 && r2.chain().size() == 1 && r2.chain()[0] == (hs::Sign{1, -1})); 
        hs::Recognizer r3 = Now();
        Enter(&r3);
        Seen d = Run(&r3, Sign(Clap(), -40.0f, 75.0f), 0.3f);
        Check("pair: the left 40 back, the right 75 forward: the Spirit Dog", Id(r3, d.cast) == "spirit_dog");
    }
}

// 2026-12-15: the stance's let-go grace (kLetGoGraceS).
void TestGrace() {
    {
        hs::Recognizer r = Now();
        Enter(&r);
        hs::Input one = Clap();
        one.hands.grip[0] = one.hands.trigger[0] = 0.0f;
        Seen s = Run(&r, one, 1.0f);
        Check("grace: one hand let go never ends it", s.cancelled == hs::Cancel::None && r.state() == hs::State::Stance);
        Seen k = Run(&r, Sign(one, 0.0f, -80.0f), 0.3f);
        Check("grace: and a sign still casts", Id(r, k.cast) == "kemuri");
    }
    {
        hs::Recognizer r = Now();
        Enter(&r);
        Run(&r, Sign(Clap(), 80.0f, -80.0f), 0.3f);
        Seen g = Run(&r, Let(Clap()), 0.25f);
        Check("grace: both let go 0.25 s keeps the stance and the chain",
              g.cancelled == hs::Cancel::None && g.last.graceGrip && r.chain().size() == 1);
        Seen o = Run(&r, Tipped2(Clap(), 85.0f, 0.15f), 0.3f);
        Seen i = Run(&r, Tipped2(Clap(), -80.0f, 0.08f), 0.3f);
        Check("grace: then the tips cast", o.lastN == 2 && Id(r, i.cast) == "kanashibari");
    }
    {
        hs::Recognizer r = Now();
        Enter(&r);
        Seen g = Run(&r, Let(Clap()), 0.5f);
        Check("grace: both let go 0.5 s ends it", g.cancelled == hs::Cancel::Grip && r.state() != hs::State::Stance);
    }
}

// --- The onryō's arts (docs/JUTSU-TREE.md 2.1, 5; 2026-12-17) -----------------------------------

// The hands at a chain's sign word ("L-90R+90"), 80 degrees each.
hs::Input At(const std::string& word) {
    hs::Sign sign;
    hs::ParseSign(word, &sign, 90.0f);
    return Sign(Clap(), 80.0f * static_cast<float>(sign.l), 80.0f * static_cast<float>(sign.r));
}

// A chain made as the hands pose it: each sign `holdS`, the clasp `claspS` between. What it cast
// ("" nothing within `afterS` after the last sign).
std::string Make(hs::Recognizer* r, const jutsu::Registry& arts, const std::string& chain, float holdS, float claspS,
                 float afterS = 0.0f) {
    Run(r, Let(Clap()), 0.5f);
    if (!Enter(r)) return "no stance";
    const std::vector<std::string> words = hs::Words(chain);
    for (size_t i = 0; i < words.size(); ++i) {
        Seen s;
        if (words[i] == "out" || words[i] == "in") {
            s = Run(r, Tipped2(Clap(), words[i] == "out" ? 85.0f : -80.0f, 0.1f), holdS);
        } else {
            s = Run(r, At(words[i]), holdS);
        }
        if (s.cast >= 0) return Id(*r, s.cast, arts) + (i + 1 < words.size() ? " too soon" : "");
        if (i + 1 < words.size()) Run(r, Clap(), claspS);
    }
    const Seen s = Run(r, Clap(), afterS);
    return Id(*r, s.cast, arts);
}

void TestArts() {
    // Every art registered: the shipped table as it is, and every chain casts its own art.
    const jutsu::Registry full = testarts::Full();
    const hs::Config shipped = hs::Parse(true, hs::kBetaTable);
    {
        const hs::Config all = jutsu::ActiveTable(shipped, full);
        bool same = all.spells.size() == shipped.spells.size();
        for (size_t i = 0; same && i < all.spells.size(); ++i) {
            same = all.spells[i].id == shipped.spells[i].id && hs::SameSigns(all.spells[i].signs, shipped.spells[i].signs);
        }
        Check("arts: all registered, the table is the shipped one", same && hs::Collisions(all) == 0);
    }
    for (const jutsu::SpellInfo& row : jutsu::kSpellTable) {
        hs::Recognizer r = Shipped(full);
        Check((std::string("arts: its chain casts ") + row.id).c_str(), Make(&r, full, row.signs2h, 0.2f, 0.15f) == row.id);
        // The hands that never rest at the clasp (the owner's cross it in 0.06 s): held a little longer.
        hs::Recognizer quick = Shipped(full);
        Check((std::string("arts: the hands through the clasp in 0.06 s, the art held 0.3 s: ") + row.id).c_str(),
              Make(&quick, full, row.signs2h, 0.3f, 0.06f) == row.id);
    }
    // The settle: one hand first out of the school's sign is no art (the left back first from
    // L-90R+90 leaves R+90, Kagefumi's), however long.
    {
        hs::Recognizer r = Shipped(full);
        Enter(&r);
        Run(&r, At("L-90R+90"), 0.2f);
        Seen s = Run(&r, At("R+90"), 0.6f);
        Check("settle: what is left of the school's sign is no art", s.cast < 0 && s.accepted == 0);
        s = Run(&r, Clap(), 0.15f);
        s = Run(&r, At("R+90"), 0.2f);
        Check("settle: after the clasp it is", Id(r, s.cast, full) == "kagefumi");
    }
    // ... and a sign passed on the way to the art, under hold + settle, is none either.
    {
        hs::Recognizer r = Shipped(full);
        Enter(&r);
        Run(&r, At("R-90"), 0.2f);
        Run(&r, Clap(), 0.03f);
        Seen s = Run(&r, At("L+90"), 0.2f);
        const bool held = s.cast < 0 && s.last.settleWait == false && s.accepted == 0;
        s = Run(&r, At("L+90"), 0.08f);
        Check("settle: no clasp: the art counts at hold + settle", held && Id(r, s.cast, full) == "gofu");
        hs::Recognizer rested = Shipped(full);
        Enter(&rested);
        Run(&rested, At("R-90"), 0.2f);
        Run(&rested, Clap(), 0.13f);
        s = Run(&rested, At("L+90"), 0.17f);
        Check("settle: the clasp rested: at the hold alone", Id(rested, s.cast, full) == "gofu");
    }
    // A chain with one way on needs no clasp (nothing to mistake): Urami's, and a player's own.
    Check("settle: only where the next sign decides", hs::Ambiguous(shipped, {hs::Sign{0, -1}}) &&
                                                          !hs::Ambiguous(shipped, {hs::Sign{-1, -1}}) &&
                                                          !hs::Ambiguous(shipped, {hs::Sign{0, 1}}));
    // The same-way pair: the left hand 0.2 s before the right on the way to both back is no guide.
    {
        hs::Recognizer r = Shipped(full);
        Enter(&r);
        bool none = true;
        for (float right = -30.0f; right >= -58.0f; right -= 1.5f) {  // 1.5 deg a frame: 0.21 s
            none = none && Run(&r, Sign(Clap(), -80.0f, right), kFrame).cast < 0;
        }
        Seen s = Run(&r, At("L-90R-90"), 0.2f);
        Check("same way: the left first on the way to both back is no guide", none && s.cast < 0 && r.chain().size() == 1 &&
                                                                                   r.chain()[0] == (hs::Sign{-1, -1}));
        // ... but a guide made with the right hand resting a little back too opens as before.
        hs::Recognizer g = Shipped(full);
        Enter(&g);
        Seen a = Run(&g, Sign(Clap(), -80.0f, -40.0f), 0.14f);
        Seen b = Run(&g, Sign(Clap(), -80.0f, -40.0f), 0.04f);
        Check("same way: the guide with the right resting 40 back opens at the hold", a.cast < 0 && Id(g, b.cast, full) == "guide");
    }
}

// Nothing players have today is lost: at every stage of the merge each of the eight spells is cast by
// its present sign (the Legends copies' table), until the art that takes its place is registered; and
// every registered art has a sign that casts it.
void TestStages() {
    struct Stage {
        const char* name;
        jutsu::Registry arts;
    };
    const Stage stages[] = {
        {"today", testarts::Today()},
        {"A5 (urami, sumigakure)", testarts::With({"urami", "sumigakure"})},
        {"A5, A2", testarts::With({"urami", "sumigakure", "gofu", "hitodama"})},
        {"A2 alone", testarts::With({"gofu", "hitodama"})},
        {"A4 alone", testarts::With({"ikazuchi"})},
        {"A3 alone", testarts::With({"onibi", "tsukumo"})},
        {"A5, A2, A4", testarts::With({"urami", "sumigakure", "gofu", "hitodama", "ikazuchi"})},
        {"all of wave A", testarts::With({"urami", "sumigakure", "gofu", "hitodama", "ikazuchi", "onibi", "tsukumo"})},
    };
    const hs::Config legends = hs::Parse(true, hs::kBetaLegends);
    const hs::Config shipped = hs::Parse(true, hs::kBetaTable);
    for (const Stage& stage : stages) {
        const std::string at = std::string("stage ") + stage.name + ": ";
        const hs::Config now = jutsu::ActiveTable(shipped, stage.arts);
        for (const hs::Spell& spell : legends.spells) {
            jutsu::Spell s = jutsu::Spell::Count;
            jutsu::SpellOfId(spell.effect, &s);
            if (jutsu::OldOf(s) && !jutsu::StandsFor(stage.arts, s)) continue;  // its art has come
            const std::string chain = jutsu::ChainOf(legends, s);
            hs::Recognizer r;
            r.SetConfig(now);
            Check((at + spell.id + " by its present sign").c_str(),
                  Make(&r, stage.arts, chain, 0.2f, 0.15f, 1.7f) == spell.id);
            // ... and when the hands let go after it, as they do today.
            hs::Recognizer l;
            l.SetConfig(now);
            Enter(&l);
            std::string got;
            for (const std::string& word : hs::Words(chain)) {
                const hs::Input in = word == "out" || word == "in" ? Tipped2(Clap(), word == "out" ? 85.0f : -80.0f, 0.1f)
                                                                   : At(word);
                const Seen seen = Run(&l, in, 0.2f);
                if (seen.cast >= 0) got = Id(l, seen.cast, stage.arts);
                if (got.empty()) Run(&l, Clap(), 0.15f);
            }
            if (got.empty()) got = Id(l, Run(&l, Let(Clap()), 0.6f).cast, stage.arts);
            Check((at + spell.id + ", and let go").c_str(), got == spell.id);
        }
        for (int i = 0; i < jutsu::kSpells; ++i) {
            const jutsu::Spell s = static_cast<jutsu::Spell>(i);
            if (!stage.arts.Of(s) || jutsu::StandsFor(stage.arts, s)) continue;
            const std::string chain = jutsu::ChainOf(now, s);
            hs::Recognizer r;
            r.SetConfig(now);
            Check((at + jutsu::SpellId(s) + " has a sign that casts it").c_str(),
                  !chain.empty() && Make(&r, stage.arts, chain, 0.2f, 0.15f, 1.7f) == jutsu::SpellId(s));
        }
    }
    {
        // Today's table is the Legends copies', sign for sign: no new sign in anyone's way.
        const hs::Config now = jutsu::ActiveTable(shipped, testarts::Today());
        bool same = now.spells.size() == legends.spells.size();
        for (const hs::Spell& spell : legends.spells) {
            jutsu::Spell s = jutsu::Spell::Count;
            same = same && jutsu::SpellOfId(spell.effect, &s) && jutsu::ChainOf(now, s) == jutsu::ChainOf(legends, s);
        }
        Check("today: the table is v0.3.5's, sign for sign", same && hs::Collisions(now) == 0);
        const jutsu::SignsNow signs = jutsu::ActiveSigns(testarts::Today());
        Check("today: what waits, for the log",
              signs.old == "urami as chi_homura, ikazuchi as hachiman, tsukumo as spirit_dog, sumigakure as kemuri" &&
                  signs.left == "gofu, hitodama, onibi, kagefumi, reigan, nukegara, shijima");
    }
    {
        // Urami before Ikazuchi: both back then both forward is still Hachiman's Fury, so Urami keeps
        // Chi-Homura's sign until Ikazuchi comes.
        const jutsu::Registry a5 = testarts::With({"urami", "sumigakure"});
        Check("stage A5: Urami keeps Chi-Homura's sign",
              jutsu::ChainOf(jutsu::ActiveTable(shipped, a5), jutsu::Spell::Urami) == "L+90" &&
                  jutsu::ChainOf(jutsu::ActiveTable(shipped, testarts::With({"urami", "ikazuchi"})), jutsu::Spell::Urami) ==
                      "L-90R-90 L+90R+90");
    }
    {
        // A player's own table is never touched: its old ids cast the art that took their place, by the
        // player's own signs, whatever is registered.
        const std::string own = "step 90\nhold 0.2\nspell chi_homura R-90\nspell kemuri L+90\nspell hachiman L-90R-90\n"
                                "spell dog as spirit_dog L+90R+90 R+90\n";
        bool migrated = true;
        Check("own table: not migrated", hs::Migrated(own, &migrated) == own && !migrated);
        const hs::Config c = hs::Parse(true, own);
        Check("own table: not the shipped one", !jutsu::IsShippedTable(c));
        for (const jutsu::Registry& arts : {testarts::Today(), testarts::Full()}) {
            const hs::Config now = jutsu::ActiveTable(c, arts);
            Check("own table: kept", now.spells.size() == 4 && jutsu::ChainOf(now, jutsu::Spell::Urami) == "R-90" &&
                                         jutsu::ChainOf(now, jutsu::Spell::Sumigakure) == "L+90" &&
                                         jutsu::ChainOf(now, jutsu::Spell::Ikazuchi) == "L-90R-90" &&
                                         jutsu::ChainOf(now, jutsu::Spell::Tsukumo) == "L+90R+90 R+90");
            hs::Recognizer r;
            r.SetConfig(now);
            const bool old = arts.Of(jutsu::Spell::Urami)->interim;
            Check("own table: its sign casts", Make(&r, arts, "R-90", 0.3f, 0.1f) == (old ? "chi_homura" : "urami"));
        }
        const jutsu::TableCheck check = jutsu::CheckTable(c);
        Check("own table: the log says the old ids",
              check.old == "chi_homura as urami, kemuri as sumigakure, hachiman as ikazuchi, spirit_dog as tsukumo");
        // The shipped spells with the player's settings are the shipped table still.
        std::string tuned = hs::kBetaLegends;
        tuned.replace(tuned.find("hold 0.15"), 9, "hold 0.25");
        const hs::Config t = hs::Parse(true, hs::Migrated(tuned, &migrated));
        Check("tuned table: today's signs, the player's hold",
              migrated && Near(t.hold, 0.25f) && jutsu::IsShippedTable(t) &&
                  jutsu::ChainOf(jutsu::ActiveTable(t, testarts::Today()), jutsu::Spell::Urami) == "L+90");
    }
}

// --- The owner's signs, replayed (owner_signs.h) -----------------------------------------------

// A sample as the two controllers' turns: the angles from the owner's base (OwnerSign), or the tips
// (the world turn WorldTip measures: side about the head's forward, forward about its right).
hs::Input SampleInput(const ownersigns::Sample& s) {
    if (s.kind == 'A') return OwnerSign(s.v[0], s.v[1], s.v[2], s.v[3]);
    hs::Input in = OwnerClap();
    for (int side = 0; side < 2; ++side) {
        const float sd = s.v[side * 2], fwd = s.v[side * 2 + 1];
        const float r[3] = {-fwd, 0.0f, -sd};  // right (1,0,0) by -fwd, forward (0,0,-1) by sd
        const float n = std::sqrt(r[0] * r[0] + r[2] * r[2]);
        if (n < 0.01f) continue;
        const float axis[3] = {r[0] / n, 0.0f, r[2] / n};
        float base[4];
        OwnerBase(side, base);
        WorldTurn(axis, n, base, in.turn[side]);
    }
    return in;
}

struct Replayed {
    std::string cast;
    int ms = -1;
    int settleWaits = 0;
};

Replayed Replay(hs::Recognizer* r, const ownersigns::Stance& t, const jutsu::Registry& arts) {
    Replayed out;
    hs::Input clap = OwnerClap();
    clap.dt = kFrame;
    for (int i = 0; i < 60 && r->state() != hs::State::Stance; ++i) r->Update(clap);
    // The last sample held a moment (the log's 0.1 s steps): to the cast and 100 ms more.
    const int last = (t.castMs > t.samples[t.count - 1].ms ? t.castMs : t.samples[t.count - 1].ms) + 100;
    int k = 0;
    for (float at = 0.0f; at <= static_cast<float>(last); at += 1000.0f * kFrame) {
        while (k + 1 < t.count && static_cast<float>(t.samples[k + 1].ms) <= at) ++k;
        const ownersigns::Sample& a = t.samples[k];
        const ownersigns::Sample& b = t.samples[k + 1 < t.count ? k + 1 : k];
        const float span = static_cast<float>(b.ms - a.ms);
        const float f = span > 0.0f ? std::fmin(1.0f, (at - static_cast<float>(a.ms)) / span) : 0.0f;
        const hs::Input x = SampleInput(a), y = SampleInput(b);
        hs::Input in = x;
        for (int side = 0; side < 2; ++side) {  // from one sample to the next, the short way
            float dot = 0.0f;
            for (int i = 0; i < 4; ++i) dot += x.turn[side][i] * y.turn[side][i];
            for (int i = 0; i < 4; ++i) {
                in.turn[side][i] = (1.0f - f) * x.turn[side][i] + f * (dot < 0.0f ? -1.0f : 1.0f) * y.turn[side][i];
            }
            hs::Normalized(in.turn[side], in.turn[side]);
        }
        in.hands.trigger[0] = in.hands.trigger[1] = a.triggers ? 1.0f : 0.0f;
        in.dt = kFrame;
        const hs::Output o = r->Update(in);
        out.settleWaits += o.settleWait ? 1 : 0;
        if (o.cast >= 0) {
            out.cast = Id(*r, o.cast, arts);
            out.ms = static_cast<int>(at);
            return out;
        }
    }
    return out;
}

void TestOwnerReplay() {
    const jutsu::Registry today = testarts::Today();
    for (const ownersigns::Stance& t : ownersigns::kStances) {
        hs::Recognizer now = Now();
        const Replayed a = Replay(&now, t, today);
        std::printf("  owner %s: the log cast %s at %d ms; now %s at %d ms (%d settle waits)\n", t.when,
                    *t.cast ? t.cast : "nothing", t.castMs, a.cast.empty() ? "nothing" : a.cast.c_str(), a.ms, a.settleWaits);
        Check((std::string("owner: ") + t.when + ": the same cast as in the log").c_str(), a.cast == t.cast);
        if (*t.cast) {
            Check((std::string("owner: ") + t.when + ": within 60 ms of it").c_str(), std::abs(a.ms - t.castMs) <= 60);
        }
        Check((std::string("owner: ") + t.when + ": the settle never holds today's signs").c_str(), a.settleWaits == 0);
        // And the same frame with no settle at all.
        hs::Config bare = now.config();
        bare.settle = 0.0f;
        hs::Recognizer none;
        none.SetConfig(bare);
        const Replayed b = Replay(&none, t, today);
        Check((std::string("owner: ") + t.when + ": as with settle 0").c_str(), b.cast == a.cast && b.ms == a.ms);
    }
    // The owner's Hachiman chain is Urami's once every art is registered: the same hands cast it.
    const jutsu::Registry full = testarts::Full();
    for (const ownersigns::Stance& t : ownersigns::kStances) {
        if (std::string(t.cast) != "hachiman") continue;
        hs::Recognizer r = Shipped(full);
        const Replayed a = Replay(&r, t, full);
        Check("owner: the same hands cast Urami with every art registered", a.cast == "urami" && std::abs(a.ms - t.castMs) <= 60);
    }
}

}  // namespace

int main() {
    TestOwnerKanashibari();
    TestGrace();
    TestSignText();
    TestTable();
    TestAngle();
    TestQuantize();
    TestEntry();
    TestGhostHost();
    TestChains();
    TestCancels();
    TestAxesText();
    TestAxesTable();
    TestAxesRecognizer();
    TestNoSignAndMenuTap();
    TestBetaTable();
    TestTips();
    TestArts();
    TestStages();
    TestOwnerReplay();
    std::printf("hand_signs_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
