#pragma once

// The player's drawn weapon meets an enemy's body (blade_body.txt, docs/BLADE-IN-BODY.md). Pure: no game
// or Windows code (blade_body_selftest); BladeBodyGame.cpp reads his bones, CameraProbe.cpp moves the hand.
//
// The owner, 2026-12-17: "what we need is collision with weapons so stabs and slashes dont go through."
//
// His body is capsules on his bones. The weapon is walked from its last place to this one, and the first
// bone it meets is its CONTACT, kept in that bone's own frame:
//   slash   the edge bites in by the blow's power and stays there; along the skin it lags
//   stab    the point goes in along its line, the guard at most; sideways the blade turns round the wound;
//           it comes out no faster than `draw`
//   press   slower than `slow`, or a blow his guard took: it rests on the skin
// The drawn hand is where the stopped weapon is held. It is let go when the weapon comes back out, or when
// the hand, the turn or the time is past its limit, or when the blow killed him; then it does not stop at
// that man again until it is clear of him. All in one space (the samurai's model space), cm and s.
//
// blade_body.txt (shipped, empty: these numbers); live, any line:
//   off
//   most <cm>      how far the hand may be held from the player's (35)
//   turn <deg>     and the blade turned from the player's (95)
//   hold <s>       and for how long, held back more than 8 cm (0.6)
//   slow <cm/s>    slower than this the blade rests on him (250)
//   full <cm/s>    the speed of a deep cut (1800)
//   shallow <cm>   how deep a light cut goes (2)
//   deep <cm>      and a full one, at most 0.8 of the bone's thickness (8)
//   drag <share>   how much the blade lags along his skin (0.5)
//   stab <cm>      how deep a point goes (35)
//   stiff <share>  how hard the wound keeps the blade's way (0.6)
//   draw <cm/s>    how fast the point comes out (150)
//   give <cm>      how far his bone goes under the blade (5; needs hit_react.txt)
//   grow <x>       his shapes (1)
//   brute <x>      a brute's, times this too (1.25)
//   buzz <share>   the drag felt in the hand (0.5)

#include <cmath>
#include <cstdint>
#include <cstring>
#include <string>

#include "game/BoneGive.h"       // kBones, CheckPose, the roles
#include "game/DeathProbe.h"     // NextWord, NumberWord
#include "game/WeaponCollide.h"  // Shape, Points, Closest

namespace tsv::bladebody {

using bladetouch::Correction;
using bladetouch::Dot;
using weaponcollide::kPieces;
using weaponcollide::kPoints;
using weaponcollide::Shape;

struct Config {
    bool on = false;
    float most = 35.0f, turn = 95.0f, hold = 0.6f;
    float slow = 250.0f, full = 1800.0f;
    float shallow = 2.0f, deep = 8.0f, drag = 0.5f;
    float stab = 35.0f, stiff = 0.6f, draw = 150.0f;
    float give = 5.0f, grow = 1.0f, brute = 1.25f, buzz = 0.5f;
    bool operator==(const Config&) const = default;
};

inline Config Parse(bool exists, const std::string& text) {
    Config c;
    c.on = exists;
    struct Word {
        const char* name;
        float* value;
        float lo, hi;
    };
    const Word words[] = {
        {"most", &c.most, 5, 80},       {"turn", &c.turn, 20, 120},   {"hold", &c.hold, 0.05f, 2},
        {"slow", &c.slow, 20, 1500},    {"full", &c.full, 300, 5000}, {"shallow", &c.shallow, 0, 15},
        {"deep", &c.deep, 0, 25},       {"drag", &c.drag, 0, 1},      {"stab", &c.stab, 2, 80},
        {"stiff", &c.stiff, 0, 1},      {"draw", &c.draw, 20, 3000},  {"give", &c.give, 0, 20},
        {"grow", &c.grow, 0.5f, 2},     {"brute", &c.brute, 0.5f, 2}, {"buzz", &c.buzz, 0, 1},
    };
    size_t at = 0;
    std::string word, value;
    while (deathprobe::NextWord(text, &at, &word)) {
        if (word == "off") c.on = false;
        for (const Word& w : words) {
            if (word != w.name) continue;
            const size_t back = at;
            float v = 0.0f;
            if (deathprobe::NextWord(text, &at, &value) && deathprobe::NumberWord(value, w.lo, w.hi, &v)) *w.value = v;
            else at = back;
        }
    }
    return c;
}

// --- His body ------------------------------------------------------------------------------------------

struct Cap {
    float a[3] = {}, b[3] = {};
    float r = 0.0f;
    int role = -1;
};
inline constexpr int kMostCaps = ragdoll::kRoles;
inline constexpr int kMostBodies = 6;

struct Body {
    uintptr_t id = 0;
    bool weak = false;  // the last blow that landed on him would kill him now
    int count = 0;
    Cap caps[kMostCaps];
    float bone[ragdoll::kRoles][16] = {};  // each role's joint, its rows 1 long
};

inline void Copy(const ragdoll::Vec3& v, float out[3]) {
    out[0] = v.x;
    out[1] = v.y;
    out[2] = v.z;
}

// From his 17 joints' matrices (any one space), each thickness times `grow`. False: not a body's pose.
inline bool BodyOf(const float bones[ragdoll::kRoles][16], float grow, Body* out) {
    ragdoll::Vec3 at[ragdoll::kRoles];
    for (int r = 0; r < ragdoll::kRoles; ++r) {
        std::memcpy(out->bone[r], bones[r], sizeof(out->bone[r]));
        for (int row = 0; row < 3; ++row) {
            float* v = out->bone[r] + row * 4;
            const float l = std::sqrt(Dot(v, v));
            if (!(l > 0.2f && l < 5.0f)) return false;
            for (int k = 0; k < 3; ++k) v[k] /= l;
            v[3] = 0.0f;
        }
        out->bone[r][15] = 1.0f;
        at[r] = ragdoll::V3(bones[r][12], bones[r][13], bones[r][14]);
    }
    int bad = -1;
    float cm = 0.0f;
    if (!bonegive::CheckPose(at, &bad, &cm)) return false;
    out->count = 0;
    const auto add = [&](const ragdoll::Vec3& a, const ragdoll::Vec3& b, float r, int role) {
        Cap& c = out->caps[out->count++];
        Copy(a, c.a);
        Copy(b, c.b);
        c.r = r * grow;
        c.role = role;
    };
    for (const bonegive::Bone& b : bonegive::kBones) {
        if (b.to >= 0) add(at[b.role], at[b.to], b.thick, b.role);
        else if (b.on > 0.0f) add(at[b.role], at[b.role] + ragdoll::Unit(at[b.role] - at[b.from]) * b.on, b.thick, b.role);
    }
    // Across him: a man is wider than he is deep, and the spine's own capsules are as deep as he is.
    add(at[ragdoll::kUpperArmL], at[ragdoll::kUpperArmR], 8.0f, ragdoll::kChest);
    add(at[ragdoll::kThighL], at[ragdoll::kThighR], 10.0f, ragdoll::kPelvis);
    return true;
}

// --- The weapon against one bone -------------------------------------------------------------------------

struct Near {
    bool found = false;
    float gap = 1.0e9f;  // cm from the skin; below 0 under it
    float n[3] = {};     // from the bone toward the weapon
    int piece = -1;      // of the blade
    float s = 0.0f;      // along that piece, 0 to 1
    float t = 0.0f;      // along the bone
};

// Only the blade meets him, not the handle and the fist.
inline Near NearCap(const float P[kPoints][3], const Cap& c) {
    Near best;
    for (int i = 1; i < kPieces; ++i) {
        Near h;
        float on[3], bone[3];
        const float dist = weaponcollide::Closest(P[i], P[i + 1], c.a, c.b, &h.s, &h.t, on, bone);
        if (!std::isfinite(dist)) continue;
        for (int k = 0; k < 3; ++k) h.n[k] = dist > 1.0e-4f ? (on[k] - bone[k]) / dist : k == 2 ? 1.0f : 0.0f;
        h.found = true;
        h.piece = i;
        h.gap = dist - c.r;
        if (h.gap < best.gap) best = h;
    }
    return best;
}

// --- The contact ---------------------------------------------------------------------------------------

enum class Kind : uint8_t { None, Slash, Stab, Press };
inline const char* KindName(Kind k) {
    return k == Kind::Slash ? "a slash" : k == Kind::Stab ? "a stab" : k == Kind::Press ? "a press" : "nothing";
}
enum class End : uint8_t { None, Out, Far, Turned, Long, Killed, Gone, Off, Jump, Count };
inline const char* EndName(End e) {
    switch (e) {
        case End::Out: return "it came out";
        case End::Far: return "the hand too far";
        case End::Turned: return "turned too far";
        case End::Long: return "held long enough";
        case End::Killed: return "the blow killed him";
        case End::Gone: return "he is gone, down or in a move";
        case End::Off: return "the weapon may not stop now";
        case End::Jump: return "the hand jumped";
        default: return "held";
    }
}

inline constexpr float kStep = 1.5f;       // cm: the finest step of the walk
inline constexpr float kRest = 8.0f;       // cm held back that count toward `hold`
inline constexpr float kHisMost = 12.0f;   // cm a man who walks into a still blade may push it
inline constexpr float kLagMost = 15.0f;   // cm it lags along the skin
inline constexpr float kPast = 0.15f;      // s at a limit before it is let go
inline constexpr float kQuick = 0.05f;     // s to glide through a man it killed
inline constexpr float kTipCm = 10.0f;     // a stab begins this near the tip
inline constexpr float kAlongTip = 0.75f;  // and its way is this much along the blade

// One contact's story, for the log.
struct Story {
    uintptr_t id = 0;
    int role = -1;
    Kind kind = Kind::None;
    End end = End::None;
    bool his = false;      // he came to the blade
    bool guarded = false;  // his guard took the blow
    float along = 0.0f;    // cm along the weapon
    float speed = 0.0f;    // cm/s of the blade there
    float power = NAN;     // the blow's, when one landed
    float depth = 0.0f;    // cm, the most
    float held = 0.0f;     // s
    float hand = 0.0f, blade = 0.0f, turn = 0.0f;  // the most: cm, cm, rad
};

struct Result {
    Correction fix;
    float pivot[3] = {};
    bool held = false;
    bool began = false;  // this image
    bool ended = false;  // this image: `story` is whole
    Story story;
    float push = 0.0f;  // cm: the weapon's farthest point from the player's, now
    // His bone's give: how far, which way and where.
    float give = 0.0f;
    float giveWay[3] = {}, giveAt[3] = {};
};

// How deep a cut goes: by its speed, and once the blow is judged by its power (0.5 light, 1.2 and more full).
inline float DepthOf(const Config& c, float speed, float power, float hands, float radius) {
    const float by = std::isfinite(power) ? (power - 0.4f) / 0.8f : (speed - c.slow) / std::fmax(1.0f, c.full - c.slow);
    const float two = 1.0f + 0.2f * std::fmin(1.0f, std::fmax(0.0f, hands - 1.0f));
    const float share = std::fmin(1.0f, std::fmax(0.0f, by));
    return std::fmin(0.8f * radius, (c.shallow + (std::fmax(c.shallow, c.deep) - c.shallow) * share) * two);
}

class Contact {
public:
    bool held() const { return kind_ != Kind::None; }
    uintptr_t who() const { return kind_ != Kind::None ? story_.id : 0; }

    // A blow of this weapon landed on `id` (RealHit.cpp): its power, and whether it killed him.
    void Landed(uintptr_t id, float power, bool killed) {
        if (killed) {
            if (who() == id) killed_ = true;
            else passing_ = id;
        } else if (who() == id) {
            story_.power = power;
            if (kind_ == Kind::Press && !story_.his) kind_ = story_.kind = Kind::Slash;
        }
    }
    // His guard took it: it goes no deeper than the skin.
    void Guarded(uintptr_t id) {
        if (who() != id) return;
        story_.guarded = true;
        if (kind_ == Kind::Slash) kind_ = story_.kind = Kind::Press;
    }

    // `frame`: the weapon as the player holds it; `bodies` in the same space. Called once an image (a repeated
    // pose, the second eye's, gives the same answer).
    Result Update(const float frame[16], const Shape& shape, float hands, const Body* bodies, int count,
                  const Config& c, bool active, float dt, float turnLength) {
        Result out;
        float P[kPoints][3];
        weaponcollide::Points(shape, frame, Correction(), P);
        bladetouch::ToWorld(shape.hand, frame, out.pivot);
        bool ok = dt >= 0.0f && dt <= 0.5f;
        for (int k = 0; k < 16; ++k) ok = ok && std::isfinite(frame[k]);
        const bool jumped = valid_ && ok && !(bladetouch::Distance(out.pivot, pivot_) < weaponcollide::kJump);
        if (!ok || jumped) {
            if (held()) Finish(&out, End::Jump);
            const uintptr_t passing = passing_;
            *this = Contact();
            passing_ = passing;
            out.fix = Correction();
            return out;
        }
        std::memcpy(pivot_, out.pivot, sizeof(pivot_));
        const float keep = std::exp(-dt / fade_);
        for (int k = 0; k < 3; ++k) {
            glide_.turn[k] *= keep;
            glide_.move[k] *= keep;
        }
        since_ += dt;
        bool moved = !valid_;
        float gone = 0.0f;
        for (int i = 1; i < kPoints && valid_; ++i) gone = std::fmax(gone, bladetouch::Distance(P[i], last_[i]));
        moved = moved || gone > 1.0e-3f;
        Correction fix;
        if (!active) {
            if (held()) LetGo(&out, End::Off, false);
            valid_ = false;
            passing_ = 0;
        } else {
            // The man it goes through: until it is clear of him.
            if (passing_) {
                const Body* b = Find(bodies, count, passing_);
                bool in = false;
                for (int i = 0; b && i < b->count && !in; ++i) in = NearCap(P, b->caps[i]).gap < 0.5f;
                if (b && !in) passing_ = 0;
            }
            if (!held() && valid_ && moved) Meet(&out, frame, shape, bodies, count, c, P, gone);
            if (held()) {
                const Body* b = Find(bodies, count, story_.id);
                if (killed_) LetGo(&out, End::Killed, true);
                else if (!b) LetGo(&out, End::Gone, false);
                else Hold(&out, &fix, frame, shape, hands, *b, c, dt, turnLength, P);
            }
            valid_ = true;
        }
        if (held()) fix_ = fix;
        for (int k = 0; k < 3; ++k) {
            out.fix.turn[k] = (held() ? fix_.turn[k] : 0.0f) + glide_.turn[k];
            out.fix.move[k] = (held() ? fix_.move[k] : 0.0f) + glide_.move[k];
        }
        out.held = held();
        if (out.held) out.story = story_;
        out.push = Moved(shape, frame, out.fix);
        if (moved || !valid_) {
            std::memcpy(last_, P, sizeof(last_));
            wasCount_ = 0;
            for (int i = 0; i < count && i < kMostBodies; ++i) was_[wasCount_++] = bodies[i];
            since_ = 0.0f;
        }
        return out;
    }

private:
    static const Body* Find(const Body* bodies, int count, uintptr_t id) {
        for (int i = 0; i < count; ++i) {
            if (bodies[i].id == id) return &bodies[i];
        }
        return nullptr;
    }
    static float Moved(const Shape& shape, const float frame[16], const Correction& fix) {
        float player[kPoints][3], drawn[kPoints][3], most = 0.0f;
        weaponcollide::Points(shape, frame, Correction(), player);
        weaponcollide::Points(shape, frame, fix, drawn);
        for (int i = 0; i < kPoints; ++i) most = std::fmax(most, bladetouch::Distance(player[i], drawn[i]));
        return most;
    }
    static void Direction(const float v[3], const float bone[16], float out[3]) {  // a bone's own, in the space
        float r[3];
        for (int k = 0; k < 3; ++k) r[k] = v[0] * bone[k] + v[1] * bone[4 + k] + v[2] * bone[8 + k];
        std::memcpy(out, r, sizeof(r));
    }
    static void Own(const float v[3], const float bone[16], float out[3]) {  // and back
        const float r[3] = {Dot(v, bone), Dot(v, bone + 4), Dot(v, bone + 8)};
        std::memcpy(out, r, sizeof(r));
    }
    // A place of the weapon's line, `z` along it, in its own space (it may be curved).
    static void At(const Shape& shape, float z, float out[3]) {
        int i = 1;
        while (i + 2 < kPoints && z > shape.local[i + 1][2]) ++i;
        const float d = shape.local[i + 1][2] - shape.local[i][2];
        weaponcollide::Lerp(shape.local[i], shape.local[i + 1], d > 1.0e-3f ? (z - shape.local[i][2]) / d : 0.0f, out);
    }
    static float Along(const Shape& shape, const Near& h) {
        return shape.local[h.piece][2] + (shape.local[h.piece + 1][2] - shape.local[h.piece][2]) * h.s;
    }

    void Finish(Result* out, End why) {
        story_.end = why;
        out->ended = true;
        out->story = story_;
        kind_ = Kind::None;
        killed_ = false;
    }
    void LetGo(Result* out, End why, bool quick) {
        passing_ = why == End::Out ? 0 : story_.id;
        for (int k = 0; k < 3; ++k) {
            glide_.turn[k] += fix_.turn[k];
            glide_.move[k] += fix_.move[k];
        }
        fix_ = Correction();
        fade_ = quick ? kQuick : weaponcollide::kFade;
        Finish(out, why);
    }

    // The first bone on the weapon's way from the last image to this one. Each bone is walked up to by
    // steps no longer than its distance, so a far one costs two looks.
    void Meet(Result* out, const float frame[16], const Shape& shape, const Body* bodies, int count, const Config& c,
              const float P[kPoints][3], float gone) {
        float first = 2.0f;
        Near hit;
        const Body* man = nullptr;
        int cap = -1;
        float hisV[3] = {};
        for (int m = 0; m < count; ++m) {
            const Body& b = bodies[m];
            if (b.id == passing_) continue;
            const Body* before = Find(was_, wasCount_, b.id);
            for (int i = 0; i < b.count; ++i) {
                const Cap& now = b.caps[i];
                const Cap& then = before && before->count == b.count ? before->caps[i] : now;
                const float his = std::fmax(bladetouch::Distance(now.a, then.a), bladetouch::Distance(now.b, then.b));
                const float way = gone + his;
                for (float f = 0.0f; f < first;) {
                    float at[kPoints][3];
                    Cap here = now;
                    for (int p = 0; p < kPoints; ++p) weaponcollide::Lerp(last_[p], P[p], f, at[p]);
                    weaponcollide::Lerp(then.a, now.a, f, here.a);
                    weaponcollide::Lerp(then.b, now.b, f, here.b);
                    const Near h = NearCap(at, here);
                    if (!h.found) break;
                    if (h.gap <= 0.0f) {
                        if (f <= 0.0f) {  // it was in him already: not stopped until it is clear of him
                            passing_ = b.id;
                            return;
                        }
                        first = f;
                        hit = h;
                        man = &b;
                        cap = i;
                        for (int k = 0; k < 3; ++k) {
                            hisV[k] = since_ > 1.0e-4f ? ((now.a[k] - then.a[k]) * (1.0f - h.t) +
                                                          (now.b[k] - then.b[k]) * h.t) / since_ : 0.0f;
                        }
                        break;
                    }
                    if (f >= 1.0f) break;
                    f = std::fmin(1.0f, f + std::fmax(h.gap, kStep) / std::fmax(way, 1.0e-3f));
                }
            }
        }
        if (!man) return;
        float v[3] = {};
        const bool timed = since_ > 1.0e-4f && since_ <= 0.25f;
        for (int k = 0; k < 3; ++k) {
            const float to = P[hit.piece][k] + (P[hit.piece + 1][k] - P[hit.piece][k]) * hit.s;
            const float from = last_[hit.piece][k] + (last_[hit.piece + 1][k] - last_[hit.piece][k]) * hit.s;
            v[k] = timed ? (to - from) / since_ : 0.0f;
        }
        const float speed = std::sqrt(Dot(v, v)), his = timed ? std::sqrt(Dot(hisV, hisV)) : 0.0f;
        const bool swing = speed >= c.slow && speed > his;
        if (swing && man->weak && speed >= 2.0f * c.slow) {  // it kills him: it goes through
            passing_ = man->id;
            return;
        }
        story_ = Story();
        story_.id = man->id;
        story_.role = man->caps[cap].role;
        story_.speed = speed;
        story_.along = Along(shape, hit);
        story_.his = !swing && his > speed && his > 30.0f;
        cap_ = cap;
        killed_ = false;
        back_ = past_ = 0.0f;
        depth_ = 0.0f;
        const float* bone = man->bone[story_.role];
        Own(hit.n, bone, side_);
        // Where on him, at the moment they met: the bone's own place then, which is its place now in its frame.
        const Cap& now = man->caps[cap];
        float skin[3], line[3];
        weaponcollide::Lerp(now.a, now.b, hit.t, line);
        for (int k = 0; k < 3; ++k) skin[k] = line[k] + hit.n[k] * now.r;
        weaponcollide::LocalIn(skin, bone, anchor_);
        zAt_ = story_.along;
        const bool point = story_.along > shape.local[kPoints - 1][2] - kTipCm &&
                           Dot(v, frame + 8) > kAlongTip * speed;
        kind_ = story_.kind = !swing ? Kind::Press : point ? Kind::Stab : Kind::Slash;
        if (kind_ == Kind::Stab) Own(frame + 8, bone, way_);
        out->began = true;
    }

    void Hold(Result* out, Correction* fix, const float frame[16], const Shape& shape, float hands, const Body& b,
              const Config& c, float dt, float turnLength, const float P[kPoints][3]) {
        const Cap& cap = b.caps[cap_ < b.count ? cap_ : 0];
        const float* bone = b.bone[cap.role];
        float over = 0.0f;  // cm the player has the blade past where it is held
        End why = End::None;
        if (kind_ == Kind::Stab) why = HoldStab(out, fix, frame, shape, bone, c, dt, P, &over);
        else why = HoldEdge(out, fix, frame, shape, hands, cap, bone, c, dt, turnLength, &over);
        float hand = std::sqrt(Dot(fix->move, fix->move)), turn = bladetouch::Angle(*fix);
        float blade = Moved(shape, frame, *fix);
        story_.held += dt;
        if (why == End::None) {
            // Past a limit it is dragged along at the limit, and after kPast let go: a full swing is past it in
            // two images, and would not be felt to stop at all.
            const float gone = std::fmin(c.most / std::fmax(hand, 1.0e-3f),
                                        story_.his ? kHisMost / std::fmax(blade, 1.0e-3f) : 1.0f);
            const float round = c.turn * hitreact::kDegree / std::fmax(turn, 1.0e-3f);
            const float share = std::fmin(gone, round);
            if (!std::isfinite(hand + turn + blade)) why = End::Far;
            if (share < 1.0f && why == End::None) {
                for (int k = 0; k < 3; ++k) {
                    fix->move[k] *= share;
                    fix->turn[k] *= share;
                }
                hand *= share;
                turn *= share;
                blade = Moved(shape, frame, *fix);
                past_ += dt;
                if (past_ > kPast) why = gone < round ? End::Far : End::Turned;
            }
            back_ = blade > kRest ? back_ + dt : 0.0f;
            if (back_ > c.hold) why = End::Long;
        }
        if (why != End::None) {
            LetGo(out, why, false);  // from where it was last held
            *fix = Correction();
            return;
        }
        story_.hand = std::fmax(story_.hand, hand);
        story_.blade = std::fmax(story_.blade, blade);
        story_.turn = std::fmax(story_.turn, turn);
        story_.depth = std::fmax(story_.depth, depth_);
        out->give = c.give * std::fmin(1.0f, over / 15.0f);
    }

    // The edge on him. The wound is a place on his bone, `depth_` under the skin, and the blade goes through it
    // however the hand turns and moves; the hand may draw the blade through it and slide it along the bone,
    // each with a lag. On the near side of the wound the blade is free.
    End HoldEdge(Result* out, Correction* fix, const float frame[16], const Shape& shape, float hands, const Cap& cap,
                 const float* bone, const Config& c, float dt, float turnLength, float* over) {
        const float want = kind_ == Kind::Slash ? DepthOf(c, story_.speed, story_.power, hands, cap.r) : 0.0f;
        depth_ = story_.held <= 0.0f ? want : want + (depth_ - want) * std::exp(-dt / 0.04f);
        float n[3], wound[3], u[3];
        Direction(side_, bone, n);
        bladetouch::ToWorld(anchor_, bone, wound);
        for (int k = 0; k < 3; ++k) {
            wound[k] -= n[k] * depth_;
            u[k] = cap.b[k] - cap.a[k];
        }
        const float across = Dot(u, n);
        for (int k = 0; k < 3; ++k) u[k] -= n[k] * across;
        const float lu = std::sqrt(Dot(u, u));
        for (int k = 0; k < 3; ++k) u[k] = lu > 1.0f ? u[k] / lu : 0.0f;
        const auto lag = [&](float cm) { return std::fmax(-kLagMost, std::fmin(kLagMost, c.drag * cm)); };
        // Which place of the blade is at the wound: as far from the hand as the wound is.
        const float tip = shape.local[kPoints - 1][2], guard = shape.local[1][2];
        const float free = shape.hand[2] + bladetouch::Distance(wound, out->pivot);
        if (free > tip + 2.0f) return End::Out;  // the tip is past it
        const float late = lag(free - zAt_);
        const float z = std::fmin(tip, std::fmax(guard + 1.0f, free - late));
        bladetouch::Plane p;
        At(shape, z, p.local);
        float own[3], off[3];
        bladetouch::ToWorld(p.local, frame, own);
        for (int k = 0; k < 3; ++k) off[k] = own[k] - wound[k];
        const float clear = Dot(off, n), slide = Dot(off, u), slid = slide - lag(slide);
        const float room = depth_ + (kind_ == Kind::Press ? 1.5f : 0.5f);
        if (clear > room) return End::Out;
        *over = std::fmax(0.0f, -clear);
        float to[3];
        if (clear < 0.0f) {
            for (int k = 0; k < 3; ++k) to[k] = wound[k] + u[k] * slid;
        } else {
            const float share = 1.0f - clear / room;
            for (int k = 0; k < 3; ++k) to[k] = own[k] + (frame[8 + k] * late - u[k] * lag(slide)) * share;
        }
        // Slid off the bone's end.
        float line[3], end[3];
        for (int k = 0; k < 3; ++k) {
            line[k] = to[k] - cap.a[k];
            end[k] = cap.b[k] - cap.a[k];
        }
        const float bones = std::sqrt(Dot(end, end)), at = bones > 1.0e-3f ? Dot(line, end) / bones : 0.0f;
        if (at < -cap.r - 5.0f || at > bones + cap.r + 5.0f) return End::Out;
        bladetouch::Shape turner;
        std::memcpy(turner.local[bladetouch::kHand], shape.hand, sizeof(shape.hand));
        for (int round = 0; round < 5; ++round) {
            float drawn[3];
            bladetouch::Place(*fix, out->pivot, own, drawn);
            const float l = bladetouch::Distance(to, drawn);
            if (!(l > 0.05f)) break;
            for (int k = 0; k < 3; ++k) {
                p.at[k] = to[k];
                p.out[k] = (to[k] - drawn[k]) / l;
            }
            *fix = bladetouch::Solve(frame, turner, &p, 1, *fix, turnLength);
        }
        std::memcpy(out->giveAt, to, sizeof(to));
        for (int k = 0; k < 3; ++k) out->giveWay[k] = -n[k];
        return End::None;
    }

    // The point in him: free along the wound, the blade turning round where it went in.
    End HoldStab(Result* out, Correction* fix, const float frame[16], const Shape& shape, const float* bone,
                 const Config& c, float dt, const float P[kPoints][3], float* over) {
        float in[3], way[3], to[3], axis[3], off[3];
        bladetouch::ToWorld(anchor_, bone, in);
        Direction(way_, bone, way);
        const float* blade = frame + 8;
        const float* tip = P[kPoints - 1];
        // Between the way it went in and the way from the hand to the wound: the blade turns round it.
        const float apart = bladetouch::Distance(in, out->pivot);
        const float stiff = apart > 5.0f ? c.stiff : 1.0f;
        for (int k = 0; k < 3; ++k) {
            to[k] = (in[k] - out->pivot[k]) / std::fmax(apart, 1.0f) * (1.0f - stiff) + way[k] * stiff;
            off[k] = tip[k] - in[k];
        }
        const float l = std::sqrt(Dot(to, to));
        if (!(l > 0.1f)) return End::Turned;
        for (int k = 0; k < 3; ++k) to[k] /= l;
        const float most = std::fmin(c.stab, shape.local[kPoints - 1][2] - shape.local[1][2] - 2.0f);
        const float deep = Dot(off, way);
        depth_ = std::fmax(std::fmin(deep, most), depth_ - c.draw * dt);
        if (depth_ <= 0.3f && deep <= 0.0f) return End::Out;
        weaponcollide::Cross(blade, to, axis);
        const float s = std::sqrt(Dot(axis, axis)), angle = std::atan2(s, Dot(blade, to));
        for (int k = 0; k < 3; ++k) fix->turn[k] = s > 1.0e-6f ? axis[k] / s * angle : 0.0f;
        float rel[3], gone = 0.0f;
        for (int k = 0; k < 3; ++k) rel[k] = tip[k] - out->pivot[k];
        bladetouch::PlaceDirection(*fix, rel, rel);
        for (int k = 0; k < 3; ++k) {
            fix->move[k] = in[k] + to[k] * depth_ - rel[k] - out->pivot[k];
            gone += fix->move[k] * fix->move[k];
        }
        gone = std::sqrt(gone);
        *over = gone;
        std::memcpy(out->giveAt, in, sizeof(in));
        for (int k = 0; k < 3; ++k) out->giveWay[k] = gone > 0.1f ? -fix->move[k] / gone : way[k];
        return End::None;
    }

    bool valid_ = false;
    float pivot_[3] = {};
    float last_[kPoints][3] = {};
    Body was_[kMostBodies];
    int wasCount_ = 0;
    float since_ = 0.0f;
    uintptr_t passing_ = 0;
    Kind kind_ = Kind::None;
    Story story_;
    int cap_ = 0;
    bool killed_ = false;
    float side_[3] = {}, anchor_[3] = {}, way_[3] = {};  // the bone's own frame
    float zAt_ = 0.0f, depth_ = 0.0f, back_ = 0.0f, past_ = 0.0f;
    float fade_ = weaponcollide::kFade;
    Correction fix_, glide_;
};

}  // namespace tsv::bladebody
