// Offline checks for placing Jin (src/game/PlaceJin.h, docs/PLACE-JIN.md): place.txt's spot
// (numbers, comments, separators, the yaw, bad text, the island's reach), the file watch (the
// text at launch never moves him; each change does, once), the matrix SetWorldMatrix is given
// (the yaw, his own heading kept, a broken matrix), the steps on the game's thread (waiting for
// him in play, the hold, the ground found three times, the timeouts, a load during the hold,
// a new request), story.txt's shore words, and the pieces of the game's code against
// src/core/Signatures.h.
//
//   build\bin\place_jin_selftest.exe

#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>

#include "core/Signatures.h"
#include "game/PlaceJin.h"
#include "game/StoryProbe.h"
#include "game/StoryStamp.h"

using namespace tsv::placejin;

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

bool Near(float a, float b, float e = 0.01f) { return std::fabs(a - b) <= e; }

void TestParse() {
    Spot s;
    std::string why;
    Check("parse: x y z", ParseSpot("60334 -266742 -453", &s, &why) && Near(s.x, 60334) &&
                              Near(s.y, -266742) && Near(s.z, -453) && !s.hasYaw);
    Check("parse: x y z yaw", ParseSpot("1 2 3 90", &s, &why) && s.hasYaw && Near(s.yaw, 90));
    Check("parse: commas, semicolons, tabs and new lines",
          ParseSpot("1.5,\t2.5;\r\n-3.5", &s, &why) && Near(s.x, 1.5f) && Near(s.y, 2.5f) &&
              Near(s.z, -3.5f));
    Check("parse: comments", ParseSpot("# the shore\n60334 -266742 -453 # Jin\n", &s, &why) &&
                                 Near(s.x, 60334) && !s.hasYaw);
    Check("parse: a trailing comment glued to a number",
          ParseSpot("1 2 3# no space", &s, &why) && Near(s.z, 3));
    Check("parse: exponents", ParseSpot("1e3 -2E2 0", &s, &why) && Near(s.x, 1000) && Near(s.y, -200));
    Check("parse: empty is not a spot", !ParseSpot("", &s, &why) && !why.empty());
    Check("parse: only a comment is not a spot", !ParseSpot("# nothing\n", &s, &why));
    Check("parse: two numbers are not a spot", !ParseSpot("1 2", &s, &why));
    Check("parse: five numbers are not a spot", !ParseSpot("1 2 3 4 5", &s, &why));
    Check("parse: a word is not a number", !ParseSpot("1 2 three", &s, &why) &&
                                               why.find("three") != std::string::npos);
    Check("parse: half a number is not a number", !ParseSpot("1 2 3x", &s, &why));
    Check("parse: nan is refused", !ParseSpot("nan 2 3", &s, &why));
    Check("parse: inf is refused", !ParseSpot("1 inf 3", &s, &why));
    Check("parse: too far across", !ParseSpot("3000000 0 0", &s, &why));
    Check("parse: too far up", !ParseSpot("0 0 300000", &s, &why));
    Check("parse: the edge is allowed", ParseSpot("2000000 -2000000 200000", &s, &why));
    Spot keep;
    keep.x = 7.0f;
    Spot out = keep;
    ParseSpot("bad", &out, &why);
    Check("parse: a bad file leaves the spot as it was", Near(out.x, 7.0f));
    Check("parse: a null why is fine", !ParseSpot("x", &out, nullptr));
}

void TestWatch() {
    FileWatch w;
    Check("watch: the text at launch is only remembered", !w.Changed(true, "1 2 3"));
    Check("watch: the same text again does nothing", !w.Changed(true, "1 2 3"));
    Check("watch: a change acts once", w.Changed(true, "1 2 4"));
    Check("watch: and not twice", !w.Changed(true, "1 2 4"));
    Check("watch: the file deleted does nothing", !w.Changed(false, ""));
    Check("watch: the same text back after a delete acts", w.Changed(true, "1 2 4"));
    Check("watch: emptied does nothing", !w.Changed(true, ""));
    FileWatch none;
    Check("watch: no file at launch", !none.Changed(false, ""));
    Check("watch: a file written later acts", none.Changed(true, "5 6 7"));
}

void TestMatrix() {
    const float p[3] = {10, 20, 30};
    float m[16];
    YawMatrix(0, p, m);
    Check("matrix: yaw 0 faces +X", Near(m[0], 1) && Near(m[1], 0) && Near(m[5], 1) && Near(m[10], 1));
    Check("matrix: the place is the last row, w 1",
          Near(m[12], 10) && Near(m[13], 20) && Near(m[14], 30) && Near(m[15], 1));
    Check("matrix: the axes have w 0", Near(m[3], 0) && Near(m[7], 0) && Near(m[11], 0));
    YawMatrix(90, p, m);
    Check("matrix: yaw 90 faces +Y", Near(m[0], 0, 1e-5f) && Near(m[1], 1) && Near(m[4], -1));
    Check("matrix: YawOf gives the yaw back", Near(YawOf(m), 90, 0.01f));
    Check("matrix: a yaw matrix is a turn", IsTurn(m));
    YawMatrix(-135, p, m);
    Check("matrix: YawOf -135", Near(YawOf(m), -135, 0.01f));

    // His own heading kept, upright again: a tilted matrix facing 30 degrees.
    float cur[16];
    YawMatrix(30, p, cur);
    const float t = 0.1f;  // a small tilt about his x axis
    const float c = std::cos(t), s = std::sin(t);
    float tilted[16];
    std::memcpy(tilted, cur, sizeof(cur));
    for (int i = 0; i < 3; ++i) {
        tilted[4 + i] = cur[4 + i] * c + cur[8 + i] * s;
        tilted[8 + i] = -cur[4 + i] * s + cur[8 + i] * c;
    }
    Spot sp;  // no yaw
    const float q[3] = {1, 2, 3};
    float out[16];
    PlaceMatrix(sp, tilted, q, out);
    Check("matrix: no yaw keeps his heading", Near(YawOf(out), 30, 0.01f));
    Check("matrix: and stands him up", Near(out[10], 1) && Near(out[2], 0) && Near(out[6], 0));
    Check("matrix: at the new place", Near(out[12], 1) && Near(out[13], 2) && Near(out[14], 3));
    sp.hasYaw = true;
    sp.yaw = -45;
    PlaceMatrix(sp, tilted, q, out);
    Check("matrix: a yaw wins over his heading", Near(YawOf(out), -45, 0.01f));
    float broken[16] = {};
    sp.hasYaw = false;
    PlaceMatrix(sp, broken, q, out);
    Check("matrix: a broken current matrix faces yaw 0", Near(YawOf(out), 0) && IsTurn(out));
    PlaceMatrix(sp, nullptr, q, out);
    Check("matrix: no current matrix faces yaw 0", Near(YawOf(out), 0));
    float scaled[16];
    YawMatrix(10, p, scaled);
    scaled[0] *= 2.0f;
    Check("matrix: a stretched axis is not a turn", !IsTurn(scaled));
    float nanm[16];
    YawMatrix(10, p, nanm);
    nanm[5] = std::nanf("");
    Check("matrix: a NaN is not a turn", !IsTurn(nanm));
}

Seen Ready(uint64_t now, bool cast = false, bool hit = false, float z = 0) {
    Seen s;
    s.now = now;
    s.ready = true;
    s.inPlay = true;
    s.rayCast = cast;
    s.rayHit = hit;
    s.groundZ = z;
    return s;
}

void TestPlacer() {
    Spot spot;
    spot.x = 100;
    spot.y = 200;
    spot.z = -453;

    // The happy path: waits for him steady, places with a reset, holds, finds ground 3 times.
    Placer p;
    Check("placer: idle at first", p.phase() == Phase::Idle && !p.busy());
    Check("placer: idle does nothing", !p.Step(Ready(5)).place);
    p.Request(spot, 1000);
    Check("placer: busy after a request", p.busy() && p.phase() == Phase::Waiting);
    Seen notReady;
    notReady.now = 1100;
    Check("placer: waits while Jin is not ready", !p.Step(notReady).place);
    Seen cut = Ready(1200);
    cut.inPlay = false;
    Check("placer: waits in a cutscene", !p.Step(cut).place);
    Check("placer: ready, not yet steady", !p.Step(Ready(1300)).place);
    Check("placer: still not steady at 0.9 s", !p.Step(Ready(2200)).place);
    Act a = p.Step(Ready(2300));
    Check("placer: steady 1 s: placed at the spot with the reset",
          a.place && a.reset && a.log && Near(a.z, -453) && p.phase() == Phase::Holding);
    a = p.Step(Ready(2350, true, false));
    Check("placer: held while the ray finds nothing (placed, no reset)",
          a.place && !a.reset && Near(a.z, -453));
    a = p.Step(Ready(2400, true, true, -460));
    Check("placer: ground once: still held", a.place && !a.reset && p.phase() == Phase::Holding);
    a = p.Step(Ready(2450, true, true, -470));
    Check("placer: ground twice: still held", a.place && !a.reset);
    a = p.Step(Ready(2500, true, true, -465));
    Check("placer: ground three times: put on it, reset, done",
          a.place && a.reset && a.log && Near(a.z, -465 + kStandAbove) && p.phase() == Phase::Done &&
              !p.busy());
    Check("placer: the final height", Near(p.finalZ(), -465 + kStandAbove));
    Check("placer: done does nothing more", !p.Step(Ready(2600, true, true, -465)).place);

    // Ground that jumps (streaming in pieces) starts the count again; a miss resets it too.
    p.Request(spot, 10000);
    p.Step(Ready(10000));
    p.Step(Ready(11000));  // placed
    p.Step(Ready(11050, true, true, -400));
    p.Step(Ready(11100, true, true, -400));
    a = p.Step(Ready(11150, true, true, -800));  // a different ground: count 1
    Check("placer: a jump in the ground starts the count again", a.place && !a.reset);
    p.Step(Ready(11200, true, false));  // a miss: count 0
    p.Step(Ready(11250, true, true, -800));
    p.Step(Ready(11300, true, true, -800));
    Check("placer: two after a miss is not enough", p.phase() == Phase::Holding);
    a = p.Step(Ready(11350, true, true, -800));
    Check("placer: three after a miss is", p.phase() == Phase::Done && Near(a.z, -800 + kStandAbove));

    // No ground in time: let go at the spot's height.
    p.Request(spot, 20000);
    p.Step(Ready(20000));
    p.Step(Ready(21000));  // placed at 21000
    p.Step(Ready(30000, true, false));
    Check("placer: still held at 9 s", p.phase() == Phase::Holding);
    a = p.Step(Ready(21000 + kHoldMostMs + 1, true, false));
    Check("placer: the hold runs out: let go at the spot's height",
          a.place && a.reset && Near(a.z, -453) && p.phase() == Phase::Done);

    // No ray at all: a shorter hold.
    p.Request(spot, 50000);
    p.Step(Ready(50000));
    p.Step(Ready(51000));
    p.Step(Ready(52000));
    Check("placer: no ray: held at 1 s", p.phase() == Phase::Holding);
    a = p.Step(Ready(51000 + kNoRayHoldMs + 1));
    Check("placer: no ray: let go after the short hold", a.reset && p.phase() == Phase::Done);

    // A load during the hold: a new Jin.
    p.Request(spot, 60000);
    p.Step(Ready(60000));
    p.Step(Ready(61000));
    Seen other = Ready(61100);
    other.sameJin = false;
    a = p.Step(other);
    Check("placer: a new Jin during the hold: let go, failed", !a.place && p.phase() == Phase::Failed);

    // Not ready during the hold: waits, then fails after the hold time.
    p.Request(spot, 70000);
    p.Step(Ready(70000));
    p.Step(Ready(71000));
    Seen gone;
    gone.now = 72000;
    Check("placer: not ready in the hold: nothing placed", !p.Step(gone).place && p.busy());
    gone.now = 71000 + kHoldMostMs + 1;
    p.Step(gone);
    Check("placer: not ready past the hold: failed", p.phase() == Phase::Failed);

    // Never ready: the request gives up.
    p.Request(spot, 80000);
    Seen never;
    never.now = 80000 + kWaitMostMs + 1;
    a = p.Step(never);
    Check("placer: never ready: failed with a line", a.log && p.phase() == Phase::Failed);

    // A new request replaces one under way; Cancel stops it.
    p.Request(spot, 90000);
    p.Step(Ready(90000));
    p.Step(Ready(91000));
    Spot other2 = spot;
    other2.z = 100;
    p.Request(other2, 91500);
    Check("placer: a new request waits again", p.phase() == Phase::Waiting && Near(p.spot().z, 100));
    p.Cancel();
    Check("placer: cancelled", !p.busy() && !p.Step(Ready(99999)).place);
}

void TestStoryWords() {
    using tsv::storyprobe::Parse;
    int bad = 0;
    Check("story.txt: shore is on with stamp", Parse("stamp", true, &bad).shore && bad == 0);
    Check("story.txt: noshore", !Parse("stamp noshore", true, &bad).shore && bad == 0);
    Check("story.txt: shore after noshore", Parse("noshore shore", true, &bad).shore && bad == 0);
    std::string why;
    Spot s;
    s.x = tsv::storystamp::kShore[0];
    s.y = tsv::storystamp::kShore[1];
    s.z = tsv::storystamp::kShore[2];
    Check("the shore spawn is a sane spot", Sane(s, &why));
}

void TestPieces() {
    for (int i = 0; i < kPieceCount; ++i) {
        const tsv::pieces::Piece& piece = kPieces[i];
        const tsv::sigs::Signature* sig = nullptr;
        for (const tsv::sigs::Signature& g : tsv::sigs::kSignatures) {
            if (std::strcmp(g.name, kSignatureNames[i]) == 0) sig = &g;
        }
        char name[160];
        std::snprintf(name, sizeof(name), "pieces: %s is in Signatures.h as %s", piece.name,
                      kSignatureNames[i]);
        Check(name, sig != nullptr);
        if (!sig) continue;
        std::snprintf(name, sizeof(name), "pieces: %s has the same place and pattern", piece.name);
        Check(name, sig->rva == piece.rva && std::strcmp(sig->pattern, piece.pattern) == 0 &&
                        sig->at == 0 && sig->resolve == tsv::sigs::Resolve::Direct);
        std::snprintf(name, sizeof(name), "pieces: %s's pattern parses", piece.name);
        Check(name, tsv::pieces::PatternSize(piece.pattern) >= 12);
    }
    bool warp = false;
    for (const tsv::sigs::Signature& g : tsv::sigs::kSignatures) {
        if (std::strcmp(g.name, "WarpSetTransforms") == 0 && g.rva == 0x916BC0) warp = true;
    }
    Check("pieces: the warp's SetTransforms is named in Signatures.h", warp);
}

}  // namespace

int main() {
    TestParse();
    TestWatch();
    TestMatrix();
    TestPlacer();
    TestStoryWords();
    TestPieces();
    std::printf("place_jin_selftest: %d checks, %d failed\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
