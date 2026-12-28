#include "game/DialogueGame.h"

#include <windows.h>

#include <atomic>
#include <cstdio>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

#include "common/Log.h"
#include "core/SwitchFiles.h"
#include "feature/Feature.h"
#include "game/CampaignGame.h"
#include "game/DialoguePlay.h"
#include "game/EconomyGame.h"
#include "game/GearGame.h"
#include "game/InGameMenuGame.h"
#include "game/InGameMenuTalk.h"
#include "game/ItemBannerGame.h"
#include "game/KiLevelGame.h"
#include "game/Occupation.h"
#include "game/OccupationGame.h"
#include "game/OverrunGame.h"
#include "game/QuestsGame.h"
#include "game/RaidsGame.h"
#include "game/RoomMove.h"
#include "game/TerritoryGame.h"
#include "game/VillagesCapture.h"
#include "game/VillagesGame.h"
#include "game/Walkup.h"
#include "xr/DebugPanelLayer.h"

namespace tsv::dialogue {
namespace {

namespace tt = tsv::territory;

constexpr const wchar_t* kSwitch = L"dialogue.txt";
constexpr const char* kPage = ingamemenu::kPageTalk;
constexpr uint64_t kPageEveryMs = 500;    // the page's numbers, when nothing says they changed (PageChanged does)
constexpr uint64_t kFactsMs = 250;        // the facts, while a talk is on
constexpr uint64_t kLookMs = 150;         // who is in reach
constexpr uint64_t kVillageMs = 1000;     // which village this is, and who stands where in it
constexpr uint64_t kMapAgainMs = 5000;    // the map's locations did not read: tried again
constexpr uint64_t kFreshMs = 600;        // an offer, a press or a fight older than this is none
constexpr uint64_t kTickEveryMs = 1500;   // the hand's tick for someone new in reach
constexpr uint64_t kByeMs = 3500;         // the farewell on the strip, and no new prompt over it meanwhile
constexpr float kStripYaw = 20.0f, kStripPitch = -26.0f;  // the banners' strip, as the walk-ups' (WalkupGame.cpp)
constexpr size_t kMostLines = 200;

std::atomic<bool> g_on{false};
std::atomic<bool> g_noMenu{false};  // menu_button.txt game: the panel never opens

std::mutex g_mutex;  // the four below. Never held while another part is called
Switch g_switch;
Session g_session;
std::vector<Mark> g_marks;
bool g_marksKnown = false;

// A tale to be picked on the War page, for the control thread (Track writes a file).
struct MarkJob {
    bool on = false;
    Request request;
    uint64_t tale = 0;
};
MarkJob g_markJob;  // g_mutex

std::mutex g_linesMutex;
std::vector<std::string> g_lines;

void Say(const std::string& line) {
    std::lock_guard lock(g_linesMutex);
    if (g_lines.size() < kMostLines) g_lines.push_back(line);
}
void Tell(const std::string& text) { Say("dialogue: " + text); }

// Between the game's thread and the XR thread.
struct Offer {
    uint64_t who = 0;  // Stand::Key, 0 nobody
    Role role = Role::Headman;
};
std::mutex g_offerMutex;
Offer g_offer;                             // g_offerMutex
std::atomic<uint64_t> g_offerAt{0};        // when it was last looked at; 0: nobody
std::atomic<uint64_t> g_pressedAt{0};      // the trigger asked for the talk
std::atomic<uint64_t> g_fightAt{0};        // the XR thread saw a fight
std::atomic<bool> g_talking{false};
std::atomic<bool> g_keeping{false};        // the trigger is still ours (TalkGate)
std::atomic<bool> g_wantMarks{false};

std::mutex g_hiringMutex;
Hiring g_hiring;  // g_hiringMutex
Hiring HiringNow() {
    std::lock_guard lock(g_hiringMutex);
    return g_hiring;
}

bool Fresh(uint64_t at, uint64_t now) { return at && (at >= now || now - at <= kFreshMs); }

Switch SwitchNow() {
    std::lock_guard lock(g_mutex);
    return g_switch;
}

std::string Metres(float m) {
    char b[24];
    std::snprintf(b, sizeof(b), "%.1f m", m);
    return b;
}

// --- The game's thread ----------------------------------------------------------------------------------------

uint32_t g_load = 0;          // the load the four below belong to
bool g_mapRead = false;
uint64_t g_mapNext = 0;
std::vector<GameVendor> g_vendors;
std::map<uint64_t, std::string> g_names;  // the game's own names of the villages

uint64_t g_here = 0;          // the village the player is in, when it is the onryō's; 0 none
std::vector<Stand> g_stands;  // who stands where in it
Stand g_offered;              // the one offered (the key is g_offer's)
uint64_t g_lookNext = 0, g_villageNext = 0, g_factsNext = 0;
uint64_t g_unseenSaid = 0;
uint64_t g_offeredSaid = 0;   // when the log last said who was in reach (g_offeredWho)
uint64_t g_offeredWho = 0;
uint64_t g_handedAt = 0;      // another page took the panel over: ours is not closed after it
uint64_t g_quietUntil = 0;    // the farewell is being read
Way g_way;

void ClearOffer() {
    if (!g_offerAt.exchange(0, std::memory_order_relaxed)) return;
    std::lock_guard lock(g_offerMutex);
    g_offer = Offer{};
}

// The map's locations, once a load: where the game's own smiths and merchants work, and the villages' names.
void ReadMap(uint64_t now) {
    if (g_mapRead || now < g_mapNext) return;
    g_mapNext = now + kMapAgainMs;
    std::vector<occupation::Location> locations;
    int bad = 0;
    if (!occupation::ReadLocations(&locations, &bad) ||
        occupation::LayoutLooksWrong(static_cast<int>(locations.size()) - bad, bad)) {
        return;
    }
    g_mapRead = true;
    g_vendors.clear();
    g_names.clear();
    for (const occupation::Location& l : locations) {
        if (l.classId != 0x116 || !l.dataRead || !l.posRead || !tt::Book::RealSpot(l.pos[0], l.pos[1])) continue;
        if (villagescapture::VendorKind(l.kind)) {
            g_vendors.push_back({l.kind, {l.pos[0], l.pos[1], l.pos[2]}});
            continue;
        }
        tt::Kind kind;
        if (!liberation::KindOf(l.kind, &kind) || kind != tt::Kind::Village || !l.label || l.label == ~0ull) continue;
        // (That the map label's id is the name's text is a guess, VILLAGES.md: one that reads as no name is left out.)
        const std::string name = quests::GameText(l.label);
        if (!name.empty() && name.size() <= 40 && name.find_first_of("{}<>\n") == std::string::npos) g_names[tt::IdOf(l)] = name;
    }
    Tell("the map: " + std::to_string(g_vendors.size()) + " place(s) where the game's own smiths, tailors and merchants work, " +
         std::to_string(g_names.size()) + " village name(s)");
}

bool PlayerLook(Look* out) {
    const uintptr_t jin = occupation::JinNow();
    if (!jin || !occupation::PlaceOf(jin, out->at)) return false;
    float eye[3] = {};
    out->known = overrun::LastView(eye, &out->yaw);
    return true;
}

bool FightNow(uint64_t now) { return roommove::InFight() || Fresh(g_fightAt.load(std::memory_order_relaxed), now); }

Facts FactsNow(const Stand& s) {
    World w;
    w.places = tt::Global().Snapshot();
    const std::shared_ptr<const villages::Table> table = villages::Current();
    w.table = table.get();
    w.ki = kilevel::ConfigNow();
    w.progress = campaign::Reached();
    const auto name = g_names.find(s.village);
    if (name != g_names.end()) w.gameName = name->second;
    w.purseKnown = gear::MenuPurse(&w.purse, nullptr);
    w.plunder = gear::WornPlunder();
    w.food = economy::FoodCarried();
    w.economyOn = w.food >= 0;
    morale::Sight sight;
    w.folkKnown = economy::PeopleOf(s.village, &w.folk, &sight);
    w.threatM = raids::ThreatM();
    w.smith = w.purseKnown && gear::PerksOn() && ingamemenu::HasPage(ingamemenu::kPageEquipment);
    const Hiring h = HiringNow();
    if (h.available && h.hire && h.available()) {
        w.party = h.party ? h.party() : 0;
        if (h.most) w.partyMost = h.most();
    }
    {
        std::lock_guard lock(g_mutex);
        w.clockMs = g_session.clockMs();
        w.marks = g_marks;
        w.marksKnown = g_marksKnown;
    }
    return FactsOf(s, w);
}

// A request's end: the page told, the log told, and a banner when the page is no longer there to show it.
// `now`: the facts after it, which the page has to know before it says what came of it (the game's thread).
void Settle(const Request& r, const Result& res, const Facts* now) {
    std::string line;
    bool shown = false;
    {
        std::lock_guard lock(g_mutex);
        if (now) g_session.Update(*now, GetTickCount64());
        Facts who = now ? *now : g_session.facts();
        if (who.village != r.village) who.village = r.village, who.name.clear();
        who.role = r.role;
        who.tag = r.tag;
        line = ResultLine(who, g_session.label(), r, res);
        shown = g_session.Settle(r, res);
    }
    Say(line + (shown ? "" : " (the page did not wait for it)"));
    ingamemenu::PageChanged(kPage);
    if (!res.ok || ingamemenu::PageShown(kPage)) return;
    if (r.ask == Ask::Collect) itembanner::Show(economy::GoodsText(res.got, res.food), "Collected: ");
    if (r.ask == Ask::Feed) itembanner::Show(std::to_string(res.food) + " Food", "Given: ");
    if (r.ask == Ask::Trade) itembanner::Show(forge::CostText(r.get), "Traded for: ");
}

// One fighter. THE ONE CALL SITE FOR HIRING: the followers' part sets it with SetHiring (DialogueGame.h) and
// brings `count` people from `village`; the Food is taken here first and given back here when nobody comes.
Result HireOne(const Request& r) {
    Result res;
    const Hiring h = HiringNow();
    if (!h.available || !h.hire || !h.available()) {
        res.why = "nobody to send yet";
        return res;
    }
    if (!economy::HireFrom(r.village, r.food)) {
        res.why = "nobody else is willing yet";
        return res;
    }
    res.ok = h.hire(r.village, 1, r.food, &res.why);
    if (!res.ok) {
        economy::FighterGone(r.village);
        economy::GiveFood(r.food);
        if (res.why.empty()) res.why = "nobody came";
    }
    return res;
}

// What was picked, carried out at this image: the facts are read again here, right before, and each payment
// looks once more in the one step that makes it (the book's, the purse's or the larder's own lock).
void CarryOut(const Request& r, const Stand& s, float distM, float leaveM) {
    Result res;
    const Facts before = FactsNow(s);
    res.why = RefusedNow(r, before, distM, leaveM);
    if (!res.why.empty()) {
        Settle(r, res, &before);
        return;
    }
    switch (r.ask) {
        case Ask::Collect: {
            const economy::Collected c = economy::CollectFrom(r.village, true);
            res.ok = c.ok;
            res.got = c.items;
            res.food = c.food;
            res.why = c.why;
            break;
        }
        case Ask::Feed:
            res.why = economy::FeedVillage(r.village, &res.food, true);
            res.ok = res.why.empty();
            break;
        case Ask::Trade: {
            const gear::Given g = gear::TradeMaterials(r.pay, r.get, &res.why);
            res.ok = g.ok;
            if (g.ok) {
                Tell("trade: " + forge::CostText(r.pay) + " for " + forge::CostText(r.get) + "; " + g.bank + ": " +
                     economy::PaidText(r.pay, g.before, g.after) + "; " + economy::PaidText(r.get, g.before, g.after));
            }
            break;
        }
        case Ask::Hire: res = HireOne(r); break;
        case Ask::News: res.ok = true; break;  // the facts just read are the news
        case Ask::MarkCamp: {
            std::lock_guard lock(g_mutex);
            for (const Mark& m : g_marks) {
                if (m.place != r.place) continue;
                g_markJob.on = true;  // settled there
                g_markJob.request = r;
                g_markJob.tale = m.tale;
                return;
            }
            res.why = "it is on no tale now";
            break;
        }
        case Ask::OpenSmith: res.ok = true; break;
        default: res.why = "not in this build"; break;
    }
    const Facts after = FactsNow(s);
    Settle(r, res, &after);
    if (r.ask == Ask::OpenSmith && res.ok) {
        // The panel stays up and turns to the gear, whose pages have the smith's work.
        g_handedAt = GetTickCount64();
        {
            std::lock_guard lock(g_mutex);
            g_session.Stop(End::HandedOver);
        }
        g_talking.store(false, std::memory_order_relaxed);
        ingamemenu::OpenPage(ingamemenu::kPageEquipment, "the smith");
    }
}

void Finish(End e, uint64_t now) {
    std::string who, bye;
    Role role = Role::Headman;
    int answers = 0;
    uint64_t since = 0;
    {
        std::lock_guard lock(g_mutex);
        if (!g_session.on()) return;
        who = Who(g_session.facts());
        role = g_session.facts().role;
        answers = g_session.answers();
        since = g_session.openedAt();
        bye = g_session.Stop(e);
        g_markJob = MarkJob{};
    }
    g_talking.store(false, std::memory_order_relaxed);
    if (e != End::Left && ingamemenu::PageShown(kPage)) ingamemenu::Close(EndText(e));
    char b[96];
    std::snprintf(b, sizeof(b), ": the talk is over after %.1f s, %d answer(s): ",
                  static_cast<double>(now >= since ? now - since : 0) / 1000.0, answers);
    Tell(who + b + EndText(e));
    if (bye.empty()) return;
    g_quietUntil = now + kByeMs;
    xr::debugpanellayer::ShowBanner(std::string(RoleTitle(role)) + ": " + bye, kByeMs, kStripYaw, kStripPitch,
                                    bannerart::Kind::Notice);
}

void BeginTalk(const Stand& s, float m, uint32_t load, uint64_t now) {
    const Facts f = FactsNow(s);
    bool begun = false;
    int talk = 0;
    {
        std::lock_guard lock(g_mutex);
        begun = g_session.Begin(f, s, load, now);
        talk = g_session.memory().talks;
    }
    if (!begun) {
        Tell(Who(f) + ": cannot be spoken to now (" + tt::PhaseName(f.phase) + ")");
        return;
    }
    g_talking.store(true, std::memory_order_relaxed);
    g_factsNext = now + kFactsMs;
    std::string why = "talking to the " + std::string(villages::RoleWord(s.role));
    ingamemenu::OpenPage(kPage, why.c_str());
    forge::Cost carried;
    for (int i = 0; i < gear::kMaterials; ++i) carried.n[i] = f.purse.have[i];
    Tell(Who(f) + ": talk " + std::to_string(talk) + " begins, " + Metres(m) + " from " + FromText(s.from) + ": " +
         tt::PhaseName(f.phase) + "; waiting " + economy::GoodsText(f.waiting, f.waitingFood) + "; you carry " +
         economy::GoodsText(carried, f.food) + "; held places near " + (f.heldNear < 0 ? "not known" : std::to_string(f.heldNear)));
}

// A talk is on.
void Talk(uint32_t load, bool play, uint64_t now) {
    Look look;
    const bool placed = play && PlayerLook(&look);
    Stand s;
    Switch w;
    Request r;
    bool take = false;
    {
        std::lock_guard lock(g_mutex);
        s = g_session.stand();
        w = g_switch;
        if (play) take = g_session.Take(load, &r);
    }
    const float distM = placed ? FlatM(look.at, s.at) : 0.0f, leaveM = LeaveM(s, w);
    if (take) CarryOut(r, s, distM, leaveM);
    if (play && load && (take || now >= g_factsNext)) {
        g_factsNext = now + kFactsMs;
        const Facts f = FactsNow(s);
        bool changed = false;
        {
            std::lock_guard lock(g_mutex);
            changed = g_session.Update(f, now);
        }
        if (changed) ingamemenu::PageChanged(kPage);
    }
    Session::Now n;
    n.tick = now;
    n.page = ingamemenu::PageShown(kPage);
    n.load = load;
    n.play = play;
    n.fight = FightNow(now);
    n.distM = distM;
    n.leaveM = leaveM;
    End e = End::None;
    {
        std::lock_guard lock(g_mutex);
        e = g_session.Watch(n);
    }
    if (e != End::None) Finish(e, now);
}

// Which village this is, and who stands where in it. Once a second.
void FindVillage(const Look& look, uint64_t now) {
    const std::vector<tt::Place> places = tt::Global().Snapshot();
    const std::shared_ptr<const villages::Table> table = villages::Current();
    const tt::Place* p = VillageHere(places, *table, look.at);
    const bool theirs = !p || !There(Role::Headman, *p);  // the headman's phases are the onryō's (RoleOpens)
    const uint64_t before = g_here;
    g_here = theirs ? 0 : p->id;
    if (!g_here) {
        g_stands.clear();
        return;
    }
    ReadMap(now);
    g_stands = StandsOf(*p, *table, g_vendors);
    if (g_here == before) return;
    const auto name = g_names.find(p->id);
    std::string line = (name != g_names.end() ? name->second : economy::VillageName(*p, *table)) + " (" +
                       tt::PhaseName(tt::PhaseOf(*p)) + "):";
    for (const Stand& s : g_stands) {
        char b[160];
        std::snprintf(b, sizeof(b), " %s%s at (%.0f, %.0f, %.0f), %s%s;", villages::RoleWord(s.role), s.tag.empty() ? "" : (" " + s.tag).c_str(),
                      s.at[0], s.at[1], s.at[2], FromText(s.from), There(s.role, *p) ? "" : ", not there yet");
        line += b;
    }
    char b[96];
    std::snprintf(b, sizeof(b), " you are at (%.0f, %.0f, %.0f)", look.at[0], look.at[1], look.at[2]);
    Tell("in " + line + b);
}

// Nobody is spoken to: who could be?
void LookAround(uint32_t load, uint64_t now) {
    if (g_noMenu.load(std::memory_order_relaxed) || ingamemenu::Shown() || now < g_quietUntil) {
        ClearOffer();
        return;
    }
    if (now < g_lookNext) return;
    g_lookNext = now + kLookMs;
    Look look;
    if (!PlayerLook(&look)) {
        ClearOffer();
        return;
    }
    if (now >= g_villageNext) {
        g_villageNext = now + kVillageMs;
        FindVillage(look, now);
    }
    tt::Place p;
    if (!g_here || !tt::Global().Get(g_here, &p)) {
        ClearOffer();
        return;
    }
    const Switch w = SwitchNow();
    const uint64_t held = g_offerAt.load(std::memory_order_relaxed) ? g_offered.Key() : 0;
    const Pick pick = PickStand(g_stands, p, look, w, held);
    const bool fight = FightNow(now);
    if (pick.index < 0 || fight) {
        ClearOffer();
        if (pick.unseen >= 0 && !fight && now - g_unseenSaid >= 10000) {
            g_unseenSaid = now;
            const Stand& s = g_stands[static_cast<size_t>(pick.unseen)];
            char b[120];
            std::snprintf(b, sizeof(b), " in reach (%.1f m) but not looked at (%.0f deg off): no prompt", FlatM(look.at, s.at),
                          OffDeg(look, s.at));
            Tell("the " + std::string(villages::RoleWord(s.role)) + b);
        }
    } else {
        g_offered = g_stands[static_cast<size_t>(pick.index)];
        const uint64_t who = g_offered.Key();
        if (who != held && (who != g_offeredWho || now - g_offeredSaid >= 5000)) {
            g_offeredWho = who;
            g_offeredSaid = now;
            char b[120];
            std::snprintf(b, sizeof(b), " in reach: %.1f m from %s, %.0f deg off: the prompt", pick.m, FromText(g_offered.from), pick.offDeg);
            Tell("the " + std::string(villages::RoleWord(g_offered.role)) + b);
        }
        {
            std::lock_guard lock(g_offerMutex);
            g_offer.who = g_offered.Key();
            g_offer.role = g_offered.role;
        }
        g_offerAt.store(now, std::memory_order_relaxed);
        const uint64_t pressed = g_pressedAt.exchange(0, std::memory_order_relaxed);
        if (Fresh(pressed, now)) {
            ClearOffer();
            BeginTalk(g_offered, pick.m, load, now);
            return;
        }
    }
    // Where the headman is, for someone who has just come (nobody is seen there yet).
    if (!w.news || fight) return;
    for (const Stand& s : g_stands) {
        if (s.role != Role::Headman) continue;
        const float m = FlatM(look.at, s.at);
        uint64_t clock = 0;
        {
            std::lock_guard lock(g_mutex);
            clock = g_session.clockMs();
        }
        if (g_way.Due(p.id, m, ReachM(s, w), clock)) {
            const auto name = g_names.find(p.id);
            const std::string text = WayText(name != g_names.end() ? name->second : economy::VillageName(p, *villages::Current()), m,
                                             raids::Bearing(look.at, s.at));
            xr::debugpanellayer::ShowBanner(text, 6000, kStripYaw, kStripPitch, bannerart::Kind::Notice);
            Tell("banner: \"" + text + "\"");
        }
        break;
    }
}

// --- The menu's thread ------------------------------------------------------------------------------------------

ingamemenu::PageContent Content() {
    const uint64_t now = GetTickCount64();
    bool gaveUp = false;
    ingamemenu::PageContent page;
    {
        std::lock_guard lock(g_mutex);
        gaveUp = g_session.GiveUp(now);
        if (g_session.on()) {
            page = Page(g_session.view(), g_session.facts());
        } else {
            page.title = "Talk";
            page.side = true;
            page.lines.push_back("There is nobody to talk to here.");
        }
    }
    if (gaveUp) Tell("the game's thread did not come by for 5 s: the request was taken back, nothing was paid");
    return page;
}

bool Row(const std::string& id, std::string* status) {
    (void)status;  // the page itself says what came of it
    std::string said;
    bool ok = false;
    {
        std::lock_guard lock(g_mutex);
        ok = g_session.Press(id, GetTickCount64(), &said);
    }
    if (ok) Say(said);
    return ok;
}

// --- The control thread --------------------------------------------------------------------------------------------

std::string MemoryText() {
    std::lock_guard lock(g_mutex);
    return g_session.Save();
}

void OnBookLoaded(const tt::LoadedBook& book, const std::string* text) {
    bool was = false, read = false;
    int talks = 0;
    size_t people = 0;
    double hours = 0.0;
    {
        std::lock_guard lock(g_mutex);
        was = g_session.on();
        read = g_session.Load(text);
        g_markJob = MarkJob{};
        talks = g_session.memory().talks;
        people = g_session.memory().people.size();
        hours = static_cast<double>(g_session.clockMs()) / static_cast<double>(economy::kHourMs);
    }
    g_talking.store(false, std::memory_order_relaxed);
    Log("dialogue: load %u: %s: %d talk(s) with %zu person(s), %.1f h of play%s", book.load,
        !text ? "no memory beside this book: nobody is known" : read ? "the memory read beside the book"
                                                                     : "the memory's file made no sense: nobody is known",
        talks, people, hours, was ? "; the talk that was on is over, and what was still asked is not done" : "");
}

// The tales a held place is on, while somebody might speak of one; and the one to pick.
void LookAtTales() {
    MarkJob job;
    {
        std::lock_guard lock(g_mutex);
        std::swap(job, g_markJob);
    }
    if (!job.on && !g_wantMarks.load(std::memory_order_relaxed)) return;
    quests::Journal j = quests::JournalNow(false, 0.0f, 0.0f);
    if (job.on) {
        Result res;
        std::string status;
        // (Track is a toggle: one that is picked already must not be let go.)
        res.ok = j.on && (j.tracked == job.tale || quests::Track(job.tale, &status));
        if (!res.ok) res.why = "that tale is over";
        Settle(job.request, res, nullptr);
        j = quests::JournalNow(false, 0.0f, 0.0f);
    }
    std::vector<Mark> marks;
    for (const quests::Quest& q : j.quests) {
        if (q.kind != quests::Kind::Fortress || !quests::Open(q.state)) continue;
        const uint64_t tale = quests::Book::Id(q);
        marks.push_back({q.key, tale, tale == j.tracked});
    }
    std::lock_guard lock(g_mutex);
    g_marks.swap(marks);
    g_marksKnown = j.on;
}

}  // namespace

void ReadSwitch(const std::wstring& dir) {
    static bool joined = false;
    if (!joined) {
        joined = true;
        tt::BookWatcher w;
        w.ext = L".talk";
        w.save = MemoryText;
        w.loaded = OnBookLoaded;
        tt::WatchBook(w);
    }
    bool present = false;
    const std::string text = switches::SwitchText(dir, kSwitch, &present);
    static std::string lastText = "?";
    static bool lastPresent = false;
    if (text != lastText || present != lastPresent) {
        lastText = text;
        lastPresent = present;
        const Switch s = ParseSwitch(text, present);
        {
            std::lock_guard lock(g_mutex);
            g_switch = s;
        }
        if (s.on) {
            if (!ingamemenu::HasPage(kPage)) ingamemenu::AddPage(kPage, Content, Row, kPageEveryMs);
            ingamemenu::KeepPlayView(kPage, s.stop);
        }
        g_on.store(s.on, std::memory_order_release);
        Log("dialogue: dialogue.txt %s: %s; %d word(s) not understood", present ? "read" : "not there", Describe(s).c_str(), s.bad);
    }
    if (g_on.load(std::memory_order_relaxed)) {
        const bool noMenu = ingamemenu::Current().mode == ingamemenu::ButtonMode::Game;
        if (g_noMenu.exchange(noMenu, std::memory_order_relaxed) != noMenu) {
            Log("dialogue: menu_button.txt %s", noMenu ? "game: the VR menu does not open, so nobody is offered" : "vr: people can be spoken to");
        }
        LookAtTales();
    }
    std::vector<std::string> lines;
    {
        std::lock_guard lock(g_linesMutex);
        lines.swap(g_lines);
    }
    for (const std::string& l : lines) Log("%s", l.c_str());
}

void NoteImage(bool gameplay, bool menu) {
    const uint64_t now = GetTickCount64();
    bool talking = g_talking.load(std::memory_order_relaxed);
    if (!g_on.load(std::memory_order_relaxed)) {
        if (talking) Finish(End::Off, now);
        ClearOffer();
        return;
    }
    uint32_t load = 0;
    if (!tt::BookReady(&load)) load = 0;
    const bool play = gameplay && !menu;
    if (load && load != g_load) {
        g_load = load;
        g_mapRead = false;
        g_mapNext = g_lookNext = g_villageNext = 0;
        g_here = 0;
        g_stands.clear();
        g_way.Forget();
        ClearOffer();
    }
    {
        std::lock_guard lock(g_mutex);
        g_session.Clock(now, play && load && (g_session.on() || !ingamemenu::Shown()));
    }
    if (talking) {
        Talk(load, play, now);
    } else {
        // A talk that a load ended (OnBookLoaded) leaves its page behind.
        const bool handed = g_handedAt && now - g_handedAt < 2000;
        if (!handed && ingamemenu::PageShown(kPage)) ingamemenu::Close("the talk is over");
        if (play && load) LookAround(load, now);
        else ClearOffer();
    }
    g_wantMarks.store(g_talking.load(std::memory_order_relaxed) || g_offerAt.load(std::memory_order_relaxed) != 0,
                      std::memory_order_relaxed);
}

bool Wanted() {
    return g_on.load(std::memory_order_relaxed) &&
           (g_offerAt.load(std::memory_order_relaxed) != 0 || g_talking.load(std::memory_order_relaxed) ||
            g_keeping.load(std::memory_order_relaxed));
}

XrOut XrTick(const XrIn& in) {
    static walkup::TalkGate gate;
    static uint64_t asked = 0, ticked = 0, textSaid = 0;
    static std::string lastText;
    XrOut out;
    const uint64_t now = GetTickCount64();
    if (in.fight) g_fightAt.store(now, std::memory_order_relaxed);
    Offer offer;
    if (Fresh(g_offerAt.load(std::memory_order_relaxed), now)) {
        std::lock_guard lock(g_offerMutex);
        offer = g_offer;
    }
    walkup::TalkIn t;
    t.who = offer.who;
    t.blocked = in.blocked;
    t.theirs = in.theirs;
    t.blade = in.blade;
    t.busy = in.busy;
    t.fight = in.fight;
    t.trigger = in.trigger;
    const walkup::TalkOut g = gate.Update(t);
    g_keeping.store(g.take, std::memory_order_relaxed);
    out.took = g.take;
    if (g.show) {
        // Four times a second, as the prompt line in the mod's words (HeadTracking.cpp VrPromptLine), whose
        // place this strip is: it goes first.
        const std::string text = PromptText(offer.role, g.sheathe);
        if (!in.stripTaken && (now - asked >= 250 || text != lastText)) {
            asked = now;
            lastText = text;
            xr::debugpanellayer::UpdateBanner(text, 700, kStripYaw, kStripPitch, xr::debugpanellayer::BannerSize::Line,
                                              xr::debugpanellayer::BannerUse::Prompt, bannerart::Kind::Notice);
        }
        if (in.gameText && in.gameText != textSaid) {
            textSaid = in.gameText;
            char b[160];
            std::snprintf(b, sizeof(b), "the game has a prompt of its own beside the %s: text %016llX (walkup.txt `text %s <id>`, "
                                        "if it is theirs); the right trigger is our talk's",
                          villages::RoleWord(offer.role), static_cast<unsigned long long>(in.gameText),
                          offer.role == Role::Smith || offer.role == Role::Trader ? "vendor" : "talk");
            Tell(b);
        }
    }
    if (g.came && !g.sheathe && now - ticked >= kTickEveryMs) {
        ticked = now;
        out.tick = true;
    }
    if (g.begin) {
        g_pressedAt.store(now, std::memory_order_relaxed);
        Tell("the right trigger at the " + std::string(villages::RoleWord(offer.role)));
    }
    return out;
}

void SetHiring(const Hiring& hiring) {
    std::lock_guard lock(g_hiringMutex);
    g_hiring = hiring;
}

namespace {

class TableRowFeature final : public feature::Feature {
public:
    std::string_view Name() const override { return "dialogue"; }
    std::wstring_view Switch() const override { return kSwitch; }
    void ReadSwitch(const feature::SwitchView& v) override {
        dialogue::ReadSwitch(v.Dir());
    }
    void OnImage(const feature::ImageCtx& c) override {
        dialogue::NoteImage(c.gameplay, c.menu);
    }
    feature::FeatureHealth Health() const override {
        feature::FeatureHealth h;
        h.active = g_talking.load(std::memory_order_relaxed);
        return h;
    }
};
TableRowFeature g_tableRow;

}  // namespace

feature::Feature& TableRow() { return g_tableRow; }

}  // namespace tsv::dialogue
