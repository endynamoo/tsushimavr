#pragma once

// The story task graph's one gate (docs/FEATURE-BASE.md "TaskGraphGate"). Five parts write the
// game's task graph through its own request queue (OccupationGame.h RequestState/RunRequests):
// the story stamp, tutorials, fortress, overrun and occupation's crunch_occupy. A queue run
// lets the missions' rules move the story, so another part's request during the spirit start
// pushed the whole prologue forward mid-ride (bout 253) or rolled Jin back to his teens.
//
// The story stamp holds the gate for the whole spirit start (StoryStampGame.cpp); every write,
// its own included, asks here first:
//   Granted   the gate is free, or held by the writer itself
//   Queued    held by another, and the writer said it can wait: kept, in order, and handed back
//             by TakeQueued once the gate is free (only writes of the epoch asked for)
//   Refused   held by another (Why::Held), or the queue is full (Why::QueueFull)
// `firstOfKind` is set on the first decision of each (writer, verdict, why) since the holder
// last changed, so the game side logs one line per kind and never one per frame.
//
// Pure: no game or Windows code, the clock is passed in. Any thread.

#include <array>
#include <cstdint>
#include <mutex>
#include <optional>
#include <vector>

#include "feature/Arbiter.h"

namespace tsv::feature::taskgraph {

enum class Writer : uint8_t { StoryStamp, Tutorials, Fortress, Overrun, Occupation, Walkup, Count };

inline const char* WriterName(Writer w) {
    switch (w) {
        case Writer::StoryStamp: return "story stamp";
        case Writer::Tutorials: return "tutorials";
        case Writer::Fortress: return "fortress";
        case Writer::Overrun: return "overrun";
        case Writer::Occupation: return "occupation";
        case Writer::Walkup: return "walkup (bamboo repeat)";
        default: return "?";
    }
}

enum class Verdict : uint8_t { Granted, Queued, Refused, Count };
enum class Why : uint8_t { None, Held, QueueFull, Forbidden, Count };
// What a writer does when another holds the gate.
enum class Wait : uint8_t { Refuse, Queue };

inline const char* VerdictName(Verdict v) {
    switch (v) {
        case Verdict::Granted: return "granted";
        case Verdict::Queued: return "queued";
        case Verdict::Refused: return "REFUSED";
        default: return "?";
    }
}
inline const char* WhyText(Why w) {
    switch (w) {
        case Why::None: return "";
        case Why::Held: return "another part holds the task graph";
        case Why::QueueFull: return "the gate's queue is full";
        case Why::Forbidden: return "a story act, ending or trophy task: never asked (docs/QUEST-ACTS-RESEARCH.md)";
        default: return "?";
    }
}

// The tasks no part of the mod ever asks (docs/QUEST-ACTS-RESEARCH.md "Short answer" 2 and
// "Risks"): the acts (t_act_*: their rules start story missions, warps, fog and boundary changes,
// both ways), the trophies (t_trophy_*), the game's end (t_game_complete, t_act_4_end: NG+ and
// trophies) and the Khan's death (m_gp_kill_khan). Every request on one is refused, whoever holds
// the gate, and logged. The ids are the game's identifiers, named through the package table
// (docs/STORY-STAMP.md "Method"), sorted by name.
struct ForbiddenTask {
    uint64_t id;
    const char* name;
};
inline constexpr ForbiddenTask kForbidden[] = {
    {0x5EA30085F5197EE7ULL, "m_gp_kill_khan"},
    {0x51484A9F29106212ULL, "t_act_2_end"},
    {0x8EA020D568D6A450ULL, "t_act_2_enter_kaneda"},
    {0x11C1FC5289BD9361ULL, "t_act_2_recruit_ishikawa"},
    {0x55BA6DDABC3D16BCULL, "t_act_2_recruit_masako"},
    {0x0309ACE592A475DDULL, "t_act_2_recruit_straw_hat"},
    {0x11EA85CB3ECE5ACAULL, "t_act_2_rescue_taka"},
    {0xE9A5802BA5079C01ULL, "t_act_2_start"},
    {0x77B5BD829CFD920FULL, "t_act_2_storm_kaneda"},
    {0x000070E8C245A9E9ULL, "t_act_3"},
    {0x5880269153B4C90DULL, "t_act_3_armor_sakai"},
    {0x51484A9F2F443803ULL, "t_act_3_end"},
    {0x12B4EFB0B40CB55AULL, "t_act_3_launch_attack"},
    {0x6FA98738D1747008ULL, "t_act_3_peasant_army"},
    {0xE9A58122CC8FAC4AULL, "t_act_3_start"},
    {0xE91116B1119A2033ULL, "t_act_3_word_shogun"},
    {0xC68D52CBBE5562D6ULL, "t_act_4_attack_khan"},
    {0xD10B271EAD06A601ULL, "t_act_4_contact_shimura"},
    {0x51484A9F35780DF4ULL, "t_act_4_end"},
    {0x34964C40E41EB8EAULL, "t_act_4_reunite_allies"},
    {0x8D495547ED802B98ULL, "t_act_4_scout_izumi"},
    {0xE9A58219F417BC93ULL, "t_act_4_start"},
    {0x05C0B097FA8BB73CULL, "t_act_iki_allies"},
    {0x877AEC79D3DD99A4ULL, "t_act_iki_defeat_eagle"},
    {0xE9A5B562415C1A21ULL, "t_act_iki_end"},
    {0xBF1AAC288927074DULL, "t_act_iki_investigate"},
    {0x4C18B83EC640E9B8ULL, "t_act_iki_start"},
    {0x8DE4DF1813860A32ULL, "t_act_iki_stronghold"},
    {0x4505C11879AFE5DCULL, "t_act_iki_warship"},
    {0xF6AB0F91A7C63041ULL, "t_game_complete"},
    {0x5977E600B0F4A0F0ULL, "t_trophy_a_moment_in_time"},
    {0xCA49320C8A2E3C02ULL, "t_trophy_bp_a_few_splinters"},
    {0x66B564E523748CE4ULL, "t_trophy_bp_all_in_the_wrist"},
    {0xFD4739E683E584A4ULL, "t_trophy_bp_blood_on_your_hands"},
    {0x4DB55FF31A78045AULL, "t_trophy_bp_bound_to_the_past"},
    {0x21FCFBB7FA72E90FULL, "t_trophy_bp_common_courtesy"},
    {0xE1128F4AB54AE0C6ULL, "t_trophy_bp_deadeye"},
    {0x5B1A4426799D47B3ULL, "t_trophy_bp_den_of_thieves"},
    {0x500EECC499E76E07ULL, "t_trophy_bp_dirge_of_the_fallen_forge"},
    {0x9CB5F4C2F27B53EEULL, "t_trophy_bp_edge_lord"},
    {0x0A61CC1677C2EFD8ULL, "t_trophy_bp_every_trick_in_the_book"},
    {0x6119A85E90876202ULL, "t_trophy_bp_favor_of_the_forgotten"},
    {0x09AACA2D7AF6CDE1ULL, "t_trophy_bp_fight_for_the_isle"},
    {0x750F54646396FEA7ULL, "t_trophy_bp_flash_of_steel"},
    {0x915659C3817929B3ULL, "t_trophy_bp_good_riddance"},
    {0xC6839221E2B439D6ULL, "t_trophy_bp_haunting_precision"},
    {0xBC083D427EE0BA72ULL, "t_trophy_bp_islands_messengers"},
    {0x9E37633A4E35FC7DULL, "t_trophy_bp_light_the_way"},
    {0x726E2986FE911E47ULL, "t_trophy_bp_like_yesterday"},
    {0xA67B5684934BC410ULL, "t_trophy_bp_looks_that_kill"},
    {0x8A141EBEB49CCB98ULL, "t_trophy_bp_lost_and_found"},
    {0xE54468E85C50EDF1ULL, "t_trophy_bp_man_of_the_people"},
    {0xFBA8AE54E87F1225ULL, "t_trophy_bp_mass_eviction"},
    {0xC1788D572473C00AULL, "t_trophy_bp_monochrome_masters"},
    {0x3CBD0A710BAF0BD6ULL, "t_trophy_bp_monochrome_masters_black"},
    {0x3CBD0A718DB1FB9EULL, "t_trophy_bp_monochrome_masters_white"},
    {0x3132AA06DB1D6D06ULL, "t_trophy_bp_new_safe_haven"},
    {0xE061C19007CD3850ULL, "t_trophy_bp_open_for_business"},
    {0x6C801EA433880D56ULL, "t_trophy_bp_quick_study"},
    {0xE1129CCEF10883ADULL, "t_trophy_bp_red_dye"},
    {0x373D215DC5642D28ULL, "t_trophy_bp_sakai_of_relief"},
    {0xEF6EBE063477731AULL, "t_trophy_bp_securing_sanctuary"},
    {0xEBBC597D91A794C0ULL, "t_trophy_bp_self_actualized"},
    {0xBA8FCA9CD6E1F0F2ULL, "t_trophy_bp_seriously_gifted"},
    {0x6F9E9BA91C4F1FF2ULL, "t_trophy_bp_the_perfect_storm"},
    {0x13A1F8643E7C6A9EULL, "t_trophy_bp_there_can_be_only_one"},
    {0x8FDE3C00932E05C0ULL, "t_trophy_bp_this_charming_man"},
    {0xC2E59FFDC6F6D62CULL, "t_trophy_bp_witness_protection"},
    {0x00824C1541F9DF14ULL, "t_trophy_bp_won_and_done"},
    {0x3099F980EB6EEA70ULL, "t_trophy_gp_silver_path_completionist"},
    {0xD7A95AC1253A4A6FULL, "t_trophy_gp_transcendence"},
    {0x9D70409164D26A39ULL, "t_trophy_ngp_purchase_from_ferryman"},
    {0x4770DEB7036EFB60ULL, "t_trophy_sp_avid_reader"},
    {0xE06866A007677318ULL, "t_trophy_sp_been_there_done_that"},
    {0xF36FECBAFC57D7B4ULL, "t_trophy_sp_cooper_clan_cosplayer"},
    {0x29906E776DA4EF4DULL, "t_trophy_sp_honor_the_unseen"},
    {0x7E53E58BE9EEC8CEULL, "t_trophy_sp_know_thy_enemy"},
    {0x4D3A7DE517D032B6ULL, "t_trophy_sp_liberator"},
    {0x83CA297FF7FD906AULL, "t_trophy_sp_minigame_completionist"},
    {0xDA2B11660668E95FULL, "t_trophy_sp_minigame_onsen"},
    {0xFC0168DF0D6C8492ULL, "t_trophy_sp_teller_of_tales"},
};

// The name of a forbidden task, nullptr when `id` is not one (0: not known, never forbidden).
inline const char* Forbidden(uint64_t id) {
    if (!id) return nullptr;
    for (const ForbiddenTask& f : kForbidden) {
        if (f.id == id) return f.name;
    }
    return nullptr;
}

// One write: a state request (run false) or a queue run (run true, task and state unused).
struct Write {
    Writer who = Writer::Count;
    uintptr_t task = 0;
    int state = 0;
    bool run = false;
    uint32_t epoch = 0;  // the writer's world (a load), so a queued write never lands in another
    uint64_t taskId = 0; // the task's own id (the runtime task's first qword), 0 not known
};

struct Decision {
    Verdict verdict = Verdict::Granted;
    Why why = Why::None;
    std::optional<Writer> holder;  // who held the gate (none: free)
    bool firstOfKind = false;
    bool granted() const { return verdict == Verdict::Granted; }
};

class Gate {
public:
    static constexpr int kHoldPriority = 100;
    static constexpr size_t kMostQueued = 256;

    // `who` holds (or renews) the gate until `untilMs`, unless released first.
    Arbiter<Writer>::Lease Hold(Writer who, uint64_t nowMs, uint64_t untilMs) {
        return arbiter_.Ask(who, kHoldPriority, nowMs, untilMs);
    }
    bool Release(Writer who) { return arbiter_.Release(who); }
    std::optional<Writer> Holder(uint64_t nowMs) { return arbiter_.Owner(nowMs); }
    // May `who` start writing now (the gate free, or its own)? The pre-check before a batch.
    bool Allows(Writer who, uint64_t nowMs) { return arbiter_.Allows(who, nowMs); }

    // `taskId`: the task's own id when the caller read it (0: not known); a forbidden one is
    // always refused (Why::Forbidden).
    Decision Request(Writer who, uintptr_t task, int state, uint64_t nowMs, Wait wait = Wait::Refuse,
                     uint32_t epoch = 0, uint64_t taskId = 0) {
        Write w;
        w.who = who;
        w.task = task;
        w.state = state;
        w.epoch = epoch;
        w.taskId = taskId;
        return Decide(w, nowMs, wait);
    }
    Decision RequestRun(Writer who, uint64_t nowMs, Wait wait = Wait::Refuse, uint32_t epoch = 0) {
        Write w;
        w.who = who;
        w.run = true;
        w.epoch = epoch;
        return Decide(w, nowMs, wait);
    }

    // Once the gate is free: the queued writes of `epoch`, in the order they were asked; the
    // others are dropped (counted in `dropped`). Empty while the gate is held.
    std::vector<Write> TakeQueued(uint64_t nowMs, uint32_t epoch, size_t* dropped = nullptr) {
        if (dropped) *dropped = 0;
        if (arbiter_.Owner(nowMs).has_value()) return {};
        std::lock_guard lock(mutex_);
        std::vector<Write> out;
        for (const Write& w : queue_) {
            if (w.epoch == epoch) {
                out.push_back(w);
            } else {
                if (dropped) ++*dropped;
                ++totals_.dropped;
            }
        }
        queue_.clear();
        return out;
    }
    size_t QueuedCount() const {
        std::lock_guard lock(mutex_);
        return queue_.size();
    }

    struct Totals {
        uint32_t granted = 0, queued = 0, refused = 0, dropped = 0, forbidden = 0;
    };
    Totals Counts() const {
        std::lock_guard lock(mutex_);
        return totals_;
    }

private:
    Decision Decide(const Write& w, uint64_t nowMs, Wait wait) {
        const std::optional<Arbiter<Writer>::Lease> lease = arbiter_.Current(nowMs);
        std::lock_guard lock(mutex_);
        const uint32_t serial = lease ? lease->serial : 0;
        if (serial != seenSerial_) {  // a new holder (or none): every kind may be said again
            seenSerial_ = serial;
            seen_.fill(false);
        }
        Decision d;
        if (lease) d.holder = lease->owner;
        if (!w.run && Forbidden(w.taskId)) {
            d.verdict = Verdict::Refused;
            d.why = Why::Forbidden;
            ++totals_.refused;
            ++totals_.forbidden;
        } else if (!lease || lease->owner == w.who) {
            d.verdict = Verdict::Granted;
            ++totals_.granted;
        } else if (wait == Wait::Queue && queue_.size() < kMostQueued) {
            d.verdict = Verdict::Queued;
            queue_.push_back(w);
            ++totals_.queued;
        } else {
            d.verdict = Verdict::Refused;
            d.why = wait == Wait::Queue ? Why::QueueFull : Why::Held;
            ++totals_.refused;
        }
        const size_t kind = (static_cast<size_t>(w.who) * static_cast<size_t>(Verdict::Count) +
                             static_cast<size_t>(d.verdict)) *
                                static_cast<size_t>(Why::Count) +
                            static_cast<size_t>(d.why);
        d.firstOfKind = !seen_[kind];
        seen_[kind] = true;
        return d;
    }

    static constexpr size_t kKinds = static_cast<size_t>(Writer::Count) * static_cast<size_t>(Verdict::Count) *
                                     static_cast<size_t>(Why::Count);

    Arbiter<Writer> arbiter_;
    mutable std::mutex mutex_;
    std::vector<Write> queue_;
    std::array<bool, kKinds> seen_{};
    uint32_t seenSerial_ = 0;
    Totals totals_;
};

}  // namespace tsv::feature::taskgraph
