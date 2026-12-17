#pragma once

// The bow on the back, out of the player's own view only (2026-12-17). Pure logic, tested in
// tests/bow_view_selftest.cpp; BowViewGame.cpp has the game's side, HeadwearGame.cpp the draws.
//
// The owner (2026-12-17, bout 368): "Hide the bow until we grab it like on the head hiding so that
// when we ride the horse or move erractically the bow does not clip the camera." That bout's log:
// the bow's grip sits 16 cm behind and 47 over the chest joint (BowPlace.h), and the view came
// within 2, 5 and 8 cm of it, and once inside it ("the view 18 cm from it (the least -1 ...)").
//
// So the bow is left out of the main view exactly as the head is (Headwear.h: the game's own skip
// of an empty mesh, draw by draw): its shadow, its place, its collision and the grab spot never
// change. It is out of the view only while ALL of these hold:
//   - it hangs on the back (the game's joint 5), and has for kSettleMs: the put-away is over and
//     MoveBow has laid it over the shoulder again;
//   - no hand has it: the left grip (BowGrips.h) and the game's own "in the hand" both show it,
//     from the same pose as the grab, so in the image drawn from that pose;
//   - the head is left out of the view now (headwear::HeadLeftOut): when the view backs up (the
//     kill camera, the samurai creator, a flat view) or the head is shown, the bow is too.
// A bow off the back (in the hand, dropped, thrown) and anyone else's are never touched: only the
// one model of the player's own stowed bow is compared.
//
// The game's "Hide bow and quiver" option (+0x1CF5301) is not used: it is one saved option for both
// things in every pass (the quiver would go too, and the shadow), and it is the player's own.
//
// The shield stowed on the back (BackSlot.h) by the same rules and the same skip, with one more: it
// leaves the view only while the eye is near it (NearView: leaning back, in the saddle), so it is
// seen over the shoulder otherwise. Its model is its own game object's, off any joint of his.
//
// head_view.txt word:  bow on|off   (default on; the shield's too)

#include <cstdint>

namespace tsv::bowview {

// On the back, with no hand on it, this long before it leaves the view.
inline constexpr uint64_t kSettleMs = 150;

enum class Why : uint8_t {
    Off,         // head_view.txt `bow off` (or the head view off): shown
    NoSkips,     // the game's draw skips are not hooked, or its model is not known: shown
    NoBow,       // no bow: nothing to hide
    InHand,      // a hand has it: shown
    OffBack,     // not on the back (dropped, thrown, on another joint): shown
    Settling,    // back on the back just now: shown for kSettleMs
    HeadShown,   // the head is drawn in the view too (backed up, outside, show_head): shown
    Clear,       // the stowed shield, not near the eye: shown
    Hidden,      // on the back: left out of the view
};

inline const char* WhyName(Why w) {
    switch (w) {
        case Why::Off: return "head_view.txt bow off, or the head view off";
        case Why::NoSkips: return "the draw skips are not hooked or its model is not known";
        case Why::NoBow: return "no bow";
        case Why::InHand: return "a hand has it";
        case Why::OffBack: return "it is off the back";
        case Why::Settling: return "it is back on the back, settling";
        case Why::HeadShown: return "the view is backed up or the head is shown";
        case Why::Clear: return "it is clear of the view";
        default: return "it is on the back";
    }
}

struct Input {
    bool on = true;         // head_view.txt: the head view on and `bow` on
    bool ready = true;      // the skips hooked and the bow's model known
    uint64_t item = 0;      // the player's own bow (0: none)
    bool onBack = false;    // attached to the game's back joint (5)
    bool inHand = false;    // the left grip has it, or the game has it in the hand
    bool headOut = false;   // the head is left out of the view now
    bool nearEye = true;    // it is near the eye (the shield: NearView; the bow: always)
    uint64_t now = 0;       // ms
};

class Stowed {
public:
    // Once a pose of the player's. The reason the bow is shown, or Hidden.
    Why Update(const Input& in) {
        const bool rests = in.item && in.onBack && !in.inHand;
        if (!rests || in.item != item_ || !resting_) {
            since_ = in.now;
        }
        resting_ = rests;
        item_ = in.item;
        why_ = Decide(in);
        return why_;
    }
    Why why() const { return why_; }
    bool hidden() const { return why_ == Why::Hidden; }

private:
    Why Decide(const Input& in) const {
        if (!in.item) return Why::NoBow;
        if (in.inHand) return Why::InHand;
        if (!in.onBack) return Why::OffBack;
        if (!in.on) return Why::Off;
        if (!in.ready) return Why::NoSkips;
        if (!in.headOut) return Why::HeadShown;
        if (!in.nearEye) return Why::Clear;
        return in.now - since_ < kSettleMs ? Why::Settling : Why::Hidden;
    }
    uint64_t item_ = 0;
    uint64_t since_ = 0;
    bool resting_ = false;
    Why why_ = Why::NoBow;
};

// The stowed shield is near the eye (cm from it, BackSlot.h ShieldDistance) within kNearCm, and stays
// so until kClearCm, so it never flickers at the edge. A distance not known is near.
inline constexpr float kNearCm = 22.0f;
inline constexpr float kClearCm = 28.0f;
inline bool NearView(float cm, bool was) { return !(cm >= (was ? kClearCm : kNearCm)); }

// Whether the instanced twins of the game's two draw lists (Headwear.h kSiteAI, kSiteBI) must be
// hooked for this bow too. A skinned part needs the palette binder, which only A and B call, so it
// is drawn there; a rigid part may go through a twin. `missed`: hidden for a second with nothing
// skipped at A or B.
inline bool NeedsTwins(int rigidParts, bool missed) { return rigidParts > 0 || missed; }

}  // namespace tsv::bowview
