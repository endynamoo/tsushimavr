#pragma once

// The game's pause count and the stray pause that stopped Jin on the shore (2026-12-11, "stuck
// on the shore after a new game": no walking, no sword). The pure part, tested by
// spirit_start_selftest; the game side is GamePauseGame.cpp.
//
// What the game does [static, build v1053.9.1110.1020, read from the player's own exe]:
// - `Pause(game, reasons)` `+0x59B390` on the game object `+0x1ED1FD0` adds 1 to game
//   `+0x80F24` on every call; the first one (the count was 0) makes an input context
//   (`+0x539D90`, set 0x10) and keeps it at game `+0x80F28`: **play's input stops**. Reason bit 1
//   also counts at `+0x80F38`, bit 2 at `+0x80F3C`, bit 4 (an options menu) at `+0x80F40`.
// - `Unpause(game, reasons)` `+0x59AE50` takes 1 from `+0x80F24` (never under 0); when it comes
//   to 0 it lets the input context go (play's input back), then takes the reasons' counts down.
//   With reasons 0 it touches no reason count.
// - The warp (its states named at `+0x180BD00`) pauses in its `LoadWorld` state's entry
//   (`+0x91A86F`: `Pause(game, (warp[+0x218] >> 2) & 1)`, then warp[+0x228] |= 0x20) and lets
//   go only in `Release` (`+0x915FD0` -> `+0x916074`) or `Done` (`+0x9149D0` -> `+0x914AF1`), each
//   `Unpause` with the same reasons when +0x228 has 0x20.
//
// The shore (tsushimavr.log 2026-12-11 15:25:55..15:37): the stamp's requests made the game run a
// warp (Jin was on the shore at 15:25:57.19, before the mod's own place at 15:26:00.4). At
// 15:25:56.262 the count went 0 -> 1 with no reason (reason 1, 2 and 4 all 0), and it stayed 1
// to the end of the log; no warp object was alive any more (a live read at 15:40: count 1 over
// the open menu's, no object with the warp's vtable `+0x1137A48`). So the warp ended without its
// Release or Done: its pause stayed, and with it the input context. `pace:` lines show the stick
// reaching the game ("stick in 144 (1.00 on average)") and Jin at "the game 0 cm/s (144 standing)"
// from 15:25:58.57 on, 1.7 s before the tutorial card (15:26:00.29) that bout 262 blamed.
// Restarting the game cleared it (a new game object, count 0): the release notes' workaround.
//
// The mod's answer (SpiritStart.h, under its own black and while it fades back in): a pause count
// above 0 with no reason count of the game's (1, 2 or 4) and no menu screen up is a stray; it is
// let go with the game's own `Unpause(game, 0)`, once per count, as the warp's Release would.

#include <cstdio>
#include <string>

namespace tsv::gamepause {

// The counts as the game keeps them (-1: not read).
struct Counts {
    int all = -1;
    int reason1 = -1;
    int reason2 = -1;
    int reason4 = -1;
};

// The pauses nothing of the game's accounts for: the count when no reason count (1, 2 or 4) is
// above 0 and no menu screen is up; 0 when something holds the game paused for a reason; -1 when
// the counts did not read.
inline int Stray(const Counts& c, bool menuUp) {
    if (c.all < 0 || c.reason1 < 0 || c.reason2 < 0 || c.reason4 < 0) return -1;
    if (menuUp || c.reason1 > 0 || c.reason2 > 0 || c.reason4 > 0) return 0;
    return c.all > 0 ? c.all : 0;
}

// "count 1 (reason 1: 0, reason 2: 0, options menus: 0)".
inline std::string Describe(const Counts& c) {
    char b[128];
    std::snprintf(b, sizeof(b), "count %d (reason 1: %d, reason 2: %d, options menus: %d)", c.all,
                  c.reason1, c.reason2, c.reason4);
    return b;
}

}  // namespace tsv::gamepause
