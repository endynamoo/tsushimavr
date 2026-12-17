#pragma once

#include <cstdint>
#include <string>

#include "game/Headwear.h"

namespace tsv::feature {
class Feature;
}  // namespace tsv::feature

// Jin's head, hair, mask and helmet in the view only (Headwear.h, docs/HEADWEAR.md,
// docs/HEAD-SHADOW-PLAN.md 6): the game's side. Install finds the places where the game's draw
// lists skip a draw whose mesh is empty (A and B, and D and E when found), the palette binder A
// and B call, and the main camera's and Jin's globals (each byte-checked, or found by its
// signature and checked again), and logs each as found or NOT found. Nothing is hooked until a
// part is hidden (head_view.txt hides his whole head by default) or the probe is on; with A or B
// missing, nothing is hidden and the old collapse stays. The skips are mid hooks that only set
// ZF on the game's own je for an empty mesh: his draw whose draw list's camera is the main
// camera, in first person, of a part hidden; every other draw (his shadow above all) is the
// game's.
namespace tsv::headwear {

// base: the game's image.
void Install(uintptr_t base);
// From the control thread, every half second: the switch files in `dir` (logs a change; hooks
// the game the first time a part is hidden or the probe is on; the probe's lines).
void Poll(const std::wstring& dir);
// From Jin's pose hook whenever the player sees through his eyes (play or a cutscene from his
// eyes). Parts are hidden only within 150 ms of it.
void NoteFirstPerson();
// Whether the head is left out of the view now (head_view.txt on, through his eyes, the eye near
// his skull), as a draw of it would be decided; and whether the draw skips are hooked. The bow on
// the back follows both (BowView.h). Any thread.
bool HeadLeftOut();
bool SkipsReady();
// The view left his eyes this image (the samurai creator's preview looks at him from outside):
// his head, hair, mask and helmet are drawn in the main view again at once, not 150 ms later.
// Any thread.
void LeaveFirstPerson();
// The part keys his model actually draws for its hair, beard, mask and head-piece groups, read
// from the model by the samurai creator (each group's parts, mesh +0x50): a key the built-in table
// (HeadwearKeys.h, from the hero_*.xmesh files) lacks is hidden through the eyes all the same, so
// every head piece the creator puts on (its GPU-simulated hair and ropes too) leaves the first-
// person view and stays in his shadow. Replaces the last set. Returns how many of them the
// built-in table did not have. Any thread.
int SetWornKeys(const uint64_t* keys, const Part* parts, int count);
// His draws hidden through the eyes only because of those keys, since the last call (the log's).
uint32_t TakeWornHits();

// head_view.txt (Headwear.h HeadView, docs/HEAD-SHADOW-PLAN.md 6): his whole head out of the
// main view only, on by default. From Jin's pose hook: whether the old head-joint collapse
// (CameraProbe CollapseHead) should run this pose. False with show_head.txt, and while the view
// hide is working; true (the fail-safe, logged "HEAD VIEW FALLBACK") when the game's draw sites
// were not found or hooked, or when the player has seen through his eyes for a second with no
// main-view draw of his head found.
bool CollapseHead(bool showHead);
// The view hide is working now (his head's main-view draws found in the last second).
bool HeadViewWorking();
// head_view.txt `follow` (HeadFollow.h): his head turns with the headset (on with head view on,
// unless `follow off`); `neckLimitDeg` gets `neck_limit` (default 60).
bool HeadFollow(float* neckLimitDeg);
// From Jin's pose hook through his eyes: the distance from the main camera to his skull, cm
// (head_view.txt's radius), and where the eye is: the radius applies only on foot (Headwear.h
// EyeAt). `placedCm`: in a cutscene from his eyes, the eye the mod places from his skull (the
// log's, -1 unknown).
void NoteEyeToHead(float cm, EyeAt at = EyeAt::OnFoot, float placedCm = -1.0f);

// The flying head (DecapFragmentGame.cpp, docs/DECAPITATION.md "Bout 359"): while `on`, the two
// skinned draw sites (A, B) note on their thread each record's binding, part and pass, so the
// palette binder (called for that record right after, on the same thread) can tell the main view's
// draws from the shadows'. Any thread.
void WatchDraws(bool on);
// The pass of the draw being bound on this thread: 1 the main view, 2 a shadow, 3 another camera,
// 0 unknown (no site record of this binding and part on this thread, or the sites not hooked).
int SitePass(uintptr_t binding, uintptr_t part);
// Whether the draw sites (A, B) and the main camera are there to tell the passes apart.
bool SitesWatchable();

// The feature table's row (src/feature/Features.cpp, docs/FEATURE-BASE.md P3): its install.
feature::Feature& TableRow();

}  // namespace tsv::headwear
