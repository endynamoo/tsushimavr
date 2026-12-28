#include "game/FollowerProbe.h"

#include <windows.h>

#include <atomic>
#include <cmath>
#include <cstring>
#include <mutex>
#include <string>

#include "common/Log.h"
#include "core/SwitchFiles.h"
#include "debug/DebugTools.h"
#include "feature/Feature.h"
#include "game/FollowersGame.h"
#include "game/GhostClones.h"
#include "game/GroupWatchGame.h"
#include "game/IntroHorde.h"
#include "game/MoreEnemies.h"
#include "game/OccupationGame.h"
#include "game/OverrunGame.h"
#include "game/PracticeYard.h"
#include "game/RealHit.h"
#include "game/RoomMove.h"
#include "game/SpawnSystem.h"
#include "game/SpawnZonesGame.h"
#include "xr/DebugPanelLayer.h"

// The follower probe's game side (FollowerProbe.h, docs/MACRO-PROBES.md): one friendly person copied
// from a friendly one of the game's own, checked, stood at a spot for a minute, then let loose beside
// the player, and let go through the spawn system. Everything on the game's thread but the file's
// read and OnDamage.
namespace tsv::followerprobe {
namespace {

constexpr const char* kTag = "followers probe";
constexpr const wchar_t* kSwitch = L"followers_probe.txt";
constexpr uint64_t kLookMs = 250;          // the probe's own looks
constexpr uint64_t kSayMs = 10000;         // a waiting line
constexpr int kMostDonors = 24;
constexpr float kEnemiesNearCm = 3000.0f;  // "enemies near" for the fight
constexpr float kFollowFarCm = 600.0f;     // beside the player: brought closer from farther than this
constexpr float kFollowBackCm = 250.0f;    // to this far behind the player
// A person's melee brain and what it is told (PracticeYardGame.cpp has the same reads).
constexpr uintptr_t kBrain = 0xA58, kHolders = 0x190, kHolderCount = 0x198, kInstruction = 0x50;

uintptr_t g_base = 0;

// The control thread to the game's.
std::mutex g_mu;
Config g_config;                    // (g_mu)
std::atomic<uint32_t> g_asks{0};
std::atomic<bool> g_word{false};    // `probe` is in the file

// The probe's person, for OnDamage (any thread).
std::atomic<uintptr_t> g_person{0};
std::atomic<int> g_byEnemies{0}, g_onEnemies{0}, g_byPlayer{0}, g_onPlayer{0}, g_byOthers{0};

// The game's thread's own.
Run g_run;
uint32_t g_asksSeen = 0;
uint64_t g_nextLook = 0, g_lastSay = 0;
uintptr_t g_jin = 0;
uintptr_t g_member = 0;
enemies::CloneDonor g_donor;
enemies::CloneDonor g_turnDonor;  // an enemy fighter to turn, when nobody friendly comes
bool g_turnOk = false;
bool g_askedCopy = false;
bool g_appeared = false, g_gone = false, g_hostile = false, g_allied = false;
bool g_groupSaid = false;
float g_spot[3] = {};
float g_face = 0.0f;
bool g_placed = false;
uint64_t g_lastTurn = 0;
bool g_wasAttacking = false;
Stand g_stand;
bool g_standJudged = false;
Fight g_fight;
bool g_besideStarted = false;
float g_healthAtBeside = -1.0f;
int g_seen[static_cast<int>(Verdict::Count)] = {};  // the last look's people near, by verdict

template <typename T>
T Get(uintptr_t from, T fallback) {
    if (from < 0x10000) return fallback;
    __try {
        T v;
        std::memcpy(&v, reinterpret_cast<const void*>(from), sizeof(v));
        return v;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return fallback;
    }
}

void Banner(const std::string& text) { xr::debugpanellayer::ShowBanner(text, 6000, 0.0f, -12.0f); }

const char* TowardsText(int t) { return t == 1 ? "ALLIED" : t == 2 ? "HOSTILE" : t == 0 ? "of no side" : "not known"; }

std::string SideText(const ghostclones::SideRead& s) {
    char b[240];
    std::snprintf(b, sizeof(b), "team %d, faction %d, hero relationship %d, side %d (%s), archetype %d %s; the game says %s to you",
                  s.team, s.faction, s.relation, s.side, s.enemySide ? "the enemies'" : "not the enemies'", s.archetype,
                  animal::Name(s.archetype), TowardsText(s.towards));
    return b;
}

void ReadView(float* yaw) {
    float eye[3] = {};
    if (!overrun::LastView(eye, yaw)) *yaw = 0.0f;
}

// The people of the game's rosters near, judged; the best to copy in `out`. True when there is one.
bool FindDonor(uintptr_t jin, const float at[3], enemies::CloneDonor* out, bool say) {
    static enemies::CloneDonor donors[kMostDonors];
    static Donor judged[kMostDonors];
    const int n = enemies::CloneDonors(at, donors, kMostDonors);
    for (int& c : g_seen) c = 0;
    for (int i = 0; i < n; ++i) {
        const enemies::CloneDonor& d = donors[i];
        const ghostclones::SideRead s = ghostclones::ReadSide(d.person, jin);
        Donor& j = judged[i];
        j = Donor{};
        j.alive = d.alive && s.person;
        j.ours = spawnsys::IsAllyPerson(d.person) || spawnsys::IsModMade(d.person);
        j.maySpawn = d.maySpawn;
        j.archetype = d.archetype;
        j.towards = s.towards;
        j.sideKnown = s.side == 1 || s.side == 2;
        j.enemySide = s.enemySide;
        j.meters = std::hypot(d.at[0] - at[0], d.at[1] - at[1]) / 100.0f;
        const Verdict v = JudgeDonor(j);
        ++g_seen[static_cast<int>(v)];
        // A dead one only when they were no enemy: whether the friendly people came and fell.
        if (say && v != Verdict::Hostile && v != Verdict::Animal && (v != Verdict::Dead || s.towards == 1)) {
            Log("%s: near: person %llX, %.0f m, kind %016llX: %s: %s", kTag, static_cast<unsigned long long>(d.person), j.meters,
                static_cast<unsigned long long>(d.kind), SideText(s).c_str(), VerdictText(v));
        }
    }
    const int turn = PickTurned(judged, n);
    g_turnOk = turn >= 0;
    if (g_turnOk) g_turnDonor = donors[turn];
    const int best = PickDonor(judged, n);
    if (best < 0) return false;
    *out = donors[best];
    return true;
}

void SayLooking(const float jin[3], uint64_t now) {
    const spawnzones::GroupAsk a = spawnzones::GroupAskNow();
    float yaw = 0.0f;
    ReadView(&yaw);
    std::string where = "no group asked for";
    if (a.state == spawnzones::GroupAsk::State::Waiting) {
        where = "waiting for the game to draw a group (" + std::to_string(a.noProxy) + " draw(s) with no free one)";
    } else if (a.state == spawnzones::GroupAsk::State::Placed) {
        char b[120];
        const float m = std::hypot(a.at[0] - jin[0], a.at[1] - jin[1]) / 100.0f;
        std::snprintf(b, sizeof(b), "the group is %.0f m away, %s: walk there", m, WayText(jin, yaw, a.at));
        where = b;
        std::snprintf(b, sizeof(b), "Probe: friendly group %.0f m %s", m, WayText(jin, yaw, a.at));
        Banner(b);
    }
    Log("%s: looking (%.0f s): %s; near now: %d friendly, %d hostile, %d of no side, %d friendly too far, %d friendly not "
        "spawnable, %d the mod's, %d group(s) with nobody alive, %d animals or of a kind not known",
        kTag, static_cast<double>(now - g_run.since()) / 1000.0, where.c_str(), g_seen[static_cast<int>(Verdict::Good)],
        g_seen[static_cast<int>(Verdict::Hostile)], g_seen[static_cast<int>(Verdict::NoSide)],
        g_seen[static_cast<int>(Verdict::TooFar)], g_seen[static_cast<int>(Verdict::MayNot)],
        g_seen[static_cast<int>(Verdict::Ours)], g_seen[static_cast<int>(Verdict::Dead)],
        g_seen[static_cast<int>(Verdict::Animal)]);
    groupwatch::Say(kTag, g_jin, false);
}

void TakeNotes() {
    spawnsys::Note notes[8];
    const int n = spawnsys::TakeNotes(spawnsys::Caller::Followers, notes, 8);
    for (int i = 0; i < n; ++i) {
        const spawnsys::Note& e = notes[i];
        if (!g_member || e.member != g_member) continue;
        Log("%s: the spawn system: member %llX %s, %.1f s after it was made", kTag, static_cast<unsigned long long>(e.member),
            spawnsys::EventName(e.event), e.ms > e.madeMs ? static_cast<double>(e.ms - e.madeMs) / 1000.0 : 0.0);
        if (e.event == spawnsys::Event::Appeared) {
            g_appeared = true;
            g_person.store(e.person, std::memory_order_release);
        } else if (e.event == spawnsys::Event::Died || e.event == spawnsys::Event::RosterGone ||
                   e.event == spawnsys::Event::NeverAppeared) {
            g_gone = true;
        }
    }
}

void Copy(uint64_t now) {
    const char* why = "";
    if (g_run.turned()) {
        g_donor = g_turnDonor;
        Log("%s: nobody friendly: an ENEMY fighter is copied and turned (%s): person %llX, archetype %d %s", kTag,
            g_run.askedTurned() ? "the word `turned`" : "the last resort", static_cast<unsigned long long>(g_donor.person),
            g_donor.archetype, animal::Name(g_donor.archetype));
    }
    spawnsys::Request r;
    r.caller = spawnsys::Caller::Followers;
    r.faction = spawnsys::Faction::Ally;  // not in the census, nor in the death feed
    r.roster = g_donor.roster;
    r.entry = spawnsys::EntryOf(g_donor.roster, g_donor.member);
    g_member = r.entry ? spawnsys::Spawn(r, &why) : 0;
    if (!g_member) {
        Log("%s: NO copy of person %llX: %s", kTag, static_cast<unsigned long long>(g_donor.person),
            r.entry ? why : "its roster entry was not found");
        g_run.CopyRefused(now);
        return;
    }
    Log("%s: a copy of person %llX asked (archetype %d %s, kind %016llX, roster %llX): member %llX", kTag,
        static_cast<unsigned long long>(g_donor.person), g_donor.archetype, animal::Name(g_donor.archetype),
        static_cast<unsigned long long>(g_donor.kind), static_cast<unsigned long long>(g_donor.roster),
        static_cast<unsigned long long>(g_member));
    Banner("Probe: a friend is coming");
}

// The person came: their side as made, and the turn only if the game does not call them allied.
void Check(uintptr_t jin) {
    const uintptr_t who = g_person.load(std::memory_order_relaxed);
    const ghostclones::SideRead s = ghostclones::ReadSide(who, jin);
    Log("%s: person %llX came: %s", kTag, static_cast<unsigned long long>(who), SideText(s).c_str());
    if (s.towards == 1) return;
    char said[160] = {};
    ghostclones::TurnToJin(who, said, sizeof(said));
    Log("%s: not allied as made, so turned: %s", kTag, said);
}

void JudgeSide(uintptr_t jin) {
    const uintptr_t who = g_person.load(std::memory_order_relaxed);
    const ghostclones::SideRead s = ghostclones::ReadSide(who, jin);
    g_allied = s.towards == 1;
    g_hostile = s.towards == 2;
    // The nearest enemy: do they call each other enemies?
    static debugtools::NearFoe foes[16];
    const int n = debugtools::AllFoesNear(foes, 16, 10000.0f, nullptr);
    char enemy[120] = "no enemy within 100 m to ask about";
    if (n > 0) {
        std::snprintf(enemy, sizeof(enemy), "to the nearest enemy they are %s, and he to them %s",
                      TowardsText(ghostclones::ReadSide(who, foes[0].who).towards),
                      TowardsText(ghostclones::ReadSide(foes[0].who, who).towards));
    }
    Log("%s: RESULT side: %llX a second later: %s; %s; the mod's blade %s", kTag, static_cast<unsigned long long>(who),
        SideText(s).c_str(), enemy, realhit::IsAlly(who) ? "passes them by (an ally)" : "would HIT them");
    Banner(g_allied ? "Probe: allied to you" : g_hostile ? "Probe: hostile, sent away" : "Probe: on no side");
    // Remembered for the hiring (Followers.h Proof): only an answer either way.
    if (g_allied || g_hostile) {
        followers::NoteSide(g_run.turned() ? followers::Source::Turned : followers::Source::Friendly, g_allied, "the follower probe");
    }
}

void BeginStand(const float jin[3]) {
    float yaw = 0.0f;
    ReadView(&yaw);
    StandSpot(jin, yaw, g_spot, &g_face);
    g_stand = Stand{};
    g_standJudged = false;
    g_lastTurn = 0;
    g_wasAttacking = false;
    const uintptr_t who = g_person.load(std::memory_order_relaxed);
    g_placed = spawnsys::PlaceOurs(who, g_spot, g_face);
    Log("%s: standing: %s at (%.0f %.0f %.0f), facing you (%.0f deg), for %llu s: stay near and do not fight", kTag,
        g_placed ? "put" : "NOT put (the placing calls refused), led", g_spot[0], g_spot[1], g_spot[2], g_face * 57.29578f,
        static_cast<unsigned long long>(kStandMs / 1000));
    Banner("Probe: standing for 60 seconds");
}

bool Attacking(uintptr_t who) {
    const uintptr_t brain = Get<uintptr_t>(who + kBrain, 0);
    const int32_t n = brain ? Get<int32_t>(brain + kHolderCount, 0) : 0;
    const uintptr_t list = n > 0 ? Get<uintptr_t>(brain + kHolders, 0) : 0;
    const uintptr_t holder = list ? Get<uintptr_t>(list, 0) : 0;
    const int32_t told = holder ? Get<int32_t>(holder + kInstruction, -1) : -1;
    return told == practiceyard::kAttackNow || told == practiceyard::kAttacking;
}

void KeepStanding(uint64_t now) {
    const uintptr_t who = g_person.load(std::memory_order_relaxed);
    roommove::Lead(who, g_spot);
    float at[3] = {}, yaw = 0.0f;
    if (!spawnsys::PoseOf(who, at, &yaw)) return;
    const float turn = std::fabs(Wrap(yaw - g_face)) * 57.29578f;
    if (now - g_run.since() >= kStandSettleMs) {
        g_stand.Look(std::hypot(at[0] - g_spot[0], at[1] - g_spot[1]), turn);
        const bool attacking = Attacking(who);
        if (attacking && !g_wasAttacking) ++g_stand.attacks;
        g_wasAttacking = attacking;
    }
    if (turn > kStandTurnDeg && now - g_lastTurn >= kTurnEveryMs) {
        g_lastTurn = now;
        // Where they are now, only turned: the place is the lead's.
        if (spawnsys::PlaceOurs(who, at, g_face) && now - g_run.since() >= kStandSettleMs) ++g_stand.turns;
    }
}

void SayStand(bool lost) {
    if (g_standJudged) return;
    g_standJudged = true;
    g_stand.lost = g_stand.lost || lost;
    Log("%s: RESULT standing: %s (%d looks: most %.0f cm off the spot, most %.0f deg off, turned back %d time(s), %d attack(s))",
        kTag, StoodText(JudgeStand(g_stand)), g_stand.looks, g_stand.mostOffCm, g_stand.mostTurnDeg, g_stand.turns,
        g_stand.attacks);
}

void BeginBeside() {
    const uintptr_t who = g_person.load(std::memory_order_relaxed);
    SayStand(false);
    roommove::Unlead(who);
    g_byEnemies = g_onEnemies = g_byPlayer = g_onPlayer = g_byOthers = 0;
    g_fight = Fight{};
    g_besideStarted = true;
    g_healthAtBeside = Get<float>(who + horde::kHealth, -1.0f);
    Log("%s: beside you now (health %.0f): cut them twice with your sword, then find enemies together", kTag,
        g_healthAtBeside);
    Banner("Probe: cut them twice, then find enemies");
}

void KeepBeside(const float at[3]) {
    const uintptr_t who = g_person.load(std::memory_order_relaxed);
    static debugtools::NearFoe foes[32];
    const bool foesNear = debugtools::AllFoesNear(foes, 32, kEnemiesNearCm, nullptr) > 0;
    g_fight.enemiesNear = g_fight.enemiesNear || foesNear;
    g_fight.byEnemies = g_byEnemies.load();
    g_fight.onEnemies = g_onEnemies.load();
    g_fight.byPlayer = g_byPlayer.load();
    g_fight.onPlayer = g_onPlayer.load();
    // Out of a fight they are brought along; in one they are left to themselves.
    float there[3] = {}, yaw = 0.0f;
    if (foesNear || !spawnsys::PoseOf(who, there, nullptr)) return;
    if (std::hypot(there[0] - at[0], there[1] - at[1]) <= kFollowFarCm) return;
    ReadView(&yaw);
    const float to[2] = {at[0] - std::cos(yaw) * kFollowBackCm, at[1] - std::sin(yaw) * kFollowBackCm};
    roommove::Lead(who, to);
}

void Finish() {
    const uintptr_t who = g_person.load(std::memory_order_relaxed);
    if (g_appeared && !g_besideStarted && g_stand.looks > 0) SayStand(true);
    if (g_besideStarted) {
        g_fight.byEnemies = g_byEnemies.load();
        g_fight.onEnemies = g_onEnemies.load();
        g_fight.byPlayer = g_byPlayer.load();
        g_fight.onPlayer = g_onPlayer.load();
        const float health = Get<float>(who + horde::kHealth, -1.0f);
        Log("%s: RESULT fighting: %s (the enemies' hits on them %d, theirs on the enemies %d, theirs on you %d, others' %d; "
            "health %.0f -> %.0f)",
            kTag, FightText(g_fight), g_fight.byEnemies, g_fight.onEnemies, g_fight.onPlayer, g_byOthers.load(),
            g_healthAtBeside, health);
        Log("%s: RESULT your sword: %s", kTag,
            g_fight.byPlayer > 0 ? "it HURTS them" : "no hit of yours landed on them (you did cut them? then it passes them by)");
    }
    if (who) roommove::Unlead(who);
    if (g_member) {
        Log("%s: let go: member %llX: %s", kTag, static_cast<unsigned long long>(g_member),
            spawnsys::Release(g_member, "followers probe"));
    } else {
        Log("%s: no person was made. What was near at the end: %d hostile, %d of no side, %d friendly too far (over %.0f m), %d "
            "friendly the spawn manager may not spawn, %d the mod's own, %d group(s) with nobody alive, %d animals or of a kind "
            "not known. Missing: a living person of a roster the game itself "
            "calls allied. Likely near a freed village's road (Japanese travellers), or at a camp of survivors by the road",
            kTag, g_seen[static_cast<int>(Verdict::Hostile)], g_seen[static_cast<int>(Verdict::NoSide)],
            g_seen[static_cast<int>(Verdict::TooFar)], kDonorFarM, g_seen[static_cast<int>(Verdict::MayNot)],
            g_seen[static_cast<int>(Verdict::Ours)], g_seen[static_cast<int>(Verdict::Dead)],
            g_seen[static_cast<int>(Verdict::Animal)]);
    }
    groupwatch::Say(kTag, g_jin, true);
    groupwatch::Drop();
    Log("%s: OVER: %s", kTag, g_run.why());
    Banner(std::string("Probe over: ") + g_run.why());
    g_person.store(0, std::memory_order_release);
    g_member = 0;
    spawnzones::DropGroupAsk();
    overrun::LetFriendlies(false);
}

void Begin(uintptr_t jin, uint64_t now) {
    if (!ghostclones::SidesReady() || !spawnsys::Ready()) {
        Log("%s: NOT started: %s: nothing was done", kTag,
            !spawnsys::Ready() ? "the spawn system is not ready in this build" : "the game's side code is not as expected in this build");
        Banner("Probe: not possible in this build");
        return;
    }
    Config c;
    {
        std::lock_guard lock(g_mu);
        c = g_config;
    }
    g_jin = jin;
    g_member = 0;
    g_person.store(0);
    g_appeared = g_gone = g_hostile = g_allied = g_groupSaid = g_besideStarted = g_standJudged = false;
    g_stand = Stand{};
    g_fight = Fight{};
    g_lastSay = now;
    spawnsys::Note old[8];
    while (spawnsys::TakeNotes(spawnsys::Caller::Followers, old, 8) > 0) {
    }
    overrun::LetFriendlies(true);
    g_run.Start(c, now);
    Log("%s: asked (followers_probe.txt `probe`): looking for a friendly person of the game's own; overrun lets the friendly "
        "people through meanwhile",
        kTag);
    Banner("Probe: looking for a friend");
}

void Install(uintptr_t base) { g_base = base; }

void NoteImage(bool gameplay, bool menu) {
    const uint64_t now = GetTickCount64();
    const uint32_t asks = g_asks.load(std::memory_order_relaxed);
    const bool off = g_run.phase() == Phase::Off;
    if (off && asks == g_asksSeen) return;
    if (now < g_nextLook) return;
    g_nextLook = now + kLookMs;
    const uintptr_t jin = occupation::JinNow();
    float at[3] = {};
    const bool play = gameplay && !menu && jin && occupation::PlaceOf(jin, at);
    if (off) {
        if (!play) return;  // the ask waits for the player in the world
        g_asksSeen = asks;
        Begin(jin, now);
        return;
    }
    g_asksSeen = asks;
    TakeNotes();
    In in;
    in.now = now;
    in.stop = !g_word.load(std::memory_order_relaxed);
    in.play = play;
    in.otherWorld = jin && jin != g_jin;
    in.appeared = g_appeared;
    in.gone = g_gone;
    in.hostile = g_hostile;
    if (play && g_run.phase() == Phase::Looking) {
        const bool say = now - g_lastSay >= kSayMs;
        in.friendNear = FindDonor(jin, at, &g_donor, say);
        in.turnNear = g_turnOk;
        const spawnzones::GroupAsk a = spawnzones::GroupAskNow();
        in.groupPlaced = a.state == spawnzones::GroupAsk::State::Placed;
        // Passed over for want of a free proxy this many draws: none will come free soon.
        in.groupStuck = !a.hooked || a.noProxy >= 5;
        if (in.groupPlaced) in.groupM = std::hypot(a.at[0] - at[0], a.at[1] - at[1]) / 100.0f;
        if (in.groupPlaced && !g_groupSaid) {
            g_groupSaid = true;
            Log("%s: the game put %s at (%.0f %.0f %.0f)", kTag, kSeedName[g_run.seed()], a.at[0], a.at[1], a.at[2]);
        }
        if (say) {
            g_lastSay = now;
            SayLooking(at, now);
        }
    }
    if (play && g_run.phase() == Phase::Standing) KeepStanding(now);
    if (play && g_run.phase() == Phase::Beside) KeepBeside(at);
    in.enemiesNear = g_fight.enemiesNear;
    in.fightDone = g_run.phase() == Phase::Beside && FightSettled(g_fight);
    switch (g_run.Step(in)) {
        case Do::AskGroup:
            groupwatch::Say(kTag, jin, true);  // the last group in full, before the next takes its place
            groupwatch::Drop();
            g_groupSaid = false;
            spawnzones::AskGroup(kSeedEncounter[g_run.seed()]);
            Log("%s: no friendly person near: the game is asked for %s, 110 to 165 m away and out of view%s", kTag,
                kSeedName[g_run.seed()],
                spawnzones::GroupAskNow().hooked ? "" : " (NOT possible: zones.txt is off or its hooks are not in)");
            break;
        case Do::Copy: Copy(now); break;
        case Do::Check: Check(jin); break;
        case Do::Judge: JudgeSide(jin); break;
        case Do::Stand: BeginStand(at); break;
        case Do::Beside: BeginBeside(); break;
        case Do::Finish: Finish(); break;
        case Do::None: break;
    }
}

// --- The control thread --------------------------------------------------------------------------------------

probeask::Latch g_latch;

void ReadSwitch(const std::wstring& dir) {
    const std::string text = switches::SwitchText(dir, kSwitch);
    const Config c = Parse(text);
    {
        std::lock_guard lock(g_mu);
        g_config = c;
    }
    g_word.store(c.probe, std::memory_order_relaxed);
    const probeask::Latch::Said said = g_latch.See(c.probe);
    if (said == probeask::Latch::Said::Asked) g_asks.fetch_add(1, std::memory_order_relaxed);
    if (said == probeask::Latch::Said::StaleAtStart) {
        Log("%s: followers_probe.txt had the word `probe` when the game started: not an ask. Take it out, save, put it back",
            kTag);
    }
}

class TableRowFeature final : public feature::Feature {
public:
    std::string_view Name() const override { return "followerprobe"; }
    std::wstring_view Switch() const override { return kSwitch; }
    bool Install(const feature::InstallCtx& c) override {
        followerprobe::Install(c.base);
        return true;
    }
    void ReadSwitch(const feature::SwitchView& v) override {
        followerprobe::ReadSwitch(v.Dir());
    }
    void OnImage(const feature::ImageCtx& c) override {
        followerprobe::NoteImage(c.gameplay, c.menu);
    }
};
TableRowFeature g_tableRow;

}  // namespace

void OnDamage(uintptr_t target, uintptr_t hit) {
    const uintptr_t who = g_person.load(std::memory_order_acquire);
    if (!who || !g_base) return;
    uintptr_t by = Get<uintptr_t>(hit + horde::kHitAttacker, 0);
    if (by && Get<uintptr_t>(by, 0) == g_base + horde::kWeaponVtable) {  // a weapon: its owner
        by = Get<uintptr_t>(Get<uintptr_t>(by + horde::kWeaponHolder, 0) + horde::kHolderOwner, 0);
    }
    if (target != who && by != who) return;
    const uintptr_t other = target == who ? by : target;
    const bool hero = other && Get<uintptr_t>(other, 0) == g_base + animal::kHeroVtable;
    const bool enemy = !hero && other && realhit::IsEnemy(other);
    if (target == who) {
        (hero ? g_byPlayer : enemy ? g_byEnemies : g_byOthers).fetch_add(1, std::memory_order_relaxed);
    } else if (hero) {
        g_onPlayer.fetch_add(1, std::memory_order_relaxed);
    } else if (enemy) {
        g_onEnemies.fetch_add(1, std::memory_order_relaxed);
    }
}

bool Running() { return g_run.phase() != Phase::Off; }

feature::Feature& TableRow() { return g_tableRow; }

}  // namespace tsv::followerprobe
