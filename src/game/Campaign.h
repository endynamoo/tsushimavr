// Campaign: the strategy layer from the south to the Khan (docs/MACRO-LOOP.md 1.1, 1.3, 2.1 and
// Stage 4 WP7). The onryō wakes on the beach below Azamo in Izuhara and takes the island back
// region by region, north toward the Khan. This file holds only the rules:
//   - which places a region's liberation counts, and when a region is liberated;
//   - the chapter the campaign has reached (it only moves forward);
//   - the chapter's gear cap (the most Ki the smith's upgrade and the drops may reach);
//   - the War page's chapter line;
//   - what the next region and a region's Legends trial wait for.
//
// The campaign regions are KiLevel.h's three (Izuhara, Toyotama, Kamiagata, split by the
// `borders` of ki_levels.txt along +y), not Territory.h's Place::region, which is the game's own
// village-area index (14 of them). A place's campaign region is read from its position, so the
// owner's border tuning moves the campaign's regions too, from one source.
//
// Pure: no game or Windows code, no I/O. Selftested by tests/campaign_selftest.cpp.
#pragma once

#include <cstdint>
#include <sstream>
#include <string>

#include "game/KiLevel.h"
#include "game/Territory.h"

namespace tsv::campaign {

using kilevel::Region;
inline constexpr int kRegions = kilevel::kRegions;

// --- Chapters --------------------------------------------------------------------------------
//
// Chapter 1 Izuhara, 2 Toyotama, 3 Kamiagata (each a region, south to north), 4 the Khan's ring
// (no places of its own: it ends when the Khan is beaten), and past that the campaign is won.
// Stored as the count of regions taken back in order (0..3) plus the Khan flag, so a chapter is
// never "skipped".
inline constexpr int kChapters = kRegions + 1;  // the three regions and the Khan's ring

// The regions in campaign order, south to north. KiLevel's enum is already in that order; the
// table says so on purpose, so reordering the enum would not quietly reorder the campaign.
inline constexpr Region kOrder[kRegions] = {Region::Izuhara, Region::Toyotama, Region::Kamiagata};

// --- The gear cap per chapter: A PROPOSAL, NOT THE OWNER'S DECISION ----------------------------
//
// MACRO-LOOP.md 1.1 proposes these (the review's numbers): while a chapter's region is held, the
// smith and the drops stop at its cap; liberating the region moves the campaign to the next
// chapter and its cap. The owner has not decided them. The last chapter's cap is 120, the gear's
// most and the number GearGame.h hard-sets today, so a campaign that has reached the Khan plays
// exactly as now.
//
// Until the owner approves (kCapsApproved), ShippedGearCap() returns 120 whatever the chapter, so
// wiring this file into the forge changes nothing in a build. Flip the flag (or tune the table)
// once the owner has played it.
inline constexpr bool kCapsApproved = false;
inline constexpr int kProposedGearCap[kChapters] = {
    50,   // chapter 1, Izuhara held        [proposal, awaiting the owner]
    80,   // chapter 2, Toyotama held       [proposal, awaiting the owner]
    110,  // chapter 3, Kamiagata held      [proposal, awaiting the owner]
    120,  // chapter 4, the Khan's ring     (= GearGame.h's 120 today)
};
inline constexpr int kGearMost = 120;  // Gear.h Item::level's top; the cap once the Khan falls
static_assert(kProposedGearCap[kChapters - 1] == kGearMost, "the last chapter's cap must stay the gear's most");

// --- Which places count ------------------------------------------------------------------------
//
// The plan (1.1, 1.3): "every village of a region freed and held", and the table adds "its
// fortress(es) freed". Camps do not count on their own: freeing a village area's camps is what
// frees its village, so they are already in the village's count.
inline bool Counts(territory::Kind k) { return k == territory::Kind::Village || k == territory::Kind::Fortress; }

// Is a counted place yours for the liberation rule?
//   Freed, Restored, Thriving: yes.
//   Under threat (Raided): yes [choice, flagged]. The raid is a fight still going; the village is
//     only lost when the raid is lost (Lost). Counting it as not free would make the chapter line
//     flicker every time a raid starts.
//   Held, dug in, contested, retaken: no.
inline bool Free(territory::Phase p) {
    using territory::Phase;
    return p == Phase::Freed || p == Phase::Restored || p == Phase::Thriving || p == Phase::UnderThreat;
}

// --- One region's tally ------------------------------------------------------------------------

struct Tally {
    int places = 0;     // villages and fortresses in the region
    int free = 0;       // of them, Free() above
    int villages = 0, villagesFree = 0;
    int fortresses = 0, fortressesFree = 0;
    int retaken = 0;    // of them, Lost (Retaken): blocks the region (2.1, "cannot count as liberated")
    int camps = 0, campsFree = 0;  // not in the rule; for the page's detail and the logs
};

// The region a place is in, by its position (y north, cm) and KiLevel's borders.
inline Region RegionOfPlace(const kilevel::Config& c, const territory::Place& p) { return kilevel::RegionOf(c, p.y); }

// How many places the saved book holds that the game has not shown yet this session (no position, so no
// region): while there are any, a region may look liberated because its last held village is not known.
template <typename Places>
inline int Unread(const Places& places) {
    int n = 0;
    for (const territory::Place& p : places) n += p.placed ? 0 : 1;
    return n;
}

// Count a region's places. Places never read from the game (placed false) have no position yet:
// they are left out rather than dropped into whatever region the origin falls in.
template <typename Places>
inline Tally TallyRegion(const Places& places, const kilevel::Config& c, Region r) {
    Tally t;
    for (const territory::Place& p : places) {
        if (!p.placed || RegionOfPlace(c, p) != r) continue;
        const territory::Phase ph = territory::PhaseOf(p);
        if (p.kind == territory::Kind::Camp) {
            ++t.camps;
            t.campsFree += Free(ph) ? 1 : 0;
            continue;
        }
        if (!Counts(p.kind)) continue;
        ++t.places;
        const bool f = Free(ph);
        t.free += f ? 1 : 0;
        t.retaken += ph == territory::Phase::Retaken ? 1 : 0;
        if (p.kind == territory::Kind::Village) {
            ++t.villages;
            t.villagesFree += f ? 1 : 0;
        } else {
            ++t.fortresses;
            t.fortressesFree += f ? 1 : 0;
        }
    }
    return t;
}

// The rule: a region is liberated when every one of its villages and fortresses is yours and
// none is retaken. A region with no counted places is NOT liberated [choice, flagged]: an empty
// book (before the map is read, or a border tuned past every village) must not hand out every
// chapter at once.
inline bool Liberated(const Tally& t) { return t.places > 0 && t.free == t.places && t.retaken == 0; }

// --- Progress: the chapter reached, which only advances ----------------------------------------
//
// [choice, flagged] Chapters only advance. A retaken village makes its region not liberated NOW
// (the War page says so, and the region's Legends trial closes), but the chapter and its gear cap
// stay: gear already upgraded to the cap would otherwise sit above it, and losing a fight's worth
// of progress to one raid would feel like a punishment, not a war. The plan's "Its region cannot
// count as liberated" (2.1) is kept by Liberated() above; this is only the high-water mark.
struct Progress {
    int regionsTaken = 0;    // regions liberated in order, south first (0..kRegions)
    bool khanBeaten = false;
};

// Text form for the game side to keep next to the slot's territory book: "campaign 1 <regions> <khan>".
// A line that does not parse leaves the progress at the start (false); numbers are clamped.
inline std::string SaveProgress(const Progress& p) {
    return "campaign 1 " + std::to_string(p.regionsTaken) + " " + (p.khanBeaten ? "1" : "0") + "\n";
}
inline bool LoadProgress(const std::string& text, Progress* out) {
    if (!out) return false;
    *out = Progress{};
    int ver = 0, regions = 0, khan = 0;
    std::string word;
    std::istringstream in(text);
    if (!(in >> word >> ver >> regions >> khan)) return false;
    if (word != "campaign" || ver < 1) return false;
    out->regionsTaken = regions < 0 ? 0 : regions > kRegions ? kRegions : regions;
    out->khanBeaten = khan != 0 && out->regionsTaken >= kRegions;
    return true;
}

// The chapter 1..kChapters (kChapters + 1: the campaign is won).
inline int Chapter(const Progress& p) {
    if (p.regionsTaken >= kRegions) return p.khanBeaten ? kChapters + 1 : kChapters;
    return (p.regionsTaken < 0 ? 0 : p.regionsTaken) + 1;
}
inline bool Won(const Progress& p) { return Chapter(p) > kChapters; }

// Move the progress forward from what is liberated now (liberated[i] in kOrder's order). Regions
// count only in order [choice, flagged]: Toyotama freed before Izuhara does not move the chapter
// until Izuhara is freed too, then both count at once. The Khan counts only after the last region.
// Returns true if the chapter moved.
inline bool Advance(Progress* p, const bool (&liberated)[kRegions], bool khanBeatenNow) {
    if (!p) return false;
    const int before = Chapter(*p);
    int lead = 0;
    while (lead < kRegions && liberated[lead]) ++lead;
    if (lead > p->regionsTaken) p->regionsTaken = lead;
    if (p->regionsTaken >= kRegions && khanBeatenNow) p->khanBeaten = true;
    return Chapter(*p) != before;
}

// The region a chapter is fought in (chapters 1..3); false for the Khan's ring and past it.
inline bool ChapterRegion(int chapter, Region* out) {
    if (chapter < 1 || chapter > kRegions) return false;
    if (out) *out = kOrder[chapter - 1];
    return true;
}

// The proposal's cap for the chapter reached (the forge and the drops would read this once the
// owner approves). The won campaign keeps the gear's most.
inline int ProposedGearCap(const Progress& p) {
    const int ch = Chapter(p);
    return ch > kChapters ? kGearMost : kProposedGearCap[ch - 1];
}
// What a build uses today: the proposal once approved, else 120 (no change from GearGame.h).
inline int ShippedGearCap(const Progress& p) { return kCapsApproved ? ProposedGearCap(p) : kGearMost; }

// --- Gates (WP7) -------------------------------------------------------------------------------

// The front: a region is open for the War page's "next target" when its chapter has been reached.
// It does not stop the onryō riding north (the Ki bands already make that hard); it is what the
// page offers and what the next region waits for: the region before it liberated, in order.
inline bool RegionOpen(const Progress& p, Region r) {
    for (int i = 0; i < kRegions; ++i) {
        if (kOrder[i] == r) return i <= p.regionsTaken;
    }
    return false;
}

// The Khan's ring opens once every region has been taken (the chapter reached, not "still held").
inline bool KhanOpen(const Progress& p) { return p.regionsTaken >= kRegions; }

// A region's Legends trial (1.3: "the region's fortress opens a Legends trial"): open while the
// region is liberated now. A retaken village closes it until the village is freed again.
inline bool TrialOpen(const Tally& t) { return Liberated(t) && t.fortressesFree > 0; }

// --- The War page's chapter line ---------------------------------------------------------------
//
// Short, plain and gender-neutral, one line under the page's title:
//   "Chapter 1: Izuhara. 3 of 6 places free. Gear cap 50."
//   "Chapter 2: Toyotama. 7 of 7 places free, 1 retaken. Gear cap 80."   (retaken shown only if any)
//   "Chapter 4: the Khan. Every region free. Gear cap 120."
//   "The island is free. Gear cap 120."
// `t` is the chapter's region's tally (unused in the Khan's ring and after); `cap` is the cap the
// build uses (ShippedGearCap), so the line never shows a cap the forge does not apply.
inline std::string ChapterLine(const Progress& p, const Tally& t, int cap) {
    const int ch = Chapter(p);
    std::string s;
    if (ch > kChapters) {
        s = "The island is free.";
    } else if (ch == kChapters) {
        s = "Chapter " + std::to_string(ch) + ": the Khan. Every region free.";
    } else {
        Region r = Region::Izuhara;
        ChapterRegion(ch, &r);
        s = "Chapter " + std::to_string(ch) + ": " + kilevel::RegionName(r) + ". ";
        if (t.places <= 0) {
            s += "No places found yet.";
        } else {
            s += std::to_string(t.free) + " of " + std::to_string(t.places) + " places free";
            if (t.retaken > 0) s += ", " + std::to_string(t.retaken) + " retaken";
            s += ".";
        }
    }
    s += " Gear cap " + std::to_string(cap) + ".";
    return s;
}

// The whole step the game side runs on each book change: tally the three regions, advance the
// progress, and give the page's line and the cap. One call, so the War page and the forge can
// never read two different chapters.
struct View {
    Tally tally[kRegions];
    bool liberated[kRegions] = {};
    bool moved = false;  // the chapter advanced on this call
    int chapter = 1;
    int cap = kGearMost;
    std::string line;
};

template <typename Places>
inline View Update(Progress* p, const Places& places, const kilevel::Config& c, bool khanBeatenNow) {
    View v;
    for (int i = 0; i < kRegions; ++i) {
        v.tally[i] = TallyRegion(places, c, kOrder[i]);
        v.liberated[i] = Liberated(v.tally[i]);
    }
    Progress none;
    Progress* q = p ? p : &none;
    v.moved = Advance(q, v.liberated, khanBeatenNow);
    v.chapter = Chapter(*q);
    v.cap = ShippedGearCap(*q);
    const Tally empty;
    v.line = ChapterLine(*q, v.chapter <= kRegions ? v.tally[v.chapter - 1] : empty, v.cap);
    return v;
}

}  // namespace tsv::campaign
