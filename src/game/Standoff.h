#pragma once

#include <cstdint>
#include <string>

// Standoffs in VR, the game's side (docs/STANDOFF-PLAN.md, docs/STANDOFF-STATUS.md). The rules
// are in StandoffInput.h and StandoffChain.h. standoffs.txt turns it on (on by default: the
// owner's rule of 2026-12-03, every gameplay feature ships on). The left grip on the scabbard
// with the thumb resting on the thumb rest for a beat, facing enemies, starts the game's
// standoff (the left stick click never does); its cameras stay in Jin's eyes; the controllers
// buzz on its steps and on the enemy's attack. While the game's CStandoffHelper says a
// standoff waits, Y is held for the player and the hilt stays seated. The kick (L3, or a firm
// push up on the left stick, StandoffKick.h) pushes the hilt up: right after the enemy's
// attack begins it slows the game's time, and a real fast draw-cut lets Y go (the game's own
// standoff strike); too early or on a feint, Y goes up at once and the game judges it. The
// strike then has Jin's body, as the game's finishers do. After it,
// the chain: each real swing of the right hand taps Y for the game's next chained kill, which
// has his body the same way.
// That was `strike game`. Since 2026-12-06 (`strike own`, the default; the owner: "The standoff
// can be fixed if we follow the same rules as Mushin where we don't use animations, we just dash
// at and slice, but without Mushin"), the draw-cut keeps Y held and is the mod's own dash and
// hit (OwnDash.h, as Mushin's), the first strike of the dash chain (StandoffDash.h), and nothing
// of the game's takes Jin's body while the standoff or its chain runs (OwnRules).
//
// The probe (standoff_probe.txt, StandoffProbe.h) is separate and logs only.
namespace tsv::standoff {

// Polled: whether standoffs.txt is there, and its text ("phases 2 3" narrows the wait).
void SetVr(bool exists, const std::string& text);
bool VrOn();

// What the pose job knows of the katana and the right hand, each image (CameraProbe.cpp
// DriveDraw, after the draw by hand).
struct Hands {
    bool known = false;      // the sword's state is known
    bool tracked = false;    // the right hand is tracked
    float at[3] = {};        // the right wrist in the world, cm (the chain's swings)
    bool stored = false;     // in the scabbard, as the player sees it
    bool handle = false;     // the right hand holds its hilt there
    bool held = false;       // drawn, in the right hand
    float pull = 0.0f;       // cm the hand has pulled the hilt away (NativeDraw out.pull)
    float handSpeed = 0.0f;  // the right wrist, cm/s; large when it is not tracked
    bool scabbard = false;   // the left grip holds the scabbard (the kick: StandoffKick.h)
    bool click = false;      // the left stick click (L3) is down
    float stickUp = 0.0f;    // the left stick's push up, -1 to 1
    // cm from the right hand to where its grip takes the hilt (NativeDraw out.reach), -1 out
    // of reach: the hand at the hilt with no grip, then a draw, is the release (StandoffInput.h
    // TouchDraw).
    float reach = -1.0f;
};

// The pose job, each image: reads the helper's phase (image base `base`), holds or lets go of
// Y, and logs every step as "standoff: ...".
void Drive(uintptr_t base, const Hands& hands);

// The pose job, before the draw by hand: no draw by hand now (NativeDraw Input::standoff).
bool FreezeDraw();

// Any thread: the game's standoff strike has Jin's body now (realhit::Finishing).
bool StrikeHasBody();

// The pose job, each image before the draw by hand: the left grip on the scabbard
// (`scabbard`) with the sword in it (`stored`), and the left thumb on the thumb rest for a
// beat (StandoffInput.h RestBeat; the left stick touched without a thumb-rest sensor), facing
// enemies who allow it: the game's standoff start (D-pad up). `click`: the left stick click
// (L3) is down, which never starts one. Returns true on the image D-pad up goes out:
// NativeDraw then shows the thumb pushing the hilt up (the koiguchi), and no draw starts.
bool ThumbRest(bool scabbard, bool stored, bool click);

// The pose job, each image before the draw by hand: a kick (StandoffKick.h) went out on the
// last image, so NativeDraw shows the thumb pushing the hilt up (the koiguchi). Once a kick.
bool TakeKickPush();

// The pad's thread, as L3 goes down: L3 is the standoff's kick now (a standoff's wait, the
// scabbard held, no kick yet), not the test marker (miss_mark.txt).
bool KickTakesL3();

// The camera's thread (KindOf): while the game starts or runs a standoff, its own cameras are
// the player's, so the view stays in Jin's eyes ("screen" in standoffs.txt: not).
bool KeepView();

// The camera's thread, each update: the share of the walk-up's turn of the view to the first
// enemy (radians, counter-clockwise as a heading), 0 when there is none (StandoffInput.h
// TurnToward, TurnStep). Only during the walk-up.
float TakeViewTurn();

// Any thread: settled in a standoff (its wait, or past the walk-up): no corrections of the view
// (no auto-centre, the eye anchor held) until the strike or the end.
bool Settled();

// Any thread: a game's standoff runs (Watch, with standoffs.txt on). Its kick is the focus then,
// not Mushin's (MushinGame.h).
bool Running();

// The dash chain (StandoffDash.h): a strike the pose job asked for, for RealHit's camera update
// (the rays, the pull, the hit). Taken once.
struct ChainStrike {
    uintptr_t target = 0;
    int number = 0;          // 1 to `most`
    int most = 0;
    float apart = 0.0f;      // cm, when picked
    bool dismember = false;  // the roll says this kill dismembers
    float drawn = 0.0f;      // the roll's draw
    float chance = 0.0f;     // standoffs.txt "dismember"
    bool oneHit = false;     // the first strike of a perfect standoff: one hit kills
    bool drawCut = false;    // the draw-cut's own strike (the game's standoff or the ghost's)
};
bool TakeChainStrike(ChainStrike* out);
// Any thread: the dash chain lives (the time slowed for it). The blade's own hits then do
// Mushin's damage, and no game move (finisher, counter) is started: its real-ms times would cut
// it short in the slowed time.
bool DashChainOn();
// Any thread: the ghost standoff runs (StandoffGhost.h): the game refused one, and the mod's
// own has the kick (L3), the focus and the dash strikes. Mushin's kick waits until it is over.
bool GhostOn();
// A standoff (the game's or the ghost's) has started in this session: unlocks Mushin.
bool EverStarted();
// Any thread: the standoff's own rules hold (`strike own`, the default, and a game's standoff,
// the ghost's or the dash chain runs): no game move, finisher, end of suffering, paired reaction
// or LB press for the game; Jin keeps his body (StandoffDash.h OwnRulesHold).
bool OwnRules();

}  // namespace tsv::standoff
