#pragma once

// The koiguchi: L3 (or a kick) with the left grip on a katana-class scabbard pushes the hilt up a
// few cm with the thumb, ready to draw. Its own system (docs/KOIGUCHI.md), so a change elsewhere
// cannot break it. No game or Windows code here (koiguchi_selftest).
//
// The owner, 2026-12-10: "The L3 hilt up function ... sometimes we make a change and this
// animation breaks, which means it needs its own system and it needs to be decoupled from where it
// is right now." On 2026-12-07 ThumbPress.h took the ROUTING of L3 out of the draw (who gets a
// press); this takes the MACHINE out: every bit of state and every rule of the slide-up lives in
// `Thumb` below. NativeDraw.h's SwordDraw owns one, feeds it what it knows (the left grip, the
// blade in the scabbard, the right hand), and only consumes what it says: the floor its travel
// eases to (`Floor`), the shorter pull that frees a pushed-up blade (`Loose`), and the output
// (`lift`, `thumbUp`, `pushed`).
//
// Who asks for it (the request): the slide-up of the weapon's class (ThumbPress.h RouteL3's
// `slideUp`: every L3 of a katana-class weapon; the tanto's class has none) or a kick (Mushin's
// one-image push, MushinGame.h TakeKickPush; the standoff's, retired 2026-12-08). Either, through
// `Pressed`. Only a press's first image counts, and only with the scabbard in the left grip and the
// blade in it (`Edge`).
//
// Verified in the headset (2026-12-07), and pinned frame by frame by koiguchi_selftest against
// tests/golden/koiguchi.txt:
//   - up kLift (4 cm; 8 until 2026-12-06, the owner asked for "a few cm"), eased in over about
//     0.08 s (the draw's travel follows Floor with exp(-dt / kEaseTime));
//   - held while the click is held, and at least kShowMs (a one-image kick still shows);
//   - let go of the click (not in a standoff, not with the right hand on the hilt, put away or
//     shown so): eased back down; let go of the scabbard: down at once;
//   - the right hand on the raised hilt: a pull past it draws (kStartHeld past the lift, never the
//     push alone, bout 208), and the blade is free at kFreeShare of its length (43 cm, not 52);
//   - with anchors, the right hand can push it back down: kPushFree of slack, the thumb follows,
//     and all the way in it has let go (the usual pull again).

#include <cmath>
#include <cstdint>

namespace tsv::koiguchi {

inline constexpr float kLift = 4.0f;           // cm the thumb pushes the hilt up
inline constexpr uint64_t kShowMs = 250;       // a push shows at least this long
inline constexpr float kPushFree = 2.0f;       // cm pushed down before the hilt goes with it
inline constexpr float kFreeShare = 0.5f;      // of the blade that frees it after a push (0.6 without)
inline constexpr float kEaseTime = 0.08f;      // s, the draw's easing toward Floor()

// What asks for a push in this image: the class's slide-up (RouteL3's slideUp) or a kick.
struct Request {
    bool slideUp = false;  // weapon::L3Route::slideUp
    bool kick = false;     // a kick's one-image push (Mushin)
};
inline bool Pressed(const Request& r) { return r.slideUp || r.kick; }

// The request of an image. The kick is only taken when the slide-up does not push already (as
// CameraProbe's `in.thumb || mushin::TakeKickPush()` always was): a kick sent while L3 is held
// (Mushin starts on that very L3) waits, and is taken on the image L3 is let go, which keeps the
// request up one image longer. `takeKick` takes it (MushinGame.h TakeKickPush).
template <class TakeKick>
Request Ask(bool slideUp, TakeKick&& takeKick) {
    Request r;
    r.slideUp = slideUp;
    r.kick = !slideUp && takeKick();
    return r;
}

// How far the thumb shows on the guard, 0 to 1, for a blade `travel` cm out: with it up to kLift,
// and fading out between kLift + 2 and kLift + 8 (further than a thumb reaches).
inline float GuardUp(float travel) {
    const float from = kLift + 2.0f, to = kLift + 8.0f;  // NativeDraw.h SmoothStep, inlined
    const float t = std::fmax(0.0f, std::fmin(1.0f, (travel - from) / (to - from)));
    return std::fmax(0.0f, std::fmin(1.0f, travel / kLift)) * (1.0f - t * t * (3.0f - 2.0f * t));
}

class Thumb {
public:
    // A new image, before the grips are taken in it: whether this is a push (the press's first
    // image, the scabbard held, the blade in it). A click with the blade out used to wait, and
    // then kept the next one 8 cm from all the way in.
    bool Edge(bool pressed, bool scabbardHeld, bool inside) {
        const bool edge = pressed && !was_ && scabbardHeld && inside;
        was_ = pressed;
        return edge;
    }

    // After the grips: up or down. `stowed`: put away, or shown so (Stored or Sheathed).
    void Step(bool edge, bool scabbardHeld, bool pressed, bool standoff, bool rightHolds,
              bool stowed, uint64_t now) {
        up_ = scabbardHeld && (up_ || edge);
        if (edge) {
            at_ = now;
        }
        // Let go of the click, a hilt the thumb holds up in the scabbard goes back down: not while
        // the right hand holds it (a draw or a push down goes on from there), and not in a
        // standoff, whose kick holds it up for the draw-cut.
        if (up_ && !pressed && !standoff && !rightHolds && stowed && now - at_ >= kShowMs) {
            up_ = false;
        }
        loose_ = loose_ || edge;  // for the rest of this draw
        if (edge) {
            lift_ = liftFrom_ = kLift;
            peak_ = -1.0e6f;  // from where the hand is now
        }
    }

    // The right hand can push a hilt that the thumb has raised back down (`may`: anchors, the
    // blade seated or drawing, not on its way in). The thumb goes with it, and has let go once it
    // is all the way in. A hand that comes back out takes it up again. Pushes are measured from
    // the furthest out (`out`, cm), so a small one does nothing.
    void PushDown(bool may, bool rightHolds, float out) {
        if (!may || !up_) {
            return;
        }
        if (!rightHolds) {
            liftFrom_ = lift_;  // it stays where it was pushed to
            peak_ = -1.0e6f;
            return;
        }
        peak_ = std::fmax(peak_, out);
        lift_ = std::fmax(0.0f, liftFrom_ - std::fmax(0.0f, peak_ - out - kPushFree));
        if (lift_ <= 0.0f) {
            up_ = false;
            pushedIn_ = true;
        }
    }

    // All the way in (travel under 0.5 cm), sliding after a push down, or put away with the thumb
    // off: it needs the thumb again for the shorter pull.
    void Seat(bool sliding, bool stowed, float travel) {
        if ((sliding && pushedIn_ && travel < 0.5f) || (stowed && !up_ && travel < 0.5f)) {
            pushedIn_ = loose_ = false;
        }
    }

    // Not known for a while (a menu or a load): nothing held up, the click as it is now.
    void Restart(bool pressed) {
        *this = Thumb{};
        was_ = pressed;
    }

    // Nothing holds it up any more: the hand let go of the hilt, or it goes in from the hand.
    void Release() { up_ = loose_ = pushedIn_ = false; }

    bool Up() const { return up_; }                    // the thumb holds the hilt up
    bool Loose() const { return loose_; }              // pushed up in this draw
    float Floor() const { return up_ ? lift_ : 0.0f; }  // cm the blade is held out
    // The blade's travel, eased toward Floor() by `back` (exp(-dt / kEaseTime)).
    float Settle(float travel, float back) const {
        const float floor = Floor();
        return floor + (travel - floor) * back;
    }

private:
    bool was_ = false;        // the request in the last image
    uint64_t at_ = 0;         // when the thumb last pushed the hilt up (ms)
    bool up_ = false;         // the thumb has pushed the hilt up
    bool loose_ = false;      // it has been pushed up in this draw
    bool pushedIn_ = false;   // and the right hand has pushed it down again
    float lift_ = 0.0f;       // how far the thumb holds it up (cm)
    float liftFrom_ = 0.0f;   // and how far it did before this push down
    float peak_ = 0.0f;       // the furthest out that the hand was since then
};

}  // namespace tsv::koiguchi
