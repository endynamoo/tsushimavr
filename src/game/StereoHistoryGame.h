#pragma once

// Native stereo, workstream C, in the game (StereoHistory.h, docs/NATIVE-STEREO.md B12-C):
// history_keep=, present_key=, pace=, eye_size=, hang_guard=. Nothing here runs unless
// native_stereo.txt said `on` at start and the second render's calls were all found
// (SyncStereoGame.cpp calls Install then); every function below is a no-op otherwise.

#include <cstdint>
#include <string>

namespace tsv::capture {
struct RenderedView;
}  // namespace tsv::capture

namespace tsv::stereohistory {

// From syncstereo::Install, once, with `on` and the plan found: checks its places in the game's
// image and makes the two read-only/skip hooks (the TAA history copy, the Present wrapper's
// frame id) and the hang watch. `text` is native_stereo.txt's text at start.
void Install(uintptr_t base, const std::wstring& dir, const std::string& text);

// From syncstereo's poll of native_stereo.txt (game thread, twice a second): the words now;
// logs each change, and every 10 s what each word did.
void OnText(const std::string& text, uint64_t now);

// From the temporal update's hook (SyncStereoGame.cpp OnTemporal), phase 0 the left eye's
// render, 1 the right's: whether this eye's own last camera goes in as its previous one
// (history_keep=left for the left eye; history_eyes=1 working for both).
bool OwnPreviousCamera(int phase);

// history_eyes=1, around the second render's calls (game thread, SyncStereoGame.cpp RunSecond):
// the right eye's own temporal sets swapped into the AA object, and back after. `rightEye`: the
// second render is the right eye (eyes=1, folded in); `camera` the main view.
void RightBegin(uintptr_t camera, bool rightEye);
void RightEnd();

// Game thread, between RightBegin and RightEnd: the groups swapped in for this right render with a
// history to keep (bit 0 the TAA's, bit 1 the screen effect's; 0 at their first use, when they
// start empty). fix/ns-right-fsr-missing: our camera cut is kept from their readers.
int RightOwnGroups();

// From the second render, where its crash guard would be cleared: false with hang_guard=1 (the
// guard stays for the run). Logs once.
bool ClearsGuardNow();

// The camera's records for this tick, keyed by the engine's frame counter: eye 0 from the
// camera hook (a pair's left eye), eye 1 from camera::RecordSecondEye (the right eye).
void NoteView(int eye, const capture::RenderedView& view);

// The present path (HeadTracking.cpp OnGameFrame), first, on the presenting thread: takes the
// frame id the Present wrapper's hook left on this thread, and the present's place in it.
void NotePresent();

// The present path, with the record found the old way: with present_key=frame and native pairs,
// replaced by the record for (this present's id, its place) when there is one.
void KeyedView(capture::RenderedView* view, bool pairsPerTick);

// The fps cap (HeadTracking.cpp PaceGamePresent): true when this present must not wait
// (pace=pair: a pair's second present). `secondRender`: the wait is asked while a pair's second
// render runs (the cap waiting on the game's thread, at its frame-generation call).
bool PaceSkipsThisPresent(bool pairsPerTick, bool secondRender = false);

}  // namespace tsv::stereohistory
