#include "game/SkillTreeGame.h"

#include <windows.h>

#include <condition_variable>
#include <deque>
#include <filesystem>
#include <mutex>
#include <thread>

#include "common/Log.h"
#include "core/SwitchFiles.h"
#include "game/ClassesGame.h"
#include "game/EquipmentGame.h"
#include "game/InGameMenuGame.h"
#include "game/ItemBannerGame.h"
#include "game/JutsuLoadoutGame.h"
#include "game/JutsuSound.h"
#include "game/Ki.h"
#include "game/Liberation.h"
#include "game/ModSaveGame.h"
#include "game/RoomMove.h"
#include "game/SkillTreeSave.h"
#include "game/SpiritCreatorGame.h"
#include "game/StoryStampGame.h"

namespace tsv::skills {
namespace {

constexpr const wchar_t* kFolder = L"TsushimaVR Skills";
constexpr const wchar_t* kExt = L".skills.json";
constexpr uint64_t kEveryMs = 1000;
constexpr uint64_t kWriteEveryMs = 3000;   // the last state's file, at most this often
constexpr uint64_t kRespecCalmMs = 10000;  // no fight for this long
// A class's starting jutsu waits for the class to have stayed this long, and as long after the game
// read a save slot (the slot's record and the slot's look come in on different threads).
constexpr uint64_t kGiftSettleMs = 3000;
// A new game's spirit start: the gift waits for its "Create your samurai" page to be shown and closed
// (the class chosen before Rise), or this long when no page comes (spirit_creator.txt off).
constexpr uint64_t kNewSaveWaitMs = 40000;

std::mutex g_mu;  // everything below
std::wstring g_dir;
Settings g_settings;
bool g_settingsRead = false;
bool g_loaded = false;  // the last state's file was looked for
State g_state;
bool g_dirty = false;  // the last state's file to write
uint64_t g_wroteAt = 0;
TamaBanner g_banner;
PageState g_page;
ki::Calm g_calmClock;
bool g_calm = true;           // no fight for kRespecCalmMs of play (the menu's time is not counted)
uint64_t g_lastFightMs = 0;  // the last moment in a fight, or the last kill (CardIsFind)
std::string g_saidWords[2];
std::string g_reopenSigns;  // the art whose Signs the page opens on next (ShowSigns), "" none
classes::Class g_giftClass = classes::Class::None;  // the class as the gift last saw it
uint64_t g_giftClassAt = 0;  // since when
uint64_t g_slotReadAt = 0;   // the game last read a save slot
bool g_saveKnown = false;    // a slot read or written, or a new game's spirit start, since the mod started
std::string g_giftSaid;      // the last gift line logged (once each)
bool g_spiritWas = false;    // storystamp::SpiritStartDone() at the last tick
uint64_t g_newSaveAt = 0;    // a new game's spirit start, until its page was shown (0 none)

// --- The files' thread ---------------------------------------------------------------------------
// The deeds come in the middle of a fight, on the game's and the XR threads: the files are written
// (a backup, a read back, two renames) on a thread of their own.

struct Job {
    std::filesystem::path path;
    std::string text;
    std::string said;  // a line once it is written ("" none)
};
std::mutex g_jobsMu;
std::condition_variable g_jobsCv;   // a job came
std::condition_variable g_jobsIdle;  // every job done
std::deque<Job> g_jobs;
bool g_writing = false;
bool g_writer = false;

void Writer() {
    std::unique_lock lock(g_jobsMu);
    for (;;) {
        g_jobsCv.wait(lock, [] { return !g_jobs.empty(); });
        const Job job = std::move(g_jobs.front());
        g_jobs.pop_front();
        g_writing = true;
        lock.unlock();
        std::string error;
        if (!WriteRecord(job.path, job.text, &error)) {
            Log("%s: the record could NOT be written (%s): %ls", kName, error.c_str(), job.path.c_str());
        } else if (!job.said.empty()) {
            Log("%s", job.said.c_str());
        }
        lock.lock();
        g_writing = false;
        if (g_jobs.empty()) g_jobsIdle.notify_all();
    }
}

void Write(const std::filesystem::path& path, const std::string& text, const std::string& said) {
    std::lock_guard lock(g_jobsMu);
    if (!g_writer) {
        g_writer = true;
        std::thread(Writer).detach();
    }
    g_jobs.push_back(Job{path, text, said});
    g_jobsCv.notify_one();
}

// Before a read: what is still to write is written (a save read just after it was written).
void WaitWritten() {
    std::unique_lock lock(g_jobsMu);
    if (!g_jobsIdle.wait_for(lock, std::chrono::seconds(2), [] { return g_jobs.empty() && !g_writing; })) {
        Log("%s: the files' thread is still writing after 2 s: reading anyway", kName);
    }
}

// --- The records ---------------------------------------------------------------------------------

// One slot's record beside the player's saves (as the loadout's and the territory book's): the mod's
// save folder when in use, else <game>\TsushimaVR Save\<id>\ (never Documents: Steam Cloud). Empty
// before the game built its save folder.
std::filesystem::path SlotPath(const std::wstring& dir, const std::string& slot) {
    const std::string stem = liberation::SlotStem(slot);  // plain ASCII
    std::wstring player = modsave::PlayerFolder();
    if (player.empty() || dir.empty() || stem.empty()) return {};
    while (!player.empty() && (player.back() == L'\\' || player.back() == L'/')) player.pop_back();
    const std::filesystem::path p(player);
    const std::filesystem::path base = modsave::ActiveWhere() == modsave::Where::Mod
                                           ? p
                                           : std::filesystem::path(dir) / modsave::kFolderName / p.filename();
    return base / kFolder / (std::wstring(stem.begin(), stem.end()) + kExt);
}

// g_mu held: "3.42 Tama; learned: hara 1, ...; spent 1".
std::string SayLocked() {
    std::string bought;
    for (const auto& [id, rank] : g_state.learned) {
        bought += (bought.empty() ? "" : ", ") + id + " " + std::to_string(rank);
    }
    RankGift gift;
    const std::string given = ClassGiftOf(g_state, &gift)
                                  ? "; the class gift: " + gift.id + " " + Roman(gift.rank) + " (" + gift.from + ")"
                                  : "";
    return TamaText(g_state.tama) + " Tama (" + TamaText(g_state.earned) + " earned, " + TamaText(Spent(g_state)) +
           " spent); learned past the start: " + (bought.empty() ? "nothing" : bought) + given;
}

// g_mu held: a state read from a file is this one now.
void TookLocked(const State& st, const std::string& from) {
    g_state = st;
    g_banner = TamaBanner{};
    std::vector<RankGift> gifts;
    for (const classes::ClassInfo& c : classes::kTable) {
        if (*c.gift) gifts.push_back({c.id, c.gift, c.giftRank});
    }
    const std::string repaired = RepairClearedGifts(&g_state, gifts);
    if (!repaired.empty()) {
        g_dirty = true;
        Log("%s: a class gift taken off earlier left %s counted as all bought: given back for what was paid; learn it "
            "again on the Skills page",
            kName, repaired.c_str());
    }
    const std::string unknown = UnknownIds(g_state);
    Log("%s: %s: %s%s", kName, from.c_str(), SayLocked().c_str(),
        unknown.empty() ? "" : ("; kept, not known to this build: " + unknown).c_str());
}

// g_mu held: each art plays at the rank learned (JutsuArts.h TreeRank).
void RanksLocked() {
    std::string said;
    bool changed = false;
    for (const Node& n : kNodes) {
        jutsu::Spell spell = jutsu::Spell::Count;
        if (n.kind != Kind::Art || n.ranks < 2 || !SpellFor(n, &spell)) continue;
        // A rank not built yet (skill_tree.txt all) plays as the last one that is.
        int rank = RankOf(g_state, g_settings, n);
        while (rank > 1 && !n.rank[rank - 1].built) --rank;
        changed = jutsu::TreeRank(spell).exchange(rank, std::memory_order_relaxed) != rank || changed;
        if (rank > 1) said += (said.empty() ? "" : ", ") + std::string(n.id) + " " + Roman(rank);
    }
    if (changed) Log("%s: the arts play at: %s", kName, said.empty() ? "rank I, all" : (said + "; the rest rank I").c_str());
}

SlotWord WordLocked() {
    RanksLocked();  // what the loadout is told goes with what the arts play at
    SlotWord w;
    w.extraSlots = ExtraSlots(g_state, g_settings);
    w.notLearned = NotLearned(g_state, g_settings);
    return w;
}

// --- The page (ingamemenu::AddPage) --------------------------------------------------------------

PageIn PageInput(const jutsu::loadout::Snap& snap, const State* st) {
    PageIn in;
    in.state = st;
    in.loadoutOn = snap.in.settings.on;
    in.slots = snap.in.settings.slots;
    in.equipped = snap.loadout.equipped;
    in.found = snap.loadout.found;
    in.unit = snap.in.unit;
    in.book = snap.loadout.book;  // the player's own sign chains (JutsuSigns.h)
    {
        jutsu::Spell s = jutsu::Spell::Count;
        jutsu::signs::Way w = jutsu::signs::Way::Clap;
        if (jutsu::signs::ArmedNow(GetTickCount64(), &s, &w)) {
            in.recording = s;
            in.recordingWay = w;
        }
    }
    for (int i = 0; i < jutsu::kSpells; ++i) {
        const jutsu::loadout::SpellNow& now = snap.in.spells[i];
        in.spells[i] = now;
        // The signs as they are now (JutsuArts.h ActiveTips), and the old spell's words while that one
        // stands in for the art (JutsuLoadoutGame.cpp PageInput).
        const char* id = jutsu::SpellId(static_cast<jutsu::Spell>(i));
        in.tips[i] = now.fromBook ? now.seal
                     : snap.in.tips ? jutsu::loadout::TipWords(id, *snap.in.tips)
                                    : jutsu::loadout::TipWords(id);
        if (now.name) {
            in.old[i] = Face{now.name, now.kanji ? now.kanji : "", now.button ? now.button : "", now.says ? now.says : ""};
        }
    }
    return in;
}

ingamemenu::PageContent Content() {
    const bool open = ingamemenu::CurrentAsk() == ingamemenu::Ask::Open;
    {
        std::lock_guard lock(g_mu);
        if (open) g_page = PageState{};
        if (open && !g_reopenSigns.empty()) {  // a chain just recorded: back on the art's Signs
            g_page.view = View::Signs;
            g_page.node = g_reopenSigns;
            g_reopenSigns.clear();
        }
        if (!g_settings.on) {
            if (open) Log("%s: skill_tree.txt off: the Jutsu page as before", kName);
        }
    }
    const jutsu::loadout::Snap snap = jutsu::loadout::Snapshot();
    State st;
    PageState page;
    Settings settings;
    bool calm = true;
    {
        std::lock_guard lock(g_mu);
        st = g_state;
        page = g_page;
        settings = g_settings;
        calm = g_calm;
    }
    if (!settings.on) return jutsu::loadout::OldPage();
    PageIn in = PageInput(snap, &st);
    in.settings = settings;
    in.calm = calm;
    return Build(page, in);
}

// Learn a rank: paid, the chime, the panel's confirmation. `*word` for the loadout (Kuji's slot).
bool LearnLocked(const std::string& id, std::string* status, SlotWord* word) {
    const Offer o = Learn(&g_state, g_settings, id);
    const Node* n = NodeOf(id);
    if (o.why != Why::Ok || !n) {
        *status = n ? WhyLine(o, *n) : "";
        Log("%s: %s %s NOT learned: %s (%s)", kName, id.c_str(), Roman(o.rank), WhyName(o.why), SayLocked().c_str());
        return false;
    }
    g_dirty = true;
    const std::string name = std::string(n->name) + (o.rank > 1 ? std::string(" ") + Roman(o.rank) : "");
    const RankInfo& r = n->rank[o.rank - 1];
    const std::string words = *r.sneak ? "; sneak.txt " + WordsText(r.sneak) : *r.ki ? "; ki.txt " + WordsText(r.ki) : "";
    Log("%s: LEARNED %s %s for %.0f Tama%s; %s", kName, n->id, Roman(o.rank), o.cost, words.c_str(), SayLocked().c_str());
    *status = name + " learned.";
    ingamemenu::Confirm("Learned: " + name);
    *word = WordLocked();
    return true;
}

bool Row(const std::string& id, std::string* status) {
    {
        std::unique_lock lock(g_mu);
        if (!g_settings.on) {
            lock.unlock();
            return jutsu::loadout::OldPageRow(id, status);
        }
    }
    const RowAsk a = ParseRow(id);
    using W = RowAsk::What;
    if (a.what == W::Reset) {
        // The art's own signs (JutsuSigns.h, docs/JUTSU-SIGNS.md).
        const Node* n = NodeOf(a.id);
        jutsu::Spell spell = jutsu::Spell::Count;
        if (!n || !SpellFor(*n, &spell) || !jutsu::signs::Editable(spell)) return false;
        jutsu::loadout::ResetSigns(spell);
        *status = std::string(n->name) + ": the shipped signs again.";
        return true;
    }
    if (a.what == W::Seal) {  // the picker opens (Go), never for an art of two hands only
        const Node* n = NodeOf(a.id);
        jutsu::Spell spell = jutsu::Spell::Count;
        if (!n || !SpellFor(*n, &spell) || jutsu::signs::TwoHandsOnly(spell)) return false;
    }
    if (a.what == W::Dir || a.what == W::Tip || a.what == W::Clear) {
        // The picker (SkillTree.h View::Pick): the sign picked is stored as the art's (JutsuSigns.h Record: a
        // first sign another equipped art has, or the Guide's, is refused and said), then the next sign.
        namespace sg = jutsu::signs;
        PageState page;
        {
            std::lock_guard lock(g_mu);
            page = g_page;
        }
        const Node* n = NodeOf(page.node);
        jutsu::Spell spell = jutsu::Spell::Count;
        if (page.view != View::Pick || !n || !SpellFor(*n, &spell) || !sg::Editable(spell)) return false;
        const sg::Way way = page.way == 0 ? sg::Way::Clap : sg::Way::Seal;
        const jutsu::loadout::Snap snap = jutsu::loadout::Snapshot();
        const std::string chain = sg::ChainOf(snap.loadout.book, spell, way);
        std::string made;
        if (a.what == W::Clear) {
            made = sg::ChainBefore(chain, page.level);
        } else if (way == sg::Way::Clap) {
            made = sg::ChainWith(chain, page.level, sg::PickSign(page.hand, a.id == "forward"));
        } else {
            made = sg::ChainWith(chain, page.level, a.id);
        }
        std::string say;
        const sg::Took took = jutsu::loadout::Recorded(spell, way, made, &say);
        const bool kept = took == sg::Took::Kept || took == sg::Took::Same;
        Log("jutsu signs: the Jutsu page's picker: %s's %s sign %d -> \"%s\": %s", n->id, sg::WayId(way), page.level,
            made.c_str(), sg::TookName(took));
        if (kept) {
            jutsusound::Learned();
        } else {
            jutsusound::Fizzle();
        }
        *status = std::string(n->name) + ": " + say + ".";
        std::lock_guard lock(g_mu);
        if (!kept) {
            g_page.hand = 0;  // the same sign again, another pick
            return true;
        }
        PageIn in = PageInput(snap, &g_state);
        in.settings = g_settings;
        return Go(&g_page, a, in);
    }
    if (a.what == W::Equip || a.what == W::Unequip) {
        const Node* n = NodeOf(a.id);
        jutsu::Spell spell = jutsu::Spell::Count;
        if (!n || !SpellFor(*n, &spell)) return false;
        const bool on = a.what == W::Equip;
        if (on && (!MayCast(spell) || !ArtOf(*n))) return false;  // its button is not shown then
        const jutsu::loadout::Change c = jutsu::loadout::Set(spell, on, "the Jutsu page");
        const bool ok = c == jutsu::loadout::Change::Equipped || c == jutsu::loadout::Change::TakenOff;
        const PageIn now = PageInput(jutsu::loadout::Snapshot(), nullptr);
        *status = ok ? NameNow(*n, now) + (on ? " equipped." : " unequipped.")
                     : std::string("Not changed: ") + jutsu::loadout::ChangeName(c) + ".";
        return ok;
    }
    if (a.what == W::Replace) {
        std::string into;
        {
            std::lock_guard lock(g_mu);
            if (g_page.view != View::Replace) return false;
            into = g_page.node;
        }
        const Node* out = NodeOf(a.id);
        const Node* n = NodeOf(into);
        jutsu::Spell gives = jutsu::Spell::Count, takes = jutsu::Spell::Count;
        if (!out || !n || !SpellFor(*out, &gives) || !SpellFor(*n, &takes) || !MayCast(takes)) return false;
        const jutsu::loadout::Change c = jutsu::loadout::Replace(gives, takes, "the Jutsu page");
        const bool ok = c == jutsu::loadout::Change::Equipped;
        const PageIn now = PageInput(jutsu::loadout::Snapshot(), nullptr);
        *status = ok ? NameNow(*n, now) + " equipped, " + NameNow(*out, now) + " off."
                     : std::string("Not changed: ") + jutsu::loadout::ChangeName(c) + ".";
        if (ok) {
            std::lock_guard lock(g_mu);
            g_page.view = View::Node;  // the art, equipped now
            g_page.page = 0;
        }
        return ok;
    }
    if (a.what == W::Learn) {
        SlotWord word;
        {
            std::lock_guard lock(g_mu);
            if (!LearnLocked(a.id, status, &word)) return false;
        }
        jutsusound::Learned();
        jutsu::loadout::FollowTree(word.extraSlots, word.notLearned, "learned");
        return true;
    }
    if (a.what == W::Confirm) {
        SlotWord word;
        {
            std::lock_guard lock(g_mu);
            std::string why;
            if (!CanRespec(g_state, g_settings, g_calm, &why)) {
                *status = "Not now: " + why + ".";
                Log("%s: respec REFUSED: %s", kName, why.c_str());
                return false;
            }
            const double back = Respec(&g_state);
            g_dirty = true;
            g_page = PageState{};
            Log("%s: RESPEC: %.0f Tama back; %s", kName, back, SayLocked().c_str());
            char b[64];
            std::snprintf(b, sizeof(b), "%.0f Tama back.", back);
            *status = b;
            word = WordLocked();
        }
        jutsu::loadout::FollowTree(word.extraSlots, word.notLearned, "a respec");
        return true;
    }
    // A move in the page.
    const jutsu::loadout::Snap snap = jutsu::loadout::Snapshot();
    std::lock_guard lock(g_mu);
    PageIn in = PageInput(snap, &g_state);
    in.settings = g_settings;
    return Go(&g_page, a, in);
}

// --- The deeds -----------------------------------------------------------------------------------

void EarnLocked(Deed d, const char* what) {
    if (!g_loaded) return;  // before the record is read: it would be lost
    const double added = Gain(&g_state, g_settings, d);
    g_dirty = true;
    if (g_settings.on && g_settings.banner) g_banner.Note(added, DeedName(d), g_state.tama);
    Log("%s: +%.2f Tama (%s%s%s): %.2f", kName, added, DeedName(d), what && *what ? ": " : "", what ? what : "",
        g_state.tama);
}

// The territory book (Territory.h): a camp, a fortress or a village freed, a raid beaten. The
// game's thread. A book read from a file moves nothing, so a load never earns.
void OnMove(const territory::Change& c) {
    territory::Place p;
    Deed d = Deed::Count;
    if (!territory::Global().Get(c.id, &p) || !DeedOfMove(c, p.kind, &d)) return;
    Earn(d, (p.name + ", " + c.why).c_str());
}

std::string Words(File f, const std::string& text) {
    std::lock_guard lock(g_mu);
    std::string kept;
    const std::string words = TreeWords(g_state, g_settings, f, text, &kept);
    const int i = static_cast<int>(f);
    const std::string say = WordsText(words.c_str()) + (kept.empty() ? "" : "; left to the player's file: " + kept);
    if (say != g_saidWords[i]) {
        g_saidWords[i] = say;
        Log("%s: the learned skills set in %s: %s", kName, f == File::Sneak ? "sneak.txt" : "ki.txt",
            say.empty() ? "nothing" : say.c_str());
    }
    return words;
}

// The class's starting jutsu (Classes.h ClassInfo::gift, SkillTree.h GiveClassGift): given once a save,
// free, the first time the class is walked with the menu closed. `*equip` the art to put on the
// loadout (a free slot), `*word` the loadout's word, `*banner` what to show; true when given.
bool ClassGiftLocked(classes::Class cls, jutsu::Spell* equip, SlotWord* word, std::string* banner) {
    const classes::ClassInfo& info = classes::InfoOf(cls);
    if (cls == classes::Class::None || !*info.gift) return false;
    RankGift before;
    const GiftHow how = GiveClassGift(&g_state, g_settings, info.id, info.gift, info.giftRank, &before);
    const std::string say = std::string(info.id) + "|" + GiftHowName(how) + "|" + before.from + before.id;
    const bool news = say != g_giftSaid;
    g_giftSaid = say;
    if (how != GiftHow::Given) {
        if (news) {
            Log("%s: %s's starting jutsu %s %s NOT given: %s%s", kName, info.name, info.gift, Roman(info.giftRank),
                GiftHowName(how),
                how == GiftHow::Already
                    ? (" (" + before.from + ": " + before.id + " " + Roman(before.rank) + "); switching classes gives no more")
                          .c_str()
                    : "");
        }
        return false;
    }
    g_dirty = true;
    Log("%s: CLASS GIFT: %s's starting jutsu %s (%s %s) learned free, no Tama spent, once a save; %s", kName, info.name,
        info.giftName, info.gift, Roman(info.giftRank), SayLocked().c_str());
    const Node* n = NodeOf(info.gift);
    if (!n || !SpellFor(*n, equip)) *equip = jutsu::Spell::Count;
    *word = WordLocked();
    *banner = std::string("Starting jutsu: ") + info.giftName;
    return true;
}

}  // namespace

void Tick(const std::wstring& dir) {
    static uint64_t last = 0;
    const uint64_t now = GetTickCount64();
    if (last && now - last < kEveryMs) return;
    last = now;

    static bool once = false;
    if (!once) {
        once = true;
        territory::Global().Listen(OnMove);
        ingamemenu::AddPage(ingamemenu::kPageSkills, Content, Row);
    }

    bool there = false;
    const std::string text = switches::SwitchText(dir, kSwitchFile, &there);
    static std::string seen;
    const std::string key = (there ? "1" : "0") + text;
    const bool fight = roommove::InFight();
    const bool menu = ingamemenu::Shown();
    const classes::Class cls = classes::Now();
    const bool spiritDone = storystamp::SpiritStartDone();
    const bool play = spiritcreator::PlayUp(), feedSeen = equipment::SlotFeedNow().hooked;

    bool follow = false;
    SlotWord word;
    std::string banner;
    bool gift = false;
    jutsu::Spell giftSpell = jutsu::Spell::Count;
    SlotWord giftWord;
    std::string giftBanner;
    {
        std::lock_guard lock(g_mu);
        g_dir = dir;
        if (!g_settingsRead || key != seen) {
            seen = key;
            g_settingsRead = true;
            g_settings = ParseSettings(there, text);
            Log("%s: skill_tree.txt %s: %s%s%s", kName, there ? "read" : "not there",
                g_settings.on ? (g_settings.all ? "ON, everything learned (all)" : "ON")
                              : "OFF (every art is the player's; the Jutsu page is the Jutsu page as before)",
                g_settings.rate != 1.0 ? (", every gain x" + TamaText(g_settings.rate)).c_str() : "",
                g_settings.unknown ? (", " + std::to_string(g_settings.unknown) + " word(s) not understood, the first \"" +
                                      g_settings.firstBad + "\"").c_str()
                                   : "");
            follow = true;
        }
        if (!g_loaded) {
            g_loaded = true;
            State st;
            std::string error;
            const ReadHow how = ReadRecord(std::filesystem::path(dir) / kSaveFile, &st, &error);
            if (how == ReadHow::Damaged || how == ReadHow::Backup) {
                Log("%s: tsushimavr_skills.json is DAMAGED (%s): set aside as .bad", kName,
                    error.empty() ? "gone" : error.c_str());
            }
            if (FirstRun(&st, g_settings)) g_dirty = true;
            TookLocked(st, std::string("the last state (tsushimavr_skills.json: ") + ReadHowName(how) + ")");
            const Counts c = CountsOf(g_state, g_settings);
            Log("%s: %d of %d arts, %d of %d upgrades, %d of %d skills; the arts known: %s", kName, c.arts, c.artsOf,
                c.upgrades, c.upgradesOf, c.skills, c.skillsOf,
                LearnedText(g_state, g_settings, Kind::Art).c_str());
            follow = true;
        }
        // The fight's clock, in play time: the menu stops the game, so the time in it is no calm.
        if (fight) g_lastFightMs = now;
        static uint64_t playMs = 0;
        if (!menu) {
            playMs += kEveryMs;
            g_calm = g_calmClock.Update(playMs, fight, kRespecCalmMs);
        }
        if (g_dirty && (!g_wroteAt || now - g_wroteAt >= kWriteEveryMs)) {
            g_dirty = false;
            g_wroteAt = now;
            Write(std::filesystem::path(dir) / kSaveFile, ToJson(g_state), "");
        }
        if (!menu) g_banner.Due(now, fight, g_state.tama, &banner);
        // A new game's spirit start: the state is still the last save's (a new game reads no record), so the
        // class gift carried from it is taken off; this save's own comes with the class chosen before Rise.
        if (spiritDone && !g_spiritWas && g_loaded) {
            double back = 0.0;
            const std::string gone = ClearClassGift(&g_state, &back);
            g_newSaveAt = now;
            g_saveKnown = true;
            g_giftSaid.clear();
            Log("%s: the spirit start (a new game): %s; this save's class gift waits for its samurai page", kName,
                gone.empty() ? "no class gift carried"
                             : ("the class gift carried from the last save taken off: " + gone +
                                (back > 0.0 ? "; the rank bought over it given back: " + TamaText(back) + " Tama" : std::string()))
                                   .c_str());
            if (!gone.empty()) {
                g_dirty = true;
                follow = true;
            }
        }
        g_spiritWas = spiritDone;
        if (g_newSaveAt && (menu || now - g_newSaveAt >= kNewSaveWaitMs)) g_newSaveAt = 0;
        if (follow) word = WordLocked();
        // The class's starting jutsu: once the class has stayed, with the menu closed (a Rise at the
        // spirit start, the Samurai page closed), not just after a save was read.
        if (cls != g_giftClass) {
            g_giftClass = cls;
            g_giftClassAt = now;
        }
        if (g_loaded && GiftMoment(g_saveKnown, feedSeen, play) && cls != classes::Class::None && !menu && !g_newSaveAt && now - g_giftClassAt >= kGiftSettleMs &&
            (!g_slotReadAt || now - g_slotReadAt >= kGiftSettleMs)) {
            gift = ClassGiftLocked(cls, &giftSpell, &giftWord, &giftBanner);
        }
    }
    if (follow) jutsu::loadout::FollowTree(word.extraSlots, word.notLearned, "skill_tree.txt");
    if (gift) {
        jutsu::loadout::FollowTree(giftWord.extraSlots, giftWord.notLearned, "the class's starting jutsu");
        if (giftSpell != jutsu::Spell::Count) {
            const jutsu::loadout::Change c = jutsu::loadout::Set(giftSpell, true, "the class's starting jutsu");
            if (c == jutsu::loadout::Change::Full) {
                Log("%s: the class's starting jutsu %s: no free slot on the loadout: equip it on the Skills page", kName,
                    jutsu::SpellId(giftSpell));
            }
        }
        jutsusound::Learned();
        itembanner::Show(giftBanner, "");
    }
    if (!banner.empty()) {
        Log("%s: banner: %s", kName, banner.c_str());
        itembanner::Show(banner, "");
    }
}

SlotWord OnSlotRead(const std::string& slot) {
    WaitWritten();
    std::lock_guard lock(g_mu);
    g_saveKnown = true;
    g_slotReadAt = GetTickCount64();  // the class's starting jutsu waits for the slot's look too
    g_giftSaid.clear();               // and is said again for this save
    const std::filesystem::path path = SlotPath(g_dir, slot);
    State st;
    std::string error;
    const ReadHow how = path.empty() ? ReadHow::None : ReadRecord(path, &st, &error);
    if (how == ReadHow::Whole || how == ReadHow::Backup) {
        if (how == ReadHow::Backup) {
            Log("%s: the record of %s is DAMAGED (%s): set aside as .bad, its backup read", kName, slot.c_str(),
                error.empty() ? "gone" : error.c_str());
        }
        TookLocked(st, "the game read " + slot + ": its record " + ReadHowName(how));
        g_dirty = true;  // the last state follows the save in play
    } else {
        Log("%s: the game read %s: %s%s%s: the last state is kept: %s", kName, slot.c_str(), ReadHowName(how),
            error.empty() ? "" : ": ", error.c_str(), SayLocked().c_str());
    }
    return WordLocked();
}

void OnSlotWrite(const std::string& slot) {
    std::lock_guard lock(g_mu);
    const std::filesystem::path path = SlotPath(g_dir, slot);
    g_saveKnown = true;
    if (path.empty() || !g_loaded) return;
    Write(path, ToJson(g_state), std::string(kName) + ": saved with the game's " + slot + ": " + SayLocked());
}

void Earn(Deed d, const char* what) {
    std::lock_guard lock(g_mu);
    EarnLocked(d, what);
}

void EarnKill(const char* how, bool elite, const char* what) {
    std::lock_guard lock(g_mu);
    g_lastFightMs = GetTickCount64();
    EarnLocked(KillDeed(how), what);
    if (elite) EarnLocked(Deed::Elite, what);
}

void EarnCard(const char* screen) {
    std::lock_guard lock(g_mu);
    const uint64_t now = GetTickCount64();
    if (CardIsFind(now, g_lastFightMs)) {
        EarnLocked(Deed::Reward, screen);
    } else {
        Log("%s: the card %s is a fight's own reward, not a find (the fight or the last kill %.1f s ago): no Tama", kName,
            screen, static_cast<double>(now - g_lastFightMs) / 1000.0);
    }
}

int Rank(const char* id) {
    std::lock_guard lock(g_mu);
    return id ? RankOf(g_state, g_settings, std::string(id)) : 0;
}

classes::GiftNow ClassGiftNow(classes::Class cls) {
    std::lock_guard lock(g_mu);
    classes::GiftNow g;
    g.tree = g_settings.on && !g_settings.all;
    RankGift before;
    if (ClassGiftOf(g_state, &before)) g.givenTo = before.from;
    const classes::ClassInfo& info = classes::InfoOf(cls);
    g.owned = *info.gift && RankOf(g_state, g_settings, std::string(info.gift)) >= info.giftRank;
    return g;
}

bool MayCast(jutsu::Spell spell) {
    std::lock_guard lock(g_mu);
    return SpellLearned(g_state, g_settings, spell);
}

// The tree's words, then the class's (Classes.h, docs/CLASSES.md: each a number so far times the class's
// factor, so it comes after the tree's and scales them).
std::string SneakWords(const std::string& sneakText) {
    const std::string tree = Words(File::Sneak, sneakText);
    return tree + classes::SneakWords(sneakText + "\n" + tree);
}

void ShowSigns(jutsu::Spell spell) {
    const Node* n = NodeOfSpell(spell);
    if (!n) return;
    {
        std::lock_guard lock(g_mu);
        g_reopenSigns = n->id;
    }
    ingamemenu::OpenPage(ingamemenu::kPageSkills, "a jutsu's signs recorded");
}

std::string KiWords(const std::string& kiText) {
    const std::string tree = Words(File::Ki, kiText);
    return tree + classes::KiWords(kiText + "\n" + tree);
}

}  // namespace tsv::skills
