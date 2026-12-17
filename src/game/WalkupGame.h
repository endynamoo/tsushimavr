#pragma once

#include <cstdint>

#include "game/Walkup.h"

namespace tsv::feature {
class Feature;
}  // namespace tsv::feature

// walkup.txt (Walkup.h), the game's side: hooks on the script's btnk natives (each checked by
// its bytes; none hooked when one differs), which count every read of btnks 89..105 for the
// probe and answer a strike the mod pressed (Answers); the probe's lines; `bamboo repeat`'s
// task-graph request, save backup and reward guard (the game's thread); a stand completed by real
// cuts (its task asked Complete, the game's thread).
namespace tsv::walkup {

// Every native hooked (the game's reads can be answered).
bool Hooked();
// walkup.txt as last read (the control thread reads it every 500 ms).
Config Current();

// The mod's thread: answer the game's next reads of `btnk` as one press of its button. False
// when the hooks are not in or walkup.txt says `pad` (then the caller presses the pad).
bool Press(int btnk);
// A read of the press of `btnk` was answered yes at least once.
bool Answered(int btnk);
// A press no read saw within kLapseMs (then gone); *btnk is it.
bool TakeLapsed(int* btnk);
// The script's last read of each strike 94..99 (ms, GetTickCount64; 0 never).
void LastStrikeReads(uint64_t out[kStrikes + 1]);

// Bamboo by a real cut (Walkup.h section 10), any thread. AskBackup: back up the save folder now
// (the strike began; the completion waits for it). AskComplete: the game's thread asks the nearest
// bamboo stand's own task Complete (through the task graph's gate, after the backup) and logs the
// Resolve stat before and 5 s after.
void AskBackup();
void AskComplete();

// The stand cut in normal play (Walkup.h section 12; walkup.txt without `bamboo game`). MetBamboo:
// the swing path's blade met a stalk (any thread). FeedStand: each XR frame, what the player does
// at the stand's prompt. Each image (the game's thread) judges the swings, counts them at the
// nearest offered BambooGame location and asks its task Complete; TakeStandCue: what the hands
// feel and hear of it (the XR thread), true while there is one.
void MetBamboo(const BladeMeet& m);
struct StandFeed {
    bool prompt = false;    // its prompt is within kStandNear
    bool trigger = false;   // the right trigger pressed now at it
    bool facing = false;    // standing at it, facing it
    bool sheathed = false;  // the blade put away now
    bool button = false;    // B pressed now
};
void FeedStand(const StandFeed& f);
enum class StandCue : uint8_t { Begin, Cut, Last, Miss, Complete, Failed };
bool TakeStandCue(StandCue* out);

// The feature table's row (src/feature/Features.cpp): the hooks, walkup.txt's read and the
// probe's lines (control thread), `bamboo repeat` (each image).
feature::Feature& TableRow();

}  // namespace tsv::walkup
