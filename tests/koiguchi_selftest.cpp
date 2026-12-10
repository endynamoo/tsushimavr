// The koiguchi's golden test (docs/KOIGUCHI.md): L3 with the left grip on the scabbard pushes
// the hilt up a few cm (the slide-up, verified in the headset 2026-12-07). The owner, 2026-12-10:
// "sometimes we make a change and this animation breaks ... it needs its own system". This pins
// it frame by frame, end to end: the L3 route (ThumbPress.h), the kick (Mushin's one-image
// push), the Koiguchi machine (Koiguchi.h) and the draw that shows it (NativeDraw.h).
//
//   build\bin\koiguchi_selftest.exe            check against tests/golden/koiguchi.txt
//   build\bin\koiguchi_selftest.exe --write    rewrite the golden file (an intended change only:
//                                              say why in the commit, and test it in the headset)
//
// The golden file was written from the draw machine as it was before the koiguchi left it
// (59897539), and every scenario's frames must match it to 4 decimals. The checks after it say
// in words what the numbers mean, so a change that breaks one names what broke.

#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "game/Koiguchi.h"
#include "game/NativeDraw.h"
#include "game/ThumbPress.h"

using namespace tsv::nativedraw;
namespace weapon = tsv::weapon;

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

bool Near(float a, float b, float tolerance = 0.01f) { return std::fabs(a - b) <= tolerance; }

void Joint(float x, float y, float z, float out[16]) {
    const float m[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, x, y, z, 1};
    std::memcpy(out, m, sizeof(m));
}

const char* StateName(State s) {
    switch (s) {
        case State::Unknown: return "UNKNOWN";
        case State::Stored: return "STORED";
        case State::Drawing: return "DRAWING";
        case State::Sliding: return "SLIDING";
        case State::Held: return "HELD";
        case State::Dropped: return "DROPPED";
        case State::Sheathed: return "SHEATHED";
    }
    return "?";
}

std::vector<std::string> g_trace;  // every frame of every scenario

// The player, as CameraProbe's DriveDraw feeds the draw: L3 goes through the one arbitration
// point (RouteL3, the scabbard held as the last image had it); a kick (Mushin's) waits until it
// is taken, as MushinGame.h's TakeKickPush, through koiguchi::Ask.
struct Player {
    SwordDraw draw;
    SwordDraw::Input in;
    SwordDraw::Output out;
    const char* scenario = "";
    int frame = 0;
    bool record = false;
    bool l3 = false;        // the left stick is clicked
    bool kick = false;      // Mushin's kick push, until it is taken
    weapon::WeaponClass cls = weapon::kKatanaClass;
    int drawPresses = 0;

    Player() {
        in.now = 100000;
        in.dt = 1.0f / 72.0f;
        in.drawn = 0;
        in.valid[0] = in.valid[1] = true;
        for (int side = 0; side < 2; ++side) {
            for (int i = 0; i < 3; ++i) {
                in.at[side][i] = kGrab[side][i];
            }
        }
        Run(50);
    }

    void Start(const char* name) {
        scenario = name;
        frame = 0;
        record = true;
    }

    void Once() {
        in.now += 14;
        Joint(in.at[0][0], in.at[0][1], in.at[0][2], in.leftHand);
        weapon::L3Claims claims;
        claims.down = l3;
        claims.weapon = cls;
        claims.scabbardHeld = out.hold[0];
        in.thumb = tsv::koiguchi::Pressed(tsv::koiguchi::Ask(
            weapon::RouteL3(claims).slideUp, [this] {
                const bool k = kick;
                kick = false;
                return k;
            }));
        const SwordDraw::Output before = out;
        out = draw.Update(in);
        drawPresses += out.pressDraw && !before.pressDraw ? 1 : 0;
        if (out.pressDraw) {
            in.drawn = 1;
        }
        if (record) {
            char line[256];
            std::snprintf(line, sizeof(line),
                          "%s %d %s travel=%.4f lift=%.4f up=%.4f pushed=%d hold=%d%d pull=%.4f "
                          "press=%d",
                          scenario, frame, StateName(out.state), out.travel, out.lift,
                          out.thumbUp, out.pushed ? 1 : 0, out.hold[0] ? 1 : 0,
                          out.hold[1] ? 1 : 0, std::isfinite(out.pull) ? out.pull : -1.0f,
                          out.pressDraw ? 1 : 0);
            g_trace.emplace_back(line);
        }
        ++frame;
    }

    void Run(int ms) {
        for (int t = 0; t < ms; t += 14) {
            Once();
        }
    }

    // The right hand along the scabbard (out of it is positive), over `ms`.
    void Along(float cm, int ms) {
        const int steps = ms / 14 > 0 ? ms / 14 : 1;
        for (int i = 0; i < steps; ++i) {
            for (int k = 0; k < 3; ++k) {
                in.at[1][k] -= out.scabbard[8 + k] * cm / steps;
            }
            Once();
        }
    }

    // The right hand takes the raised hilt where it is.
    void TakeHilt() {
        ToModel(kGrab[1], out.sword, in.at[1]);
        in.grip[1] = true;
    }
};

// How long (ms) from the press until the hilt is this far up, and how far after `ms`.
int MsTo(Player* p, float cm, int most) {
    for (int t = 0; t <= most; t += 14) {
        if (p->out.travel >= cm) {
            return t;
        }
        p->Once();
    }
    return -1;
}

// 1. L3 held with the scabbard held: up 4 cm, eased, for as long as it is clicked; let go, down.
void ScenarioHold() {
    Player p;
    p.in.grip[0] = true;
    p.Run(300);
    p.Start("hold");
    p.l3 = true;
    p.Once();
    Check("hold: the press frame reports the push, 4 cm",
          p.out.pushed && p.out.lift == kThumb && kThumb == 4.0f);
    const float first = p.out.travel;
    Check("hold: the first image is the eased start, not a jump", first > 0.0f && first < 1.0f);
    Check("hold: eased over kEaseTime (0.08 s)",
          Near(first, kThumb * (1.0f - std::exp(-p.in.dt / tsv::koiguchi::kEaseTime)), 1.0e-4f));
    const int to95 = MsTo(&p, 0.95f * kThumb, 1000);
    Check("hold: 95% up within 0.25 s (0.08 s easing)", to95 > 0 && to95 <= 250);
    p.Run(1000);
    Check("hold: held up 4 cm while clicked", Near(p.out.travel, kThumb, 0.01f) &&
                                                  p.out.lift == kThumb && p.out.thumbUp > 0.99f &&
                                                  p.out.state == State::Stored && !p.out.pushed);
    Check("hold: never a draw", p.drawPresses == 0);
    p.l3 = false;
    p.Once();
    Check("hold: let go (held >= kThumbShowMs), the lift ends at once", p.out.lift == 0.0f);
    p.Run(600);
    Check("hold: eased back down", p.out.travel == 0.0f && p.out.thumbUp == 0.0f);
}

// 2. A tap (one image of L3): shown at least kThumbShowMs, then down.
void ScenarioTap() {
    Player p;
    p.in.grip[0] = true;
    p.Run(300);
    p.Start("tap");
    p.l3 = true;
    p.Once();
    p.l3 = false;
    int shown = 14;
    while (p.out.lift > 0.0f && shown < 2000) {
        p.Once();
        shown += 14;
    }
    Check("tap: shown for kThumbShowMs (250 ms) and no longer",
          shown >= static_cast<int>(kThumbShowMs) && shown <= static_cast<int>(kThumbShowMs) + 28);
    p.Run(600);
    Check("tap: and back down", p.out.travel == 0.0f);
}

// 3. Mushin's kick: one image's push, no L3; the same as a tap.
void ScenarioKick() {
    Player p;
    p.in.grip[0] = true;
    p.Run(300);
    p.Start("kick");
    p.kick = true;
    p.Once();
    Check("kick: pushes the hilt up", p.out.pushed && p.out.lift == kThumb);
    p.Run(150);
    Check("kick: up while shown", p.out.lift == kThumb && p.out.travel > 0.75f * kThumb);
    p.Run(800);
    Check("kick: then down, never drawn", p.out.travel == 0.0f && p.drawPresses == 0);
    // And without the scabbard held, a kick does nothing.
    p.in.grip[0] = false;
    p.Run(100);
    p.kick = true;
    p.Once();
    Check("kick: not without the scabbard held", !p.out.pushed && p.out.lift == 0.0f);
}

// 4. The tanto's class has no slide-up: L3 with the scabbard held raises nothing.
void ScenarioTanto() {
    Player p;
    p.cls = weapon::kTantoClass;
    p.in.grip[0] = true;
    p.Run(300);
    p.Start("tanto");
    p.l3 = true;
    p.Run(600);
    Check("tanto: no slide-up", !p.out.pushed && p.out.lift == 0.0f && p.out.travel == 0.0f);
}

// 5. Without the scabbard held, nothing; taking it while L3 is still down, nothing either (the
// press edge was spent).
void ScenarioNoScabbard() {
    Player p;
    p.Start("noscabbard");
    p.l3 = true;
    p.Run(300);
    Check("no scabbard: nothing", !p.out.pushed && p.out.lift == 0.0f && p.out.travel == 0.0f);
    p.in.grip[0] = true;
    p.Run(300);
    Check("no scabbard: a grip after the press does not raise it",
          p.out.hold[0] && p.out.lift == 0.0f && p.out.travel == 0.0f);
    p.l3 = false;
    p.Once();
    p.l3 = true;
    p.Once();
    Check("no scabbard: the next press does", p.out.pushed && p.out.lift == kThumb);
}

// 6. Raised, then the right hand draws: it frees at kFreeThumb (43 cm), not kFree (52).
void ScenarioDraw() {
    Player p;
    p.in.anchors = true;
    p.in.grip[0] = true;
    p.Run(300);
    p.Start("draw");
    p.l3 = true;
    p.Run(500);
    p.TakeHilt();
    p.Run(100);
    p.l3 = false;
    p.Run(50);
    Check("draw: the right hand holds it up", p.out.hold[1] && Near(p.out.travel, kThumb, 0.1f));
    float freedAt = -1.0f;
    for (int i = 0; i < 80 && freedAt < 0.0f; ++i) {
        p.Along(1.0f, 14);
        if (p.out.state == State::Held) {
            freedAt = p.out.pull;
        }
    }
    Check("draw: freed early, at the thumb's 50% (43 cm), not 60%",
          freedAt >= kFreeThumb && freedAt < kFreeThumb + 2.0f);
    Check("draw: one draw press", p.drawPresses == 1);
}

// 7. Raised, the right hand pushes it back down (anchors), and lets go: put away, never drawn.
void ScenarioPushDown() {
    Player p;
    p.in.anchors = true;
    p.in.grip[0] = true;
    p.Run(300);
    p.Start("pushdown");
    p.l3 = true;
    p.Run(500);
    p.TakeHilt();
    p.Run(100);
    p.l3 = false;
    p.Run(50);
    p.Along(-1.5f, 100);
    p.Run(200);
    Check("push down: not for a small push", Near(p.out.travel, kThumb, 0.1f));
    p.Along(-12.0f, 350);
    p.Run(200);
    Check("push down: all the way in, the thumb let go",
          p.out.travel < 0.1f && p.out.thumbUp == 0.0f && p.out.lift == 0.0f);
    p.in.grip[1] = false;
    p.Run(600);
    Check("push down: put away, never drawn",
          p.out.state == State::Stored && p.drawPresses == 0);
}

// 8. Shown sheathed (the game has it drawn): L3 raises it the same, and nothing else.
void ScenarioSheathed() {
    Player p;
    p.in.drawn = 1;
    p.Run(100);
    p.in.grip[0] = true;
    p.Run(300);
    p.Start("sheathed");
    p.l3 = true;
    p.Run(1000);
    Check("sheathed: up 4 cm, still sheathed",
          p.out.state == State::Sheathed && Near(p.out.travel, kThumb, 0.01f));
    p.in.grip[0] = false;  // let go of the scabbard: the thumb goes with it
    p.Once();
    Check("sheathed: let go of the scabbard, the lift ends", p.out.lift == 0.0f);
    p.Run(600);
    Check("sheathed: and it goes down", p.out.travel < 0.01f);
}

// 9. A standoff keeps it up after the click (its draw-cut), and lets it down when over.
void ScenarioStandoff() {
    Player p;
    p.in.grip[0] = true;
    p.Run(300);
    p.Start("standoff");
    p.in.standoff = true;
    p.l3 = true;
    p.Run(100);
    p.l3 = false;
    p.Run(1500);
    Check("standoff: kept up", Near(p.out.travel, kThumb, 0.01f));
    p.in.standoff = false;
    p.Run(800);
    Check("standoff: over, down", p.out.travel == 0.0f);
}

// 10. Pressed again while it eases down: back up from where it is, no jump.
void ScenarioAgain() {
    Player p;
    p.in.grip[0] = true;
    p.Run(300);
    p.Start("again");
    p.l3 = true;
    p.Run(400);
    p.l3 = false;
    p.Run(42);
    const float mid = p.out.travel;
    p.l3 = true;
    p.Once();
    Check("again: from where it was", p.out.pushed && std::fabs(p.out.travel - mid) < 1.0f);
    p.Run(400);
    Check("again: back up", Near(p.out.travel, kThumb, 0.01f));
}

// 11. Mushin: the kick is sent on the very L3 that starts it, while the slide-up already pushes.
// It waits, and is taken on the image L3 is let go: the request stays up one image longer.
void ScenarioMushin() {
    Player p;
    p.in.grip[0] = true;
    p.Run(300);
    p.Start("mushin");
    p.l3 = true;
    p.kick = true;
    p.Once();
    Check("mushin: one push", p.out.pushed && p.out.lift == kThumb);
    p.Run(500);
    Check("mushin: the kick waits while L3 pushes", p.kick);
    p.l3 = false;
    p.Once();
    Check("mushin: taken on the image L3 is let go, no second push",
          !p.kick && !p.out.pushed && p.out.lift == kThumb);
    p.Once();
    Check("mushin: and then down as after any click", p.out.lift == 0.0f);
    p.Run(600);
    Check("mushin: never drawn", p.out.travel == 0.0f && p.drawPresses == 0);
}

// The machine alone (Koiguchi.h), without the draw.
void TestMachine() {
    using tsv::koiguchi::Thumb;
    Check("machine: 4 cm, 250 ms, 2 cm slack, half the blade",
          tsv::koiguchi::kLift == 4.0f && tsv::koiguchi::kShowMs == 250 &&
              tsv::koiguchi::kPushFree == 2.0f && kFreeThumb == 43.0f && kFree > kFreeThumb);
    Thumb t;
    Check("machine: idle", !t.Up() && t.Floor() == 0.0f && !t.Loose());
    Check("machine: no edge without the scabbard", !t.Edge(true, false, true));
    Check("machine: no edge while still held", !t.Edge(true, true, true));
    t.Edge(false, true, true);
    Check("machine: no edge with the blade out", !t.Edge(true, true, false));
    t.Edge(false, true, true);
    const bool edge = t.Edge(true, true, true);
    Check("machine: the edge", edge);
    t.Step(edge, true, true, false, false, true, 1000);
    Check("machine: up 4 cm, loose", t.Up() && t.Floor() == 4.0f && t.Loose());
    t.Edge(false, true, true);
    t.Step(false, true, false, false, false, true, 1000 + 249);
    Check("machine: shown 250 ms after a let go", t.Up());
    t.Step(false, true, false, false, false, true, 1000 + 250);
    Check("machine: then down, still loose for this draw", !t.Up() && t.Loose());
    t.Seat(false, true, 0.4f);
    Check("machine: all the way in, not loose", !t.Loose());
    Check("machine: settles toward the floor", t.Settle(2.0f, 0.5f) == 1.0f);
    Check("machine: the guard shown",
          tsv::koiguchi::GuardUp(0.0f) == 0.0f && tsv::koiguchi::GuardUp(4.0f) == 1.0f &&
              tsv::koiguchi::GuardUp(2.0f) == 0.5f && tsv::koiguchi::GuardUp(12.0f) == 0.0f);
    bool taken = false;
    const auto r = tsv::koiguchi::Ask(true, [&] { return taken = true; });
    Check("machine: a kick is not taken while the slide-up pushes", !taken && r.slideUp && !r.kick);
    Check("machine: the tanto class never slides up",
          !weapon::kTantoClass.thumbSlideUp && weapon::kKatanaClass.thumbSlideUp);
}

std::string ReadSource(const char* path) {
    std::string text;
    if (FILE* f = std::fopen((std::string(TSUSHIMAVR_SOURCE_DIR) + "/" + path).c_str(), "rb")) {
        char buffer[4096];
        size_t n;
        while ((n = std::fread(buffer, 1, sizeof(buffer), f)) > 0) {
            text.append(buffer, n);
        }
        std::fclose(f);
    }
    return text;
}

// The decoupling itself: the draw keeps no state or rule of the thumb's (only Koiguchi.h does),
// and the caller sends the kick through the koiguchi's request.
void TestDecoupled() {
    const std::string draw = ReadSource("src/game/NativeDraw.h");
    bool none = !draw.empty();
    for (const char* token : {"thumbWas_", "thumbAt_", "thumb_ =", "thumb_ ||", "lift_ =",
                              "liftFrom_", "peak_", "loose_", "pushedIn_", "kThumbShowMs)"}) {
        if (draw.find(token) != std::string::npos) {
            std::printf("NativeDraw.h has the thumb's own `%s`: it belongs in Koiguchi.h\n", token);
            none = false;
        }
    }
    Check("decoupled: NativeDraw.h keeps none of the thumb's state", none);
    Check("decoupled: NativeDraw.h owns one koiguchi::Thumb",
          draw.find("koiguchi::Thumb koi_;") != std::string::npos);
    const std::string probe = ReadSource("src/game/CameraProbe.cpp");
    Check("decoupled: the kick goes through the koiguchi's request",
          probe.find("koiguchi::Pressed(koiguchi::Ask(in.thumb, mushin::TakeKickPush))") !=
                  std::string::npos &&
              probe.find("|| mushin::TakeKickPush()") == std::string::npos);
}

std::string GoldenPath() { return std::string(TSUSHIMAVR_SOURCE_DIR) + "/tests/golden/koiguchi.txt"; }

}  // namespace

int main(int argc, char** argv) {
    const bool write = argc > 1 && std::strcmp(argv[1], "--write") == 0;
    ScenarioHold();
    ScenarioTap();
    ScenarioKick();
    ScenarioTanto();
    ScenarioNoScabbard();
    ScenarioDraw();
    ScenarioPushDown();
    ScenarioSheathed();
    ScenarioStandoff();
    ScenarioAgain();
    ScenarioMushin();
    TestMachine();
    TestDecoupled();

    const std::string path = GoldenPath();
    if (write) {
        FILE* f = std::fopen(path.c_str(), "wb");
        if (!f) {
            std::printf("FAIL cannot write %s\n", path.c_str());
            return 1;
        }
        std::fprintf(f, "# koiguchi_selftest golden frames (docs/KOIGUCHI.md). Rewrite only for an\n"
                        "# intended change: koiguchi_selftest.exe --write\n");
        for (const std::string& line : g_trace) {
            std::fprintf(f, "%s\n", line.c_str());
        }
        std::fclose(f);
        std::printf("wrote %zu frames to %s\n", g_trace.size(), path.c_str());
    }
    std::vector<std::string> golden;
    if (FILE* f = std::fopen(path.c_str(), "rb")) {
        char line[512];
        while (std::fgets(line, sizeof(line), f)) {
            std::string s(line);
            while (!s.empty() && (s.back() == '\n' || s.back() == '\r')) {
                s.pop_back();
            }
            if (!s.empty() && s[0] != '#') {
                golden.push_back(s);
            }
        }
        std::fclose(f);
    }
    size_t differ = 0;
    for (size_t i = 0; i < g_trace.size() || i < golden.size(); ++i) {
        const std::string got = i < g_trace.size() ? g_trace[i] : "(none)";
        const std::string want = i < golden.size() ? golden[i] : "(none)";
        if (got != want) {
            if (differ < 5) {
                std::printf("golden frame %zu differs:\n  want %s\n  got  %s\n", i, want.c_str(),
                            got.c_str());
            }
            ++differ;
        }
    }
    Check("golden: every frame as today's verified slide-up", !golden.empty() && differ == 0);

    std::printf("koiguchi: %d checks, %d failures, %zu golden frames\n", g_checks, g_failures,
                g_trace.size());
    return g_failures == 0 ? 0 : 1;
}
