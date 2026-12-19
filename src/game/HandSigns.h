#pragma once

#include <cmath>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "game/VrMenu.h"

// Hand signs (2026-12-07, build/housekeeping/captures/HAND-SIGN-SPELLS-RESEARCH.md): the
// "seal stance" and its signs. Both names are the mod's own.
//
// The seal stance: the prayer clap (game/VrMenu.h's gesture: both grips and both triggers, the
// controllers together and side by side in front of the chest) with nothing in either hand,
// held 0.3 s. Then each controller's turn is taken as its baseline; the stance lasts while
// both grips are held (the triggers may relax).
//
// A sign: each hand tipped about its own X axis (OpenXR's grip pose: +X is the palm's normal,
// so with the palms together both point to the player's right, and a turn about X keeps the
// palms pressed together while the fingers sweep forward or back). Per hand:
//   d = q0^-1 q (the turn since the baseline, in the hand's frame); twist = 2 atan2(d.x, d.w),
//   swing = 2 acos(sqrt(d.w^2 + d.x^2)) (the part off the axis); angle = -twist, so +90 is
//   the fingertips tipped forward, away from the chest (to be confirmed by probe P1).
// Each hand's angle is binned to 45-degree steps (-4..+4, +-4 the same bin, 180) when it is
// within `tolerance` of the step; between steps the last bin is kept (no flicker). A hand
// turned more than `purity` off the axis is unclear: nothing is accepted. The sign is the pair
// (left bin, right bin); (0, 0) is neutral.
//
// Accepting: a sign held `hold` s (not neutral) is accepted; the same sign counts again only
// after the hands left it (neutral or another sign). A sign passed on the way to the next one
// (one hand going on the same way, no neutral between) is replaced by it, so tipping slowly
// through 45 to 90 is one sign. Up to kMaxSigns signs make a chain; `timeout` s with no new one
// clears it (a fizzle). Once the chain is the start of a longer spell, a sign that goes on with
// no spell is passed over, not added (PassedOver, 2026-12-15: a hand caught between two signs).
// A chain that is a spell and that no longer spell starts with casts at
// once (auto-cast, unless "noautocast"); otherwise it casts when both triggers are let go with
// an exact match, and fizzles if it matches nothing. With auto-cast, a chain that is a spell but
// also the start of a longer one casts too when no other sign comes for kAloneS, when both grips
// are let go and when the hands part (2026-12-17). A cast ends the stance.
//
// Cancel: either grip let go, the hands more than kApartCancel apart (or untracked) for
// kApartS, a weapon taken or anything else that makes the hands busy (VrMenu's Busy, the tanto
// or any weapon, riding, down, a cutscene, a menu), `idle` s with no sign.
//
// After the stance ends (a cast, a cancel), every grip and trigger stays kept from the game
// until all four are let go, and the fists stay muted kMuteAfterS after that.
//
// Spells come from hand_signs.txt (the game folder; the feature is off without it):
//   spell <id> [as <effect>] <sign> [<sign> ...]
//                                    a sign: L<deg>, R<deg> or both (L-45R+90); steps of
//                                    `step`. `as`: several chains may cast one effect (the
//                                    effects the mod knows: ghost_host, guide); without it the
//                                    id is the effect.
//   hold <s>  tolerance <deg>  timeout <s>  purity <deg>  idle <s>
//   step <deg>                       15, 30, 45 (the default) or 90: the angles' steps
//   noautocast                       only cast on the triggers' release
//   probe                            log both hands' angles while in the stance (P1)
//   menutap <s>                      the clap let go within <s> s (0.2..3) with no sign made
//                                    opens the VR menu (the clap's old meaning; off without it)
//   settle <s>                       the clasp between a school's sign and its art's (0..1, 0.1;
//                                    0: none): after a sign that only starts spells, the next
//                                    angle sign counts once both hands have been back near
//                                    upright (within `tolerance` of 0) this long. The rhythm is
//                                    "school, clasp, art" (docs/JUTSU-TREE.md 2.1): in a school
//                                    whose arts use all four one-hand signs, a hand that arrives
//                                    first on its way to the art would make another art's sign.
//                                    The tips (out, in) are not held back, and a chain that can go
//                                    on only one way needs no clasp (nothing to mistake it for).
//                                    The clasp is never the only way (2026-12-17: the owner's hands
//                                    can cross it in about 0.05 s): the art's sign held `settle` longer
//                                    than `hold` counts without it.
//   poses on|off|classic             Jin's hands clasp in the stance and take each sign's
//                                    shape, the palms snapped to the steps (SignPose.h);
//                                    on when not named; classic: without the 2026-12-18
//                                    character poses (clap, neutral, out, in, the one-hand seal)
//   jutsu_sounds on|off              the jutsu's synthesized sounds (JutsuSound.h): a tick for
//                                    each sign, the cast's release, the fizzle, the realm's drone
//   jutsu_volume <0..1>              their volume (0.6)
//   table                            the spells cast are this file's table (JutsuArts.h ActiveTable),
//                                    as before the player's own signs; without it each art casts by
//                                    its own chain of up to three signs, a level a sign (JutsuSigns.h,
//                                    docs/JUTSU-SIGNS.md), and the spell lines only seed those once
//   off                              the same as no file
// With no valid spell line the built-in table is used: ghost_host = R+90.
//
// Angles and diagonals (2026-12-08, the sign library's second form): a hand's angle may name
// its axis, x (the default, the tip about the palm's normal, as above), y or z (OpenXR's grip
// pose: y up the hand when it points ahead, z back toward the wrist), and two or three at once
// make a diagonal: Rx+90 is R+90, Ry-45 a turn about y, Rx+45y+45 a tip and a turn together.
// While no spell names y or z, the recognizer is exactly the first form (the swing-twist
// split and `purity`). Once one does, each hand's turn since the baseline is taken as a
// rotation vector (its axis times its angle, in the hand's frame, signs as x's: + is -twist),
// each axis binned on its own; a hand is clear only when all three are within `tolerance` of a
// step, and `purity` is not used.
//
// A stance that ends with no sign made says so (Output::noSign) with the biggest turn each hand
// reached about each axis (Output::peak), so the log shows how far from a sign the hands were
// (2026-12-09, docs/JUTSU.md: in the owner's eight stances of 2026-12-08 no hand passed 35 deg).
//
// Out and in (2026-12-14, the secret jutsu Shuradō: Kanashibari, Kanashibari.h; the owner: "out is
// 90 degrees to the left and in is 90 degrees to the right, like pointing into the center or
// pointing out from the center"): the jutsu's standard tips (OneHandSeal.h's), here made by BOTH
// hands at once. `out`: each hand tipped about 90 degrees away from the body's middle (the left
// hand's fingertips to the left, the right's to the right); `in`: each tipped toward the middle.
// Measured as the one-hand seal measures them: in the world, against the head's level frame
// taken when the stance began (WorldTip), the side part within kTipTolerance of 90 and the
// forward part under kTipPurity, held `hold` s. They are looked for only when the chain so far is
// the start of a spell whose next sign is one (NextTip); then no angle sign is taken, the
// hands may part up to kTipApartM (tipped hands move the controllers apart), and the triggers
// let go do not fizzle the chain. No other spell changes.
//
// Pure: tested in tests/hand_signs_selftest.cpp; xr/HeadTracking.cpp runs it on the XR thread.
namespace tsv::handsigns {

inline constexpr int kMaxSigns = 6;
inline constexpr float kStep = 45.0f;  // the default step
inline constexpr float kApartCancel = 0.27f;  // m between the controllers
inline constexpr float kApartS = 0.30f;       // that long
inline constexpr float kMuteAfterS = 0.30f;   // the fists stay muted after the stance
inline constexpr float kDegrees = 57.2957795f;
// out/in: 45..135 degrees to the side (2026-12-15: 40 before; the owner's log had a right hand at
// +46 when out was wanted)
inline constexpr float kTipTolerance = 45.0f;
inline constexpr float kTipPurity = 60.0f;     // and under this forward or back
inline constexpr float kTipApartM = 0.60f;     // while a tip is wanted, the hands may part this far
// The stance's grace (2026-12-15, the owner's log: `the stance ends: a grip let go` ten times a
// minute): one grip let go never ends it, and both let go end it only after this long; the
// triggers let go (a cast or fizzle) count only after this long too.
inline constexpr float kLetGoGraceS = 0.40f;
// The clap while it forms: a dropped frame of it (a press flickering) keeps the hold this long.
inline constexpr float kClapGraceS = 0.15f;
// The opposite pair (2026-12-15, the owner's "up/down" for Kanashibari's L+90R-90: the left only
// reached +33 twist, the right -72 with 50 swing, UNCLEAR): when both hands tip opposite ways,
// each at least kPairEachDeg, kPairTotalDeg apart in all (the log: +33 and -64 at the least), each hand's swing under kPairPurity,
// the pair sign (L+R- or L-R+) is taken, not the one hand's sign. Each hand's tip here is its
// whole fingertip tip forward or back in the world (FingerPitch: the twist and the swing that
// goes the same way), or the twist when that is bigger.
inline constexpr float kPairEachDeg = 30.0f;
inline constexpr float kPairTotalDeg = 95.0f;
inline constexpr float kPairPurity = 80.0f;
// The same-way pair (2026-12-16, docs/JUTSU-TREE.md 2.1: a left hand that reached -90 first opened
// the guide on the way to both back): when both hands tip the same way, each at least
// kSameEachDeg (their whole tips, swing under kPairPurity), and a spell goes on with the pair
// (L-90R-90, L+90R+90), no one-hand sign is taken for kSameHoldS while it forms: while the hand
// behind still goes on (kSameGoesDeg more within kSameGoesS; 2026-12-17: the owner's guide of bout 370
// was the left 64 back with the right resting 38 back, and it must not wait). And a one-hand
// sign taken anyway (the other hand slower still) is replaced by the pair when the other hand
// joins it the same way within kSameHoldS of its accept, with no neutral between.
inline constexpr float kSameEachDeg = 30.0f;
inline constexpr float kSameHoldS = 0.25f;
inline constexpr float kSameGoesDeg = 3.0f;
inline constexpr float kSameGoesS = 0.08f;
inline constexpr float kSettleS = 0.1f;   // `settle`'s default (0: off)
inline constexpr float kMostSettleS = 1.0f;
// A chain that is a spell and the start of a longer one (a sign the player knows that now also
// names a school: JutsuArts.h ActiveSigns, or a level I whose level II is learned: JutsuSigns.h) casts
// by itself after this long with no other sign (`alone <s>`; it was 1.5 s, the owner asked for about half
// a second, 2026-12-18).
inline constexpr float kAloneS = 0.6f;
inline constexpr float kLeastAloneS = 0.2f;
inline constexpr float kMostAloneS = 2.0f;

// The built-in table, when hand_signs.txt names no spell.
inline constexpr const char* kDefaultTable = "spell ghost_host R+90\n";

// The beta's table (2026-12-09, docs/JUTSU.md 2.3; the onryō's arts 2026-12-16,
// docs/JUTSU-TREE.md 2.1), shipped as hand_signs.txt (core/ShippedDefaults.h has the same text):
// x-axis signs only (the simple recognizer, so a sloppy tip still counts), steps of 90 with the
// widest tolerance, a 0.15 s hold, the quick clap opens the VR menu, the clasp between the school
// and the art (`settle`). The spells: the mod's own kept as they were (Ghost Host the right hand
// forward, the guide the left back, Genjutsu both forward, the secret Shuradō: Kanashibari the
// left forward with the right back, then both tipped out, then in); then the school's sign
// (Elements the left forward, Spirit the right back, Combat both back, Stealth the left back with
// the right forward), a rest at the clasp, and the art's sign, which means the same in every
// school (the right forward strikes or sends out, the left forward raises, the left back draws in
// or leaves behind, the right back veils; both forward is the thrust; the school's sign again,
// Shijima). Jutsu.h's kSpellTable gives each art the same chain (tests/jutsu_selftest.cpp).
inline constexpr const char* kBetaTable =
    "probe\nstep 90\ntolerance 29\nhold 0.15\ntimeout 2.7\npurity 47\nmenutap 1\nsettle 0.1\n"
    "spell ghost_host R+90\nspell guide L-90\nspell genjutsu L+90R+90\n"
    "spell kanashibari L+90R-90 out in\n"
    "spell onibi L+90 R+90\nspell ikazuchi L+90 L+90\n"
    "spell tsukumo R-90 R+90\nspell hitodama R-90 L-90\nspell gofu R-90 L+90\n"
    "spell urami L-90R-90 L+90R+90\n"
    "spell sumigakure L-90R+90 R-90\nspell kagefumi L-90R+90 R+90\nspell reigan L-90R+90 L+90\n"
    "spell nukegara L-90R+90 L-90\nspell shijima L-90R+90 L-90R+90\n";
// The table of 2026-12-15 afternoon to 2026-12-16 (the Legends copies Chi-Homura, Kemuri,
// Hachiman's Fury and the Spirit Dog, before the onryō's arts took their places): read as
// kBetaTable too.
inline constexpr const char* kBetaLegends =
    "probe\nstep 90\ntolerance 29\nhold 0.15\ntimeout 2.7\npurity 47\nmenutap 1\nspell ghost_host R+90\n"
    "spell chi_homura L+90\nspell kemuri R-90\nspell guide L-90\n"
    "spell hachiman L-90R-90 L+90R+90\nspell spirit_dog L-90R+90\nspell genjutsu L+90R+90\n"
    "spell kanashibari L+90R-90 out in\n";
// The table of 2026-12-15 morning, Kanashibari with four signs (L+90R-90 L-90R+90 out in) before
// the double flip was dropped: read as kBetaTable too.
inline constexpr const char* kBetaNine =
    "probe\nstep 90\ntolerance 29\nhold 0.15\ntimeout 2.7\npurity 47\nmenutap 1\nspell ghost_host R+90\n"
    "spell chi_homura L+90\nspell kemuri R-90\nspell guide L-90\n"
    "spell hachiman L-90R-90 L+90R+90\nspell spirit_dog L-90R+90\nspell genjutsu L+90R+90\n"
    "spell kanashibari L+90R-90 L-90R+90 out in\n";
// The eight-spell table of 2026-12-14, before the signs were made a third easier (2026-12-15,
// owner): read as kBetaTable too.
inline constexpr const char* kBetaEight =
    "probe\nstep 90\ntolerance 22\nhold 0.2\nmenutap 1\nspell ghost_host R+90\n"
    "spell chi_homura L+90\nspell kemuri R-90\nspell guide L-90\n"
    "spell hachiman L-90R-90 L+90R+90\nspell spirit_dog L-90R+90\nspell genjutsu L+90R+90\n"
    "spell kanashibari L+90R-90 L-90R+90 out in\n";
// The seven-spell table shipped by this branch before Kanashibari: read as kBetaTable too.
inline constexpr const char* kBetaSeven =
    "probe\nstep 90\ntolerance 22\nhold 0.2\nmenutap 1\nspell ghost_host R+90\n"
    "spell chi_homura L+90\nspell kemuri R-90\nspell guide L-90\n"
    "spell hachiman L-90R-90 L+90R+90\nspell spirit_dog L-90R+90\nspell genjutsu L+90R+90\n";
// The six-spell table shipped by this branch before Genjutsu: read as kBetaTable too.
inline constexpr const char* kBetaSix =
    "probe\nstep 90\ntolerance 22\nhold 0.2\nmenutap 1\nspell ghost_host R+90\n"
    "spell chi_homura L+90\nspell kemuri R-90\nspell guide L-90\n"
    "spell hachiman L-90R-90 L+90R+90\nspell spirit_dog L-90R+90\n";
// The five-spell table shipped by this branch before the Spirit Dog: read as kBetaTable too.
inline constexpr const char* kBetaFive =
    "probe\nstep 90\ntolerance 22\nhold 0.2\nmenutap 1\nspell ghost_host R+90\n"
    "spell chi_homura L+90\nspell kemuri R-90\nspell guide L-90\n"
    "spell hachiman L-90R-90 L+90R+90\n";
// The beta's first table (2026-12-09, four spells), shipped by this branch before the
// ultimate: read as kBetaTable too.
inline constexpr const char* kBetaFour =
    "probe\nstep 90\ntolerance 22\nhold 0.2\nmenutap 1\nspell ghost_host R+90\n"
    "spell chi_homura L+90\nspell kemuri R-90\nspell guide L-90\n";
// The table shipped before it (2026-12-09 morning: any 90-degree turn of the right hand about any
// axis casts Ghost Host). A hand_signs.txt with exactly this text was written by the mod, not the
// player, so it is read as kBetaTable (Migrated).
inline constexpr const char* kShippedBefore =
    "probe\nstep 90\ntolerance 22\nspell gh_x as ghost_host R+90\nspell gh_xn as ghost_host R-90\n"
    "spell gh_y as ghost_host Ry+90\nspell gh_yn as ghost_host Ry-90\nspell gh_z as ghost_host Rz+90\n"
    "spell gh_zn as ghost_host Rz-90\n";

// The text's lines with no \r, no spaces at either end and no empty lines.
inline std::string Lines(const std::string& text) {
    std::string out, line;
    auto flush = [&]() {
        size_t a = 0, b = line.size();
        while (a < b && (line[a] == ' ' || line[a] == '\t' || line[a] == '\r')) ++a;
        while (b > a && (line[b - 1] == ' ' || line[b - 1] == '\t' || line[b - 1] == '\r')) --b;
        if (b > a) out += line.substr(a, b - a) + "\n";
        line.clear();
    };
    for (char c : text) {
        if (c == '\n') flush();
        else line += c;
    }
    flush();
    return out;
}

// The `spell` lines of Lines(text) (`spells` true) or every other line (false), in order.
inline std::string SpellLines(const std::string& lines, bool spells) {
    std::string out;
    size_t at = 0;
    while (at < lines.size()) {
        size_t end = lines.find('\n', at);
        if (end == std::string::npos) end = lines.size();
        const std::string line = lines.substr(at, end - at);
        at = end + 1;
        const bool spell = line.compare(0, 6, "spell ") == 0 || line.compare(0, 6, "spell\t") == 0;
        if (spell == spells) out += line + "\n";
    }
    return out;
}

// The text's spell lines are exactly those of a table the mod shipped (today's too): none was touched.
inline bool ShippedSpells(const std::string& text) {
    const std::string spells = SpellLines(Lines(text), true);
    for (const char* shipped : {kBetaFour, kBetaFive, kBetaSix, kBetaSeven, kBetaNine, kBetaLegends, kBetaTable}) {
        if (spells == SpellLines(Lines(shipped), true)) return true;
    }
    return false;
}

// hand_signs.txt's text as it is read: a table the mod shipped before is read as the beta's.
// A beta table with its spells as shipped but its settings tuned by the player (hold, menutap,
// tolerance, probe...; the owner's of 2026-12-11 had menutap 0.2, so it never got the secret
// jutsu of 2026-12-14) keeps those settings and gets today's spells (2026-12-15).
// The Legends copies' table (kBetaLegends, 2026-12-16) too: its settings kept, today's spells.
inline std::string Migrated(const std::string& text, bool* migrated = nullptr) {
    const std::string lines = Lines(text);
    const bool old = lines == Lines(kShippedBefore) || lines == Lines(kBetaFour) ||
                     lines == Lines(kBetaFive) || lines == Lines(kBetaSix) ||
                     lines == Lines(kBetaSeven) || lines == Lines(kBetaEight) ||
                     lines == Lines(kBetaNine) || lines == Lines(kBetaLegends);
    if (migrated) *migrated = old;
    if (old) return std::string(kBetaTable);
    const std::string spells = SpellLines(lines, true);
    const std::string now = SpellLines(Lines(kBetaTable), true);
    if (spells.empty() || spells == now || !ShippedSpells(lines)) return text;
    if (migrated) *migrated = true;
    return SpellLines(lines, false) + now;
}

// --- A sign -------------------------------------------------------------------------------

// Each hand's bin about x (l, r), and about y and z (ly, lz, ry, rz): steps of `step` degrees,
// -(half - 1)..half where half = 180 / step (with 45: -3..4; 4 is 180, -4 is written as 4).
// `tip`: a both-hands tip instead (+1 `out`, -1 `in`; the angles are then all 0).
struct Sign {
    int l = 0;
    int r = 0;
    int ly = 0;
    int lz = 0;
    int ry = 0;
    int rz = 0;
    int tip = 0;
    bool Neutral() const {
        return l == 0 && r == 0 && ly == 0 && lz == 0 && ry == 0 && rz == 0 && tip == 0;
    }
    bool OffAxis() const { return ly != 0 || lz != 0 || ry != 0 || rz != 0; }
    bool Tip() const { return tip != 0; }
    bool operator==(const Sign& o) const {
        return l == o.l && r == o.r && ly == o.ly && lz == o.lz && ry == o.ry && rz == o.rz &&
               tip == o.tip;
    }
    bool operator!=(const Sign& o) const { return !(*this == o); }
};

// The steps allowed: each divides 180.
inline bool StepOk(float step) {
    return step == 15.0f || step == 30.0f || step == 45.0f || step == 90.0f;
}

inline int NormalBin(int bin, float step = kStep) {
    const int half = static_cast<int>(180.0f / step + 0.5f);
    const int full = 2 * half;
    bin %= full;
    if (bin <= -half) bin += full;
    if (bin > half) bin -= full;
    return bin;  // -(half - 1)..half
}

// "L-45R+90", "R+90", "L+180", "Rx+45y+45", "Ly-90"; neutral is "0".
inline std::string SignText(const Sign& s, float step = kStep) {
    if (s.tip > 0) return "out";
    if (s.tip < 0) return "in";
    std::string text;
    const int unit = static_cast<int>(step + 0.5f);
    auto angle = [&](char axis, int bin, bool named) {
        const int deg = bin * unit;
        if (named) text += axis;
        text += deg >= 0 ? "+" : "-";
        text += std::to_string(deg >= 0 ? deg : -deg);
    };
    auto add = [&](char hand, int x, int y, int z) {
        if (x == 0 && y == 0 && z == 0) return;
        text += hand;
        const bool named = y != 0 || z != 0;
        if (x != 0) angle('x', x, named);
        if (y != 0) angle('y', y, true);
        if (z != 0) angle('z', z, true);
    };
    add('L', s.l, s.ly, s.lz);
    add('R', s.r, s.ry, s.rz);
    return text.empty() ? "0" : text;
}

// One sign's text: L and/or R, each with one or more angles, each an optional axis (x, y or z;
// x when not named) and a whole number of degrees, a step of `step` in -180..180 (+ optional).
// A hand not named is upright. False if it is not a sign, or both upright.
// `out` and `in` (any case): both hands tipped out, or in.
inline bool ParseSign(const std::string& text, Sign* out, float step = kStep) {
    Sign s;
    bool seen[2] = {false, false};
    size_t i = 0;
    if (text.empty() || !StepOk(step)) return false;
    {
        std::string low;
        for (char c : text) low += (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c;
        if (low == "out" || low == "in") {
            s.tip = low == "out" ? 1 : -1;
            *out = s;
            return true;
        }
    }
    const int unit = static_cast<int>(step + 0.5f);
    auto digit = [&](size_t at) { return at < text.size() && text[at] >= '0' && text[at] <= '9'; };
    while (i < text.size()) {
        const char hand = text[i];
        const int side = hand == 'L' || hand == 'l' ? 0 : hand == 'R' || hand == 'r' ? 1 : -1;
        if (side < 0 || seen[side]) return false;
        seen[side] = true;
        ++i;
        bool axisSeen[3] = {false, false, false};
        int angles = 0;
        // Angles until the next hand or the end.
        while (i < text.size() && text[i] != 'L' && text[i] != 'l' && text[i] != 'R' &&
               text[i] != 'r') {
            int axis = 0;
            const char a = text[i];
            if (a == 'x' || a == 'X' || a == 'y' || a == 'Y' || a == 'z' || a == 'Z') {
                axis = a == 'x' || a == 'X' ? 0 : a == 'y' || a == 'Y' ? 1 : 2;
                ++i;
            } else if (angles > 0) {
                return false;  // a second angle must name its axis
            }
            if (axisSeen[axis]) return false;
            axisSeen[axis] = true;
            int sign = 1;
            if (i < text.size() && (text[i] == '+' || text[i] == '-')) {
                sign = text[i] == '-' ? -1 : 1;
                ++i;
            }
            if (!digit(i)) return false;
            int deg = 0;
            while (digit(i)) {
                deg = deg * 10 + (text[i] - '0');
                if (deg > 360) return false;
                ++i;
            }
            if (deg % unit != 0 || deg > 180) return false;
            const int bin = NormalBin(sign * deg / unit, step);
            int* slot = side == 0 ? (axis == 0 ? &s.l : axis == 1 ? &s.ly : &s.lz)
                                  : (axis == 0 ? &s.r : axis == 1 ? &s.ry : &s.rz);
            *slot = bin;
            ++angles;
        }
        if (angles == 0) return false;
    }
    if (s.Neutral()) return false;
    *out = s;
    return true;
}

// --- The spell table ----------------------------------------------------------------------

struct Spell {
    std::string id;
    std::string effect;  // what it casts (`as`; else the id)
    std::vector<Sign> signs;
};

struct Config {
    bool on = false;
    std::vector<Spell> spells;
    bool builtIn = true;      // the built-in table (no spell line in the file)
    float hold = 0.19f;       // s (2026-12-15: a third easier, owner)
    float tolerance = 20.0f;  // degrees round each step
    float timeout = 2.7f;     // s between signs
    float alone = kAloneS;    // s with no other sign before a chain that starts a longer one casts
    float purity = 47.0f;     // degrees off the axis
    float idle = 10.7f;       // s in the stance with no sign
    bool autocast = true;
    bool probe = false;
    float menuTap = 0.0f;     // s: a clap let go this soon with no sign opens the menu (0 off)
    float settle = kSettleS;  // s at the clasp between a school's sign and its art's (0: none)
    float step = kStep;       // degrees between bins (15, 30, 45, 90)
    bool axes = false;        // some spell names y or z: the rotation-vector recognizer
    bool poses = true;        // Jin's hands take the signs' shapes (SignPose.h); `poses` word
    bool characterPoses = true;  // ... with the 12-18 character poses (`poses classic`: without)
    bool sounds = true;       // jutsu_sounds (JutsuSound.h)
    bool fixedTable = false;  // `table`: the file's own spell table (no player's chains, no levels)
    float volume = 0.6f;      // jutsu_volume
    int badLines = 0;         // lines not understood (the log says the first)
    std::string firstBad;
};

inline std::string Trim(const std::string& s) {
    size_t a = 0, b = s.size();
    auto space = [](char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; };
    while (a < b && space(s[a])) ++a;
    while (b > a && space(s[b - 1])) --b;
    return s.substr(a, b - a);
}

inline std::vector<std::string> Words(const std::string& line) {
    std::vector<std::string> words;
    size_t i = 0;
    while (i < line.size()) {
        while (i < line.size() && (line[i] == ' ' || line[i] == '\t')) ++i;
        const size_t start = i;
        while (i < line.size() && line[i] != ' ' && line[i] != '\t') ++i;
        if (i > start) words.push_back(line.substr(start, i - start));
    }
    return words;
}

inline bool Number(const std::string& word, float lo, float hi, float* out) {
    char* end = nullptr;
    const float v = std::strtof(word.c_str(), &end);
    if (end == word.c_str() || *end != '\0' || !(v >= lo) || !(v <= hi)) return false;
    *out = v;
    return true;
}

inline bool SameSigns(const std::vector<Sign>& a, const std::vector<Sign>& b) {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i) {
        if (a[i] != b[i]) return false;
    }
    return true;
}

// Reads one line of the table into `config`. False if it was not understood.
inline bool ParseLine(const std::string& raw, Config* config, bool* off) {
    std::string line = raw;
    const size_t hash = line.find('#');
    if (hash != std::string::npos) line.resize(hash);
    const std::vector<std::string> w = Words(Trim(line));
    if (w.empty()) return true;
    const std::string& key = w[0];
    if (key == "spell") {
        size_t first = 2;
        Spell spell;
        spell.id = w.size() > 1 ? w[1] : "";
        spell.effect = spell.id;
        if (w.size() > 3 && w[2] == "as") {
            spell.effect = w[3];
            first = 4;
        }
        if (w.size() < first + 1 || w.size() > first + static_cast<size_t>(kMaxSigns)) return false;
        for (size_t i = first; i < w.size(); ++i) {
            Sign s;
            if (!ParseSign(w[i], &s, config->step)) return false;
            spell.signs.push_back(s);
        }
        for (const Spell& other : config->spells) {
            if (other.id == spell.id || SameSigns(other.signs, spell.signs)) return false;
        }
        config->spells.push_back(spell);
        return true;
    }
    if (key == "noautocast" && w.size() == 1) {
        config->autocast = false;
        return true;
    }
    if (key == "probe" && w.size() == 1) {
        config->probe = true;
        return true;
    }
    if (key == "table" && w.size() == 1) {
        config->fixedTable = true;
        return true;
    }
    if (key == "off" && w.size() == 1) {
        *off = true;
        return true;
    }
    if (w.size() != 2) return false;
    if (key == "hold") return Number(w[1], 0.05f, 2.0f, &config->hold);
    if (key == "tolerance") return Number(w[1], 5.0f, 30.0f, &config->tolerance);
    if (key == "timeout") return Number(w[1], 0.5f, 10.0f, &config->timeout);
    if (key == "alone") return Number(w[1], kLeastAloneS, kMostAloneS, &config->alone);
    if (key == "purity") return Number(w[1], 5.0f, 90.0f, &config->purity);
    if (key == "idle") return Number(w[1], 1.0f, 60.0f, &config->idle);
    if (key == "menutap") return Number(w[1], 0.2f, 3.0f, &config->menuTap);
    if (key == "settle") return Number(w[1], 0.0f, kMostSettleS, &config->settle);
    if (key == "jutsu_volume") return Number(w[1], 0.0f, 1.0f, &config->volume);
    if (key == "jutsu_sounds") {
        if (w[1] != "on" && w[1] != "off") return false;
        config->sounds = w[1] == "on";
        return true;
    }
    if (key == "poses") {
        if (w[1] != "on" && w[1] != "off" && w[1] != "classic") return false;
        config->poses = w[1] != "off";
        config->characterPoses = w[1] == "on";
        return true;
    }
    if (key == "step") {
        float step = 0.0f;
        if (!Number(w[1], 15.0f, 90.0f, &step) || !StepOk(step)) return false;
        config->step = step;
        return true;
    }
    return false;
}

// hand_signs.txt: `exists` whether the file is there, `text` its words.
inline Config Parse(bool exists, const std::string& text) {
    Config config;
    bool off = false;
    // The step first, wherever its line is: the spells' angles are read in it.
    for (size_t at = 0; at < text.size();) {
        const std::string line = vrmenu::NextLine(text, &at);
        std::string bare = line;
        const size_t hash = bare.find('#');
        if (hash != std::string::npos) bare.resize(hash);
        const std::vector<std::string> w = Words(Trim(bare));
        float step = 0.0f;
        if (w.size() == 2 && w[0] == "step" && Number(w[1], 15.0f, 90.0f, &step) && StepOk(step)) {
            config.step = step;
        }
    }
    for (size_t at = 0; at < text.size();) {
        const std::string line = vrmenu::NextLine(text, &at);
        if (!ParseLine(line, &config, &off)) {
            if (config.badLines++ == 0) config.firstBad = Trim(line);
        }
    }
    config.builtIn = config.spells.empty();
    if (config.builtIn) {
        bool unused = false;
        Config table;
        table.step = config.step;
        if (!ParseLine(kDefaultTable, &table, &unused)) {  // R+90 needs a step of 45 or 90 (or 15, 30)
            table.step = kStep;
            ParseLine(kDefaultTable, &table, &unused);
        }
        config.spells = table.spells;
    }
    // A tolerance at or past half a step would reach the next bin.
    config.tolerance = std::fmin(config.tolerance, 0.5f * config.step - 0.5f);
    config.axes = false;
    for (const Spell& spell : config.spells) {
        for (const Sign& sign : spell.signs) config.axes = config.axes || sign.OffAxis();
    }
    config.on = exists && !off;
    return config;
}

// The spell `signs` is, or -1.
inline int SpellOf(const Config& config, const std::vector<Sign>& signs) {
    for (size_t i = 0; i < config.spells.size(); ++i) {
        if (SameSigns(config.spells[i].signs, signs)) return static_cast<int>(i);
    }
    return -1;
}

// The tip a spell wants next after `signs` (+1 out, -1 in), or 0: no spell that
// starts with `signs` goes on with one.
inline int NextTip(const Config& config, const std::vector<Sign>& signs) {
    for (const Spell& spell : config.spells) {
        if (spell.signs.size() <= signs.size()) continue;
        bool same = true;
        for (size_t i = 0; i < signs.size() && same; ++i) same = spell.signs[i] == signs[i];
        if (same && spell.signs[signs.size()].tip != 0) return spell.signs[signs.size()].tip;
    }
    return 0;
}

// Spells that would get in each other's way: one's chain the same as, or the start of, another's
// (the shorter would cast first, or neither could be told apart). `first` gets the first pair's
// ids ("a / b"). 0 for a table where every chain stands alone.
inline int Collisions(const Config& config, std::string* first = nullptr) {
    int n = 0;
    for (size_t a = 0; a < config.spells.size(); ++a) {
        for (size_t b = 0; b < config.spells.size(); ++b) {
            if (a == b) continue;
            const std::vector<Sign>& x = config.spells[a].signs;
            const std::vector<Sign>& y = config.spells[b].signs;
            if (x.size() > y.size() || (x.size() == y.size() && a > b)) continue;
            bool same = true;
            for (size_t i = 0; i < x.size() && same; ++i) same = x[i] == y[i];
            if (!same) continue;
            if (n++ == 0 && first) *first = config.spells[a].id + " / " + config.spells[b].id;
        }
    }
    return n;
}

// Some spell starts with `signs` and is longer.
inline bool LongerStarts(const Config& config, const std::vector<Sign>& signs) {
    for (const Spell& spell : config.spells) {
        if (spell.signs.size() <= signs.size()) continue;
        bool same = true;
        for (size_t i = 0; i < signs.size() && same; ++i) same = spell.signs[i] == signs[i];
        if (same) return true;
    }
    return false;
}

// The spells longer than `signs` that start with them go on with more than one sign: the next
// sign decides which (a school's sign), so one made on the way to another would be a mistake.
inline bool Ambiguous(const Config& config, const std::vector<Sign>& signs) {
    const Sign* next = nullptr;
    for (const Spell& spell : config.spells) {
        if (spell.signs.size() <= signs.size()) continue;
        bool same = true;
        for (size_t i = 0; i < signs.size() && same; ++i) same = spell.signs[i] == signs[i];
        if (!same) continue;
        if (next && *next != spell.signs[signs.size()]) return true;
        next = &spell.signs[signs.size()];
    }
    return false;
}

// What is left of `last` while the hands leave it one after the other: each hand upright or still
// where it was (L-90R+90 with the left back first is R+90, another art's sign).
inline bool Remnant(const Sign& sign, const Sign& last) {
    const int is[6] = {sign.l, sign.r, sign.ly, sign.lz, sign.ry, sign.rz};
    const int was[6] = {last.l, last.r, last.ly, last.lz, last.ry, last.rz};
    for (int i = 0; i < 6; ++i) {
        if (is[i] != 0 && is[i] != was[i]) return false;
    }
    return !sign.Neutral() && !sign.Tip() && !last.Tip();
}

// Some spell is `signs` or starts with them.
inline bool AnyStarts(const Config& config, const std::vector<Sign>& signs) {
    return SpellOf(config, signs) >= 0 || LongerStarts(config, signs);
}

// The chain locked (2026-12-15): `chain` is the start of a longer spell (two signs or more made
// so far count; one made counts too) and `sign` does not go on with any spell that starts so.
// Such a sign is a hand caught on its way between two signs (a hand that arrives first makes a
// one-hand sign for a moment, as the old Kanashibari's L+90R-90 to L-90R+90 did): it
// is passed over, not added, so the chain is not spoiled.
inline bool PassedOver(const Config& config, const std::vector<Sign>& chain, const Sign& sign) {
    if (chain.empty() || !LongerStarts(config, chain)) return false;
    std::vector<Sign> next = chain;
    next.push_back(sign);
    return !AnyStarts(config, next);
}

// The longest spell `chain` is the start of (or is), for the log: its index, else -1.
inline int Toward(const Config& config, const std::vector<Sign>& chain) {
    int best = -1;
    size_t most = 0;
    for (size_t i = 0; i < config.spells.size(); ++i) {
        const std::vector<Sign>& s = config.spells[i].signs;
        if (s.size() < chain.size() || chain.empty()) continue;
        bool same = true;
        for (size_t k = 0; k < chain.size() && same; ++k) same = s[k] == chain[k];
        if (same && s.size() > most) {
            most = s.size();
            best = static_cast<int>(i);
        }
    }
    return best;
}

// How well a hand's tip matches `want` (+1 out, -1 in), 0..1: 1 at 90 degrees to that side with
// no forward part, 0 at the tolerance's edge or the wrong side (the dev log's match score).
inline float TipScore(float fwd, float sideDeg, int hand, int want) {
    if (!std::isfinite(fwd) || !std::isfinite(sideDeg) || want == 0) return 0.0f;
    const bool toRight = sideDeg > 0.0f;
    const int dir = (hand == 0) == toRight ? -1 : 1;
    if (dir != want) return 0.0f;
    const float side = 1.0f - std::fabs(std::fabs(sideDeg) - 90.0f) / kTipTolerance;
    const float ahead = 1.0f - std::fabs(fwd) / kTipPurity;
    const float s = std::fmin(side, ahead);
    return s > 0.0f ? s : 0.0f;
}

// --- The angles ---------------------------------------------------------------------------

// Quaternions as x, y, z, w (OpenXR's order).
inline void Multiply(const float a[4], const float b[4], float out[4]) {
    const float x = a[3] * b[0] + a[0] * b[3] + a[1] * b[2] - a[2] * b[1];
    const float y = a[3] * b[1] - a[0] * b[2] + a[1] * b[3] + a[2] * b[0];
    const float z = a[3] * b[2] + a[0] * b[1] - a[1] * b[0] + a[2] * b[3];
    const float w = a[3] * b[3] - a[0] * b[0] - a[1] * b[1] - a[2] * b[2];
    out[0] = x;
    out[1] = y;
    out[2] = z;
    out[3] = w;
}

inline bool Normalized(const float q[4], float out[4]) {
    const float n = q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3];
    if (!(n > 0.25f) || !(n < 4.0f)) return false;
    const float s = 1.0f / std::sqrt(n);
    for (int i = 0; i < 4; ++i) out[i] = q[i] * s;
    return true;
}

// One hand's sign angle (degrees, -180..180: +90 the fingertips tipped forward) and its swing
// off the X axis (degrees, 0..180), from the baseline `q0` to `q`. False if either is no turn.
inline bool Angle(const float q0[4], const float q[4], float* angle, float* swing) {
    float a[4], b[4];
    if (!Normalized(q0, a) || !Normalized(q, b)) return false;
    const float inverse[4] = {-a[0], -a[1], -a[2], a[3]};
    float d[4];
    Multiply(inverse, b, d);
    if (d[3] < 0.0f) {  // the same turn: keep w >= 0 so the twist is within -180..180
        for (int i = 0; i < 4; ++i) d[i] = -d[i];
    }
    float twist = 2.0f * std::atan2(d[0], d[3]) * kDegrees;  // -180..180
    if (twist <= -180.0f) twist += 360.0f;
    const float onAxis = std::sqrt(d[3] * d[3] + d[0] * d[0]);
    *swing = 2.0f * std::acos(std::fmin(1.0f, onAxis)) * kDegrees;
    *angle = twist == 0.0f ? 0.0f : -twist;
    if (*angle <= -180.0f) *angle += 360.0f;
    return true;
}

// The bin of `angle` with hysteresis: within `tolerance` of a step that step, else `last`.
inline int Quantize(float angle, int last, float tolerance, float step = kStep) {
    if (!std::isfinite(angle)) return last;
    const float steps = angle / step;
    const int nearest = static_cast<int>(std::lround(steps));
    const float off = std::fabs(angle - step * static_cast<float>(nearest));
    if (off <= tolerance) return NormalBin(nearest, step);
    return last;
}

// Within `tolerance` of a step (no hysteresis).
inline bool OnStep(float angle, float tolerance, float step = kStep) {
    if (!std::isfinite(angle)) return false;
    const float nearest = step * static_cast<float>(std::lround(angle / step));
    return std::fabs(angle - nearest) <= tolerance;
}

// One hand's turn from `q0` to `q` as a rotation vector in the hand's frame (degrees about x,
// y and z, each with x's sign convention: + is the negative turn, so +90 about x is the
// fingertips tipped forward). False if either is no turn.
inline bool AxisAngles(const float q0[4], const float q[4], float out[3]) {
    float a[4], b[4];
    if (!Normalized(q0, a) || !Normalized(q, b)) return false;
    const float inverse[4] = {-a[0], -a[1], -a[2], a[3]};
    float d[4];
    Multiply(inverse, b, d);
    if (d[3] < 0.0f) {
        for (int i = 0; i < 4; ++i) d[i] = -d[i];
    }
    const float v = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
    if (!(v > 1e-6f)) {
        out[0] = out[1] = out[2] = 0.0f;
        return true;
    }
    const float angle = 2.0f * std::atan2(v, d[3]) * kDegrees;  // 0..180
    for (int i = 0; i < 3; ++i) {
        float c = -angle * d[i] / v;
        if (c == 0.0f) c = 0.0f;  // no -0
        out[i] = c;
    }
    return true;
}

// A hand's tip from the baseline `q0` to `q` in the head's level frame (`forward`, `right`: unit,
// level), the one-hand seal's measure: `fwd` + the fingertips away from the chest, `side` + to the
// player's right (degrees); the part about the vertical (a key's turn) is left out. False if
// either is no turn.
inline bool WorldTip(const float q0[4], const float q[4], const float forward[3], const float right[3],
                     float* fwd, float* side) {
    float a[4], b[4];
    if (!Normalized(q0, a) || !Normalized(q, b)) return false;
    const float inverse[4] = {-a[0], -a[1], -a[2], a[3]};
    float d[4];
    Multiply(b, inverse, d);  // the world's turn: q = d q0
    if (d[3] < 0.0f) {
        for (int i = 0; i < 4; ++i) d[i] = -d[i];
    }
    const float v = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
    float r[3] = {0.0f, 0.0f, 0.0f};
    if (v > 1e-6f) {
        const float angle = 2.0f * std::atan2(v, d[3]) * kDegrees;
        for (int i = 0; i < 3; ++i) r[i] = angle * d[i] / v;
    }
    *fwd = -vrmenu::Dot3(r, right);   // about +right by +a takes up to back: forward is the negative
    *side = vrmenu::Dot3(r, forward); // about +back by +a takes up to the left: right is about +forward
    return true;
}

// The hand `hand`'s (0 left, 1 right) tip out (+1) or in (-1), or 0 (none, or between).
inline int TipOf(float fwd, float sideDeg, int hand) {
    const float f = std::fabs(fwd), s = std::fabs(sideDeg);
    if (!std::isfinite(f) || !std::isfinite(s)) return 0;
    if (std::fabs(s - 90.0f) > kTipTolerance || f >= kTipPurity) return 0;
    const bool toRight = sideDeg > 0.0f;
    return (hand == 0) == toRight ? -1 : 1;  // the left hand in is to the right
}

// A hand's fingertips' tip forward (+) or back (-) in the world from the baseline `q0` to `q`
// (degrees): the grip's -Z (the controller's front, up along the fingers in the clap) in the
// plane of the head's level `forward` and up (`right` x `forward`). False when the fingertips
// did not point up at the baseline (then forward and back mean nothing), or either is no turn.
inline bool FingerPitch(const float q0[4], const float q[4], const float forward[3], const float right[3],
                        float* pitch) {
    float a[4], b[4];
    if (!Normalized(q0, a) || !Normalized(q, b)) return false;
    const float front[3] = {0.0f, 0.0f, -1.0f};
    float f0[3], f[3];
    cameramath::Rotate(a, front, f0);
    cameramath::Rotate(b, front, f);
    const float up[3] = {right[1] * forward[2] - right[2] * forward[1], right[2] * forward[0] - right[0] * forward[2],
                         right[0] * forward[1] - right[1] * forward[0]};
    if (!(vrmenu::Dot3(f0, up) > 0.5f)) return false;
    float d = (std::atan2(vrmenu::Dot3(f, forward), vrmenu::Dot3(f, up)) -
               std::atan2(vrmenu::Dot3(f0, forward), vrmenu::Dot3(f0, up))) *
              kDegrees;
    if (d > 180.0f) d -= 360.0f;
    if (d <= -180.0f) d += 360.0f;
    if (!std::isfinite(d)) return false;
    *pitch = d;
    return true;
}

// A hand's whole tip for the opposite pair: the world pitch when it goes the twist's way and is
// bigger, else the twist (`angle`).
inline float WholeTip(float angle, bool pitchOk, float pitch) {
    if (pitchOk && (pitch > 0.0f) == (angle > 0.0f) && std::fabs(pitch) > std::fabs(angle)) return pitch;
    return angle;
}

// The opposite pair from the two hands' whole tips and swings: +1 (L+R-), -1 (L-R+), 0 none.
// `forming`: both went opposite ways at least kPairEachDeg (the pair is on its way, so a one-hand
// sign is not taken).
inline int OppositePair(float left, float right, float swingL, float swingR, bool* forming) {
    *forming = false;
    if (!std::isfinite(left) || !std::isfinite(right)) return 0;
    if ((left > 0.0f) == (right > 0.0f) || left == 0.0f || right == 0.0f) return 0;
    if (std::fabs(left) < kPairEachDeg || std::fabs(right) < kPairEachDeg) return 0;
    if (!(swingL <= kPairPurity) || !(swingR <= kPairPurity)) return 0;
    *forming = true;
    if (std::fabs(left - right) < kPairTotalDeg) return 0;
    return left > 0.0f ? 1 : -1;
}

// --- The recognizer -----------------------------------------------------------------------

// What keeps the stance from starting, or ends it.
struct Busy {
    vrmenu::Busy hands;     // the menu's: sword, bow, gadget, reins, standoff, skip
    bool weapon = false;    // the tanto or any weapon in a hand
    bool riding = false;
    bool down = false;      // dead or downed
    bool cutscene = false;
    bool menu = false;      // the game's menu or the VR menu
    bool guard = false;     // the gesture guard: the horse call's whistle has the hands (GestureGuard.h)
};

enum class Cancel { None, Grip, Apart, Busy, Idle, Off };

inline const char* CancelName(Cancel why) {
    switch (why) {
        case Cancel::Grip: return "a grip let go";
        case Cancel::Apart: return "hands apart";
        case Cancel::Busy: return "hands busy";
        case Cancel::Idle: return "no sign for too long";
        case Cancel::Off: return "turned off or out of play";
        default: return "";
    }
}

enum class Fizzle { None, Timeout, NoMatch, TooLong };

inline const char* FizzleName(Fizzle why) {
    switch (why) {
        case Fizzle::Timeout: return "no next sign in time";
        case Fizzle::NoMatch: return "no spell is these signs";
        case Fizzle::TooLong: return "too many signs";
        default: return "";
    }
}

// The reason a busy state ends or refuses the stance, for the log.
inline const char* BusyName(const Busy& b) {
    if (b.hands.sword) return "sword in hand";
    if (b.weapon) return "a weapon in hand";
    if (b.hands.bow) return "bow up";
    if (b.hands.gadget) return "gadget in hand";
    if (b.hands.reins) return "on the reins";
    if (b.hands.standoff) return "standoff";
    if (b.hands.skip) return "cutscene skip";
    if (b.riding) return "riding";
    if (b.down) return "down";
    if (b.cutscene) return "cutscene";
    if (b.menu) return "menu";
    if (b.guard) return "the horse call's whistle (the gesture guard)";
    return "";
}

inline bool AnyBusy(const Busy& b) {
    return b.hands.sword || b.hands.bow || b.hands.gadget || b.hands.reins || b.hands.standoff ||
           b.hands.skip || b.weapon || b.riding || b.down || b.cutscene || b.menu || b.guard;
}

struct Input {
    float dt = 0.0f;
    bool inPlay = false;          // the headset shows the game from Jin's eyes
    vrmenu::Hands hands;          // grips, triggers, the controllers (raw) and the head
    bool turnValid[2] = {false, false};
    float turn[2][4] = {{0, 0, 0, 1}, {0, 0, 0, 1}};  // each controller's raw orientation
    Busy busy;
    // The hands are knuckle to knuckle (OneHandSeal.h Knuckles: the fist seal's shape), not
    // palm to palm: the clap does not form.
    bool fistShape = false;
};

struct HandState {
    float angle = 0.0f;  // degrees, + forward
    float swing = 0.0f;  // degrees off the axis
    int bin = 0;
    bool clear = false;  // swing within purity (with axes: all three on a step)
    float angleY = 0.0f; // with axes: degrees about y and z (the rotation vector's)
    float angleZ = 0.0f;
    int binY = 0;
    int binZ = 0;
    float whole = 0.0f;  // the whole tip for the opposite pair (WholeTip), degrees
};

enum class State { Idle, Building, Stance, After };

struct Output {
    bool entered = false;
    int accepted = 0;         // the chain's length when a sign was accepted now, else 0
    bool replaced = false;    // it replaced the sign passed on the way to it
    int acceptHand = -1;      // the hand that moved: 0 left, 1 right, 2 both
    Sign sign;                // the sign accepted
    int cast = -1;            // the spell cast now (Config::spells), else -1
    Fizzle fizzled = Fizzle::None;
    Cancel cancelled = Cancel::None;
    const char* busyWhy = "";  // Cancel::Busy: what
    bool stance = false;      // in the seal stance now
    // The game gets no grips and no triggers (the clap forming or held, the stance, or after
    // it until all four are let go).
    bool blockHands = false;
    bool muteFists = false;   // the stance, its forming, and kMuteAfterS after
    HandState hand[2];
    float relative = 0.0f;    // right angle minus left
    int chain = 0;            // signs in the chain now
    // The stance ended now (a cancel, never a cast) with no sign accepted in it.
    bool noSign = false;
    float peak[2][3] = {};    // then: each hand's biggest turn about x, y, z (degrees; without
                              // axes, y is the swing off x and z is 0)
    float stanceS = 0.0f;     // then: how long the stance lasted
    bool menuTap = false;     // then: `menutap`: a grip let go soon enough: open the VR menu
    // A sign passed over now (PassedOver: the chain is locked on a longer spell).
    bool passedOver = false;
    Sign passed;
    // A tip wanted next (NextTip): +1 out, -1 in, else 0; then each hand's measure and match.
    int tipWant = 0;
    float tipSide[2] = {};    // degrees, + to the player's right
    float tipFwd[2] = {};     // degrees, + forward
    float tipScore[2] = {};   // TipScore, 0..1
    float tipHeld = 0.0f;     // both there this long (s)
    // The sign accepted now is the opposite pair (OppositePair), by the hands' whole tips.
    bool pair = false;
    // A grip or the triggers let go now, in the grace (kLetGoGraceS): nothing ends yet.
    bool graceGrip = false;
    // The clasp (`settle`): an angle sign held back now, waiting for the clasp (said once a
    // step), and the clasp held now (the art's sign may come).
    bool settleWait = false;
    // The cast now is of a chain that also starts a longer spell (kAloneS, or the hands let go or
    // parted).
    bool alone = false;
    bool settled = false;
    // The same-way pair forms (kSameHoldS): a one-hand sign held back now.
    bool sameWait = false;
    // The sign accepted now replaced a one-hand sign that the other hand joined (kSameHoldS).
    bool joined = false;
};

// The hands' shape as the clap's, but without the buttons: together, side by side, at the
// chest. Used to keep the presses from the game from the first one.
inline bool TogetherAtChest(const vrmenu::Hands& h) {
    vrmenu::Hands pressed = h;
    pressed.grip[0] = pressed.grip[1] = pressed.trigger[0] = pressed.trigger[1] = 1.0f;
    return vrmenu::Shape(pressed) == vrmenu::Why::Clap;
}

inline float Apart(const vrmenu::Hands& h) {
    float gap[3];
    for (int i = 0; i < 3; ++i) gap[i] = h.at[1][i] - h.at[0][i];
    return std::sqrt(vrmenu::Dot3(gap, gap));
}

class Recognizer {
public:
    void SetConfig(const Config& config) { config_ = config; }
    const Config& config() const { return config_; }
    State state() const { return state_; }
    const std::vector<Sign>& chain() const { return chain_; }
    // Each hand's turn when the stance began (SignPose.h holds the palms to it).
    const float* base(int side) const { return base_[side > 0 ? 1 : 0]; }
    // The clasp is wanted before the next angle sign (`settle`).
    bool waitingForClasp() const { return needSettle_; }

    Output Update(const Input& in) {
        Output out;
        float dt = in.dt;
        if (!(dt > 0.0f)) dt = 0.0f;
        if (dt > 0.1f) dt = 0.1f;  // a hitch is not a hold
        const bool any = vrmenu::AnyPressed(in.hands);
        const bool allowed = config_.on && in.inPlay;
        const bool busy = AnyBusy(in.busy);

        if (state_ == State::Stance) {
            stanceS_ += dt;
            Stance(in, dt, allowed, busy, &out);
            if (state_ != State::Stance && out.cast < 0 && !signMade_) {
                out.noSign = true;
                std::memcpy(out.peak, peak_, sizeof(peak_));
                out.stanceS = stanceS_;
                out.menuTap = config_.menuTap > 0.0f && out.cancelled == Cancel::Grip &&
                              stanceS_ - gripGone_ <= config_.menuTap;
            }
        } else if (state_ == State::After) {
            if (!any) {
                state_ = State::Idle;
                muteLeft_ = kMuteAfterS;
            }
        }
        if (state_ == State::Idle || state_ == State::Building) {
            const bool forming = allowed && !busy && !in.fistShape && any && TogetherAtChest(in.hands) &&
                                 in.hands.valid[0] && in.hands.valid[1];
            const bool clap = allowed && !busy && !in.fistShape &&
                              vrmenu::Check(in.hands, in.busy.hands) == vrmenu::Why::Clap &&
                              in.turnValid[0] && in.turnValid[1];
            if (clap) {
                held_ += dt;
                clapLost_ = 0.0f;
                state_ = State::Building;
                if (held_ >= vrmenu::kHoldS) Enter(in, &out);
            } else if (held_ > 0.0f && clapLost_ + dt <= kClapGraceS && allowed && !busy) {
                clapLost_ += dt;  // a flicker: the hold waits, it does not start again
                state_ = State::Building;
            } else {
                held_ = 0.0f;
                clapLost_ = 0.0f;
                state_ = forming ? State::Building : State::Idle;
            }
        }
        if (state_ != State::Idle) muteLeft_ = kMuteAfterS;
        else if (muteLeft_ > 0.0f) muteLeft_ = std::fmax(0.0f, muteLeft_ - dt);
        out.stance = state_ == State::Stance;
        out.blockHands = state_ != State::Idle;
        out.muteFists = state_ != State::Idle || muteLeft_ > 0.0f;
        out.hand[0] = hand_[0];
        out.hand[1] = hand_[1];
        out.relative = hand_[1].angle - hand_[0].angle;
        out.chain = static_cast<int>(chain_.size());
        return out;
    }

    // Ends everything at once (the feature turned off).
    void Reset() {
        state_ = State::Idle;
        held_ = 0.0f;
        clapLost_ = 0.0f;
        chain_.clear();
        muteLeft_ = 0.0f;
        hand_[0] = hand_[1] = HandState();
    }

private:
    void Enter(const Input& in, Output* out) {
        state_ = State::Stance;
        held_ = 0.0f;
        for (int side = 0; side < 2; ++side) {
            Normalized(in.turn[side], base_[side]);
            hand_[side] = HandState();
            hand_[side].clear = true;
        }
        chain_.clear();
        stanceS_ = 0.0f;
        signMade_ = false;
        std::memset(peak_, 0, sizeof(peak_));
        stable_ = Sign();
        stableFor_ = 0.0f;
        armed_ = false;  // neutral is never accepted anyway
        sinceSign_ = 0.0f;
        sinceAccept_ = 0.0f;
        restS_ = 0.0f;
        apartFor_ = 0.0f;
        lastAccepted_ = Sign();
        neutralSince_ = true;
        triggersWere_ = true;
        tipFor_ = 0.0f;
        gripGone_ = 0.0f;
        triggersGone_ = 0.0f;
        clapLost_ = 0.0f;
        needSettle_ = false;
        settledFor_ = 0.0f;
        settleSaid_ = false;
        sameFor_ = sameBehind_ = sameRest_ = 0.0f;
        vrmenu::Level(in.hands.headQ, forward_, right_);  // the tips' frame (WorldTip)
        out->entered = true;
    }

    void End(Output* out) {
        state_ = State::After;
        chain_.clear();
        (void)out;
    }

    void Stance(const Input& in, float dt, bool allowed, bool busy, Output* out) {
        // Cancels first.
        if (!allowed) {
            out->cancelled = Cancel::Off;
            End(out);
            return;
        }
        // Both grips let go for kLetGoGraceS ends it; one grip, or a flicker, does not.
        if (in.hands.grip[0] < vrmenu::kRelease && in.hands.grip[1] < vrmenu::kRelease) {
            gripGone_ += dt;
            if (gripGone_ >= kLetGoGraceS) {
                if (CastAlone(out)) return;
                out->cancelled = Cancel::Grip;
                End(out);
                return;
            }
            out->graceGrip = true;
        } else {
            gripGone_ = 0.0f;
        }
        if (busy) {
            out->cancelled = Cancel::Busy;
            out->busyWhy = BusyName(in.busy);
            End(out);
            return;
        }
        const bool tracked = in.hands.valid[0] && in.hands.valid[1] && in.turnValid[0] &&
                             in.turnValid[1];
        // A tip is wanted next (NextTip): tipped hands move the controllers apart a little.
        const int want = NextTip(config_, chain_);
        const float gap = tracked ? Apart(in.hands) : NAN;
        if (!tracked || !(gap <= (want != 0 ? kTipApartM : kApartCancel))) {
            apartFor_ += dt;
            if (apartFor_ >= kApartS) {
                if (tracked && CastAlone(out)) return;
                out->cancelled = Cancel::Apart;
                End(out);
                return;
            }
        } else {
            apartFor_ = 0.0f;
        }
        sinceSign_ += dt;
        if (sinceSign_ >= config_.idle) {
            out->cancelled = Cancel::Idle;
            End(out);
            return;
        }

        // The tip: both hands tipped out (or in), held `hold` s.
        if (want != 0 && tracked) {
            int got[2] = {0, 0};
            out->tipWant = want;
            for (int side = 0; side < 2; ++side) {
                float fwd = 0.0f, sd = 0.0f;
                if (WorldTip(base_[side], in.turn[side], forward_, right_, &fwd, &sd)) {
                    got[side] = TipOf(fwd, sd, side);
                    out->tipSide[side] = sd;
                    out->tipFwd[side] = fwd;
                    out->tipScore[side] = TipScore(fwd, sd, side, want);
                }
            }
            const bool there = got[0] == want && got[1] == want;
            tipFor_ = there ? tipFor_ + dt : 0.0f;
            out->tipHeld = tipFor_;
            if (got[0] != 0 || got[1] != 0) sinceSign_ = 0.0f;
            if (there && tipFor_ >= config_.hold) {
                Sign s;
                s.tip = want;
                tipFor_ = 0.0f;
                stable_ = Sign();
                stableFor_ = 0.0f;
                Accept(s, out);
                if (state_ != State::Stance) return;  // it cast
            }
        } else {
            tipFor_ = 0.0f;
        }

        // The angles (no angle sign while a tip is wanted: only the tip goes on with the chain).
        bool clear = tracked && want == 0;
        for (int side = 0; side < 2 && tracked; ++side) {
            HandState& h = hand_[side];
            if (config_.axes) {
                float v[3];
                if (!AxisAngles(base_[side], in.turn[side], v)) {
                    clear = false;
                    continue;
                }
                const float step = config_.step, tol = config_.tolerance;
                h.angle = v[0];
                h.angleY = v[1];
                h.angleZ = v[2];
                for (int i = 0; i < 3; ++i) Peak(side, i, v[i]);
                h.swing = std::sqrt(v[1] * v[1] + v[2] * v[2]);
                h.clear = OnStep(v[0], tol, step) && OnStep(v[1], tol, step) &&
                          OnStep(v[2], tol, step);
                if (h.clear) {
                    h.bin = Quantize(v[0], h.bin, tol, step);
                    h.binY = Quantize(v[1], h.binY, tol, step);
                    h.binZ = Quantize(v[2], h.binZ, tol, step);
                }
                clear = clear && h.clear;
                continue;
            }
            float angle = 0.0f, swing = 0.0f;
            if (!Angle(base_[side], in.turn[side], &angle, &swing)) {
                clear = false;
                continue;
            }
            h.angle = angle;
            h.swing = swing;
            float pitch = 0.0f;
            const bool pitchOk = FingerPitch(base_[side], in.turn[side], forward_, right_, &pitch);
            h.whole = WholeTip(angle, pitchOk, pitch);
            Peak(side, 0, angle);
            Peak(side, 1, swing);
            h.clear = swing <= config_.purity;
            if (h.clear) h.bin = Quantize(angle, h.bin, config_.tolerance, config_.step);
            clear = clear && h.clear;
        }
        Sign now;
        now.l = hand_[0].bin;
        now.r = hand_[1].bin;
        if (config_.axes) {
            now.ly = hand_[0].binY;
            now.lz = hand_[0].binZ;
            now.ry = hand_[1].binY;
            now.rz = hand_[1].binZ;
        }
        // The opposite pair (kPairTotalDeg): both hands tipped opposite ways at once is the pair
        // sign when a spell goes on with it, before either hand's own sign.
        bool pairNow = false;
        if (!config_.axes && tracked && want == 0) {
            bool forming = false;
            const int dir = OppositePair(hand_[0].whole, hand_[1].whole, hand_[0].swing, hand_[1].swing, &forming);
            const int k = static_cast<int>(90.0f / config_.step + 0.5f);
            Sign pair;
            pair.l = forming ? (hand_[0].whole > 0.0f ? k : -k) : 0;
            pair.r = -pair.l;
            std::vector<Sign> next = chain_;
            next.push_back(pair);
            if (forming && AnyStarts(config_, next)) {
                if (dir != 0) {
                    now = pair;
                    clear = true;
                    pairNow = true;
                } else {
                    clear = false;  // on its way: no one-hand sign meanwhile
                }
            }
        }

        // A sign held back now (`held`: not accepted, its hold still counted), and how long it must be
        // held.
        bool held = false;
        float need = config_.hold;

        // The same-way pair (kSameEachDeg, kSameHoldS): both hands on their way the same way to a
        // pair a spell goes on with: a one-hand sign is not taken meanwhile, for a while.
        if (!config_.axes && tracked && want == 0 && !pairNow) {
            const float a = hand_[0].whole, b = hand_[1].whole;
            bool forming = std::isfinite(a) && std::isfinite(b) && a != 0.0f && b != 0.0f && (a > 0.0f) == (b > 0.0f) &&
                           std::fabs(a) >= kSameEachDeg && std::fabs(b) >= kSameEachDeg &&
                           hand_[0].swing <= kPairPurity && hand_[1].swing <= kPairPurity;
            if (forming) {
                const int k = static_cast<int>(90.0f / config_.step + 0.5f);
                Sign pair;
                pair.l = pair.r = a > 0.0f ? k : -k;
                std::vector<Sign> next = chain_;
                next.push_back(pair);
                forming = AnyStarts(config_, next);
            }
            sameFor_ = forming ? sameFor_ + dt : 0.0f;
            // The hand behind: on its way while its tip grows.
            const float behind = std::fmin(std::fabs(a), std::fabs(b));
            if (!forming || behind > sameBehind_ + kSameGoesDeg) {
                sameBehind_ = forming ? behind : 0.0f;
                sameRest_ = 0.0f;
            } else {
                sameRest_ += dt;
            }
            const bool oneHand = (now.l != 0) != (now.r != 0);
            if (forming && oneHand && sameFor_ < kSameHoldS && sameRest_ < kSameGoesS && clear && !WouldReplace(now)) {
                held = true;
                out->sameWait = true;
            }
        } else {
            sameFor_ = 0.0f;
        }

        // The clasp (`settle`): after a school's sign (Ambiguous), an angle sign counts at its usual
        // hold once both hands have rested near upright `settle` s. Without the clasp it must be held
        // `settle` longer (a hand caught on its way does not stay), and what is left of the school's
        // sign (one hand back, the other not yet) never counts. (A sign that replaces the last, a hand
        // going on or the other hand joining it, is not held back.)
        if (needSettle_) {
            bool upright = tracked;
            for (int side = 0; side < 2 && upright; ++side) {
                const HandState& h = hand_[side];
                upright = std::fabs(h.angle) <= config_.tolerance && h.swing <= config_.purity;
                if (config_.axes) {
                    upright = upright && std::fabs(h.angleY) <= config_.tolerance &&
                              std::fabs(h.angleZ) <= config_.tolerance;
                }
            }
            settledFor_ = upright ? settledFor_ + dt : 0.0f;
            if (settledFor_ >= config_.settle) {
                needSettle_ = false;
                out->settled = true;
            } else if (clear && !now.Neutral() && !WouldReplace(now)) {
                if (!neutralSince_ && Remnant(now, lastAccepted_)) held = true;
                need = config_.hold + config_.settle;
                if (!settleSaid_ && now == stable_ && armed_ && stableFor_ >= config_.hold) {
                    out->settleWait = true;
                    settleSaid_ = true;
                }
            }
        }

        // The chain's timeout.
        if (!chain_.empty()) {
            sinceAccept_ += dt;
            // A spell that also starts a longer one: no other sign came for `alone` since the hands came back
            // to the clasp. A sign still held, or the next on its way, is not "alone" (with 0.6 s, holding the
            // first sign a moment would cast level I before the second: hand_signs_selftest's chain).
            const bool making = clear && !now.Neutral();
            restS_ = making ? 0.0f : restS_ + dt;
            if (sinceAccept_ >= config_.timeout || restS_ >= config_.alone) {
                if (CastAlone(out)) return;
            }
            if (sinceAccept_ >= config_.timeout) {
                out->fizzled = Fizzle::Timeout;
                chain_.clear();
                needSettle_ = false;
            }
        }

        // Holding a sign.
        if (clear) {
            if (now != stable_) {
                stable_ = now;
                stableFor_ = 0.0f;
                if (now != lastAccepted_) armed_ = true;
                if (now.Neutral()) neutralSince_ = true;
            } else {
                stableFor_ += dt;
            }
            if (!now.Neutral()) sinceSign_ = 0.0f;
            if (armed_ && !now.Neutral() && !held && stableFor_ >= need) {
                Accept(now, out);
                if (out->accepted > 0 && pairNow) out->pair = true;
            }
        } else {
            stableFor_ = 0.0f;
        }

        // The triggers let go: a cast on an exact match, else a fizzle.
        const bool triggers = in.hands.trigger[0] >= vrmenu::kPress ||
                              in.hands.trigger[1] >= vrmenu::kPress;
        const bool released = in.hands.trigger[0] < vrmenu::kRelease &&
                              in.hands.trigger[1] < vrmenu::kRelease;
        triggersGone_ = released ? triggersGone_ + dt : 0.0f;
        if (released && triggersGone_ < kLetGoGraceS) out->graceGrip = true;
        if (triggersWere_ && released && triggersGone_ >= kLetGoGraceS && state_ == State::Stance &&
            !chain_.empty() && NextTip(config_, chain_) == 0) {
            const int spell = SpellOf(config_, chain_);
            if (spell >= 0) {
                out->cast = spell;
                End(out);
                return;
            }
            out->fizzled = Fizzle::NoMatch;
            chain_.clear();
            needSettle_ = false;
        }
        if (triggers) triggersWere_ = true;
        else if (released && triggersGone_ >= kLetGoGraceS) triggersWere_ = false;
    }

    // The chain is a spell that only waited because a longer one starts with it: cast it. Only with
    // auto-cast (without it, the triggers' release casts).
    bool CastAlone(Output* out) {
        if (!config_.autocast || chain_.empty() || NextTip(config_, chain_) != 0) return false;
        const int spell = SpellOf(config_, chain_);
        if (spell < 0) return false;
        out->cast = spell;
        out->alone = true;
        End(out);
        return true;
    }

    // `sign` replaces the chain's last (passed on the way): one hand went on the same way from
    // the last sign, no neutral between.
    bool WouldReplace(const Sign& sign) const {
        if (sign.Tip() || lastAccepted_.Tip() || neutralSince_ || chain_.empty() ||
            !(chain_.back() == lastAccepted_)) {
            return false;
        }
        const int half = static_cast<int>(180.0f / config_.step + 0.5f);
        auto further = [half](int a, int b) {  // b is a went on the same way
            return a != 0 && b != 0 && (a > 0) == (b > 0) && std::abs(b) > std::abs(a) &&
                   std::abs(b) <= half;
        };
        const Sign& last = lastAccepted_;
        // The other hand joined (kSameHoldS): the last sign was one hand's, this one is both
        // hands the same way with that hand where it was, soon after: the hand that arrived first
        // was on its way to the pair (when the chain so made starts a spell).
        if (!last.OffAxis() && !sign.OffAxis() && sinceAccept_ <= kSameHoldS) {
            const bool leftFirst = last.l != 0 && last.r == 0 && sign.l == last.l && sign.r == last.l;
            const bool rightFirst = last.r != 0 && last.l == 0 && sign.r == last.r && sign.l == last.r;
            if (leftFirst || rightFirst) {
                std::vector<Sign> next = chain_;
                next.back() = sign;
                return AnyStarts(config_, next);
            }
        }
        // Exactly one of the six angles changed, and it went on the same way.
        const int was[6] = {last.l, last.r, last.ly, last.lz, last.ry, last.rz};
        const int is[6] = {sign.l, sign.r, sign.ly, sign.lz, sign.ry, sign.rz};
        int changed = -1, count = 0;
        for (int i = 0; i < 6; ++i) {
            if (was[i] != is[i]) {
                changed = i;
                ++count;
            }
        }
        return count == 1 && further(was[changed], is[changed]);
    }

    void Peak(int side, int axis, float degrees) {
        const float a = std::fabs(degrees);
        if (std::isfinite(a) && a > peak_[side][axis]) peak_[side][axis] = a;
    }

    void Accept(const Sign& sign, Output* out) {
        signMade_ = true;
        armed_ = false;
        sinceSign_ = 0.0f;
        // Passed on the way: one hand went on the same way from the last sign (or the other hand
        // joined it), no neutral between; the last sign is replaced. Before the times restart.
        const bool replace = WouldReplace(sign);
        if (!replace && PassedOver(config_, chain_, sign)) {
            // Locked on a longer spell (PassedOver): this sign is not added, and the chain's
            // timeout goes on from its last real sign.
            out->passedOver = true;
            out->passed = sign;
            return;
        }
        sinceAccept_ = 0.0f;
        restS_ = 0.0f;
        // The hand that moved, from the last sign (or neutral).
        const Sign from = neutralSince_ ? Sign() : lastAccepted_;
        const bool movedL = sign.l != from.l || sign.ly != from.ly || sign.lz != from.lz;
        const bool movedR = sign.r != from.r || sign.ry != from.ry || sign.rz != from.rz;
        out->acceptHand = sign.Tip() || (movedL && movedR) ? 2 : movedL ? 0 : 1;
        lastAccepted_ = sign;
        // After a tip the hands' angles start afresh: the next angle sign is armed.
        neutralSince_ = sign.Tip();
        if (replace) {
            const Sign& was = chain_.back();
            out->joined = !was.OffAxis() && (was.l == 0) != (was.r == 0) && sign.l != 0 && sign.r != 0;
            chain_.back() = sign;
            out->replaced = true;
        } else {
            if (static_cast<int>(chain_.size()) >= kMaxSigns) {
                out->fizzled = Fizzle::TooLong;
                chain_.clear();
            }
            chain_.push_back(sign);
        }
        out->accepted = static_cast<int>(chain_.size());
        out->sign = sign;
        // The clasp: after a school's sign (more than one way on, and no tip comes next).
        needSettle_ = config_.settle > 0.0f && !sign.Tip() && Ambiguous(config_, chain_) &&
                      NextTip(config_, chain_) == 0;
        settledFor_ = 0.0f;
        settleSaid_ = false;
        if (config_.autocast) {
            const int spell = SpellOf(config_, chain_);
            if (spell >= 0 && !LongerStarts(config_, chain_)) {
                out->cast = spell;
                End(out);
            }
        }
    }

    Config config_;
    State state_ = State::Idle;
    float held_ = 0.0f;
    float base_[2][4] = {{0, 0, 0, 1}, {0, 0, 0, 1}};
    HandState hand_[2];
    std::vector<Sign> chain_;
    Sign stable_;
    float stableFor_ = 0.0f;
    bool armed_ = false;
    Sign lastAccepted_;
    bool neutralSince_ = true;
    float sinceSign_ = 0.0f;
    float sinceAccept_ = 0.0f;
    float restS_ = 0.0f;  // s at the clasp since the last sign was made (`alone`)
    float apartFor_ = 0.0f;
    bool triggersWere_ = false;
    float tipFor_ = 0.0f;     // the tip held so long
    float gripGone_ = 0.0f;   // both grips let go this long (kLetGoGraceS)
    float triggersGone_ = 0.0f;  // both triggers let go this long
    float clapLost_ = 0.0f;   // the forming clap missed this long (kClapGraceS)
    float forward_[3] = {0.0f, 0.0f, -1.0f};  // the head's level frame at the stance's start
    float right_[3] = {1.0f, 0.0f, 0.0f};
    float muteLeft_ = 0.0f;
    float stanceS_ = 0.0f;
    bool signMade_ = false;
    float peak_[2][3] = {};
    bool needSettle_ = false;   // the clasp is wanted before the next angle sign (`settle`)
    float settledFor_ = 0.0f;   // both hands near upright this long
    bool settleSaid_ = false;   // Output::settleWait said for this step
    float sameFor_ = 0.0f;      // the same-way pair forming this long (kSameHoldS)
    float sameBehind_ = 0.0f;   // the hand behind: how far it had come when it last went on
    float sameRest_ = 0.0f;     // and how long ago that was
};

}  // namespace tsv::handsigns
