#include "game/FollowersGame.h"

#include <windows.h>

#include <atomic>
#include <cmath>
#include <cstring>
#include <fstream>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

#include "common/Log.h"
#include "core/GameBuild.h"
#include "core/SwitchFiles.h"
#include "debug/DebugTools.h"
#include "feature/Feature.h"
#include "game/CameraProbe.h"
#include "game/EconomyGame.h"
#include "game/FollowerCommands.h"
#include "game/FollowerProbe.h"
#include "game/GhostClones.h"
#include "game/GhostHost.h"
#include "game/GroupWatchGame.h"
#include "game/InGameMenuGame.h"
#include "game/IntroHorde.h"
#include "game/ItemBannerGame.h"
#include "game/MainMenuGame.h"
#include "game/MoreEnemies.h"
#include "game/OccupationGame.h"
#include "game/OverrunGame.h"
#include "game/PlaceJinGame.h"
#include "game/PracticeYard.h"
#include "game/RealHit.h"
#include "game/ReinforceGame.h"
#include "game/RoomMove.h"
#include "game/SpawnSystem.h"
#include "game/SpawnView.h"
#include "game/SpawnZonesGame.h"
#include "game/TerritoryGame.h"
#include "game/TorsoGadgets.h"
#include "render/BoltMath.h"
#include "xr/HeadTracking.h"

// The followers' game side (FollowersGame.h; the rules Followers.h; docs/FOLLOWERS.md). Four times a second
// on the game's thread; the hand commands on the XR thread; the files on the control thread.
namespace tsv::followers {
namespace {

static_assert(kMostParty <= roommove::kMostLed, "one lead slot each");
static_assert(kMostParty <= ghostclones::kMostAskers, "one target spec each");
static_assert(kLeadMostCm < ghosthost::kJumpCm, "a lead never jumps: that keeps the height they stood at");
static_assert(kComeMostMs > spawnsys::kAppearMs + spawnview::kMostWaitMs, "waited for longer than the spawn system does");

constexpr const wchar_t* kSwitch = L"followers.txt";
constexpr const wchar_t* kProofFile = L"tsushimavr_followers.ini";
constexpr uint64_t kTickMs = 250;           // RoomMove's leads go stale after 500
constexpr uint64_t kScanMs = 1000;          // who is near, while somebody is wanted
constexpr uint64_t kPolledMs = 3000;        // HireAvailable was asked this lately: look, also under its page
constexpr uint64_t kHireMostMs = 180000;    // of play: a hire that long on its way is over
constexpr uint64_t kSeekMs = 300000;        // the page closed with nobody near: they are looked for this long
constexpr uint64_t kSpawnGapMs = 500;
constexpr uint64_t kPlaceGapMs = 2000;      // one person is put near at most this often
constexpr uint64_t kSummaryMs = 30000;
constexpr uint64_t kSayMs = 15000;          // a waiting line
constexpr uint64_t kPartyNoteMs = 5000;     // the book's Warband
constexpr int kMostDonors = 24;
constexpr int kMostFoes = 64;
constexpr float kFoesCm = 6000.0f;
constexpr float kAwayCm = 4000.0f;          // a hostile one is put at least this far off, where people stand
constexpr uint64_t kLineMs = 400;           // the pointing line stays this long after the command
// A person's melee brain and what it is told (FollowerProbe.cpp, PracticeYardGame.cpp: the same reads).
constexpr uintptr_t kBrain = 0xA58, kHolders = 0x190, kHolderCount = 0x198, kInstruction = 0x50;

uintptr_t g_base = 0;
std::atomic<bool> g_ready{false};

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

unsigned long long X(uintptr_t v) { return static_cast<unsigned long long>(v); }

void Banner(const std::string& text) { itembanner::Show(text, ""); }

// --- Between the threads (g_mu) ----------------------------------------------------------------------------

std::mutex g_mu;
Config g_config;
Party g_party;                  // the slot's, as the game's thread and the files see it
Hired g_hire;                   // the last hire
bool g_hireNew = false;         // asked, not begun by the game's thread
uint32_t g_hireCount = 0;
bool g_dismissAll = false;
std::vector<int> g_dismissOne;
std::vector<std::function<void(const Hired&)>> g_listeners;
Proof g_proof;
std::string g_proofWrite;       // the file's next text (empty: nothing to write)
struct Told {
    Command command = Command::None;
    int side = -1;
    bool ray = false;
    float from[3] = {};
    float dir[3] = {};
};
std::vector<Told> g_told;       // the hand commands, for the game's thread

std::atomic<bool> g_on{false};
std::atomic<bool> g_gestures{true};
std::atomic<uint32_t> g_devHires{0};
std::atomic<uint64_t> g_polledAt{0};
std::atomic<int> g_donorsNear{-1};     // friendly people who can fight near; -1 not looked
std::atomic<bool> g_sent{false};       // a friendly group is asked for
std::atomic<int> g_roomNow{0};
std::atomic<bool> g_commandable{false};
std::atomic<uint64_t> g_commandableAt{0};
std::atomic<float> g_foeCm{-1.0f};     // the nearest enemy to the player

// For OnDamage (any thread): the bodies here, by place, and what was counted.
std::atomic<int> g_people{0};
std::atomic<uintptr_t> g_person[kMostParty];
std::atomic<int> g_hitsBy[kMostParty], g_hitsOn[kMostParty], g_hitsPlayer[kMostParty];
std::atomic<uint64_t> g_foughtAt[kMostParty];

// --- The game's thread's own ----------------------------------------------------------------------------------

enum class State : uint8_t { Away, Asked, Checking, Here };
const char* StateName(State s) {
    switch (s) {
        case State::Asked: return "on the way";
        case State::Checking: return "being looked at";
        case State::Here: return "here";
        default: return "away";
    }
}

// One of the party's bodies, or one sent for who is not in the party yet (id 0). Its place in the array is
// its lead slot, its target spec and where it walks.
struct Body {
    bool used = false;
    uint32_t id = 0;
    Kind kind = Kind::Straw;
    uint64_t village = 0;
    int price = 0;
    State state = State::Away;
    uint64_t since = 0;       // the state's
    uint64_t wantedPlay = 0;  // play time it was sent for (a hire's limit)
    uint64_t askedPlay = 0;   // and asked of the spawn system (which also waits through a menu)
    uint64_t nextTry = 0;     // ~0: not again in this load
    int tries = 0, hostile = 0;
    uintptr_t roster = 0, member = 0, person = 0;
    Source source = Source::Friendly;
    bool looked = false;      // its side read as it came
    // Once here:
    Order order = Order::Follow;
    Flat hold;                // where told to stand
    uintptr_t target = 0;
    bool leading = false;
    float bestOff = 0.0f;
    uint64_t nearerAt = 0;
    uint64_t placedAt = 0;
    uint64_t askedAt = 0, ownAt = 0;
    bool wasAttacking = false;
    uint32_t turn = 0;
    uint64_t sideAt = 0;
    int hostileLooks = 0;
    int percent = 100;        // Morale.h holdPercent
    bool wasSpent = false;
};
Body g_bodies[kMostParty];

uint32_t g_load = 0;
uintptr_t g_jin = 0;
uint64_t g_nextTick = 0, g_lastTick = 0;
uint64_t g_playMs = 0;         // since the load
bool g_wasOn = false;
bool g_reconciled = false;
bool g_letting = false;        // overrun lets the friendly people through for us
uint32_t g_devSeen = 0;
uint64_t g_seekUntil = 0;      // the Talk page asked and nobody was near: fighters are looked for until then
uint64_t g_lastSpawn = 0, g_lastPlace = 0, g_lastScan = 0, g_lastSay = 0, g_lastSummary = 0, g_lastNote = 0;
Heading g_heading;
Seeker g_seeker;
bool g_groupSaid = false;
enemies::CloneDonor g_donor;
Source g_donorSource = Source::Friendly;
bool g_donorOk = false;
bool g_devWaits = false;       // a developer's hire is on its way: either kind of donor, whatever was seen before
enemies::CloneDonor g_seen[kMostDonors];  // the last look's, for where to send a hostile one
int g_seenCount = 0;
followerprobe::Verdict g_seenAs[kMostDonors] = {};
uintptr_t g_bad[8] = {};                  // rosters whose copy came out hostile or never came
int g_nextBad = 0;
int g_lastStraw = 0, g_lastLegends = 0;
struct Count {
    int led = 0, placed = 0, asked = 0, taken = 0, noSlot = 0;
} g_count;

debugtools::NearFoe g_foes[kMostFoes];
int g_foeCount = 0;

const char* TowardsText(int t) { return t == 1 ? "ALLIED" : t == 2 ? "HOSTILE" : t == 0 ? "of no side" : "not known"; }

std::string SideText(const ghostclones::SideRead& s) {
    char b[240];
    std::snprintf(b, sizeof(b), "team %d, faction %d, hero relationship %d, side %d (%s), archetype %d %s; the game says %s to you",
                  s.team, s.faction, s.relation, s.side, s.enemySide ? "the enemies'" : "not the enemies'", s.archetype,
                  animal::Name(s.archetype), TowardsText(s.towards));
    return b;
}

int BodiesIn(State s) {
    int n = 0;
    for (const Body& b : g_bodies) n += b.used && b.state == s;
    return n;
}

int IndexOf(const Body& b) { return static_cast<int>(&b - g_bodies); }

void Publish() {
    int n = 0;
    for (int i = 0; i < kMostParty; ++i) {
        const Body& b = g_bodies[i];
        const uintptr_t who = b.used && b.state == State::Here ? b.person : 0;
        g_person[i].store(who, std::memory_order_release);
        n += who != 0;
    }
    g_people.store(n, std::memory_order_release);
}

void ClearCounts(int i) {
    g_hitsBy[i].store(0);
    g_hitsOn[i].store(0);
    g_hitsPlayer[i].store(0);
    g_foughtAt[i].store(0);
}

// The body lets go of everything it holds in the game; the member itself is Release's.
void LetGo(Body& b) {
    if (b.person) roommove::Unlead(b.person);
    ghostclones::DropAttack(IndexOf(b));
    b.leading = false;
    b.target = 0;
    b.person = 0;
    b.member = 0;
    b.roster = 0;
}

void BadRoster(uintptr_t roster) {
    if (!roster) return;
    for (const uintptr_t r : g_bad) {
        if (r == roster) return;
    }
    g_bad[g_nextBad] = roster;
    g_nextBad = (g_nextBad + 1) % static_cast<int>(sizeof(g_bad) / sizeof(g_bad[0]));
}
bool IsBad(uintptr_t roster) {
    for (const uintptr_t r : g_bad) {
        if (roster && r == roster) return true;
    }
    return false;
}

// --- A hire's answers ---------------------------------------------------------------------------------------------

enum class Answered : uint8_t { Came, Hostile, Failed };
void Answer1(Answered a) {
    Hired done;
    std::vector<std::function<void(const Hired&)>> tell;
    {
        std::lock_guard lock(g_mu);
        if (!g_hire.ask || g_hire.over) return;
        ++(a == Answered::Came ? g_hire.came : a == Answered::Hostile ? g_hire.hostile : g_hire.failed);
        if (!AllAnswered(g_hire)) return;
        g_hire.over = true;
        done = g_hire;
        tell = g_listeners;
    }
    Log("followers: hire %u is over: %d of %d came (%d Food), %d hostile and sent away, %d never came", done.ask, done.came,
        done.asked, done.food(), done.hostile, done.failed);
    Banner(HiredText(done));
    for (const auto& f : tell) f(done);
}

// No body any more, and it was no death: the party keeps them and they are made again; one sent for and not
// yet in the party is a hire that failed.
void Away(Body& b, const char* why, uint64_t now, bool hostile, uint64_t retry) {
    LetGo(b);
    if (!b.id) {
        Log("followers: one sent for %s", why);
        b = Body{};
        Answer1(hostile ? Answered::Hostile : Answered::Failed);
        Publish();
        return;
    }
    b.state = State::Away;
    b.since = now;
    b.hostile = hostile ? b.hostile + 1 : 0;
    ++b.tries;
    b.nextTry = b.hostile >= kMostHostile ? ~0ull : now + retry;
    if (b.nextTry == ~0ull) {
        Log("followers: %u (%s) %s: %d hostile copies in a row, no more tries until a load", b.id, KindName(b.kind), why, b.hostile);
    } else {
        Log("followers: %u (%s) %s: made again in %.0f s at the soonest", b.id, KindName(b.kind), why,
            static_cast<double>(b.nextTry - now) / 1000.0);
    }
    Publish();
}

// Out of the game's hands and ours: never freed, never defeated (spawnsys::Release, bout 241). A hostile one
// is first put where other people of the game's stand, far from the player, on ground that is known.
void SendOff(Body& b, const Flat& player, bool hostile) {
    if (hostile && b.person) {
        int best = -1;
        float far_ = kAwayCm;
        bool foes = false;
        for (int i = 0; i < g_seenCount; ++i) {
            if (!g_seen[i].alive || g_seenAs[i] == followerprobe::Verdict::Good) continue;
            const float d = Apart({g_seen[i].at[0], g_seen[i].at[1]}, player);
            const bool foe = g_seenAs[i] == followerprobe::Verdict::Hostile;
            if (d < kAwayCm || (foes && !foe)) continue;
            if (best >= 0 && d <= far_ && foe == foes) continue;
            best = i;
            far_ = d;
            foes = foe;
        }
        float at[3] = {}, yaw = 0.0f;
        const bool known = spawnsys::PoseOf(b.person, at, &yaw);
        if (best >= 0) {
            float to[3] = {g_seen[best].at[0] + 150.0f, g_seen[best].at[1], g_seen[best].at[2] + 10.0f};
            const bool put = spawnsys::PlaceOurs(b.person, to, yaw);
            Log("followers: the hostile one %s %.0f m away, among %s", put ? "is put" : "could NOT be put", far_ / 100.0f,
                foes ? "the enemies" : "other people");
        } else {
            Log("followers: the hostile one is left where they came, %.0f m away (no other people far enough to put them with)",
                known ? Apart({at[0], at[1]}, player) / 100.0f : -1.0f);
        }
    }
    const uintptr_t member = b.member;
    roommove::Unlead(b.person);
    if (member) {
        Log("followers: member %llX let go: %s", X(member), spawnsys::Release(member, "followers", hostile));
    }
}

bool Proven() {
    std::lock_guard lock(g_mu);
    return kProven || g_proof.Best() == Side::Allied;
}

// --- Who is near ---------------------------------------------------------------------------------------------------

void Look4Donors(uintptr_t jin, const float at[3], uint64_t now) {
    if (now - g_lastScan < kScanMs) return;
    g_lastScan = now;
    bool villagers = false, mayTurn = false;
    Proof proof;
    {
        std::lock_guard lock(g_mu);
        villagers = g_config.villagers;
        proof = g_proof;
        mayTurn = !g_config.friendsOnly && (g_devWaits || proof.turned != Side::Hostile);
    }
    static followerprobe::Donor judged[kMostDonors];
    g_seenCount = enemies::CloneDonors(at, g_seen, kMostDonors);
    int fighters = 0, folk = 0, foes = 0, dead = 0, other = 0;
    const bool say = now - g_lastSay >= kSayMs;
    for (int i = 0; i < g_seenCount; ++i) {
        const enemies::CloneDonor& d = g_seen[i];
        const ghostclones::SideRead s = ghostclones::ReadSide(d.person, jin);
        followerprobe::Donor& j = judged[i];
        j = followerprobe::Donor{};
        j.alive = d.alive && s.person;
        j.ours = spawnsys::IsAllyPerson(d.person) || spawnsys::IsModMade(d.person);
        j.maySpawn = d.maySpawn && !IsBad(d.roster);
        j.archetype = d.archetype;
        j.towards = s.towards;
        j.sideKnown = s.side == 1 || s.side == 2;
        j.enemySide = s.enemySide;
        j.meters = Apart({d.at[0], d.at[1]}, {at[0], at[1]}) / 100.0f;
        followerprobe::Verdict v = followerprobe::JudgeDonor(j);
        const bool villager = followerprobe::Villager(d.archetype);
        // A villager has no weapon: they would follow and never fight.
        if (v == followerprobe::Verdict::Good && villager && !villagers) {
            ++folk;
            j.maySpawn = false;
        } else if (v == followerprobe::Verdict::Good) {
            ++fighters;
        } else {
            ++(v == followerprobe::Verdict::Hostile ? foes : v == followerprobe::Verdict::Dead ? dead : other);
        }
        g_seenAs[i] = v;
        if (say && (v == followerprobe::Verdict::Good || v == followerprobe::Verdict::MayNot || v == followerprobe::Verdict::TooFar)) {
            Log("followers: near: person %llX, %.0f m: %s: %s%s", X(d.person), j.meters, SideText(s).c_str(),
                followerprobe::VerdictText(v), IsBad(d.roster) ? " (its group gave a hostile one or none before)" : "");
        }
    }
    int turnable = 0;
    for (int i = 0; mayTurn && i < g_seenCount; ++i) turnable += followerprobe::TurnRank(judged[i]) >= 0;
    // The Talk page counts only a kind that was seen to come out allied.
    if (proof.turned != Side::Allied && !kProven) turnable = 0;
    if (fighters + turnable == 0 && now - g_polledAt.load(std::memory_order_relaxed) <= kPolledMs) g_seekUntil = now + kSeekMs;
    int best = followerprobe::PickDonor(judged, g_seenCount);
    g_donorSource = Source::Friendly;
    if (best < 0 && mayTurn) {
        best = followerprobe::PickTurned(judged, g_seenCount);
        g_donorSource = Source::Turned;
    }
    g_donorOk = best >= 0;
    if (g_donorOk) g_donor = g_seen[best];
    g_donorsNear.store(fighters + turnable, std::memory_order_relaxed);
    if (say) {
        g_lastSay = now;
        Log("followers: looking: %d friendly who can fight, %d villager(s), %d hostile, %d group(s) with nobody alive, %d other; "
            "overrun %s",
            fighters, folk, foes, dead, other, g_letting ? "lets the friendly people through" : "as overrun.txt says");
        if (g_seeker.asking()) groupwatch::Say("followers", jin, false);
    }
}

// The people near as they are now: a hostile one is sent to where some of them stand.
void LookAgain(uintptr_t jin, const float at[3], uint64_t now) {
    g_lastScan = 0;
    Look4Donors(jin, at, now);
}

// A friendly group asked of the game while somebody is wanted and none is near (Seeker).
void Seek(bool wanted, const float at[3], uint64_t now) {
    const spawnzones::GroupAsk a = spawnzones::GroupAskNow();
    Seeker::In in;
    in.now = now;
    in.wanted = wanted;
    in.donor = g_donorOk;
    in.placed = g_seeker.asking() && a.state == spawnzones::GroupAsk::State::Placed;
    in.stuck = !a.hooked || a.noProxy >= 5;
    if (in.placed) in.groupM = Apart({a.at[0], a.at[1]}, {at[0], at[1]}) / 100.0f;
    if (in.placed && !g_groupSaid) {
        g_groupSaid = true;
        float eye[3] = {}, yaw = 0.0f;
        overrun::LastView(eye, &yaw);
        char b[96];
        std::snprintf(b, sizeof(b), "Fighters on the road, %.0f m %s", in.groupM, followerprobe::WayText(at, yaw, a.at));
        Log("followers: the game put %s at (%.0f %.0f %.0f), %.0f m away", followerprobe::kSeedName[g_seeker.kind()], a.at[0],
            a.at[1], a.at[2], in.groupM);
        Banner(b);
    }
    switch (g_seeker.Step(in)) {
        case Seeker::Do::Ask:
            groupwatch::Say("followers", g_jin, true);  // the last one in full
            groupwatch::Drop();
            g_groupSaid = false;
            spawnzones::AskGroup(followerprobe::kSeedEncounter[g_seeker.kind()]);
            Log("followers: nobody friendly who can fight is near: the game is asked for %s%s",
                followerprobe::kSeedName[g_seeker.kind()],
                a.hooked ? "" : " (NOT possible: zones.txt is off or its hooks are not in)");
            break;
        case Seeker::Do::Drop:
            groupwatch::Say("followers", g_jin, true);
            groupwatch::Drop();
            spawnzones::DropGroupAsk();
            if (!g_donorOk && wanted) Log("followers: none of the friendly groups came: asked again in a few minutes");
            break;
        case Seeker::Do::None: break;
    }
}

// --- Making and judging one ---------------------------------------------------------------------------------------------

void Make(Body& b, uint64_t now) {
    const char* why = "";
    spawnsys::Refusal refusal = spawnsys::Refusal::None;
    spawnsys::Request r;
    r.caller = spawnsys::Caller::Party;
    r.faction = spawnsys::Faction::Ally;
    r.roster = g_donor.roster;
    r.entry = spawnsys::EntryOf(g_donor.roster, g_donor.member);
    g_lastSpawn = now;
    const uintptr_t member = r.entry ? spawnsys::Spawn(r, &why, &refusal) : 0;
    if (!member) {
        if (refusal != spawnsys::Refusal::None && spawnsys::Limit(refusal)) {
            b.nextTry = now + 1000;  // a wait, not an answer
            return;
        }
        BadRoster(g_donor.roster);
        g_donorOk = false;
        g_lastScan = 0;
        b.nextTry = now + kSpawnGapMs;
        Log("followers: NO copy of person %llX: %s; another donor is looked for", X(g_donor.person),
            r.entry ? why : "its roster entry was not found");
        return;
    }
    b.member = member;
    b.source = g_donorSource;
    b.roster = g_donor.roster;
    b.state = State::Asked;
    b.since = now;
    b.askedPlay = g_playMs;
    b.looked = false;
    Log("followers: %s: a copy of person %llX asked (%s, archetype %d %s, roster %llX): member %llX; they come out of your sight",
        b.id ? ("number " + std::to_string(b.id) + " again").c_str() : "one sent for", X(g_donor.person), SourceName(b.source),
        g_donor.archetype, animal::Name(g_donor.archetype), X(g_donor.roster), X(member));
}

void Arrive(Body& b, uint64_t now) {
    if (!b.id) {
        if (b.village && !economy::HireFrom(b.village, b.price)) {
            Log("followers: %llX came, but the %d Food for them is gone, or nobody from there is willing any more", X(b.person), b.price);
            SendOff(b, {}, false);
            Away(b, "was sent home again", now, false, 0);
            return;
        }
        uint32_t id = 0;
        {
            std::lock_guard lock(g_mu);
            id = g_party.Join(b.kind, b.village);
        }
        if (!id) {
            if (b.village) {
                economy::GiveFood(b.price);
                economy::FighterGone(b.village);
            }
            SendOff(b, {}, false);
            Away(b, "found no place in the party", now, false, 0);
            return;
        }
        b.id = id;
        Log("followers: number %u JOINS (%s, village %016llX, %d Food)", id, KindName(b.kind),
            static_cast<unsigned long long>(b.village), b.price);
        Answer1(Answered::Came);
    } else {
        Log("followers: number %u is back", b.id);
    }
    b.state = State::Here;
    b.since = now;
    b.tries = b.hostile = 0;
    b.sideAt = now;
    b.hostileLooks = 0;
    b.order = Order::Follow;
    b.leading = false;
    b.askedAt = b.ownAt = 0;
    b.wasSpent = false;
    ClearCounts(IndexOf(b));
    Publish();
}

// Looked at where they came out, before anything leads them to the player.
void Judge(Body& b, uintptr_t jin, const float at[3], uint64_t now) {
    const Flat player{at[0], at[1]};
    const ghostclones::SideRead s = ghostclones::ReadSide(b.person, jin);
    if (!b.looked) {
        b.looked = true;
        b.since = now;
        float there[3] = {};
        spawnsys::PoseOf(b.person, there, nullptr);
        Log("followers: person %llX came %.0f m from you: %s", X(b.person), Apart({there[0], there[1]}, player) / 100.0f,
            SideText(s).c_str());
        if (s.towards != 1) {
            char said[160] = {};
            ghostclones::TurnToJin(b.person, said, sizeof(said));
            Log("followers: not allied as made, so turned: %s", said);
        }
        return;
    }
    if (now - b.since < kSideMs) return;
    const Side side = SideOf(s.towards);
    Log("followers: %llX a second later: %s: %s", X(b.person), SideText(s).c_str(),
        side == Side::Allied ? "one of yours" : "NOT one of yours: sent away, never brought near");
    if (side != Side::Unknown) NoteSide(b.source, side == Side::Allied, "a follower as they came");
    if (side == Side::Allied) {
        Arrive(b, now);
        return;
    }
    BadRoster(b.roster);
    LookAgain(jin, at, now);
    SendOff(b, player, true);
    Away(b, side == Side::Hostile ? "came out hostile" : "came out on no side", now, true, RetryMs(1, true));
}

void Fell(Body& b) {
    Fate fate = Fate::None;
    int left = 0;
    {
        std::lock_guard lock(g_mu);
        fate = g_party.Fell(b.id);
        left = g_party.Fit();
    }
    const uint64_t village = b.village;
    const uint32_t id = b.id;
    LetGo(b);
    b = Body{};
    Publish();
    territory::NoteFollowerLost(0);
    if (fate == Fate::Lost && village) economy::FighterGone(village);
    Log("followers: number %u FELL: %s; %d still fit", id,
        fate == Fate::Lost ? "gone" : fate == Fate::Wounded ? "wounded, back after 10 minutes of play" : "not in the party", left);
    Banner(fate == Fate::Wounded ? "One of yours is wounded" : "One of yours fell");
}

void TakeNotes(bool inPlay, uint64_t now) {
    spawnsys::Note notes[16];
    const int n = spawnsys::TakeNotes(spawnsys::Caller::Party, notes, 16);
    for (int i = 0; i < n; ++i) {
        const spawnsys::Note& e = notes[i];
        Body* b = nullptr;
        for (Body& x : g_bodies) {
            if (x.used && x.member && x.member == e.member) b = &x;
        }
        if (!b) continue;
        if (e.event == spawnsys::Event::Appeared) {
            if (b->state != State::Asked) continue;
            b->person = e.person;
            b->state = State::Checking;
            b->since = now;
            b->looked = false;
            continue;
        }
        if (e.event == spawnsys::Event::NeverAppeared) {
            BadRoster(b->roster);
            g_donorOk = false;
            Away(*b, "never appeared", now, false, RetryMs(b->tries + 1, false));
            continue;
        }
        if (e.event == spawnsys::Event::Died) {
            float at[3] = {};
            bool down = false;
            const bool person = debugtools::PersonNow(e.person, at, &down);
            if (b->state == State::Here && JudgeLoss(person, down, inPlay) == Loss::Fell) {
                Fell(*b);
            } else {
                Away(*b, "is no longer in the world (no death seen)", now, false, 3000);
            }
            continue;
        }
        if (e.event == spawnsys::Event::RosterGone) {
            Away(*b, "went with the group they were copied from (unloaded)", now, false, 3000);
        }
    }
}

// --- Orders ------------------------------------------------------------------------------------------------------------------

void Obey(const Told& t, const float at[3], float gaze) {
    const Flat player{at[0], at[1]};
    Order order = Order::Follow;
    uintptr_t target = 0;
    Flat place = player;
    if (t.command == Command::Hold) order = Order::Hold;
    if (t.command == Command::Hide) {
        order = Order::Hide;
        Flat sum;
        int n = 0;
        for (int i = 0; i < g_foeCount && n < 8; ++i, ++n) {
            sum.x += at[0] + g_foes[i].dx;
            sum.y += at[1] + g_foes[i].dy;
        }
        // Nobody near: hidden from what the player looks at.
        place = n ? Flat{sum.x / static_cast<float>(n), sum.y / static_cast<float>(n)}
                  : Flat{player.x + std::cos(gaze) * 2000.0f, player.y + std::sin(gaze) * 2000.0f};
    }
    if (t.command == Command::Attack) {
        if (!t.ray) {
            Log("followers: ATTACK: the pointing line is not known: nothing done");
            return;
        }
        AimFoe foes[kMostFoes];
        for (int i = 0; i < g_foeCount; ++i) {
            foes[i].who = g_foes[i].who;
            foes[i].chest[0] = at[0] + g_foes[i].dx;
            foes[i].chest[1] = at[1] + g_foes[i].dy;
            foes[i].chest[2] = at[2] + g_foes[i].dz + 130.0f;
        }
        const Aimed a = PickAim(t.from, t.dir, foes, g_foeCount, at[2]);
        if (a.who) {
            order = Order::Attack;
            target = a.who;
        } else if (a.place) {
            order = Order::Go;
            place = {a.at[0], a.at[1]};
        } else {
            Log("followers: ATTACK: pointed at no enemy and no ground: nothing done");
            return;
        }
        Log("followers: pointed at %s, %.0f m from you", a.who ? "an enemy" : "a place", Apart({a.at[0], a.at[1]}, player) / 100.0f);
    }
    int told = 0;
    for (Body& b : g_bodies) {
        if (!b.used || b.state != State::Here) continue;
        const int i = IndexOf(b);
        b.order = order;
        b.target = target;
        b.leading = false;
        float p[3] = {};
        if (order == Order::Hold && spawnsys::PoseOf(b.person, p, nullptr)) b.hold = {p[0], p[1]};
        if (order == Order::Hide) b.hold = HideSpot(i, player, place);
        if (order == Order::Go) {
            // The places of a walk, round the spot: the party's own spacing.
            const float way = std::atan2(place.y - player.y, place.x - player.x);
            b.hold = FollowSpot(i, {place.x + std::cos(way) * 250.0f, place.y + std::sin(way) * 250.0f}, way);
        }
        if (target) Log("followers: ATTACK %u -> %llX", b.id, X(target));
        ++told;
    }
    Log("followers: %s: %d told", OrderName(order), told);
    Banner(CommandName(t.command));
}

// --- Each one, four times a second ---------------------------------------------------------------------------------------------

bool Attacking(uintptr_t who) {
    const uintptr_t brain = Get<uintptr_t>(who + kBrain, 0);
    const int32_t n = brain ? Get<int32_t>(brain + kHolderCount, 0) : 0;
    const uintptr_t list = n > 0 ? Get<uintptr_t>(brain + kHolders, 0) : 0;
    const uintptr_t holder = list ? Get<uintptr_t>(list, 0) : 0;
    const int32_t told = holder ? Get<int32_t>(holder + kInstruction, -1) : -1;
    return told == practiceyard::kAttackNow || told == practiceyard::kAttacking;
}

void PutNear(Body& b, const float at[3], float gaze, uint64_t now) {
    if (now - g_lastPlace < kSpawnGapMs || (b.placedAt && now - b.placedAt < kPlaceGapMs)) return;
    g_lastPlace = b.placedAt = now;
    const Flat spot = ArriveSpot(IndexOf(b), {at[0], at[1]}, gaze);
    const float to[3] = {spot.x, spot.y, at[2] + 10.0f};
    roommove::Unlead(b.person);
    char said[160] = {};
    bool put = placejin::PlaceNow(b.person, to, gaze * 57.29578f, said, sizeof(said));
    if (!put) put = spawnsys::PlaceOurs(b.person, to, gaze);
    b.leading = false;
    ++g_count.placed;
    Log("followers: number %u was too far behind: %s behind you (%s)", b.id, put ? "put" : "could NOT be put", said);
}

void Walk(Body& b, uintptr_t jin, const float at[3], float gaze, uint64_t now) {
    const int i = IndexOf(b);
    float p[3] = {}, yaw = 0.0f;
    if (!spawnsys::PoseOf(b.person, p, &yaw)) return;
    const Flat me{p[0], p[1]}, player{at[0], at[1]};
    // Still on the player's side? Looked at as long as they follow.
    if (now - b.sideAt >= kSideAgainMs) {
        b.sideAt = now;
        const ghostclones::SideRead s = ghostclones::ReadSide(b.person, jin);
        b.hostileLooks = s.towards == 2 ? b.hostileLooks + 1 : 0;
        const int struck = g_hitsPlayer[i].load();
        if (b.hostileLooks >= kSideTurned || struck >= 2) {
            Log("followers: number %u is hostile now (%s; %d hit(s) on you): sent away", b.id, SideText(s).c_str(), struck);
            BadRoster(b.roster);
            LookAgain(jin, at, now);
            SendOff(b, player, true);
            Away(b, "turned on you", now, true, RetryMs(1, true));
            return;
        }
        morale::Folk folk;
        b.percent = b.village && economy::PeopleOf(b.village, &folk, nullptr) ? morale::BandOf(folk.Level()).holdPercent : 100;
    }
    const bool attacking = Attacking(b.person);
    if (attacking && !b.wasAttacking) b.ownAt = now;
    b.wasAttacking = attacking;

    Look l;
    l.playerCm = Apart(me, player);
    uintptr_t foe = 0;
    Flat targetAt;
    for (int k = 0; k < g_foeCount; ++k) {
        const Flat f{at[0] + g_foes[k].dx, at[1] + g_foes[k].dy};
        const float d = Apart(me, f);
        if (l.foeCm < 0.0f || d < l.foeCm) {
            l.foeCm = d;
            foe = g_foes[k].who;
        }
        if (b.target && g_foes[k].who == b.target) {
            l.targetCm = d;
            targetAt = f;
        }
    }
    if (b.order == Order::Attack && l.targetCm < 0.0f) {
        Log("followers: number %u: the enemy they were sent at is down or gone: FOLLOW", b.id);
        b.order = Order::Follow;
        b.target = 0;
    }
    l.order = b.order;
    const float most = Get<float>(b.person + horde::kMostHealth, 0.0f);
    l.health = most > 0.0f ? Get<float>(b.person + horde::kHealth, most) / most : 1.0f;
    l.hold = b.percent;
    const bool spent = Spent(l);
    if (spent != b.wasSpent) {
        b.wasSpent = spent;
        if (spent) Log("followers: number %u falls back (health %.0f%%, holds %d%%)", b.id, l.health * 100.0f, b.percent);
    }
    Flat spot = FollowSpot(i, player, g_heading.yaw());
    if (!spent && (b.order == Order::Hold || b.order == Order::Go || b.order == Order::Hide)) spot = b.hold;
    if (!spent && b.order == Order::Attack) {
        const float d = l.targetCm > 1.0f ? l.targetCm : 1.0f;  // short of them, not on them
        const float stop = d > 200.0f ? (d - 200.0f) / d : 0.0f;
        spot = {me.x + (targetAt.x - me.x) * stop, me.y + (targetAt.y - me.y) * stop};
    }
    l.offCm = Apart(me, spot);
    l.leading = b.leading;
    if (b.leading && l.offCm < b.bestOff - 50.0f) {
        b.bestOff = l.offCm;
        b.nearerAt = now;
    }
    l.noNearerMs = b.leading ? now - b.nearerAt : 0;
    l.sinceAskMs = b.askedAt ? now - b.askedAt : ~0ull;
    l.sinceOwnMs = b.ownAt ? now - b.ownAt : ~0ull;
    const Act act = Decide(l);
    if (act != Act::Lead && b.leading) {
        roommove::Unlead(b.person);
        b.leading = false;
    }
    switch (act) {
        case Act::Lead: {
            if (!b.leading) {
                b.leading = true;
                b.bestOff = l.offCm;
                b.nearerAt = now;
                ++g_count.led;
            }
            const Flat to = Toward(me, WayRound(player, gaze, me, spot));
            const float xy[2] = {to.x, to.y};
            if (!roommove::Lead(b.person, xy)) ++g_count.noSlot;
            break;
        }
        case Act::Place: PutNear(b, at, gaze, now); break;
        case Act::Strike: {
            const uintptr_t who = b.order == Order::Attack && !spent ? b.target : foe;
            char said[160] = {};
            const int answer = ghostclones::AskAttack(i, b.person, who, b.turn++, said, sizeof(said));
            b.askedAt = now;
            ++g_count.asked;
            g_count.taken += answer == 1;
            Log("followers: number %u strikes at %llX, %.1f m away: %s", b.id, X(who),
                (b.order == Order::Attack ? l.targetCm : l.foeCm) / 100.0f, said);
            break;
        }
        case Act::Stay: break;
    }
}

// --- The asks and the loads -----------------------------------------------------------------------------------------------------------

Body* FreeBody() {
    for (Body& b : g_bodies) {
        if (!b.used) return &b;
    }
    return nullptr;
}

void SendHome(Body& b) {
    const uint32_t id = b.id;
    const uint64_t village = b.village;
    SendOff(b, {}, false);
    LetGo(b);
    b = Body{};
    Publish();
    if (!id) {
        Answer1(Answered::Failed);
        return;
    }
    {
        std::lock_guard lock(g_mu);
        g_party.Leave(id);
    }
    if (village) economy::FighterGone(village);
    Log("followers: number %u is sent home", id);
}

void TakeAsks(uint64_t now) {
    const uint32_t dev = g_devHires.load(std::memory_order_relaxed);
    bool all = false, fresh = false;
    std::vector<int> one;
    Hired h;
    {
        std::lock_guard lock(g_mu);
        if (dev != g_devSeen) {
            g_devSeen = dev;
            if (g_hire.ask && !g_hire.over) {
                Log("followers: `hire`: one is on the way already: not asked");
            } else if (g_party.Room(Kind::Straw) <= 0) {
                Log("followers: `hire`: the party is full (%d straw men): not asked", g_party.Count(Kind::Straw));
            } else {
                g_hire = Hired{};
                g_hire.ask = ++g_hireCount;
                g_hire.asked = 1;
                g_hireNew = true;
                Log("followers: `hire`: one straw man sent for, no village, no Food");
            }
        }
        std::swap(all, g_dismissAll);
        one.swap(g_dismissOne);
        fresh = g_hireNew;
        g_hireNew = false;
        h = g_hire;
    }
    if (all) {
        for (Body& b : g_bodies) {
            if (b.used) SendHome(b);
        }
    }
    for (const int i : one) {
        if (i >= 0 && i < kMostParty && g_bodies[i].used) SendHome(g_bodies[i]);
    }
    if (!fresh) return;
    Banner("Someone is on the way");
    for (int i = 0; i < h.asked; ++i) {
        Body* b = FreeBody();
        if (!b) {
            Answer1(Answered::Failed);
            continue;
        }
        *b = Body{};
        b->used = true;
        b->village = h.village;
        b->price = h.price;
        b->since = now;
        b->wantedPlay = g_playMs;
    }
}

// Another world: every person of the last one is gone with it. The party is the book's (read by then), all of
// them away.
void NewWorld(const char* why, uint64_t now) {
    int bodies = 0;
    for (Body& b : g_bodies) {
        if (!b.used) continue;
        if (b.member) {
            ++bodies;
            spawnsys::Release(b.member, "followers: a load");
        }
        LetGo(b);
        const bool hire = !b.id;
        b = Body{};
        if (hire) Answer1(Answered::Failed);
    }
    Party party;
    {
        std::lock_guard lock(g_mu);
        party = g_party;
        g_told.clear();
        if (g_hireNew) {  // asked in the old world and not begun: over, nothing taken
            g_hireNew = false;
            g_hire.failed = g_hire.asked;
            g_hire.over = true;
        }
    }
    int i = 0;
    for (const Member& m : party) {
        if (!m.id) continue;
        Body& b = g_bodies[i++];
        b.used = true;
        b.id = m.id;
        b.kind = m.kind;
        b.village = m.village;
        b.since = now;
    }
    g_playMs = 0;
    g_seekUntil = 0;
    g_reconciled = false;
    g_heading.Reset();
    if (g_seeker.asking()) spawnzones::DropGroupAsk();
    g_seeker.Reset();
    g_donorOk = false;
    g_seenCount = 0;
    for (uintptr_t& r : g_bad) r = 0;
    Publish();
    if (party.Total() || bodies) {
        Log("followers: %s: %d in the party (%d straw, %d legends, %d fallen so far); %d let go with the old world; they come back "
            "after %.0f s of play, once a friendly group is near",
            why, party.Total(), party.Count(Kind::Straw), party.Count(Kind::Legend), party.fallen(), bodies,
            static_cast<double>(kAfterLoadMs) / 1000.0);
    }
}

// The villages count the fighters who left them (Morale.h Folk::fighters, saved in a file of its own). One
// counted there and in no party any more eats for nobody: given back once a load.
void Reconcile() {
    Party party;
    {
        std::lock_guard lock(g_mu);
        party = g_party;
    }
    for (const territory::Place& p : territory::Global().Snapshot()) {
        morale::Folk folk;
        if (!economy::PeopleOf(p.id, &folk, nullptr)) continue;
        const int extra = folk.fighters - party.OfVillage(p.id);
        for (int i = 0; i < extra; ++i) economy::FighterGone(p.id);
        if (extra > 0) Log("followers: %s counted %d fighter(s) who are in no party: taken off", p.name.c_str(), extra);
    }
}

void Tell(uint64_t now) {
    Seen seen[kMostParty];
    int here = 0;
    for (int i = 0; i < kMostParty; ++i) {
        const Body& b = g_bodies[i];
        seen[i].kind = b.kind;
        seen[i].here = b.used && b.state == State::Here;
        seen[i].hiding = b.order == Order::Hide;
        const uint64_t fought = g_foughtAt[i].load();
        seen[i].sinceFoughtMs = fought ? now - fought : ~0ull;
        here += seen[i].here;
    }
    const heat::Party p = HeatOf(seen, kMostParty);
    if (p.straw != g_lastStraw || p.legends != g_lastLegends) {
        g_lastStraw = p.straw;
        g_lastLegends = p.legends;
        reinforce::SetParty(p.straw, p.legends);
        Log("followers: the enemy reckons with %d straw and %d legend(s) (party weight %d)", p.straw, p.legends, heat::PartyWeight(p));
    }
    if (here && now - g_lastNote >= kPartyNoteMs) {
        g_lastNote = now;
        territory::NoteParty(0, here);
    }
    bool any = false;
    for (const Body& b : g_bodies) any = any || b.used;
    if (!any || now - g_lastSummary < kSummaryMs) return;
    g_lastSummary = now;
    std::string who;
    for (int i = 0; i < kMostParty; ++i) {
        const Body& b = g_bodies[i];
        if (!b.used) continue;
        char t[160];
        std::snprintf(t, sizeof(t), "%s%u %s%s%s (hits on enemies %d, on them %d, on you %d)", who.empty() ? "" : "; ", b.id,
                      StateName(b.state), b.state == State::Here ? " " : "", b.state == State::Here ? OrderName(b.order) : "",
                      g_hitsBy[i].load(), g_hitsOn[i].load(), g_hitsPlayer[i].load());
        who += t;
    }
    Log("followers: %d here: %s", here, who.c_str());
    Log("followers: so far: set out %d time(s), put near %d, attacks asked %d (%d taken), no lead slot %d; %d enem(ies) near",
        g_count.led, g_count.placed, g_count.asked, g_count.taken, g_count.noSlot, g_foeCount);
}

void TurnedOff() {
    for (Body& b : g_bodies) {
        if (b.used && b.member) {
            SendOff(b, {}, false);
        }
        LetGo(b);
        b = Body{};
    }
    Publish();
    g_commandable.store(false);
    if (g_letting && !followerprobe::Running()) overrun::LetFriendlies(false);
    g_letting = false;
    if (g_seeker.asking()) spawnzones::DropGroupAsk();
    g_seeker.Reset();
    reinforce::SetParty(0, 0);
    g_lastStraw = g_lastLegends = 0;
    g_load = 0;  // turned on again: the party's bodies are made anew
    g_jin = 0;
}

void NoteImage(bool gameplay, bool menu) {
    if (!g_on.load(std::memory_order_relaxed)) {
        if (g_wasOn) TurnedOff();
        g_wasOn = false;
        return;
    }
    const uint64_t now = GetTickCount64();
    if (now < g_nextTick) return;
    g_nextTick = now + kTickMs;
    const uint64_t dt = g_lastTick && now - g_lastTick < 500 ? now - g_lastTick : 0;
    g_lastTick = now;
    if (!g_ready) return;
    uint32_t load = 0;
    const bool book = territory::BookReady(&load);
    // Between a load and its book nothing is known; without the book at all (liberation.txt off) the party
    // lives only as long as the game does.
    if (!book && territory::On()) {
        g_commandable.store(false);
        return;
    }
    const uintptr_t jin = occupation::JinNow();
    float at[3] = {};
    const bool world = gameplay && !menu && jin && occupation::PlaceOf(jin, at);
    if (!world) {
        g_commandable.store(false);
        return;
    }
    if (!g_wasOn || (book && load != g_load) || jin != g_jin) {
        NewWorld(!g_wasOn ? "on" : book && load != g_load ? "a load" : "another world", now);
        g_wasOn = true;
        g_load = load;
        g_jin = jin;
    }
    const bool probe = followerprobe::Running();
    const uint64_t polled = g_polledAt.load(std::memory_order_relaxed);
    const bool polling = polled && now - polled <= kPolledMs;
    const bool play = !ingamemenu::Shown() && !mainmenu::GameMenuUp() && !realhit::JinIsDown();
    if (!play) {
        // Under the Talk page the world stands still: only the look at who is near, for its answer.
        g_commandable.store(false);
        if (polling && !probe && Proven()) Look4Donors(jin, at, now);
        g_sent.store(now < g_seekUntil, std::memory_order_relaxed);
        return;
    }
    g_playMs += dt;
    const bool settled = g_playMs >= kAfterLoadMs;
    float eye[3] = {}, gaze = 0.0f;
    overrun::LastView(eye, &gaze);
    const Flat player{at[0], at[1]};
    g_heading.Update(player, gaze);
    TakeNotes(true, now);
    TakeAsks(now);
    if (settled && !g_reconciled) {
        g_reconciled = true;
        Reconcile();
    }
    {
        int back = 0;
        Party party;
        {
            std::lock_guard lock(g_mu);
            back = g_party.Heal(dt);
            party = g_party;
            g_roomNow.store(party.Room(Kind::Straw), std::memory_order_relaxed);
        }
        if (back) Log("followers: %d wounded back on their feet", back);
        // A wounded Legend has no body; back on their feet they get one.
        for (const Member& m : party) {
            if (!m.Fit()) continue;
            bool there = false;
            for (const Body& b : g_bodies) there = there || (b.used && b.id == m.id);
            Body* b = there ? nullptr : FreeBody();
            if (!b) continue;
            *b = Body{};
            b->used = true;
            b->id = m.id;
            b->kind = m.kind;
            b->village = m.village;
            b->since = now;
        }
    }
    // Who needs a body, and can one be made?
    g_devWaits = false;
    for (const Body& b : g_bodies) g_devWaits = g_devWaits || (b.used && !b.id && !b.village);
    bool wanted = (polling || now < g_seekUntil) && g_roomNow.load() > 0 && Proven();
    Body* next = nullptr;
    for (Body& b : g_bodies) {
        if (!b.used) continue;
        if (b.state == State::Asked && g_playMs - b.askedPlay > kComeMostMs) {
            SendOff(b, player, false);
            Away(b, "did not come in time", now, false, RetryMs(b.tries + 1, false));
            continue;
        }
        if (b.state == State::Checking) Judge(b, jin, at, now);
        if (!b.used || b.state != State::Away) continue;
        if (!b.id && g_playMs - b.wantedPlay > kHireMostMs) {
            Away(b, "had nobody to come from in 3 minutes of play", now, false, 0);
            continue;
        }
        if (!settled || now < b.nextTry) continue;
        wanted = true;
        if (!next) next = &b;
    }
    if (!probe) {
        if (wanted) {
            Look4Donors(jin, at, now);
        } else {
            g_donorOk = false;
        }
        Seek(wanted, at, now);
        g_sent.store(now < g_seekUntil || g_seeker.asking(), std::memory_order_relaxed);
        // A body lives as long as its donor's group: the friendly groups stay let through while anyone is here.
        const bool let = wanted || BodiesIn(State::Asked) || BodiesIn(State::Checking) || BodiesIn(State::Here);
        if (let) overrun::LetFriendlies(true);  // said again each time: the probe's end takes it back
        if (!let && g_letting) overrun::LetFriendlies(false);
        g_letting = let;
        if (next && g_donorOk && now - g_lastSpawn >= kSpawnGapMs) Make(*next, now);
    }
    // The enemies near, once for everyone.
    const int here = BodiesIn(State::Here);
    g_foeCount = here ? debugtools::AllFoesNear(g_foes, kMostFoes, kFoesCm, nullptr) : 0;
    float nearest = -1.0f;
    for (int i = 0; i < g_foeCount; ++i) {
        const float d = std::hypot(g_foes[i].dx, g_foes[i].dy);
        if (nearest < 0.0f || d < nearest) nearest = d;
    }
    g_foeCm.store(nearest, std::memory_order_relaxed);
    std::vector<Told> told;
    {
        std::lock_guard lock(g_mu);
        told.swap(g_told);
    }
    for (const Told& t : told) Obey(t, at, gaze);
    for (Body& b : g_bodies) {
        if (b.used && b.state == State::Here) Walk(b, jin, at, gaze, now);
    }
    g_commandableAt.store(now, std::memory_order_relaxed);
    g_commandable.store(BodiesIn(State::Here) > 0, std::memory_order_release);
    Tell(now);
}

// --- The control thread -----------------------------------------------------------------------------------------------------------------------

std::string PartyText() {
    std::lock_guard lock(g_mu);
    return g_party.Save();
}

void OnBookLoaded(const territory::LoadedBook& book, const std::string* text) {
    Party party;
    int dropped = 0;
    const bool read = text && Party::Load(*text, &party, &dropped);
    {
        std::lock_guard lock(g_mu);
        g_party = party;
    }
    Log("followers: load %u: %s: %d in the party%s", book.load,
        read ? "read beside the book" : text ? "the file made no sense: nobody" : "no file beside this book: nobody", party.Total(),
        dropped ? (" (" + std::to_string(dropped) + " over the limits left out)").c_str() : "");
}

void OnFall(const liberation::Fall& f) {
    if (!f.verdict.warband) return;
    int n = 0;
    {
        std::lock_guard lock(g_mu);
        g_party.Warband();
        n = g_party.Fit();
    }
    Log("followers: %s fell with nobody lost (Warband): %d follower(s) one place the more seasoned", f.name.c_str(), n);
}

probeask::Latch g_hireWord, g_dismissWord;

void ReadSwitch(const std::wstring& dir) {
    static bool joined = false;
    if (!joined) {
        joined = true;
        territory::BookWatcher w;
        w.ext = L".followers";
        w.save = PartyText;
        w.loaded = OnBookLoaded;
        territory::WatchBook(w);
        territory::ListenFalls(OnFall);
        const Proof proof = ParseProof(switches::ReadFile(dir + kProofFile, nullptr), build::Loaded().peTimestamp);
        std::lock_guard lock(g_mu);
        g_proof = proof;
        Log("followers: a copied person's side, as remembered (tsushimavr_followers.ini): a friendly one's copy %s, an enemy fighter's "
            "turned %s: hiring %s",
            SideName(proof.friendly), SideName(proof.turned),
            kProven || proof.Best() == Side::Allied ? "is open" : "stays shut until one comes out allied");
    }
    // Ghost Host's code and the spawn system are looked for as the mod starts, after this row's install.
    g_ready.store(g_base && ghostclones::SidesReady() && spawnsys::Ready(), std::memory_order_relaxed);
    bool present = false;
    const std::string text = switches::SwitchText(dir, kSwitch, &present);
    static std::string lastText = "?";
    static bool lastPresent = false;
    const Config c = Parse(present, text);
    if (text != lastText || present != lastPresent) {
        lastText = text;
        lastPresent = present;
        {
            std::lock_guard lock(g_mu);
            g_config = c;
        }
        g_gestures.store(c.gestures, std::memory_order_relaxed);
        g_on.store(c.on, std::memory_order_release);
        Log("followers: followers.txt %s: %s%s%s", present ? "read" : "not there",
            c.on ? "ON: nothing happens until somebody is hired (at most 4 straw men)" : "off",
            c.on && !c.gestures ? ", no hand commands" : "", c.on && c.villagers ? ", villagers may come too" : "");
    }
    using Said = probeask::Latch::Said;
    const Said hire = g_hireWord.See(c.on && c.hire);
    if (hire == Said::Asked) g_devHires.fetch_add(1, std::memory_order_relaxed);
    if (hire == Said::StaleAtStart) Log("followers: followers.txt had `hire` when the game started: not an ask. Take it out, save, put it back");
    if (g_dismissWord.See(c.on && c.dismiss) == Said::Asked) Dismiss();
    std::string proof;
    {
        std::lock_guard lock(g_mu);
        proof.swap(g_proofWrite);
    }
    if (!proof.empty()) {
        std::ofstream out(dir + kProofFile, std::ios::binary | std::ios::trunc);
        out << proof;
        out.flush();
        Log("followers: tsushimavr_followers.ini %s", out ? "written" : "could NOT be written: remembered for this session only");
    }
}

// --- The hand commands (the XR thread) -----------------------------------------------------------------------------------------------------------

Reader g_reader;
uint64_t g_lastNo = 0;

std::mutex g_lineMu;
struct Line {
    float from[3] = {}, to[3] = {};
    uint64_t since = 0, until = 0;
};
Line g_line;

const char* HandName(int side) { return side == 0 ? "left" : "right"; }

// The hand's pointing line in the world, as Ikazuchi's aim has it (IkazuchiGame.cpp HandRay).
bool HandRay(int side, const HandIn& h, float from[3], float dir[3]) {
    camera::AimFrame frame;
    if (!camera::AimFrameNow(&frame) || !frame.hand[side]) return false;
    float room[3];
    command_math::Rotate(h.q, h.aim, room);
    torsogadgets::RoomToGame(room, frame.turn, dir);
    const float n = std::sqrt(command_math::Dot(dir, dir));
    if (!(n > 0.5f)) return false;
    for (int k = 0; k < 3; ++k) {
        dir[k] /= n;
        from[k] = frame.at[side][k];
    }
    return true;
}

// --- The feature's row ------------------------------------------------------------------------------------------------------------------------------

class TableRowFeature final : public feature::Feature {
public:
    std::string_view Name() const override { return "followers"; }
    std::wstring_view Switch() const override { return kSwitch; }
    bool Install(const feature::InstallCtx& c) override {
        g_base = c.base;
        return true;
    }
    void ReadSwitch(const feature::SwitchView& v) override {
        followers::ReadSwitch(v.Dir());
    }
    void OnImage(const feature::ImageCtx& c) override {
        followers::NoteImage(c.gameplay, c.menu);
    }
    feature::FeatureHealth Health() const override {
        feature::FeatureHealth h;
        h.active = g_people.load(std::memory_order_relaxed) > 0;
        if (g_on.load(std::memory_order_relaxed) && !g_ready) h.lastError = "the game's side code or the spawn system is not ready";
        return h;
    }
};
TableRowFeature g_tableRow;

}  // namespace

// --- For the others --------------------------------------------------------------------------------------------------------------------------------------

Answer HireAvailable() {
    const uint64_t now = GetTickCount64();
    const uint64_t polled = g_polledAt.exchange(now, std::memory_order_relaxed);
    HireFacts f;
    f.on = g_on.load(std::memory_order_relaxed);
    f.ready = g_ready;
    // The first ask in a while: who was near then says nothing now.
    if (!polled || now - polled > kPolledMs) g_donorsNear.store(-1, std::memory_order_relaxed);
    f.donors = g_donorsNear.load(std::memory_order_relaxed);
    f.sent = g_sent.load(std::memory_order_relaxed);
    {
        std::lock_guard lock(g_mu);
        f.proof = g_proof.Best();
        f.busy = g_hire.ask && !g_hire.over;
        f.room = g_party.Room(Kind::Straw);
    }
    const char* why = HireRefusal(f);
    return {why == nullptr, why ? why : ""};
}

Hired Hire(uint64_t village, int count) {
    Hired h;
    h.village = village;
    const Answer a = HireAvailable();
    morale::Folk folk;
    int food = 0, willing = 0;
    if (!a.ok) {
        h.why = a.why;
    } else if (!village || !economy::PeopleOf(village, &folk, nullptr)) {
        h.why = "nobody here to ask";
    } else {
        h.price = morale::BandOf(folk.Level()).foodEach;
        willing = morale::HiresLeft(folk);
        food = economy::FoodCarried();
        std::lock_guard lock(g_mu);
        h.asked = HireLot(count, g_party.Room(Kind::Straw), willing, food, h.price);
        if (h.asked > 0) {
            h.ask = ++g_hireCount;
            g_hire = h;
            g_hireNew = true;
        } else {
            h.why = willing <= 0 ? "nobody else is willing yet"
                    : food < h.price ? std::to_string(h.price - (food < 0 ? 0 : food)) + " Food short"
                                     : "nobody asked for";
        }
    }
    Log("followers: a hire of %d from village %016llX: %s (price %d, willing %d, Food carried %d)", count,
        static_cast<unsigned long long>(village), h.ask ? (std::to_string(h.asked) + " sent for").c_str() : ("NOT: " + h.why).c_str(),
        h.price, willing, food);
    return h;
}

Hired LastHire() {
    std::lock_guard lock(g_mu);
    return g_hire;
}

void ListenHires(std::function<void(const Hired&)> listener) {
    if (!listener) return;
    std::lock_guard lock(g_mu);
    g_listeners.push_back(std::move(listener));
}

int PartyCount() {
    if (!g_on.load(std::memory_order_relaxed)) return -1;
    std::lock_guard lock(g_mu);
    return g_party.Total();
}
int PartyMost() { return kMostStraw; }  // no Legends in play yet
int Fallen() {
    std::lock_guard lock(g_mu);
    return g_party.fallen();
}

void Dismiss(int index) {
    std::lock_guard lock(g_mu);
    if (index < 0) {
        g_dismissAll = true;
    } else if (g_dismissOne.size() < static_cast<size_t>(kMostParty)) {
        g_dismissOne.push_back(index);
    }
}

void NoteSide(Source source, bool allied, const char* from) {
    const Side side = allied ? Side::Allied : Side::Hostile;
    std::lock_guard lock(g_mu);
    if (g_proof.Of(source) == side) return;
    g_proof.Of(source) = side;
    g_proofWrite = ProofText(g_proof, build::Loaded().peTimestamp, from);
    Log("followers: the copy of %s came out %s (%s): hiring %s from now on", SourceName(source), SideName(side), from,
        g_proof.Best() == Side::Allied || kProven ? "is open" : "is shut");
}

bool Owns(uintptr_t person) {
    if (!person || g_people.load(std::memory_order_acquire) <= 0) return false;
    for (const auto& p : g_person) {
        if (p.load(std::memory_order_relaxed) == person) return true;
    }
    return false;
}

void OnDamage(uintptr_t target, uintptr_t hit) {
    if (g_people.load(std::memory_order_acquire) <= 0 || !g_base) return;
    uintptr_t by = Get<uintptr_t>(hit + horde::kHitAttacker, 0);
    if (by && Get<uintptr_t>(by, 0) == g_base + horde::kWeaponVtable) {  // a weapon: its owner
        by = Get<uintptr_t>(Get<uintptr_t>(by + horde::kWeaponHolder, 0) + horde::kHolderOwner, 0);
    }
    for (int i = 0; i < kMostParty; ++i) {
        const uintptr_t who = g_person[i].load(std::memory_order_relaxed);
        if (!who || (target != who && by != who)) continue;
        const uintptr_t other = target == who ? by : target;
        const bool hero = other && Get<uintptr_t>(other, 0) == g_base + animal::kHeroVtable;
        const bool enemy = !hero && other && realhit::IsEnemy(other);
        if (target == who && !hero) g_hitsOn[i].fetch_add(1, std::memory_order_relaxed);
        if (by == who && enemy) g_hitsBy[i].fetch_add(1, std::memory_order_relaxed);
        if (by == who && hero) g_hitsPlayer[i].fetch_add(1, std::memory_order_relaxed);
        if (enemy) g_foughtAt[i].store(GetTickCount64(), std::memory_order_relaxed);
    }
}

XrOut XrUpdate(const XrHands& hands) {
    XrOut out;
    const uint64_t now = GetTickCount64();
    const bool someone = g_commandable.load(std::memory_order_acquire) && now - g_commandableAt.load(std::memory_order_relaxed) <= 1000 &&
                         g_gestures.load(std::memory_order_relaxed);
    static bool idle = true;
    if (!someone && idle) return out;  // nobody to command: every grip is what it always was
    In in;
    in.now = now;
    in.on = someone && !hands.blocked && roommove::OnFoot();
    in.headKnown = xr::HeadPose(in.head, in.headQ);
    in.foeCm = g_foeCm.load(std::memory_order_relaxed);
    in.prompt = hands.prompt;
    for (int k = 0; k < 2; ++k) {
        HandIn& h = in.hand[k];
        h.known = xr::HandPose(k, h.at, h.q);
        xr::AimInGrip(k, h.aim);
        h.grip = hands.grip[k];
        h.trigger = hands.trigger[k];
        h.free = camera::HandFree(k);
        h.inReach = hands.inReach[k] || camera::GripClaimed(k);
        h.heldOff = hands.heldOff[k];
    }
    const Out o = g_reader.Update(in);
    idle = !o.takes[0] && !o.takes[1];
    out.takes[0] = o.takes[0];
    out.takes[1] = o.takes[1];
    out.hands = g_reader.Hands();
    float from[3], dir[3];
    if (o.pointing >= 0 && HandRay(o.pointing, in.hand[o.pointing], from, dir)) {
        std::lock_guard lock(g_lineMu);
        if (now > g_line.until) g_line.since = now;
        for (int k = 0; k < 3; ++k) {
            g_line.from[k] = from[k] + dir[k] * 15.0f;
            g_line.to[k] = from[k] + dir[k] * 1500.0f;
        }
        g_line.until = now + kLineMs;
    }
    switch (o.event) {
        case Event::Given: {
            Told t;
            t.command = o.command;
            t.side = o.side;
            if (o.command == Command::Attack) t.ray = HandRay(o.side, in.hand[o.side], t.from, t.dir);
            {
                std::lock_guard lock(g_mu);
                if (g_told.size() < 4) g_told.push_back(t);
            }
            out.pulse[o.side] = 0.6f;
            out.pulseNs = 60000000;
            Log("followers: the %s hand: %s: %s (%.2f s)", HandName(o.side), ShapeName(o.shape), CommandName(o.command),
                static_cast<double>(o.heldMs) / 1000.0);
            break;
        }
        case Event::Ended:
        case Event::Refused:
            if (now - g_lastNo < 2000) break;
            g_lastNo = now;
            Log("followers: the %s hand: %s, no command: %s%s", HandName(o.side), ShapeName(o.shape), NotName(o.why),
                o.event == Event::Refused ? " (the grip is left to what it was for)" : "");
            break;
        default: break;
    }
    return out;
}

void AddToScene(uint64_t now, bolt::Scene* scene) {
    if (!scene) return;
    bolt::Bolt b;
    {
        std::lock_guard lock(g_lineMu);
        if (now > g_line.until) return;
        b.kind = bolt::Kind::Aim;
        std::memcpy(b.from, g_line.from, sizeof(b.from));
        std::memcpy(b.to, g_line.to, sizeof(b.to));
        b.age = static_cast<float>(now - g_line.since) / 1000.0f;
        b.seed = 77;
    }
    bolt::Scene mine;
    if (!bolt::Build(&b, 1, now / bolt::kJitterMs, &mine)) return;
    for (int i = 0; i < mine.count && scene->count < bolt::kSegments; ++i) {
        const int at = scene->count++;
        std::memcpy(scene->seg[at], mine.seg[i], sizeof(mine.seg[i]));
        std::memcpy(scene->look[at], mine.look[i], sizeof(mine.look[i]));
        scene->key[at] = mine.key[i];
    }
}

feature::Feature& TableRow() { return g_tableRow; }

}  // namespace tsv::followers
