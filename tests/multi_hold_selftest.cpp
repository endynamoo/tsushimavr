// Offline checks for multi-hold (src/game/MultiHold.h): multi_hold.txt's words, the count with
// its limits (the most, the player's stock, only at the source), the trigger kept from the game,
// the fan's angles, the slots between the fingers from the knuckles (and that they follow the
// hand), the knuckles kept in the target's frame, and each kunai of a volley taking its own enemy.
//   build\bin\multi_hold_selftest.exe

#include <cmath>
#include <cstring>
#include <cstdio>

#include "game/MultiHold.h"

namespace mh = tsv::multihold;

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

bool Near(float a, float b, float tolerance) { return std::fabs(a - b) <= tolerance; }

bool Near3(const float a[3], const float b[3], float tolerance) {
    return Near(a[0], b[0], tolerance) && Near(a[1], b[1], tolerance) && Near(a[2], b[2], tolerance);
}

void TestParse() {
    const mh::Config none = mh::Parse(false, "kunai_max 2");
    Check("parse: no file, off", !none.on);
    const mh::Config d = mh::Parse(true, "");
    Check("parse: defaults", d.on && d.kunaiMax == 5 && d.arrowsMax == 4 && d.fanDeg == 4.0f &&
                                 d.kunaiFanDeg == 8.0f && d.volley && d.gapMs == 120 &&
                                 d.sourceShare == 2.0f);
    const mh::Config c = mh::Parse(true, "kunai_max 2\narrows_max 3\nfan_deg 6\nkunai_fan_deg 15\n"
                                         "kunai_volley 0\nkunai_gap_ms 200\nsource_share 1.5\nkunai_hold_shift 2\n");
    Check("parse: kunai_hold_shift", c.kunaiShift == 2.0f && d.kunaiShift == mh::kKunaiRing &&
                                         mh::Parse(true, "kunai_hold_shift 40").kunaiShift == mh::kKunaiRing);
    Check("parse: words", c.kunaiMax == 2 && c.arrowsMax == 3 && c.fanDeg == 6.0f &&
                              c.kunaiFanDeg == 15.0f && !c.volley && c.gapMs == 200 &&
                              c.sourceShare == 1.5f);
    // fan_deg is its own word: kunai_fan_deg alone does not set it.
    const mh::Config k = mh::Parse(true, "kunai_fan_deg 20");
    Check("parse: fan_deg not inside kunai_fan_deg", k.fanDeg == 4.0f && k.kunaiFanDeg == 20.0f);
    const mh::Config bad = mh::Parse(true, "kunai_max 6 arrows_max 9 fan_deg 40 kunai_volley 2");
    Check("parse: out of range keeps the default",
          bad.kunaiMax == 5 && bad.arrowsMax == 4 && bad.fanDeg == 4.0f && bad.volley);
    Check("parse: off", !mh::Parse(true, "off\n").on);
    Check("parse: 'off' inside a word is not off", mh::Parse(true, "kickoff 1\n").on);
    Check("parse: most per kind", mh::Most(c, mh::Kind::Kunai) == 2 && mh::Most(c, mh::Kind::Arrow) == 3);
}

void TestLimit() {
    Check("limit: stock not known", mh::Limit(3, -1) == 3);
    Check("limit: more than the most", mh::Limit(3, 10) == 3);
    Check("limit: the player's stock", mh::Limit(4, 2) == 2);
    Check("limit: at least the one taken", mh::Limit(3, 0) == 1);
    Check("at source", mh::AtSource(20.0f, 12.0f, 2.0f) && !mh::AtSource(25.0f, 12.0f, 2.0f) &&
                           !mh::AtSource(-1.0f, 12.0f, 2.0f));
}

void TestCounter() {
    mh::Counter c;
    mh::Input in;
    in.most = 3;
    mh::Output o = c.Update(in);
    Check("count: nothing held", o.count == 0 && o.event == mh::Event::None && !o.keepTrigger);
    in.holding = true;
    in.atSource = true;
    o = c.Update(in);
    Check("count: the grip takes one", o.count == 1 && o.event == mh::Event::Started);
    Check("count: the trigger is kept at the source", o.keepTrigger);
    // Three presses: two added (3 in all), the third full.
    int added = 0, full = 0;
    for (int i = 0; i < 3; ++i) {
        in.trigger = 1.0f;
        o = c.Update(in);
        added += o.event == mh::Event::Added ? 1 : 0;
        full += o.event == mh::Event::Full ? 1 : 0;
        // Held down: no second add.
        o = c.Update(in);
        Check("count: held down adds once", o.event == mh::Event::None);
        in.trigger = 0.0f;
        c.Update(in);
    }
    Check("count: up to the most", c.count() == 3 && added == 2 && full == 1);
    // A wavering trigger (between let-go and press) is one press.
    mh::Counter w;
    mh::Input wi;
    wi.holding = wi.atSource = true;
    wi.most = 4;
    w.Update(wi);
    const float wave[] = {0.7f, 0.45f, 0.65f, 0.4f, 0.7f};
    for (float t : wave) {
        wi.trigger = t;
        w.Update(wi);
    }
    Check("count: a wavering trigger is one press", w.count() == 2);
    // The player's stock limits it.
    mh::Counter s;
    mh::Input si;
    si.holding = si.atSource = true;
    si.most = 4;
    si.stock = 2;
    s.Update(si);
    int noStock = 0;
    for (int i = 0; i < 3; ++i) {
        si.trigger = 1.0f;
        noStock += s.Update(si).event == mh::Event::NoStock ? 1 : 0;
        si.trigger = 0.0f;
        s.Update(si);
    }
    Check("count: never more than the player has", s.count() == 2 && noStock == 2);
    // Away from the source: the trigger adds nothing and reaches the game.
    mh::Counter a;
    mh::Input ai;
    ai.holding = true;
    ai.most = 3;
    a.Update(ai);
    ai.trigger = 1.0f;
    o = a.Update(ai);
    Check("count: away from the source nothing is added", a.count() == 1 && !o.keepTrigger);
    // A press begun at the source stays kept as the hand leaves, until fully let go.
    mh::Counter k;
    mh::Input ki;
    ki.holding = ki.atSource = true;
    ki.most = 3;
    k.Update(ki);
    ki.trigger = 1.0f;
    k.Update(ki);
    ki.atSource = false;
    o = k.Update(ki);
    Check("count: kept after leaving while still down", o.keepTrigger && o.count == 2);
    ki.trigger = 0.0f;
    o = k.Update(ki);
    Check("count: free once let go", !o.keepTrigger);
    // Let go: ended, with how many.
    ki.holding = false;
    o = k.Update(ki);
    Check("count: let go ends it", o.event == mh::Event::Ended && o.ended == 2 && o.count == 0);
    o = k.Update(ki);
    Check("count: ended once", o.event == mh::Event::None);
}

void TestFan() {
    Check("fan: one is on the aim", mh::FanOffset(0, 1, 4.0f) == 0.0f);
    Check("fan: three", Near(mh::FanOffset(0, 3, 4.0f), -4.0f, 1e-5f) && mh::FanOffset(1, 3, 4.0f) == 0.0f &&
                            Near(mh::FanOffset(2, 3, 4.0f), 4.0f, 1e-5f));
    Check("fan: four centred", Near(mh::FanOffset(0, 4, 4.0f), -6.0f, 1e-5f) &&
                                   Near(mh::FanOffset(3, 4, 4.0f), 6.0f, 1e-5f));
    Check("arrow ammo", mh::ArrowAmmo(0) == 0 && mh::ArrowAmmo(1) == 1 && mh::ArrowAmmo(5) == 4 &&
                            mh::ArrowAmmo(2) == 0 && mh::ArrowAmmo(-1) == 0);
    Check("fan: centre index", mh::CenterIndex(1) == 0 && mh::CenterIndex(3) == 1 && mh::CenterIndex(4) == 1);
    // Game space: X forward, Z up. A line 10 deg up, fanned, keeps its pitch and length; the lines
    // are `deg` apart in heading.
    const float up[3] = {0.0f, 0.0f, 1.0f};
    const float pitch = 10.0f * mh::kDegree;
    const float dir[3] = {5000.0f * std::cos(pitch), 0.0f, 5000.0f * std::sin(pitch)};
    float lines[4][3];
    bool ok = true;
    for (int i = 0; i < 4; ++i) {
        ok = ok && mh::FanDir(dir, up, mh::FanOffset(i, 4, 4.0f), lines[i]);
    }
    Check("fan: made", ok);
    bool sameLength = true, samePitch = true, apart = true;
    for (int i = 0; i < 4; ++i) {
        sameLength = sameLength && Near(mh::Len(lines[i]), 5000.0f, 0.5f);
        samePitch = samePitch && Near(lines[i][2], dir[2], 0.5f);
        if (i > 0) {
            const float h0 = std::atan2(lines[i - 1][1], lines[i - 1][0]) / mh::kDegree;
            const float h1 = std::atan2(lines[i][1], lines[i][0]) / mh::kDegree;
            apart = apart && Near(h1 - h0, 4.0f, 0.01f);
        }
    }
    Check("fan: lengths kept", sameLength);
    Check("fan: pitch kept (level fan)", samePitch);
    Check("fan: 4 deg apart in heading", apart);
    // + is to the left (+Y in game space; -X in the room's OpenXR space with +Y up, -Z forward).
    Check("fan: + is left (game)", lines[3][1] > 0.0f);
    const float roomUp[3] = {0.0f, 1.0f, 0.0f};
    const float ahead[3] = {0.0f, 0.0f, -1.0f};
    float left[3];
    mh::FanDir(ahead, roomUp, 10.0f, left);
    Check("fan: + is left (room)", left[0] < 0.0f);
    // Straight up: no level turn.
    const float vertical[3] = {0.0f, 0.0f, 1.0f};
    float same[3];
    Check("fan: straight up is not fanned", !mh::FanDir(vertical, up, 5.0f, same) && Near3(same, vertical, 1e-6f));

    // Each kunai of a volley on its own hand's side (VolleyOffset): the room's up Y, forward -Z.
    {
        const float roomUp[3] = {0.0f, 1.0f, 0.0f};
        const float forward[3] = {0.0f, 0.0f, -1.0f};
        float right0[3], right2[3], left0[3], left2[3];
        mh::FanDir(forward, roomUp, mh::VolleyOffset(0, 3, 8.0f, 1), right0);
        mh::FanDir(forward, roomUp, mh::VolleyOffset(2, 3, 8.0f, 1), right2);
        mh::FanDir(forward, roomUp, mh::VolleyOffset(0, 3, 8.0f, 0), left0);
        mh::FanDir(forward, roomUp, mh::VolleyOffset(2, 3, 8.0f, 0), left2);
        Check("volley: the right hand's index kunai leaves on its thumb side (left)", right0[0] < -0.1f);
        Check("volley: the right hand's little-finger kunai on the right", right2[0] > 0.1f);
        Check("volley: the left hand's index kunai leaves on its thumb side (right)", left0[0] > 0.1f);
        Check("volley: the left hand's little-finger kunai on the left", left2[0] < -0.1f);
        Check("volley: the middle one on the throw", mh::VolleyOffset(1, 3, 8.0f, 1) == 0.0f &&
                                                       mh::VolleyOffset(1, 3, 8.0f, 0) == 0.0f);
        // Five: the 4th outside the index's, the 5th outside the little finger's, 8 deg apart.
        const float want[5] = {8.0f, 0.0f, -8.0f, 16.0f, -16.0f};
        bool five = true;
        for (int i = 0; i < 5; ++i) five = five && mh::VolleyOffset(i, 5, 8.0f, 1) == want[i];
        Check("volley: five, the 4th and the 5th on the outside", five);
        Check("volley: four, centred", mh::VolleyOffset(3, 4, 8.0f, 1) == 12.0f && mh::VolleyOffset(2, 4, 8.0f, 1) == -12.0f);
        Check("volley: one alone on the throw", mh::VolleyOffset(0, 1, 8.0f, 1) == 0.0f);
    }}

// A right hand, palm down, at the origin pointing +X: the thumb toward +Y (Jin's left), its back up.
mh::Hand RightHand() {
    mh::Hand h;
    h.side = 1;
    const float knuckles[4][3] = {{9.0f, 2.8f, 0.0f}, {9.2f, 0.9f, 0.0f}, {8.8f, -1.0f, 0.0f}, {8.0f, -2.8f, 0.0f}};
    for (int i = 0; i < 4; ++i) {
        for (int k = 0; k < 3; ++k) h.knuckle[i][k] = knuckles[i][k];
    }
    return h;
}

// The same hand turned `deg` about Z and moved by `move`.
mh::Hand Moved(const mh::Hand& h, float deg, const float move[3]) {
    mh::Hand out = h;
    const float c = std::cos(deg * mh::kDegree), s = std::sin(deg * mh::kDegree);
    const auto turn = [&](const float p[3], float o[3]) {
        o[0] = c * p[0] - s * p[1] + move[0];
        o[1] = s * p[0] + c * p[1] + move[1];
        o[2] = p[2] + move[2];
    };
    turn(h.wrist, out.wrist);
    for (int i = 0; i < 4; ++i) turn(h.knuckle[i], out.knuckle[i]);
    return out;
}

void TestSlots() {
    const mh::Hand h = RightHand();
    float f[3], a[3], b[3];
    Check("hand: axes", mh::HandAxes(h, f, a, b));
    Check("hand: right hand's back is up", b[2] > 0.99f && a[1] > 0.99f && f[0] > 0.99f);
    mh::Pose s[mh::kSlots];
    bool all = true;
    for (int i = 0; i < mh::kSlots; ++i) all = all && mh::SlotAt(h, i, &s[i]);
    Check("slots: all four", all);
    // The gaps between neighbouring knuckles, a little toward the palm; in order across the hand.
    for (int g = 0; g < 3; ++g) {
        const float mid[3] = {0.5f * (h.knuckle[g][0] + h.knuckle[g + 1][0]),
                              0.5f * (h.knuckle[g][1] + h.knuckle[g + 1][1]), -mh::kGapPalm};
        Check("slots: a gap between its two knuckles, toward the palm", Near3(s[g].at, mid, 1e-4f));
    }
    Check("slots: in order from the index", s[0].at[1] > s[1].at[1] && s[1].at[1] > s[2].at[1]);
    Check("slots: the thumb's over the index knuckle, past it",
          s[3].at[1] > h.knuckle[0][1] && s[3].at[2] > 0.5f);
    // Arrows: parallel, nocks toward the wrist (their +Z backward), a column across the hand.
    mh::Pose arrows[3];
    bool parallel = true;
    for (int i = 0; i < 3; ++i) {
        Check("arrows: placed", mh::ArrowPose(h, i, &arrows[i]));
        parallel = parallel && Near(arrows[i].z[0], -1.0f, 1e-4f);
    }
    Check("arrows: parallel, nocks toward the wrist", parallel);
    const float spread = arrows[0].at[1] - arrows[2].at[1];
    Check("arrows: spread across the whole hand", spread > 3.0f && spread < 6.0f);
    // Right-handed frames.
    float c[3];
    mh::Cross(arrows[0].z, arrows[0].x, c);
    Check("arrows: y = z x x", Near3(c, arrows[0].y, 1e-4f));
    // Kunai: three fanned like claws, the middle straight, the outer ones kClawDeg out, blades
    // forward out of the knuckles, handles behind them.
    mh::Pose k[3];
    for (int i = 0; i < 3; ++i) Check("kunai: placed", mh::KunaiPose(h, i, 3, &k[i]));
    Check("kunai: the middle one straight along the hand", mh::Dot(k[1].z, f) > 0.99999f);
    // Headings from the hand's own forward (its knuckles' middle is a little off +X).
    const float ahead = std::atan2(f[1], f[0]) / mh::kDegree;
    const float out0 = std::atan2(k[0].z[1], k[0].z[0]) / mh::kDegree - ahead;
    const float out2 = std::atan2(k[2].z[1], k[2].z[0]) / mh::kDegree - ahead;
    Check("kunai: fanned out toward each side", Near(out0, mh::kClawDeg, 0.01f) && Near(out2, -mh::kClawDeg, 0.01f));
    // Bout 366: held by the rings at the gaps, the handles and blades out past the knuckles. The ring
    // (about -4 along the game's model, -6.3 along ours) lies at its gap, within 2.5 cm.
    mh::Pose gap1;
    mh::SlotAt(h, 1, &gap1);
    float ring[3];
    for (int q = 0; q < 3; ++q) ring[q] = k[1].at[q] - k[1].z[q] * 4.0f;
    const float off[3] = {ring[0] - gap1.at[0], ring[1] - gap1.at[1], ring[2] - gap1.at[2]};
    Check("kunai: the ring at its gap", mh::Len(off) < 2.5f);
    Check("kunai: the handle's middle out past the knuckles", k[1].at[0] > h.knuckle[1][0] + 2.0f);
    Check("kunai: the blade's start out past the knuckles", k[1].at[0] + 4.5f > h.knuckle[1][0] + 6.0f);
    // The fanned ones too: each ring at its own gap.
    bool rings = true;
    for (int q = 0; q < 3; ++q) {
        mh::Pose g;
        mh::SlotAt(h, q, &g);
        float r[3];
        for (int c = 0; c < 3; ++c) r[c] = k[q].at[c] - k[q].z[c] * mh::kKunaiRing - g.at[c];
        rings = rings && mh::Len(r) < 1e-3f;
    }
    Check("kunai: each ring at its gap (the shift along its own line)", rings);
    // kunai_hold_shift moves them along their own line.
    mh::Pose moved;
    mh::KunaiPose(h, 1, 3, &moved, 0.0f);
    Check("kunai: shift 0 puts the handle's middle at the gap", mh::Len(moved.at) > 0.0f &&
                                                                    std::fabs(moved.at[0] - gap1.at[0]) < 1e-4f);
    mh::Pose two[2];
    mh::KunaiPose(h, 0, 2, &two[0]);
    mh::KunaiPose(h, 1, 2, &two[1]);
    const float t0 = std::atan2(two[0].z[1], two[0].z[0]) / mh::kDegree - ahead;
    const float t1 = std::atan2(two[1].z[1], two[1].z[0]) / mh::kDegree - ahead;
    Check("kunai: two fanned evenly", Near(t0, -t1, 0.01f) && t0 > 0.0f);
    Check("kunai: no fourth of three", !mh::KunaiPose(h, 3, 3, &two[0]) && !mh::KunaiPose(h, 5, 5, &two[0]));
    // Five: the first three where they were, the 4th past the index, the 5th past the little finger,
    // one level fan, kClawDeg apart.
    mh::Pose fan[5];
    bool placed = true, same = true, level = true;
    for (int i = 0; i < 5; ++i) placed = placed && mh::KunaiPose(h, i, 5, &fan[i]);
    for (int i = 0; i < 3; ++i) same = same && Near3(fan[i].at, k[i].at, 1e-4f) && Near3(fan[i].z, k[i].z, 1e-4f);
    const int order[5] = {3, 0, 1, 2, 4};  // from the thumb's side
    for (int i = 0; i + 1 < 5; ++i) {
        const mh::Pose &l5 = fan[order[i]], &r5 = fan[order[i + 1]];
        level = level && Near(mh::Apart(l5.z, r5.z), mh::kClawDeg, 0.05f) && l5.at[1] > r5.at[1] + 1.2f &&
                Near(l5.at[2], r5.at[2], 0.01f);
    }
    Check("kunai: five placed", placed);
    Check("kunai: the first three stay as more are added", same);
    Check("kunai: five, one level fan from the thumb's side", level);
    // The left hand is the mirror: its back still out of its back, its index-side kunai toward
    // its thumb.
    mh::Hand l = h;
    l.side = 0;
    for (int i = 0; i < 4; ++i) l.knuckle[i][1] = -h.knuckle[i][1];
    mh::HandAxes(l, f, a, b);
    Check("hand: the left hand's back is up too", b[2] > 0.99f && a[1] < -0.99f);
    mh::Pose lk;
    mh::KunaiPose(l, 0, 3, &lk);
    Check("kunai: the left hand's index side toward its thumb", lk.z[1] < -0.1f);
    // They follow the hand: turned and moved, every slot turns and moves with it.
    const float move[3] = {30.0f, -12.0f, 110.0f};
    const mh::Hand m = Moved(h, 70.0f, move);
    bool follows = true;
    for (int i = 0; i < mh::kSlots; ++i) {
        mh::Pose moved;
        mh::SlotAt(m, i, &moved);
        const mh::Hand point = [&] {
            mh::Hand p;
            for (int q = 0; q < 3; ++q) p.wrist[q] = s[i].at[q];
            return p;
        }();
        mh::Hand expect = Moved(point, 70.0f, move);
        follows = follows && Near3(moved.at, expect.wrist, 1e-3f);
        const float c70 = std::cos(70.0f * mh::kDegree), s70 = std::sin(70.0f * mh::kDegree);
        const float z[3] = {c70 * s[i].z[0] - s70 * s[i].z[1], s70 * s[i].z[0] + c70 * s[i].z[1], s[i].z[2]};
        follows = follows && Near3(moved.z, z, 1e-4f);
    }
    Check("slots: follow the hand", follows);
    // A hand with its knuckles on the wrist says nothing.
    mh::Hand flat;
    Check("slots: nothing usable", !mh::SlotAt(flat, 0, &s[0]));
}

void TestBasis() {
    const float wrist[3] = {12.0f, -20.0f, 120.0f};
    const float fingers[3] = {0.0f, 1.0f, 0.0f};
    const float thumb[3] = {0.0f, 0.3f, 1.0f};  // not square: made square
    mh::Basis b;
    Check("basis: made", mh::TargetBasis(wrist, fingers, thumb, &b));
    Check("basis: square", Near(mh::Dot(b.f, b.t), 0.0f, 1e-5f) && Near(mh::Dot(b.t, b.n), 0.0f, 1e-5f));
    const float p[3] = {14.0f, -10.0f, 121.5f};
    float l[3], back[3];
    mh::ToLocal(b, p, l);
    mh::FromLocal(b, l, back);
    Check("basis: round trip", Near3(p, back, 1e-4f));
    float local[4][3];
    mh::DefaultKnuckles(local);
    Check("knuckles: the defaults are sane", mh::KnucklesSane(local));
    float far[4][3];
    mh::DefaultKnuckles(far);
    far[2][0] = 40.0f;
    Check("knuckles: one far off is not", !mh::KnucklesSane(far));
    mh::Hand h;
    Check("knuckles: a hand from the target", mh::HandFrom(b, 1, local, &h));
    float f[3], a[3], n[3];
    mh::HandAxes(h, f, a, n);
    Check("knuckles: along the target's fingers", mh::Dot(f, b.f) > 0.99f);
    Check("knuckles: across toward its thumb", mh::Dot(a, b.t) > 0.99f);
}

void TestPick() {
    // Jin at the origin throwing along +X; three enemies ahead, 4, 5 and 6 m.
    const float from[3] = {0.0f, 0.0f, 130.0f};
    const float chests[3][3] = {{400.0f, 0.0f, 130.0f}, {500.0f, 60.0f, 130.0f}, {600.0f, -80.0f, 130.0f}};
    const float dir[3] = {1.0f, 0.0f, 0.0f};
    bool taken[3] = {};
    int picked[3];
    for (int i = 0; i < 3; ++i) {
        const tsv::kunai::Pick p = mh::PickUntaken(from, dir, chests, 3, 2500.0f, 90.0f, taken);
        picked[i] = p.index;
        if (p.index >= 0) taken[p.index] = true;
    }
    Check("pick: each kunai its own enemy, nearest first",
          picked[0] == 0 && picked[1] == 1 && picked[2] == 2);
    const tsv::kunai::Pick shared = mh::PickUntaken(from, dir, chests, 3, 2500.0f, 90.0f, taken);
    Check("pick: all taken, the nearest is shared", shared.index == 0);
    const tsv::kunai::Pick plain = mh::PickUntaken(from, dir, chests, 3, 2500.0f, 90.0f, nullptr);
    Check("pick: none taken is the plain pick", plain.index == 0);
}

}  // namespace

// The game arrow's joint: turned `deg` about Z, at `at`; its length along the joint's +X.
void ArrowJoint(float deg, const float at[3], float m[16]) {
    const float c = std::cos(deg * mh::kDegree), s = std::sin(deg * mh::kDegree);
    const float j[16] = {c, s, 0, 0, -s, c, 0, 0, 0, 0, 1, 0, at[0], at[1], at[2], 1};
    for (int k = 0; k < 16; ++k) m[k] = j[k];
}

void TestChildren() {
    const mh::ArrowChildren d = mh::ParseChildren("");
    Check("children: defaults", d.frame == mh::ChildFrame::String && d.spread == 1.6f && d.angleDeg == 0.0f &&
                                    d.shift == 6.0f && d.blendMs == 100.0f && !d.debug && !d.custom[0]);
    const mh::ArrowChildren c = mh::ParseChildren(
        "fan_deg 4\narrow_child_frame shaft\narrow_child_spread 2.5\narrow_child_angle 3\n"
        "arrow_child_shift 10\narrow_nock_blend 250\narrow_child_debug 1\n"
        "arrow_child_offset 2 1 -2 0.5\narrow_child_offset 3, 4, 5, 6\narrow_child_offset 9 1 1 1\n");
    Check("children: words", c.frame == mh::ChildFrame::Shaft && c.spread == 2.5f && c.angleDeg == 3.0f &&
                                 c.shift == 10.0f && c.blendMs == 250.0f && c.debug);
    Check("children: offsets by index", !c.custom[0] && c.custom[1] && c.offset[1][0] == 1.0f &&
                                            c.offset[1][1] == -2.0f && c.offset[1][2] == 0.5f && c.custom[2] &&
                                            c.offset[2][2] == 6.0f);
    Check("children: debug 1 logs only, no gizmo", c.debug && !c.gizmo);
    const mh::ArrowChildren g2 = mh::ParseChildren("arrow_child_debug 2");
    Check("children: debug 2 adds the gizmo", g2.debug && g2.gizmo && g2 != c);
    Check("children: frame hand", mh::ParseChildren("arrow_child_frame hand").frame == mh::ChildFrame::Hand);
    Check("children: out of range kept", mh::ParseChildren("arrow_child_spread 50").spread == 1.6f);
    Check("children: changed", c != d && d == mh::ParseChildren("nothing here"));

    // Steps skip the game's own (the middle).
    Check("children: steps of 4", mh::ChildStep(0, 4) == -1 && mh::ChildStep(1, 4) == 1 && mh::ChildStep(2, 4) == 2);
    Check("children: steps of 3 and 2", mh::ChildStep(0, 3) == -1 && mh::ChildStep(1, 3) == 1 && mh::ChildStep(0, 2) == 1);

    // The game arrow along +X at (50, 0, 140), Jin up +Z: the string frame's side is +Z.
    const float up[3] = {0.0f, 0.0f, 1.0f};
    const float axis[3] = {1.0f, 0.0f, 0.0f};
    const float at[3] = {50.0f, 0.0f, 140.0f};
    float joint[16];
    ArrowJoint(0.0f, at, joint);
    mh::ArrowFrame f;
    Check("frame: string", mh::ArrowFrameOf(joint, axis, mh::ChildFrame::String, up, nullptr, &f));
    Check("frame: along the arrow, side up", f.along[0] > 0.999f && f.side[2] > 0.999f && f.third[1] < -0.999f);
    // Children: parallel to the game's (nock backward), spaced along the side, shifted along it.
    mh::Pose p[3];
    bool all = true;
    for (int k = 0; k < 3; ++k) all = all && mh::ChildPose(f, d, k, 4, &p[k]);
    Check("children: placed", all);
    Check("children: parallel, nocks back", p[0].z[0] < -0.999f && p[1].z[0] < -0.999f && p[2].z[0] < -0.999f);
    Check("children: spaced on the string line", Near(p[0].at[2], 140.0f - 1.6f, 1e-4f) &&
                                                     Near(p[1].at[2], 141.6f, 1e-4f) && Near(p[2].at[2], 143.2f, 1e-4f));
    Check("children: shifted along the arrow", Near(p[0].at[0], 56.0f, 1e-4f));
    Check("children: no fourth extra", !mh::ChildPose(f, d, 2, 3, &p[0]) && !mh::ChildPose(f, d, 0, 1, &p[0]));
    // Follow like children: the game's arrow turned and moved, each child keeps its place in its frame.
    const float at2[3] = {10.0f, -30.0f, 120.0f};
    float joint2[16];
    ArrowJoint(40.0f, at2, joint2);
    mh::ArrowFrame g;
    mh::ArrowFrameOf(joint2, axis, mh::ChildFrame::String, up, nullptr, &g);
    bool follows = true;
    for (int k = 0; k < 3; ++k) {
        mh::Pose a, b;
        mh::ChildPose(f, d, k, 4, &a);
        mh::ChildPose(g, d, k, 4, &b);
        float la[3], lb[3];
        const float da[3] = {a.at[0] - f.at[0], a.at[1] - f.at[1], a.at[2] - f.at[2]};
        const float db[3] = {b.at[0] - g.at[0], b.at[1] - g.at[1], b.at[2] - g.at[2]};
        la[0] = mh::Dot(da, f.along); la[1] = mh::Dot(da, f.side); la[2] = mh::Dot(da, f.third);
        lb[0] = mh::Dot(db, g.along); lb[1] = mh::Dot(db, g.side); lb[2] = mh::Dot(db, g.third);
        follows = follows && Near3(la, lb, 1e-3f) && Near(mh::Dot(b.z, g.along), -1.0f, 1e-4f);
    }
    Check("children: follow the game's arrow", follows);
    // The angle: each step turned that much in the fan's plane (about third).
    mh::ArrowChildren turned = d;
    turned.angleDeg = 4.0f;
    mh::Pose t;
    mh::ChildPose(f, turned, 2, 4, &t);  // step +2
    const float back[3] = {-t.z[0], -t.z[1], -t.z[2]};
    Check("children: turned 2 steps of 4 deg", Near(mh::Apart(back, f.along), 8.0f, 0.01f));
    // A custom offset replaces the place outright.
    mh::ArrowChildren custom = d;
    custom.custom[0] = true;
    custom.offset[0][0] = 3.0f; custom.offset[0][1] = 0.0f; custom.offset[0][2] = 2.0f;
    mh::ChildPose(f, custom, 0, 4, &t);
    const float want[3] = {53.0f, -2.0f, 140.0f};  // third is -Y here
    Check("children: offset in the frame", Near3(t.at, want, 1e-4f));
    // Frames: shaft (the joint's own axis least along), hand (the knuckle line), and safe fallbacks.
    Check("frame: shaft", mh::ArrowFrameOf(joint, axis, mh::ChildFrame::Shaft, up, nullptr, &g) &&
                              std::fabs(g.side[1]) > 0.999f);
    const float across[3] = {0.3f, 1.0f, 0.0f};
    Check("frame: hand", mh::ArrowFrameOf(joint, axis, mh::ChildFrame::Hand, up, across, &g) && g.side[1] > 0.999f);
    const float vertical[3] = {0.0f, 0.0f, 1.0f};  // the arrow straight up: up is along it, the shaft's used
    Check("frame: string straight up falls back", mh::ArrowFrameOf(joint, vertical, mh::ChildFrame::String, up, nullptr, &g) &&
                                                      std::fabs(mh::Dot(g.side, g.along)) < 1e-4f);
    float bad[16];
    ArrowJoint(0.0f, at, bad);
    bad[5] = std::nanf("");
    Check("frame: a NaN joint is nothing", !mh::ArrowFrameOf(bad, axis, mh::ChildFrame::String, up, nullptr, &g));
    const float none[3] = {0.0f, 0.0f, 0.0f};
    Check("frame: no axis is nothing", !mh::ArrowFrameOf(joint, none, mh::ChildFrame::String, up, nullptr, &g));
    // The shot's fan: level as before, or in the drawn plane (step x deg about third).
    Check("launch: level by default", !d.launchDrawn && mh::ParseChildren("arrow_launch_plane drawn").launchDrawn);
    const float v[3] = {5000.0f, 0.0f, 0.0f};
    float line[3];
    mh::FanLine(v, 3, 4, 4.0f, up, nullptr, line);
    float level[3];
    mh::FanDir(v, up, mh::FanOffset(3, 4, 4.0f), level);
    Check("launch: level is the old fan", Near3(line, level, 1e-3f));
    mh::FanLine(v, 3, 4, 4.0f, up, f.third, line);  // step +2 in the string frame: up
    Check("launch: drawn plane, toward +side", line[2] > 0.0f && Near(mh::Apart(line, v), 8.0f, 0.01f) &&
                                                   Near(mh::Len(line), 5000.0f, 0.5f));
    mh::FanLine(v, 1, 4, 4.0f, up, f.third, line);
    Check("launch: the game's own stays on the aim", Near3(line, v, 1e-3f));
    // The blend: 100 ms to the children, back the same, eased; poses mixed stay square.
    float share = 0.0f;
    share = mh::BlendStep(share, true, 0.05f, 100.0f);
    Check("blend: half way in 50 ms", Near(share, 0.5f, 1e-5f));
    share = mh::BlendStep(share, true, 0.08f, 100.0f);
    Check("blend: there, not past", share == 1.0f);
    Check("blend: 0 ms is at once", mh::BlendStep(0.0f, true, 0.001f, 0.0f) == 1.0f);
    Check("blend: back off the string", mh::BlendStep(1.0f, false, 0.025f, 100.0f) == 0.75f);
    Check("ease", mh::Ease(0.0f) == 0.0f && mh::Ease(1.0f) == 1.0f && Near(mh::Ease(0.5f), 0.5f, 1e-6f));
    mh::Pose a, b, m;
    mh::ChildPose(f, d, 0, 4, &a);
    b = a;
    b.at[1] += 10.0f;
    b.z[0] = 0.0f; b.z[1] = -1.0f; b.z[2] = 0.0f;
    b.x[0] = 0.0f; b.x[1] = 0.0f; b.x[2] = 1.0f;
    mh::Cross(b.z, b.x, b.y);
    mh::BlendPose(a, b, 0.5f, &m);
    Check("blend: place half way", Near(m.at[1], a.at[1] + 5.0f, 1e-4f));
    Check("blend: square axes", Near(mh::Len(m.z), 1.0f, 1e-4f) && Near(mh::Dot(m.z, m.x), 0.0f, 1e-4f) &&
                                    Near(mh::Len(m.y), 1.0f, 1e-4f));
    mh::BlendPose(a, b, 0.0f, &m);
    Check("blend: 0 is the first", Near3(m.at, a.at, 1e-5f) && Near3(m.z, a.z, 1e-5f));
}

// The extra arrows' look (the owner, 2026-12-16 ~15:10: "the shading should match more").
void TestArrowLook() {
    const mh::ArrowLookTrim d = mh::ParseArrowLook("on");
    Check("look: defaults", d.match == 0.9f && d.brightness == 1.0f && d.tint[0] == 1.0f && d.tint[1] == 1.0f &&
                                d.tint[2] == 1.0f);
    const mh::ArrowLookTrim t = mh::ParseArrowLook("arrow_match 0.5\narrow_tint 1.1 0.9 0.8\narrow_brightness 0.7");
    Check("look: words", t.match == 0.5f && t.brightness == 0.7f && Near(t.tint[0], 1.1f, 1e-6f) &&
                             Near(t.tint[1], 0.9f, 1e-6f) && Near(t.tint[2], 0.8f, 1e-6f));
    const mh::ArrowLookTrim bad = mh::ParseArrowLook("arrow_match 2 arrow_tint 1 9 1 arrow_brightness 0.01");
    Check("look: out of range keeps the default", bad.match == 0.9f && bad.tint[1] == 1.0f && bad.brightness == 1.0f);
    Check("look: a tint of two numbers is none", mh::ParseArrowLook("arrow_tint 1.2 1.2").tint[0] == 1.0f);
    Check("look: changes compare", t != d && d == mh::ParseArrowLook(""));
    // The step from the game's arrow to each extra: its points less it are the game's.
    mh::ArrowFrame f;
    f.at[0] = 10.0f;
    f.at[1] = -4.0f;
    f.at[2] = 120.0f;
    const float s = std::sqrt(0.5f);
    const float along[3] = {s, s, 0.0f}, side[3] = {-s, s, 0.0f}, third[3] = {0.0f, 0.0f, 1.0f};
    std::memcpy(f.along, along, sizeof(along));
    std::memcpy(f.side, side, sizeof(side));
    std::memcpy(f.third, third, sizeof(third));
    mh::ArrowChildren c;
    bool all = true;
    for (int k = 0; k < 3; ++k) {
        mh::Pose p;
        float step[3];
        all = all && mh::ChildPose(f, c, k, 4, &p) && mh::ChildToGame(f, c, k, 4, p, step);
        // A point of the extra (its nock, +Z 6) less the step, in the world: on the game's arrow.
        float point[3], game[3];
        for (int i = 0; i < 3; ++i) {
            point[i] = p.at[i] + p.z[i] * 6.0f;
            game[i] = point[i] - (p.x[i] * step[0] + p.y[i] * step[1] + p.z[i] * step[2]);
        }
        const float d0[3] = {game[0] - f.at[0], game[1] - f.at[1], game[2] - f.at[2]};
        const float alongCm = mh::Dot(d0, f.along);
        const float off[3] = {d0[0] - f.along[0] * alongCm, d0[1] - f.along[1] * alongCm, d0[2] - f.along[2] * alongCm};
        all = all && mh::Len(off) < 1e-3f && mh::Len(step) > 1.0f;
    }
    Check("look: each extra less its step lies on the game's arrow", all);
    mh::Pose p;
    float step[3];
    Check("look: no step for an extra not held", !mh::ChildToGame(f, c, 2, 3, p, step));
}

int main() {
    TestArrowLook();
    TestParse();
    TestLimit();
    TestCounter();
    TestFan();
    TestSlots();
    TestBasis();
    TestPick();
    TestChildren();
    std::printf("multi_hold_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
