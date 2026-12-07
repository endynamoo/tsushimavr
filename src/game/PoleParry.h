#pragma once

// A pole's thrust (a spear, a naginata, a pike), parried (pole_parry.txt). No game code here,
// so it can be tested on its own (block_selftest).
//
// Bout 227 (2026-12-07, the owner, against spearmen and pikemen): he set the blade across the
// pole's path early and held a still guard. The mod graded that still blade a block, pressed
// LB for it 85 to 324 ms BEFORE the thrust's window ("timed by its point ... BEFORE 0 ms into
// its window ... block"), and the game made every one of them a block, never a parry. Two more
// things kept a pole's parry out of reach: a parry must swing AGAINST the attack's way
// (BladeBlock.h Against), but a thrust comes along its own shaft, so a flick into the shaft
// is ACROSS its way, never against it; and the swings asked (840 and 1680 cm/s, a 31.5 degree
// turn) are a sword fight's, not a small flick.
//
// So, against a pole's thrust:
// - A blade already across the thrust's line (within `across` degrees of a right angle) when
//   its point arrives is a soft parry, held still or not (`still 0` turns this off).
// - A small flick into the shaft near contact (at least `perfect_swing` cm/s and a turn of
//   `perfect_turn` degrees, within `perfect_off` of a right angle) is a perfect parry. Into
//   the shaft is anything but along with the thrust (more than 60 degrees from its way).
// - LB goes down at contact, `soft_lead` / `perfect_lead` s before the point meets the blade,
//   or inside the thrust's window: not early. A block pressed early (the blade not across
//   yet) is pressed again as the parry when the blade is across at contact.
// - The thrust meets the blade `reach` times further out than a sword (1.15 before).
// - A guard up to `block_off` degrees from a right angle meets it (45 for a sword).

#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>

#include "game/BladeBlock.h"

namespace tsv::blade {

struct PoleParry {
    bool still = true;            // a blade across the line, held still, is a soft parry
    float across = 45.0f;         // degrees from a right angle: across the thrust's line
    float blockOff = 50.0f;       // degrees: the widest guard that meets a thrust at all
    float softSwing = 500.0f;     // cm/s: a swing this fast into the shaft is a soft parry too
    float perfectSwing = 450.0f;  // cm/s: the small flick near contact
    float perfectTurn = 8.0f;     // degrees the blade turns in that flick
    float perfectOff = 50.0f;     // degrees from a right angle, at most, for a perfect parry
    float reach = 1.30f;          // a pole's thrust meets the blade this much further out
    float softLead = 0.20f;       // s before the point meets the blade: LB for a soft parry
    float perfectLead = 0.12f;    // s: LB for a perfect one
};

inline float PoleClamp(float v, float lo, float hi, float otherwise) {
    return std::isfinite(v) ? std::fmin(std::fmax(v, lo), hi) : otherwise;
}

// "name value" lines ('=' or ':' allowed, '#' or ';' a comment). Unknown names are left out;
// no file, or an empty one, gives the defaults.
inline PoleParry ParsePoleParry(const std::string& text) {
    PoleParry p;
    size_t start = 0;
    while (start <= text.size()) {
        size_t end = text.find('\n', start);
        if (end == std::string::npos) end = text.size();
        std::string line = text.substr(start, end - start);
        start = end + 1;
        const size_t comment = line.find_first_of("#;");
        if (comment != std::string::npos) line.resize(comment);
        for (char& c : line) {
            if (c == '=' || c == ':' || c == '\t' || c == '\r') c = ' ';
            if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
        }
        char name[32] = {};
        float value = 0.0f;
        if (std::sscanf(line.c_str(), "%31s %f", name, &value) != 2) continue;
        if (!std::strcmp(name, "still")) p.still = value != 0.0f;
        else if (!std::strcmp(name, "across")) p.across = value;
        else if (!std::strcmp(name, "block_off")) p.blockOff = value;
        else if (!std::strcmp(name, "soft_swing")) p.softSwing = value;
        else if (!std::strcmp(name, "perfect_swing")) p.perfectSwing = value;
        else if (!std::strcmp(name, "perfect_turn")) p.perfectTurn = value;
        else if (!std::strcmp(name, "perfect_off")) p.perfectOff = value;
        else if (!std::strcmp(name, "reach")) p.reach = value;
        else if (!std::strcmp(name, "soft_lead")) p.softLead = value;
        else if (!std::strcmp(name, "perfect_lead")) p.perfectLead = value;
    }
    const PoleParry d;
    p.blockOff = PoleClamp(p.blockOff, 30.0f, 70.0f, d.blockOff);
    p.across = PoleClamp(p.across, 0.0f, p.blockOff, d.across);
    p.softSwing = PoleClamp(p.softSwing, 0.0f, 5000.0f, d.softSwing);
    p.perfectSwing = PoleClamp(p.perfectSwing, 0.0f, 5000.0f, d.perfectSwing);
    p.perfectTurn = PoleClamp(p.perfectTurn, 0.0f, 90.0f, d.perfectTurn);
    p.perfectOff = PoleClamp(p.perfectOff, 0.0f, p.blockOff, d.perfectOff);
    p.reach = PoleClamp(p.reach, 1.0f, 2.0f, d.reach);
    p.softLead = PoleClamp(p.softLead, 0.02f, 1.0f, d.softLead);
    p.perfectLead = PoleClamp(p.perfectLead, 0.02f, 1.0f, d.perfectLead);
    return p;
}

// Whether the player's blade (`mine`, cm/s where it meets) moves INTO a thrust (`theirs`, the
// way the pole moves there): anything but along with it, more than 60 degrees from its way.
// A blade that hardly moves, or a thrust whose way is not known, does not go along with it.
inline bool IntoShaft(const float mine[3], const float theirs[3]) {
    float dot = 0.0f, a = 0.0f, b = 0.0f;
    for (int k = 0; k < 3; ++k) {
        dot += mine[k] * theirs[k];
        a += mine[k] * mine[k];
        b += theirs[k] * theirs[k];
    }
    if (!(a > 1.0f && b >= kMoving * kMoving) || !std::isfinite(dot)) {
        return true;
    }
    return dot <= 0.5f * std::sqrt(a * b);
}

// What the blade makes of a pole's thrust: `off` degrees from a right angle to it, the tip's
// swing (cm/s) and turn (degrees) just now, and how the blade and the pole move where they meet.
inline Guard ClassifyPoleThrust(float off, float swing, float turned, const float mine[3],
                                const float theirs[3], const PoleParry& p) {
    if (!(off >= 0.0f && off <= p.blockOff)) {
        return Guard::None;
    }
    const bool into = IntoShaft(mine, theirs);
    const bool moving = std::isfinite(swing) && swing > 0.0f;
    if (into && moving && swing >= p.perfectSwing && std::isfinite(turned) &&
        turned >= p.perfectTurn && off <= p.perfectOff) {
        return Guard::Perfect;
    }
    if (p.still && off <= p.across) {
        return Guard::Soft;  // across its line when the point arrives: held still, it counts
    }
    if (into && moving && swing >= p.softSwing && off <= p.across) {
        return Guard::Soft;
    }
    return Guard::Block;
}

inline bool SamePoleParry(const PoleParry& a, const PoleParry& b) {
    return a.still == b.still && a.across == b.across && a.blockOff == b.blockOff &&
           a.softSwing == b.softSwing && a.perfectSwing == b.perfectSwing &&
           a.perfectTurn == b.perfectTurn && a.perfectOff == b.perfectOff && a.reach == b.reach &&
           a.softLead == b.softLead && a.perfectLead == b.perfectLead;
}

// How long before the point meets the blade LB goes down for this guard against a thrust: a
// parry at contact (`softLead`, `perfectLead`), a block as for any attack (`blockLead`).
inline float PoleLead(Guard guard, const PoleParry& p, float blockLead) {
    return guard == Guard::Perfect ? p.perfectLead
           : guard == Guard::Soft  ? p.softLead
                                   : blockLead;
}

}  // namespace tsv::blade
