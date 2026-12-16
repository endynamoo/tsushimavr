#pragma once

#include <cstdint>
#include <string>

#include "game/Challenge.h"

namespace tsv::feature {
class Feature;
}  // namespace tsv::feature

// The challenge, the game's side (docs/CHALLENGE.md). The rules are in Challenge.h. It replaced
// the scripted standoff (standoffs.txt, retired 2026-12-08): no D-pad up, no game standoff, no
// cameras, no kick, no held Y.
//
// The threads: the pose job (CameraProbe.cpp DriveDraw) reads the thumb-rest gesture (ThumbRest)
// and runs the challenge each image (Drive); the draws and pulls are noted where they happen
// (NoteDraw, the pose job's); a flash's own cut goes to RealHit's camera update as Iai's do
// (iai::SendChallengeStrike), whose answer comes back by CutOver; the alert of the enemies is made
// on the game's thread (GameThreadStep, from the main view's camera update).
namespace tsv::challenge {

// The control thread: whether challenge.txt is there, and its text (Challenge.h Parse).
void SetSettings(bool exists, const std::string& text);
Settings Current();

// The pose job, each image before the draw by hand: the left grip on the scabbard (`scabbard`)
// with the katana in it (`stored`) or drawn in a hand (`drawn`, a longer rest), and the left
// thumb on the thumb rest for a beat (ThumbRest.h; the left stick touched without a thumb-rest
// sensor). `click`: L3 is down (never a start). `grip` and `reach`: the left grip closed and the
// hand's distance to the scabbard's hold (cm, -1 not known), for the near miss's line and buzz.
// True on the image the challenge is asked for.
struct Gesture {
    bool scabbard = false;
    bool stored = false;
    bool drawn = false;
    bool gone = false;
    bool grip = false;
    float reach = -1.0f;
    bool click = false;
    int katanaSide = -1;  // the hand that holds the drawn katana (0 left, 1 right; -1 none)
};
// Also the war horn's (ChallengeOverhaul.h WarHorn): a raise of the scabbard's hand or the katana's
// over the head, or this gesture, then a clap of the two controllers.
bool ThumbRest(const Gesture& gesture);

// Something came into a hand: a draw, a take or a pull (`side`: 0 left, 1 right). Any thread;
// taken by the next Drive.
void NoteDraw(Source source, int side);

// The pose job, each image (after the draw by hand): the challenge's life (Challenge.h Run), the
// flash's strike, the chain-slash's links (realhit::AskChainDash), the slow beat if any (the
// focus slot, clockslot::WantStandoff) and the log. `slashSpeed`: the right wrist against Jin's
// body, cm/s (1e9: not tracked); `blade`: a blade is in a hand (the chain-slash's slash).
void Drive(uintptr_t base, float slashSpeed, bool blade);

// Any thread: a challenge runs.
bool Active();
// Any thread: the slow beat after a cut runs (no game move then: its real-ms times would run
// short in the slowed time).
bool Slowed();
// A challenge has started in this session: unlocks Mushin (it was the first standoff before).
bool EverStarted();

// RealHit's camera update: the challenge's flash's own cut is over (iai::StrikeOver).
void CutOver(uintptr_t target, bool landed, bool killed);

// The game's thread, each image of the main view: the alert asked by a start (the encounters'
// alarm, FortressGame.h RaiseAlarmFor), the war horn's alarm, the Oni wave's call
// (fortressreact::CallOniWave) and the terror's Stumbles (knockdown::RequestStumble).
void GameThreadStep();

// The feature table's row (src/feature/Features.cpp, docs/FEATURE-BASE.md P2):
// the alert's step, every image.
feature::Feature& TableRow();

}  // namespace tsv::challenge
