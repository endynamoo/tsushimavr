#include "game/SamuraiCreatorGame.h"

#include <windows.h>

#include <atomic>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <mutex>
#include <string>
#include <vector>

#include <safetyhook.hpp>

#include "common/Log.h"
#include "core/SwitchFiles.h"
#include "debug/DebugTools.h"
#include "feature/Feature.h"
#include "game/BodyBridge.h"
#include "game/CutsceneSkipGame.h"
#include "game/EquipmentGame.h"
#include "game/GameSound.h"
#include "game/Gear.h"
#include "game/HeadwearGame.h"
#include "game/HeroineVoice.h"
#include "game/HeroVoiceGame.h"
#include "game/InGameMenuGame.h"
#include "game/AppearanceGame.h"
#include "game/ClassesGame.h"
#include "game/MainMenu.h"
#include "game/MainMenuGame.h"
#include "game/PlaceJinGame.h"
#include "game/RealHit.h"
#include "game/RigMapGame.h"
#include "game/SamuraiArt.h"
#include "game/SamuraiCreator.h"
#include "game/SkillTreeGame.h"
#include "game/SpiritCreatorGame.h"
#include "xr/HeadTracking.h"

namespace tsv::creator {
namespace {

constexpr const char* kName = "creator";

// --- The control thread's and the menu's (g_mu) ---------------------------------------------------
std::mutex g_mu;
Config g_config;           // creator.txt
bool g_read = false;       // creator.txt read once
std::string g_configText;  // as last read ("\x01": no file)
std::wstring g_dir;        // the game folder
Saved g_saved;             // tsushimavr_look.json
bool g_loaded = false;     // the save read (or found missing)
bool g_pageAdded = false;
std::atomic<bool> g_soundHooked{false};
// The look's file, written outside g_mu (the game's thread and the camera never wait on a disk).
std::mutex g_fileMu;
bool g_savePending = false;  // g_mu
std::string g_saveText, g_saveWhy;  // g_mu
// creator.txt's preview, for the camera hook without g_mu.
std::atomic<bool> g_previewEnabled{false};
std::atomic<float> g_previewDistance{220.0f}, g_previewSide{40.0f}, g_previewOrbit{35.0f};
// The VR menu's near stop (PreviewTime): stepped up to Mushin's 0.1 once, if the game's camera
// did not pose at the near stop (the control thread's).
bool g_timeStepped = false;
float g_keepAsked = -1.0f;        // the last KeepPlayView asked (the control thread's)
uint64_t g_pageShownSince = 0;    // the control thread's: the page seen shown since (0: not)
std::atomic<uint64_t> g_cameraCall{0};  // PreviewView's last call (the camera posed in VR play)
std::atomic<bool> g_flickReset{false};  // the page opened: a stick already pushed is not a step
uint32_t g_reads = 0, g_writes = 0;  // the slot feed's counts handled
bool g_feedSeen = false;

// What the game's thread takes (a new plan when g_planVersion moves).
std::atomic<uint32_t> g_planVersion{1};
std::vector<GroupWant> g_plan;  // g_mu
std::atomic<uint32_t> g_sound{0};  // hero_outfit's forced value (0 the game's)
std::atomic<int> g_archetype{-1};  // hero_legends_archetype's (-1 the game's), `sounds test` only
// The voice (HeroVoice.h): the class voice's option and creator.txt's `voice`, handed to
// herovoice::Set outside g_mu (ApplyVoice: its first call puts the line resolver's hook in).
std::atomic<int> g_voiceOption{0};
std::atomic<int> g_voiceScope{static_cast<int>(herovoice::Scope::Off)};
std::atomic<int> g_grunts{static_cast<int>(herogrunts::Mode::On)};  // creator.txt `grunts` (HeroGrunts.h)
std::atomic<int> g_classSounds{0};  // creator.txt `classsounds` (ClassSounds.h Mode, development)
// The options not on the hero's model (Click skips them), read once a model on the game's thread.
std::mutex g_missingMu;
Missing g_missingOptions;  // g_missingMu

// What the page shows of the game's side.
std::atomic<int> g_shown{0}, g_hidden{0}, g_missing{0};
std::atomic<bool> g_faulted{false};
std::atomic<bool> g_previewOn{false};
bool g_headView = false;                 // g_mu: the page's Head view is shown
bool g_classFocus = false;               // g_mu: the Class row was the last clicked (its lines shown)
std::atomic<bool> g_heroineWorn{false};  // the heroine's model is the hero's now (her face a group of it)
std::atomic<bool> g_wornKnown{false};    // a model has been read in this run (g_heroineWorn says which)
std::atomic<bool> g_heroineWanted{false};  // the Body row's Woman, or creator.txt `body heroine`
std::atomic<uintptr_t> g_wornPawn{0};      // the hero object whose model g_heroineWorn describes
std::atomic<bool> g_bodyLive{false};       // creator.txt `body_live` (the body bridge, BodyBridge.h)
std::atomic<uint32_t> g_bodyClicks{0};     // Body row clicks, counted after g_heroineWanted is set
// The bridge's state for the page and the spirit start (BodyBridge.h Status, packed; the game's thread
// writes it): phase, wait, fail and closing, a byte each.
std::atomic<uint32_t> g_bridgeStatus{0};
std::atomic<bool> g_bridgeBusy{false};
void HookPick();  // the game's model pick (below)

std::string ReadAll(const std::wstring& path, bool* there) {
    std::ifstream file(path, std::ios::binary);
    if (there) *there = static_cast<bool>(file);
    return file ? std::string(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()) : std::string();
}

// Under g_mu: the plan and the sound from the look now.
void Replan() {
    g_plan = Plan(g_saved.current, g_config);
    g_sound.store(SoundValue(g_saved.current, g_config));
    g_archetype.store(ArchetypeValue(g_saved.current, g_config));
    g_voiceOption.store(VoiceOption(g_saved.current, g_config));
    g_voiceScope.store(static_cast<int>(VoiceScope(g_config)));
    g_grunts.store(static_cast<int>(GruntsMode(g_config)));
    g_classSounds.store(ClassSoundsMode(g_config));
    g_planVersion.fetch_add(1, std::memory_order_relaxed);
    classes::Set(ClassOf(g_saved.current));  // the class follows the look (Classes.h): logged when it changes
}

// Under g_mu: the body the game's next model pick gives (the Body row's choice, else creator.txt's
// `body`), logged when it changes. True when it is hers (the pick's hook then goes in).
bool UpdateWantedLocked(const char* why) {
    const bool her = g_config.on && WantsHer(g_saved.current, g_config.heroine);
    if (g_heroineWanted.exchange(her) != her) {
        Log("%s: BODY CHOSEN (%s): %s (the %s); the game gives it at its next model pick (the body bridge's own "
            "load, a death or a loaded save), with that body's look and voice",
            kName, why, BodyLabel(her), g_saved.current.want.empty() ? "creator.txt `body`" : "Body row");
    }
    return her;
}

// Not under g_mu: the voice to the line resolver's hook (it logs only a change).
void ApplyVoice() {
    herovoice::Set(g_voiceOption.load(), static_cast<herovoice::Scope>(g_voiceScope.load()));
    herogrunts::Set(static_cast<herogrunts::Mode>(g_grunts.load()), g_voiceOption.load());
    herogrunts::SetClassSounds(g_classSounds.load(), g_voiceOption.load());  // ClassSounds.h
}

// Under g_mu: the file's text to write (FlushSave writes it, outside g_mu).
void SaveLocked(const char* why) {
    if (g_dir.empty()) return;
    g_saveText = ToJson(g_saved);
    g_saveWhy = std::string(why) + ": " + Describe(g_saved.current) + "; " + std::to_string(g_saved.slots.size()) +
                " slot record(s)";
    g_savePending = true;
}

// Not under g_mu: the text SaveLocked left, written.
void FlushSave() {
    std::lock_guard file(g_fileMu);
    std::string text, why;
    std::wstring dir;
    {
        std::lock_guard lock(g_mu);
        if (!g_savePending) return;
        g_savePending = false;
        text.swap(g_saveText);
        why.swap(g_saveWhy);
        dir = g_dir;
    }
    std::string error;
    const std::wstring path = dir + std::wstring(kSaveName, kSaveName + std::strlen(kSaveName));
    if (gear::WriteAtomic(std::filesystem::path(path), text, &error)) {
        Log("%s: saved %s (%s)", kName, kSaveName, why.c_str());
    } else {
        Log("%s: saving %s FAILED (%s): %s", kName, kSaveName, why.c_str(), error.c_str());
    }
}

// Under g_mu: the body worn's own look, voice included, brought back (HeroineLooks.h MoveToBody), once
// the game's thread has read a model in this run (before that the saved body stays). The other
// body's is kept in the save beside it, so a start or a swap loses nothing. Nothing of the look
// changes at the click: it all follows the body, or the body did not come and nothing did. True when
// it changed (the caller flushes the save and the voice outside g_mu).
bool SyncBodyLocked(const char* why) {
    if (!g_wornKnown.load(std::memory_order_relaxed)) return false;
    const heroine::Body worn =
        g_heroineWorn.load(std::memory_order_relaxed) ? heroine::Body::Heroine : heroine::Body::Hero;
    const Look before = g_saved.current;
    bool known = false;
    if (!heroine::MoveToBody(&g_saved, worn, classes::On() && classes::SettingsNow().look, &known)) return false;
    const int sounds = g_saved.current.at(creator::Row::Sounds);
    Log("%s: BODY CHANGE (%s): the %s worn, %s: %s; the voice %s (`%s`); kept for the other body: %s", kName, why,
        worn == heroine::Body::Heroine ? "Woman" : "Man",
        known ? "its own look brought back" : "its first look made from the other's, each row by its key",
        Describe(g_saved.current).c_str(), PickedOption(g_saved.current, creator::Row::Sounds).label,
        sounds >= 0 && sounds < herovoice::kClassCount ? herovoice::kClassSpeakers[sounds] : "?", Describe(before).c_str());
    Replan();
    SaveLocked("the body changed");
    return true;
}

// Under g_mu: tsushimavr_look.json, once.
void LoadLocked() {
    if (g_loaded || g_dir.empty()) return;
    g_loaded = true;
    const std::wstring path = g_dir + std::wstring(kSaveName, kSaveName + std::strlen(kSaveName));
    bool there = false;
    const std::string text = ReadAll(path, &there);
    if (!there) {
        Log("%s: no %s yet: the game's own look until one is chosen", kName, kSaveName);
        return;
    }
    std::string error;
    int skipped = 0;
    if (!FromJson(text, &g_saved, &error, &skipped)) {
        std::error_code ec;
        std::filesystem::rename(path, path + L".bad", ec);
        g_saved = Saved{};
        Log("%s: %s is BROKEN (%s): set aside as %s.bad%s; the game's own look", kName, kSaveName, error.c_str(),
            kSaveName, ec ? " (the rename failed)" : "");
        return;
    }
    Log("%s: %s read: %s; %zu slot record(s)%s", kName, kSaveName, Describe(g_saved.current).c_str(),
        g_saved.slots.size(), skipped ? "; some options not known: the game's own there" : "");
}

// Under g_mu: the game's slot reads and writes since the last look (EquipmentGame's NxSave hooks).
void FollowSlotsLocked() {
    const equipment::SlotFeed feed = equipment::SlotFeedNow();
    if (!feed.hooked) return;
    if (!g_feedSeen) {
        g_feedSeen = true;
        g_reads = feed.reads;
        g_writes = feed.writes;
        // The slot read before the creator was first read (the boot's load): its look now.
        if (feed.reads > 0 && !feed.lastRead.empty()) {
            bool found = false;
            if (SlotRead(&g_saved, feed.lastRead, &found)) {
                Log("%s: the game loaded %s: its look (%s)", kName, feed.lastRead.c_str(), Describe(g_saved.current).c_str());
                Replan();
            }
        }
        return;
    }
    if (feed.reads != g_reads) {
        g_reads = feed.reads;
        bool found = false;
        const bool changed = SlotRead(&g_saved, feed.lastRead, &found);
        Log("%s: the game loaded %s: %s", kName, feed.lastRead.c_str(),
            !found     ? "no look kept with it: the look stays"
            : changed ? "its look brought back"
                      : "its look is the one worn");
        if (changed) {
            Replan();
            SaveLocked("a load");
        }
    }
    if (feed.writes != g_writes) {
        g_writes = feed.writes;
        if (SlotWritten(&g_saved, feed.lastWritten)) SaveLocked(("the game saved " + feed.lastWritten).c_str());
    }
}

// The page's line for the body change ("" when the bridge has nothing to say).
std::string BridgeLine() {
    const uint32_t packed = g_bridgeStatus.load(std::memory_order_relaxed);
    bodybridge::Status s;
    s.phase = static_cast<bodybridge::Phase>(packed & 0xFF);
    s.wait = static_cast<bodybridge::Wait>(packed >> 8 & 0xFF);
    s.fail = static_cast<bodybridge::Fail>(packed >> 16 & 0xFF);
    s.closing = (packed >> 24) != 0;
    // Off or idle: the page's own rule (the choice against the body worn).
    if (s.phase == bodybridge::Phase::Off || s.phase == bodybridge::Phase::Idle) return std::string();
    return bodybridge::StatusLine(g_heroineWanted.load(std::memory_order_relaxed), s);
}

ingamemenu::PageContent Content() {
    // The class's starting jutsu as the skill tree has it (its lock never with this one held).
    classes::Class cls = classes::Class::None;
    {
        std::lock_guard lock(g_mu);
        cls = ClassOf(g_saved.current);
    }
    const classes::GiftNow gift = classes::On() ? skills::ClassGiftNow(cls) : classes::GiftNow{};
    std::lock_guard lock(g_mu);
    PageState s;
    s.previewOn = g_previewOn.load(std::memory_order_relaxed);
    s.shown = g_shown.load(std::memory_order_relaxed);
    s.hidden = g_hidden.load(std::memory_order_relaxed);
    s.missing = g_missing.load(std::memory_order_relaxed);
    s.faulted = g_faulted.load(std::memory_order_relaxed);
    s.soundSeen = gamesound::LastSwitch(nullptr, nullptr);
    s.headHidden = headwear::SkipsReady();  // the head left out of the player's own view
    s.heroine = g_heroineWorn.load(std::memory_order_relaxed);
    s.bodyLine = BridgeLine();
    s.classes = classes::On();  // classes.txt: the Class row (Classes.h)
    s.classSettings = classes::SettingsNow();
    s.classGift = gift;
    if (g_config.on) SyncBodyLocked("the page");  // the rows read the worn body's lists (saved at the next tick)
    if (!g_config.on) {
        ingamemenu::PageContent off;
        off.title = kPageName;
        off.lines.push_back("The samurai creator is off (creator.txt off).");
        return off;
    }
    if (ingamemenu::CurrentAsk() == ingamemenu::Ask::Open) {
        Log("%s: page opened (%s)%s", kName, Describe(g_saved.current).c_str(),
            g_config.preview ? "; the view steps out of the body while it is shown" : "; preview off (creator.txt)");
        // The quick fade of the steps out and back (Comfort.h SnapFade): its pipeline made now.
        if (g_config.preview) xr::WantViewSnapFade();
        g_flickReset.store(true, std::memory_order_relaxed);
        g_headView = false;  // every opening starts at the first view
        g_classFocus = false;
    }
    s.classFocus = g_classFocus;
    s.headView = g_headView;
    ingamemenu::PageContent page = Page(g_saved.current, g_config, s);
    samuraiart::AddGrid(&page, g_saved.current, g_config, s);  // what is worn as pictures (SamuraiArt.h)
    spiritcreator::DecoratePage(&page);  // the spirit start's "Create your samurai": its line and Rise
    return page;
}

bool Row(const std::string& id, std::string* status) {
    if (spiritcreator::RiseClicked(id, status)) return true;  // the spirit start's Rise (SpiritCreatorGame.h)
    bool wantsHer = false, bodyClicked = false;
    {
        std::lock_guard lock(g_mu);
        if (!g_config.on) return false;
        if (BodyClick(id, &g_saved.current, g_config.heroine, status)) {
            bodyClicked = true;
            g_classFocus = false;
            Log("%s: row \"%s\": %s (worn now: %s)", kName, id.c_str(), BodyRowLabel(g_saved.current, g_config.heroine).c_str(),
                g_heroineWorn.load(std::memory_order_relaxed) ? "Woman" : "Man");
            wantsHer = UpdateWantedLocked("the Body row");
            KeepChoice(&g_saved);  // a death before the next autosave keeps it
            SaveLocked("the Body row");
        }
    }
    if (bodyClicked) {
        if (wantsHer) HookPick();
        g_bodyClicks.fetch_add(1);  // after the choice and the hook: the bridge starts on it
        FlushSave();
        return true;
    }
    {
        std::lock_guard lock(g_mu);
        if (!g_config.on) return false;
        bool head = g_headView;
        if (ViewClick(id, &head)) {
            if (head == g_headView) return false;
            g_headView = head;
            g_classFocus = false;
            Log("%s: the %s view (%s)", kName, head ? "Head" : "first", Describe(g_saved.current).c_str());
            if (status) *status = head ? "Head" : "Samurai";
            return true;
        }
        SyncBodyLocked("a row clicked");
        const Look before = g_saved.current;
        // The Class row (Classes.h, docs/CLASSES.md): the next path, its look and voice.
        const classes::Settings cs = classes::SettingsNow();
        if (cs.on && ClassClick(id, &g_saved.current, cs.look, cs, status)) {
            Log("%s: CLASS: %s (the look %s, the voice %s%s; was %s): %s", kName, classes::NameOf(ClassOf(g_saved.current)),
                PickedOption(g_saved.current, creator::Row::Look).label,
                PickedOption(g_saved.current, creator::Row::Sounds).label,
                cs.look ? "" : "; classes.txt `look off`: left as they were",
                classes::NameOf(ClassOf(before)), Describe(g_saved.current).c_str());
            g_classFocus = true;  // the page's left side is the class's now (Classes.h ClassLines)
            Replan();
            SaveLocked("the Class row");
        } else {
            Missing missing;
            {
                std::lock_guard lockMissing(g_missingMu);
                missing = g_missingOptions;
            }
            if (!Click(id, &g_saved.current, status, &missing)) return false;
            g_classFocus = false;
            Log("%s: row \"%s\": %s (was %s)", kName, id.c_str(), Describe(g_saved.current).c_str(),
                Describe(before).c_str());
            Replan();
            SaveLocked("a choice on the page");
        }
    }
    ApplyVoice();
    FlushSave();
    return true;
}

// --- The game's thread ------------------------------------------------------------------------------

// Byte checks: AddGroup +0x587700 and RemoveGroup +0x58F150 (pawn, name hash): FindGroup
// +0x58D4E0, then the group worker (+0x5875A0 shows, +0x58EFF0 hides), as the pawn's group sets
// (+0x68C400) call them.
constexpr uint32_t kAddGroup = 0x587700, kRemoveGroup = 0x58F150;
constexpr uint8_t kAddCode[] = {0x40, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8B, 0xD9, 0xE8, 0xD2, 0x5D,
                                0x00, 0x00, 0x48, 0x85, 0xC0, 0x74, 0x10, 0x48, 0x8B, 0xD0, 0x48, 0x8B,
                                0xCB, 0x48, 0x83, 0xC4, 0x20, 0x5B, 0xE9, 0x7D, 0xFE, 0xFF, 0xFF};
constexpr uint8_t kRemoveCode[] = {0x40, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8B, 0xD9, 0xE8, 0x82, 0xE3,
                                   0xFF, 0xFF, 0x48, 0x85, 0xC0, 0x74, 0x10, 0x48, 0x8B, 0xD0, 0x48, 0x8B,
                                   0xCB, 0x48, 0x83, 0xC4, 0x20, 0x5B, 0xE9, 0x7D, 0xFE, 0xFF, 0xFF};
// The model's groups (AppearanceGame.cpp GroupOf): [pawn+0x28] its model data, the groups at
// [def+0x90] (count [def+0x98], 0x40 bytes each) then a sorted {hash, group*} index; a group's
// bit u16 at +0xC in the removed bits [pawn+0x4F0]; another model at [pawn+0x580] (not touched).
constexpr uintptr_t kDefAt = 0x28, kGroups = 0x90, kGroupCount = 0x98, kGroupSize = 0x40, kOtherModel = 0x580,
                    kRemovedBits = 0x4F0, kGroupBit = 0xC;
// The model's rig (AppearanceGame.cpp kSkeletonAt): [def+0x190] -> [+0x18], its joint count +0x18.
constexpr uintptr_t kSkeletonAt = 0x190;
constexpr int32_t kMostGroups = 8192;

// No C++ objects in the SEH functions.
bool Read(uintptr_t address, void* out, size_t size) {
    if (address < 0x10000) return false;
    __try {
        std::memcpy(out, reinterpret_cast<const void*>(address), size);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

template <typename T>
T Get(uintptr_t address, T fallback) {
    T v{};
    return Read(address, &v, sizeof(T)) ? v : fallback;
}

using GroupFn = void(__fastcall*)(uintptr_t pawn, uint64_t hash);
bool CallGroup(uintptr_t fn, uintptr_t pawn, uint64_t hash) {
    __try {
        reinterpret_cast<GroupFn>(fn)(pawn, hash);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// The group record of `hash` on the pawn's model; 0 not on it; -1 another model is on the pawn.
intptr_t GroupOf(uintptr_t pawn, uintptr_t def, uint64_t hash) {
    if (Get<uintptr_t>(pawn + kOtherModel, 0)) return -1;
    const uintptr_t groups = Get<uintptr_t>(def + kGroups, 0);
    const int32_t n = Get<int32_t>(def + kGroupCount, -1);
    if (!groups || n <= 0 || n > kMostGroups) return 0;
    const uintptr_t index = groups + static_cast<uintptr_t>(n) * kGroupSize;
    int lo = 0, hi = n;
    while (lo < hi) {
        const int mid = lo + (hi - lo) / 2;
        uint64_t at = 0;
        if (!Read(index + static_cast<uintptr_t>(mid) * 16, &at, sizeof(at))) return 0;
        if (at == hash) return static_cast<intptr_t>(Get<uintptr_t>(index + static_cast<uintptr_t>(mid) * 16 + 8, 0));
        if (static_cast<int64_t>(at) < static_cast<int64_t>(hash)) {
            lo = mid + 1;
        } else {
            hi = mid;
        }
    }
    return 0;
}

// The record of another row with the same name that has parts, when `record` (the row GroupOf and
// the game's FindGroup land on) has none; 0 when there is none. A name listed twice in the index
// (her two shoulder pieces, HeroineLooks.h) has an empty twin row, and the binary search lands on
// the empty one for the left piece: the pieces line reads the twin so it says what is drawn.
uintptr_t TwinWithParts(uintptr_t def, uint64_t hash, uintptr_t record) {
    uint16_t range[2] = {0, 0};
    if (!record || !Read(record, range, sizeof(range)) || range[0] < range[1]) return 0;
    const uintptr_t groups = Get<uintptr_t>(def + kGroups, 0);
    const int32_t n = Get<int32_t>(def + kGroupCount, -1);
    if (!groups || n <= 0 || n > kMostGroups) return 0;
    const uintptr_t index = groups + static_cast<uintptr_t>(n) * kGroupSize;
    for (int i = 0; i < n; ++i) {
        uint64_t at = 0;
        if (!Read(index + static_cast<uintptr_t>(i) * 16, &at, sizeof(at))) return 0;
        if (at != hash) continue;
        const uintptr_t other = Get<uintptr_t>(index + static_cast<uintptr_t>(i) * 16 + 8, 0);
        uint16_t r[2] = {0, 0};
        if (other && other != record && Read(other, r, sizeof(r)) && r[0] < r[1]) return other;
    }
    return 0;
}

// -1: not read.
int Removed(uintptr_t pawn, uintptr_t record) {
    const uint16_t bit = Get<uint16_t>(record + kGroupBit, 0xFFFF);
    const uintptr_t bits = Get<uintptr_t>(pawn + kRemovedBits, 0);
    uint64_t word = 0;
    if (bit == 0xFFFF || !bits || !Read(bits + (bit >> 6) * 8, &word, sizeof(word))) return -1;
    return static_cast<int>((word >> (bit & 63)) & 1);
}

struct Entry {
    GroupWant want;
    uintptr_t record = 0;  // 0: not on the model
    bool touched = false;  // the mod changed it on this pawn
    bool wasRemoved = false;  // the game's own state before the first change
};

// The game's thread only.
int g_code = -1;  // the two functions' bytes: -1 not checked, 0 differ, 1 as expected
uintptr_t g_base = 0;
uintptr_t g_pawn = 0, g_def = 0;
uint32_t g_version = 0;
std::vector<Entry> g_entries;
uint32_t g_soundApplied = ~0u;
bool g_otherSaid = false;
uint32_t g_putBack = 0;      // groups put back after the game changed them (the 10 s line)
uint64_t g_putBackLog = 0;

bool CodeReady() {
    if (g_code >= 0) return g_code == 1;
    g_base = reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
    uint8_t add[sizeof(kAddCode)] = {}, remove[sizeof(kRemoveCode)] = {};
    g_code = Read(g_base + kAddGroup, add, sizeof(add)) && Read(g_base + kRemoveGroup, remove, sizeof(remove)) &&
             std::memcmp(add, kAddCode, sizeof(add)) == 0 && std::memcmp(remove, kRemoveCode, sizeof(remove)) == 0;
    Log("%s: the game's AddGroup (+0x%X) and RemoveGroup (+0x%X) %s", kName, kAddGroup, kRemoveGroup,
        g_code ? "found: the look can be put on" : "NOT as expected (another game build?): no look, the page only");
    return g_code == 1;
}

// One group to the state wanted. False on a fault.
bool Put(Entry& e, uintptr_t pawn, bool* changed) {
    *changed = false;
    if (!e.record) return true;
    const int removed = Removed(pawn, e.record);
    if (removed < 0) return true;
    const bool show = e.want.want == Want::Show;
    if (show != (removed == 1)) return true;  // already so
    if (!e.touched) {
        e.touched = true;
        e.wasRemoved = removed == 1;
    }
    *changed = true;
    return CallGroup(g_base + (show ? kAddGroup : kRemoveGroup), pawn, e.want.hash);
}

void Fault(const Entry& e) {
    g_faulted.store(true);
    Log("%s: the game's %s FAULTED on %s: the look is no longer put on until the game restarts", kName,
        e.want.want == Want::Show ? "AddGroup" : "RemoveGroup", e.want.mesh.c_str());
}

// The groups the old plan changed and the new one does not: back as the game had them.
void GiveBack(const std::vector<Entry>& old, uintptr_t pawn) {
    int back = 0;
    for (const Entry& e : old) {
        if (!e.touched || !e.record) continue;
        bool kept = false;
        for (const Entry& n : g_entries) kept = kept || n.want.hash == e.want.hash;
        if (kept) continue;
        const int removed = Removed(pawn, e.record);
        if (removed < 0 || (removed == 1) == e.wasRemoved) continue;
        if (!CallGroup(g_base + (e.wasRemoved ? kRemoveGroup : kAddGroup), pawn, e.want.hash)) {
            Fault(e);
            return;
        }
        ++back;
    }
    if (back) Log("%s: %d group(s) given back as the game had them", kName, back);
}

// His model's binding and parts (DecapFragmentGame.cpp's layout, as for every person): the binding
// [pawn+0x2E8] (its owner [+0x68] the pawn), its parts [+0x70] (0x20 bytes each, [part] the mesh,
// the key at mesh +0x50 as the head hide reads it), their count [[+0x48]+8]; a group record's first
// two u16 are its parts' range.
constexpr uintptr_t kBindingAt = 0x2E8, kBindingOwner = 0x68, kBindingParts = 0x70, kBindingResource = 0x48,
                    kPartSize = 0x20, kMeshKey = 0x50;
constexpr int32_t kMostParts = 8192;
uintptr_t g_keysPawn = 0, g_keysDef = 0;  // the model whose head keys were given to the head hide

headwear::Part HeadHidePart(HideAs h) {
    switch (h) {
        case HideAs::Face: return headwear::Part::Face;
        case HideAs::Hair: return headwear::Part::Hair;
        case HideAs::Mask: return headwear::Part::Mask;
        case HideAs::Helmet: return headwear::Part::Helmet;
        default: return headwear::Part::None;
    }
}

// The draw keys of every hair, beard, mask and head-piece group of his model (shown or not: the
// keys do not change with the look), given to the view-only head hide, once per model. The owner
// (2026-12-16): "The mask we add to the player needs to be included in camera culling for our
// camera". The built-in table comes from the hero_*.xmesh files; these are what the model draws,
// its GPU-simulated hair and ropes (DECAPITATION.md "Masked heads") among them.
void PublishHeadKeys(uintptr_t pawn, uintptr_t def) {
    if (pawn == g_keysPawn && def == g_keysDef) return;
    g_keysPawn = pawn;
    g_keysDef = def;
    const uintptr_t binding = Get<uintptr_t>(pawn + kBindingAt, 0);
    const uintptr_t parts = binding ? Get<uintptr_t>(binding + kBindingParts, 0) : 0;
    const uintptr_t resource = binding ? Get<uintptr_t>(binding + kBindingResource, 0) : 0;
    const int32_t partCount = resource ? Get<int32_t>(resource + 8, -1) : -1;
    if (!binding || Get<uintptr_t>(binding + kBindingOwner, 0) != pawn || parts < 0x10000 || partCount <= 0 ||
        partCount > kMostParts) {
        Log("%s: head pieces' draw keys NOT read (his model's binding %llX, its owner not him or its parts not "
            "read): the head hide keeps its built-in table only",
            kName, static_cast<unsigned long long>(binding));
        return;
    }
    std::vector<uint64_t> keys;
    std::vector<headwear::Part> what;
    int groups = 0, missing = 0;
    // One group's parts' draw keys, as the part `part` of the head.
    const auto take = [&](uint64_t hash, headwear::Part part) {
        const intptr_t record = GroupOf(pawn, def, hash);
        if (record <= 0) {
            ++missing;
            return;
        }
        uint16_t range[2] = {0, 0};
        if (!Read(static_cast<uintptr_t>(record), range, sizeof(range))) return;
        ++groups;
        for (int p = range[0]; p < range[1] && p < partCount; ++p) {
            const uintptr_t mesh = Get<uintptr_t>(parts + static_cast<uintptr_t>(p) * kPartSize, 0);
            const uint64_t key = mesh >= 0x10000 ? Get<uint64_t>(mesh + kMeshKey, 0) : 0;
            if (!key) continue;
            keys.push_back(key);
            what.push_back(part);
        }
    };
    // The heroine's model (her face a group of it): her own list of head pieces (HeroineView.h
    // kHeadPieces, 68: her face, brows, hairs, masks, helmets, hats, bands, blindfolds); his name
    // rule would miss 11 of them. Else his meshes, then her face, brows and hairs (not on his).
    const bool her = GroupOf(pawn, def, GroupHash(kHeroineFace)) > 0;
    if (her) {
        for (const heroine::HeadPiece& p : heroine::kHeadPieces) {
            const headwear::Part part = p.part == heroine::HidePart::Face   ? headwear::Part::Face
                                        : p.part == heroine::HidePart::Hair ? headwear::Part::Hair
                                        : p.part == heroine::HidePart::Mask ? headwear::Part::Mask
                                                                            : headwear::Part::Helmet;
            take(heroine::GroupHash(p.group), part);
        }
    } else {
        for (int i = 0; i < kHeroMeshCount + kHeroineMeshCount; ++i) {
            const char* mesh = i < kHeroMeshCount ? kHeroMeshes[i] : kHeroineMeshes[i - kHeroMeshCount];
            const headwear::Part part = HeadHidePart(HeadHideOf(mesh));
            if (part == headwear::Part::None) continue;
            take(GroupHash(mesh), part);
        }
    }
    const int unknown = headwear::SetWornKeys(keys.data(), what.data(), static_cast<int>(keys.size()));
    if (her) {
        Log("%s: head pieces' draw keys given to the head hide: %zu part(s) of %d of the heroine's %d head pieces "
            "(her face, brows, hairs, masks, helmets, hats and bands; %d not on the model); %d of the keys NOT in "
            "its built-in table (hidden through the eyes only from now)",
            kName, keys.size(), groups, heroine::kHeadPieceCount, missing, unknown);
        return;
    }
    Log("%s: head pieces' draw keys given to the head hide: %zu part(s) of %d face, hair, beard, mask and "
        "head-piece group(s) of the model (%d not on it); %d of the keys NOT in its built-in table (hidden through "
        "the eyes only from now)",
        kName, keys.size(), groups, missing, unknown);
}

void PublishMissing(uintptr_t pawn, uintptr_t def);  // below, with the sounds

// A list of names in as many lines as it takes (a log line holds 2048 characters).
constexpr size_t kLogPiece = 1700;
void LogList(const char* head, const std::vector<std::string>& names) {
    const std::vector<std::string> pieces = JoinChunks(names, kLogPiece);
    if (pieces.empty()) {
        Log("%s: %s: none", kName, head);
        return;
    }
    for (size_t i = 0; i < pieces.size(); ++i) {
        char part[32] = "";
        if (pieces.size() > 1) std::snprintf(part, sizeof(part), " (%zu of %zu)", i + 1, pieces.size());
        Log("%s: %s%s: %s", kName, head, part, pieces[i].c_str());
    }
}

// Every group of the look by name, as it is put on (the owner, 2026-12-18: "look at the looks and
// wire the missing looks"): shown, hidden that the game showed, already removed (a count), and
// not on this model. Before the first Put, so "that were shown" is the state the look found.
uint64_t g_ownSig = 0;  // the game's thread: the game's own pieces last logged (WatchOwn)
void LogPlanGroups(uintptr_t pawn) {
    if (g_entries.empty()) return;
    std::vector<std::string> shows, hidesNow, missing;
    int alreadyRemoved = 0;
    for (const Entry& e : g_entries) {
        const std::string name = ShortName(e.want.mesh);
        const bool show = e.want.want == Want::Show;
        if (!e.record) {
            missing.push_back(name + (show ? " (to show)" : ""));
            continue;
        }
        if (show) {
            shows.push_back(name);
            continue;
        }
        if (Removed(pawn, e.record) == 0) {
            hidesNow.push_back(name);
        } else {
            ++alreadyRemoved;
        }
    }
    Log("%s: the look's groups: %zu shown, %zu hidden that were shown, %d hidden already removed, %zu not on this "
        "model (lists follow)",
        kName, shows.size(), hidesNow.size(), alreadyRemoved, missing.size());
    LogList("  shown by the look", shows);
    LogList("  hidden by the look (they were shown)", hidesNow);
    LogList("  NOT on this model", missing);
}

// The game's own pieces (every group no row of the look decides), logged when they change, at most
// every 2 s: with the Look row on "Current armour" this is the game's own set for the worn armour
// and rank, so wearing each armour once in the game's menu names its true set (research 8.4).
constexpr uint64_t kOwnEveryMs = 2000;
uint64_t g_ownAt = 0;
void WatchOwnHer(uintptr_t pawn, uintptr_t def);  // below: the census of her model's groups

void WatchOwn(uintptr_t pawn, uintptr_t def, uint64_t now) {
    if (now - g_ownAt < kOwnEveryMs) return;
    g_ownAt = now;
    if (g_heroineWorn.load(std::memory_order_relaxed)) {
        WatchOwnHer(pawn, def);
        return;
    }
    std::vector<std::string> outfit, head, body;
    uint64_t sig = 1469598103934665603ull;
    for (int i = 0; i < kHeroMeshCount; ++i) {
        const creator::Part part = PartOf(kHeroMeshes[i]);
        if (part == creator::Part::Prop) continue;
        const uint64_t hash = GroupHash(kHeroMeshes[i]);
        bool planned = false;
        for (const Entry& e : g_entries) planned = planned || e.want.hash == hash;
        if (planned) continue;
        const intptr_t record = GroupOf(pawn, def, hash);
        if (record <= 0) continue;
        const int removed = Removed(pawn, static_cast<uintptr_t>(record));
        if (removed < 0) continue;
        sig = (sig ^ (hash + static_cast<uint64_t>(removed))) * 1099511628211ull;
        if (part == creator::Part::Body) {
            if (removed == 1) body.push_back(ShortName(kHeroMeshes[i]));
        } else if (removed == 0) {
            (part == creator::Part::Outfit ? outfit : head).push_back(ShortName(kHeroMeshes[i]));
        }
    }
    if (sig == g_ownSig) return;
    g_ownSig = sig;
    Log("%s: the game's own pieces now (no row of the look decides them): %zu outfit group(s) shown, %zu hair, "
        "beard, mask and head piece(s) shown, %zu body group(s) removed",
        kName, outfit.size(), head.size(), body.size());
    LogList("  the outfit the game shows", outfit);
    LogList("  the hair, beard, mask and head pieces the game shows", head);
    LogList("  the body's groups the game removed", body);
}

// The heroine's model (docs/FEMALE-SAMURAI.md stage 2, 7.4): every group of the model that no row
// of the look decides, read from the model's own group index (its hash and record), logged when
// the shown set changes (after a spawn and after each gear refresh: what the game puts on her with
// the story's gear on). Named by HeroineLooks.h's table (its kind), else by hash: one of her 93
// unnamed rows, or a hash not in her table at all (another model than hers).
void WatchOwnHer(uintptr_t pawn, uintptr_t def) {
    const uintptr_t groups = Get<uintptr_t>(def + kGroups, 0);
    const int32_t n = Get<int32_t>(def + kGroupCount, -1);
    if (!groups || n <= 0 || n > kMostGroups) return;
    const uintptr_t index = groups + static_cast<uintptr_t>(n) * kGroupSize;
    std::vector<std::string> named, unnamed, unknown;
    int shown = 0, removed = 0, planned = 0, notRead = 0;
    uint64_t sig = 1469598103934665603ull;
    for (int32_t i = 0; i < n; ++i) {
        uint64_t hash = 0, record = 0;
        if (!Read(index + static_cast<uintptr_t>(i) * 16, &hash, sizeof(hash)) ||
            !Read(index + static_cast<uintptr_t>(i) * 16 + 8, &record, sizeof(record)) || record < 0x10000) {
            ++notRead;
            continue;
        }
        bool decided = false;
        for (const Entry& e : g_entries) decided = decided || e.want.hash == hash;
        if (decided) {
            ++planned;
            continue;
        }
        const int r = Removed(pawn, static_cast<uintptr_t>(record));
        if (r < 0) {
            ++notRead;
            continue;
        }
        sig = (sig ^ (hash + static_cast<uint64_t>(r))) * 1099511628211ull;
        if (r == 1) {
            ++removed;
            continue;
        }
        ++shown;
        char hex[24];
        std::snprintf(hex, sizeof(hex), "#%016llX", static_cast<unsigned long long>(hash));
        if (const heroine::Group* g = heroine::GroupOf(hash)) {
            named.push_back(std::string(g->name) + " (" + heroine::KindName(g->kind) + ")");
        } else {
            bool hers = false;
            for (const heroine::Unnamed& u : heroine::kUnnamed) hers = hers || u.hash == hash;
            (hers ? unnamed : unknown).push_back(hex);
        }
    }
    if (sig == g_ownSig) return;
    g_ownSig = sig;
    Log("%s: the heroine's model: %d group(s) (her package's index has %d); the game shows %d no row decides "
        "(%zu named, %zu of her unnamed rows, %zu NOT in her table), %d removed, %d decided by the look, %d not read",
        kName, n, heroine::kIndexRows, shown, named.size(), unnamed.size(), unknown.size(), removed, planned,
        notRead);
    LogList("  her groups the game shows", named);
    LogList("  her unnamed groups the game shows (by hash)", unnamed);
    LogList("  groups shown that are NOT in her table (by hash)", unknown);
}

void Resolve(uintptr_t pawn, uintptr_t def, uint32_t version) {
    std::vector<GroupWant> plan;
    {
        std::lock_guard lock(g_mu);
        plan = g_plan;
    }
    const bool samePawn = pawn == g_pawn && def == g_def;
    std::vector<Entry> old;
    old.swap(g_entries);
    if (!samePawn) old.clear();  // another body (a load, a model swap): nothing of the old to give back
    int shown = 0, hidden = 0, missing = 0;
    std::string missed;
    if (!samePawn) g_ownSig = 0;  // another body: the game's own pieces said again
    for (const GroupWant& w : plan) {
        Entry e;
        e.want = w;
        const intptr_t record = GroupOf(pawn, def, w.hash);
        if (record < 0) {
            if (!g_otherSaid) {
                g_otherSaid = true;
                Log("%s: another model is on the hero (a costume or a scene's): the look waits for the hero's own", kName);
            }
            g_entries.clear();
            g_pawn = pawn;
            g_def = def;
            g_version = version;
            return;
        }
        e.record = static_cast<uintptr_t>(record);
        for (const Entry& o : old) {
            if (o.want.hash == w.hash && o.touched) {
                e.touched = true;
                e.wasRemoved = o.wasRemoved;
            }
        }
        if (!e.record) {
            ++missing;
            if (w.want == Want::Show && missed.size() < 300) missed += (missed.empty() ? "" : " ") + w.mesh;
        } else {
            ++(w.want == Want::Show ? shown : hidden);
        }
        g_entries.push_back(e);
    }
    g_otherSaid = false;
    PublishHeadKeys(pawn, def);
    PublishMissing(pawn, def);
    if (samePawn) GiveBack(old, pawn);
    g_pawn = pawn;
    g_def = def;
    g_version = version;
    g_shown.store(shown);
    g_hidden.store(hidden);
    g_missing.store(missing);
    // The look changes only the model's groups: its rig, which the VR body (IK, legs, head hide)
    // works on, is the same. Said with each new look, so a headset test can see it.
    const uintptr_t skeleton = Get<uintptr_t>(def + kSkeletonAt, 0);
    const uintptr_t rig = skeleton ? Get<uintptr_t>(skeleton + 0x18, 0) : 0;
    const int joints = rig ? Get<int32_t>(rig + 0x18, -1) : -1;
    Log("%s: the look on the hero %llX: %d group(s) to show, %d to hide, %d of the plan not on this model%s%s; his rig "
        "%d joints (%s)",
        kName, static_cast<unsigned long long>(pawn), shown, hidden, missing, missed.empty() ? "" : "; shown ones missing: ",
        missed.c_str(), joints, RigVerdict(joints));
    LogPlanGroups(pawn);
}

uint64_t g_soundObject = 0;  // the game's thread: the object the last apply went to

void ApplySound() {
    if (!g_soundHooked.load(std::memory_order_relaxed)) return;
    const uint32_t want = g_sound.load(std::memory_order_relaxed);
    const int archetype = g_archetype.load(std::memory_order_relaxed);
    uint64_t object = 0;
    uint32_t game = 0;
    const bool seen = gamesound::LastSwitch(&object, &game);
    const uint32_t key = want ^ (seen ? 0x80000000u : 0u);
    // Again when the game moved the switch to another sound object of the hero's (bout 354: 1735,
    // then 1775): the switch follows by the hook, the RTPC only from here.
    if (key == g_soundApplied && object == g_soundObject) return;
    g_soundApplied = key;
    g_soundObject = object;
    gamesound::ForceSwitch(kHeroOutfit, want);
    static bool everForced = false;  // the game's own, never changed: nothing to say or set back
    if (!want && !everForced) return;
    everForced = everForced || want != 0;
    if (!seen) {
        Log("%s: class sounds: hero_outfit %s; the game has not set it on the hero's sound object yet: it is "
            "forced from the game's next set (an armour change or a load)",
            kName, want ? "forced" : "the game's own");
        return;
    }
    const uint32_t now = want ? want : game;
    const bool ok = gamesound::SetSwitchNow(kHeroOutfit, now, object);
    // The class's archetype RTPC with it, as a Legends session sends both; the game's own default
    // again with the game's own switch.
    const bool rtpc = archetype >= 0 ? gamesound::SetRtpcNow(kLegendsArchetype, static_cast<float>(archetype), object)
                                     : gamesound::ResetRtpcNow(kLegendsArchetype, object);
    Log("%s: class sounds (sounds test): hero_outfit 0x%08X on the hero's sound object %llu (%s)%s; "
        "hero_legends_archetype %s%s",
        kName, now, static_cast<unsigned long long>(object),
        want ? "forced on every set of the game's" : "the game's own again", ok ? "" : ": SetSwitch NOT reached",
        archetype >= 0 ? std::to_string(archetype).c_str() : "the default again", rtpc ? "" : " (NOT reached)");
}

// The rows' options none of whose meshes is a group of this model (Click skips them), and those
// only part of whose meshes are, once a model; with which of the hero's 311 meshes are on it.
void PublishMissing(uintptr_t pawn, uintptr_t def) {
    static uintptr_t s_pawn = 0, s_def = 0;
    if (pawn == s_pawn && def == s_def) return;
    s_pawn = pawn;
    s_def = def;
    Config c;
    {
        std::lock_guard lock(g_mu);
        c = g_config;
    }
    const bool heroine = GroupOf(pawn, def, GroupHash(kHeroineFace)) > 0;
    // Her lists' words are her groups' names or `#<hash>` (HeroineLooks.h); his are his meshes.
    const auto onModel = [&](const std::string& mesh) {
        return GroupOf(pawn, def, heroine ? heroine::WordGroupHash(mesh) : GroupHash(mesh)) > 0;
    };
    g_heroineWorn.store(heroine);
    g_wornKnown.store(true);
    g_wornPawn.store(pawn);
    int herOn = 0;
    for (int i = 0; i < kHeroineMeshCount; ++i) herOn += onModel(kHeroineMeshes[i]) ? 1 : 0;
    Log("%s: the model worn: %s (the heroine's face, brows and hairs on it: %d of %d); the Head view shows %s", kName,
        heroine ? "the Legends heroine's" : "the hero's", herOn, kHeroineMeshCount,
        heroine ? "her Hair and Brows (her lists: HeroineLooks.h)" : "his Hair, Beard and Band");
    if (heroine) {
        // Her rows' options (HeroineLooks.h) none of whose groups is on the model: skipped by Click.
        const heroine::Body body = heroine::Body::Heroine;
        int herGroups = 0;
        for (const heroine::Group& g : heroine::kGroups) herGroups += GroupOf(pawn, def, g.hash) > 0 ? 1 : 0;
        Missing m;
        std::vector<std::string> none, partly;
        for (const creator::Row r : kMeshRows) {
            const Options o = heroine::OptionsFor(body, r);
            for (int i = 1; i < o.count && i < 64; ++i) {
                const Coverage cov = CoverageOf(heroine::HerMeshesOf(r, i, c), onModel);
                if (!cov.meshes) continue;
                if (cov.None()) {
                    m.bits[static_cast<int>(r)] |= 1ull << i;
                    none.push_back(std::string(heroine::HerRowKey(r)) + " " + o.list[i].key);
                } else if (cov.Partly()) {
                    std::string what = std::string(heroine::HerRowKey(r)) + " " + o.list[i].key + " (";
                    for (size_t k = 0; k < cov.missing.size(); ++k) what += (k ? " " : "") + cov.missing[k];
                    partly.push_back(what + ")");
                }
            }
        }
        {
            std::lock_guard lock(g_missingMu);
            g_missingOptions = m;
        }
        Log("%s: her named groups on the model: %d of %d (the model has %d group(s)); %zu of her options not on it, "
            "skipped by their rows; %zu shown in part",
            kName, herGroups, heroine::kGroupCount, Get<int32_t>(def + kGroupCount, -1), none.size(), partly.size());
        LogList("  her options skipped (none of their groups on the model)", none);
        LogList("  her options shown in part (the groups not on the model)", partly);
        return;
    }
    int on = 0;
    std::vector<std::string> notOn;
    for (int i = 0; i < kHeroMeshCount; ++i) {
        if (onModel(kHeroMeshes[i])) {
            ++on;
        } else {
            notOn.push_back(ShortName(kHeroMeshes[i]));
        }
    }
    Log("%s: the hero's meshes on his model: %d of %d (the model has %d group(s); the others are groups the mod has "
        "no name for)",
        kName, on, kHeroMeshCount, Get<int32_t>(def + kGroupCount, -1));
    LogList("  the hero's meshes NOT on his model", notOn);
    Missing m;
    std::vector<std::string> none, partly;
    int otherBody = 0;  // the other model's rows' options (not on this one: expected, a count only)
    for (const creator::Row r : kMeshRows) {
        const Options o = OptionsOf(r);
        const bool otherRow = HeroineRow(r) != heroine && (HeroineRow(r) || r == creator::Row::Hair ||
                                                           r == creator::Row::Beard);
        for (int i = 1; i < o.count && i < 64; ++i) {
            const Coverage cov = CoverageOf(MeshesOf(r, i, c), onModel);
            if (!cov.meshes) continue;  // shows nothing of its own (a "none"): never skipped
            if (cov.None()) {
                m.bits[static_cast<int>(r)] |= 1ull << i;
                if (otherRow) {
                    ++otherBody;
                    continue;
                }
                none.push_back(std::string(RowKey(r)) + " " + o.list[i].key);
            } else if (cov.Partly()) {
                std::string what = std::string(RowKey(r)) + " " + o.list[i].key + " (";
                for (size_t k = 0; k < cov.missing.size(); ++k) what += (k ? " " : "") + ShortName(cov.missing[k]);
                partly.push_back(what + ")");
            }
        }
    }
    {
        std::lock_guard lock(g_missingMu);
        g_missingOptions = m;
    }
    Log("%s: %zu option(s) not on the hero's model, skipped by their rows; %zu shown in part (pieces not on it); %d "
        "of the other body's rows (hidden on this one's page)",
        kName, none.size(), partly.size(), otherBody);
    LogList("  options skipped (none of their pieces on the model)", none);
    LogList("  options shown in part (the pieces not on the model)", partly);
}

// --- Each shown piece, a second after a look is put on (the owner, 2026-12-16 11:00: "We need that
// same GPU simulation on the armors that disappear") -------------------------------------------------
// [static, v1053.9.1110.1020] Showing a group is already the game's own path to its simulation:
// AddGroup's worker (+0x5875A0) calls the binding's refresh +0x9D8C40, which, for a binding with
// simulated parts ([binding+0x3A] bit 0x10), calls +0x9D7070: the two particle buffers ([rec+0x18],
// [rec+0x20], +0x57A570) for every skin record a shown part uses. The CPU workers size the palette
// each frame (+0x5793B0 from +0x59F936 / +0x59FAA5), giving each such record its rows after the
// skeleton's ([rec+0x9C]), and +0x57D2A0 builds its GPU job each frame. So nothing more is called
// here: this line says, per piece, whether that happened, so a piece that does not draw is named
// with its reason (removed again, no mesh, a simulated record with no buffers or no rows).
constexpr uintptr_t kBindingRecords = 0x78, kRecordSize = 0xD0, kRecordRows = 0x10, kRecordSim = 0x18,
                    kRecordStart = 0x9C, kGroupChildren = 0x38, kBindingFlags = 0x3A;
constexpr uint64_t kCheckAfterMs = 1000;
uint64_t g_checkAt = 0;  // the game's thread: when the next per-piece line is due (0 none)

void CheckPieces(uintptr_t pawn) {
    const uintptr_t binding = Get<uintptr_t>(pawn + kBindingAt, 0);
    const uintptr_t parts = binding ? Get<uintptr_t>(binding + kBindingParts, 0) : 0;
    const uintptr_t records = binding ? Get<uintptr_t>(binding + kBindingRecords, 0) : 0;
    const uintptr_t resource = binding ? Get<uintptr_t>(binding + kBindingResource, 0) : 0;
    const int32_t partCount = resource ? Get<int32_t>(resource + 8, -1) : -1;
    if (!binding || Get<uintptr_t>(binding + kBindingOwner, 0) != pawn || parts < 0x10000 || records < 0x10000 ||
        partCount <= 0 || partCount > kMostParts) {
        Log("%s: pieces: his model's parts not read (binding %llX): no per-piece line", kName,
            static_cast<unsigned long long>(binding));
        return;
    }
    const bool simModel = (Get<uint8_t>(binding + kBindingFlags, 0) & 0x10) != 0;
    std::string each;
    int groups = 0, drawn = 0, doubtful = 0;
    for (const Entry& e : g_entries) {
        if (e.want.want != Want::Show || !e.record) continue;
        ++groups;
        // A name listed twice: the row with the parts (TwinWithParts), as that one is drawn.
        const uintptr_t twin = TwinWithParts(Get<uintptr_t>(pawn + kDefAt, 0), e.want.hash, e.record);
        const uintptr_t record = twin ? twin : e.record;
        uint16_t range[2] = {0, 0};
        Read(record, range, sizeof(range));
        const int32_t children = Get<int32_t>(record + kGroupChildren, 0);
        const int removed = Removed(pawn, record);
        int count = 0, noMesh = 0, sim = 0, noBuffers = 0, noRows = 0;
        for (int p = range[0]; p < range[1] && p < partCount; ++p) {
            ++count;
            const uintptr_t entry = parts + static_cast<uintptr_t>(p) * kPartSize;
            if (Get<uintptr_t>(entry, 0) < 0x10000) {
                ++noMesh;
                continue;
            }
            const int16_t rec = Get<int16_t>(entry + 0x16, -1);
            if (rec < 0) continue;
            const uintptr_t r = records + static_cast<uintptr_t>(rec) * kRecordSize;
            const uintptr_t rowsAt = Get<uintptr_t>(r + kRecordRows, 0);
            const int32_t rows = rowsAt ? Get<int32_t>(rowsAt, 0) : 0;
            const uintptr_t buffers = Get<uintptr_t>(r + kRecordSim, 0);
            const int32_t start = Get<int32_t>(r + kRecordStart, -1);
            // A simulated record: buffers made for it (shown), or its rows past the skeleton's.
            if (buffers) {
                ++sim;
                if (start < 0 || rows <= 0) ++noRows;
            } else if (simModel && rows > 0 && start < 0) {
                ++noBuffers;
            }
        }
        const bool ok = removed == 0 && count > noMesh && noRows == 0;
        if (ok) ++drawn; else ++doubtful;
        if (each.size() < 1500) {
            char line[200];
            std::snprintf(line, sizeof(line), "%s%s%s %s, %d part(s)%s, %d simulated%s%s%s", each.empty() ? "" : "; ",
                          e.want.mesh.c_str(), twin ? " (its twin row)" : "",
                          removed == 1 ? "REMOVED again" : removed == 0 ? "shown" : "not read", count,
                          noMesh ? " (some with no mesh)" : "", sim,
                          noRows ? " (NO palette rows for some)" : "",
                          noBuffers ? " (records with no particle buffers)" : "",
                          children > 0 ? ", with attached things" : "");
            each += line;
        }
    }
    std::string body;
    for (int i = 0; i < kHeroMeshCount; ++i) {
        if (PartOf(kHeroMeshes[i]) != creator::Part::Body) continue;
        const intptr_t record = GroupOf(pawn, Get<uintptr_t>(pawn + kDefAt, 0), GroupHash(kHeroMeshes[i]));
        if (record <= 0) continue;
        const int removed = Removed(pawn, static_cast<uintptr_t>(record));
        if (removed == 1) body += std::string(body.empty() ? "" : ", ") + (kHeroMeshes[i] + 5);  // past "hero_"
    }
    Log("%s: pieces of the look (%s model): %d shown group(s), %d drawn as far as read, %d NOT: %s; the body's groups "
        "removed under it: %s",
        kName, simModel ? "a simulating" : "a plain", groups, drawn, doubtful, each.empty() ? "none" : each.c_str(),
        body.empty() ? "none" : body.c_str());
}

void OnImageGame(uintptr_t pawn, uint64_t now) {
    if (g_faulted.load(std::memory_order_relaxed)) return;
    ApplySound();
    if (!pawn || !CodeReady()) return;
    const uintptr_t def = Get<uintptr_t>(pawn + kDefAt, 0);
    if (!def) return;
    // The worn model's rig: his names kept, another's mapped for the VR body (RigMapGame.h).
    if (!Get<uintptr_t>(pawn + kOtherModel, 0)) rigmap::NoteWorn(def, g_heroineWanted.load(std::memory_order_relaxed));
    const uint32_t version = g_planVersion.load(std::memory_order_relaxed);
    if (pawn != g_pawn || def != g_def || version != g_version) {
        Resolve(pawn, def, version);
        g_checkAt = now + kCheckAfterMs;
    }
    if (g_checkAt && now >= g_checkAt) {
        g_checkAt = 0;
        CheckPieces(pawn);
    }
    if (g_def == def && !Get<uintptr_t>(pawn + kOtherModel, 0)) WatchOwn(pawn, def, now);
    for (Entry& e : g_entries) {
        const bool wasTouched = e.touched;
        bool changed = false;
        if (!Put(e, pawn, &changed)) {
            Fault(e);
            return;
        }
        if (changed && wasTouched) ++g_putBack;  // the game's refresh had changed it back
    }
    if (g_putBack && now - g_putBackLog >= 10000) {
        Log("%s: %u group(s) put back in the last 10 s after the game's own refresh changed them", kName, g_putBack);
        g_putBack = 0;
        g_putBackLog = now;
    }
}

// --- The preview (the camera hook's thread) ----------------------------------------------------------
constexpr uint64_t kPreviewFreshMs = 150;
std::atomic<uint64_t> g_previewTick{0};
Preview g_preview;            // the camera hook's thread
uintptr_t g_previewJin = 0;
uint64_t g_previewLast = 0;   // the last image it moved
bool g_previewHeld = false;
uint64_t g_previewSince = 0;
float g_orbit = 35.0f;        // the camera hook's: where the view stands round the body now
Flick g_flick;                // the camera hook's: the sideways push that walks it round
int g_steps = 0;              // walks round this preview (the log)

void EndPreview(const char* why, uint64_t now) {
    if (!g_previewHeld) return;
    g_previewHeld = false;
    g_previewOn.store(false);
    g_previewTick.store(0);
    xr::NoteViewSnap();  // the quick fade hides the step back into the body
    Log("%s: preview ENDED after %.1f s (%s): the view is back in the body (the quick fade), the head hidden "
        "again through the eyes; walked round %d time(s)",
        kName, static_cast<double>(now - g_previewSince) / 1000.0, why, g_steps);
}

// The control thread (ReadSwitch, every half second): the VR menu's near stop for the page, and
// its one step up when the game's camera did not pose at it.
void KeepTime(uint64_t now) {
    Config c;
    {
        std::lock_guard lock(g_mu);
        c = g_config;
    }
    const bool shown = ingamemenu::PageShown(kPageName);
    if (!shown) {
        g_pageShownSince = 0;
    } else if (!g_pageShownSince) {
        g_pageShownSince = now;
    }
    float keep = PreviewTime(c, g_timeStepped);
    // Only while the slot already holds the near stop asked (so the menu's pause is on and put)
    // and no cutscene has the camera: then a camera that does not pose is waiting for more time.
    const uint64_t call = g_cameraCall.load(std::memory_order_relaxed);
    const uint64_t sinceCall = call && now >= call ? now - call : UINT64_MAX;
    if (shown && keep > 0.0f && std::fabs(clockslot::FocusScale() - keep) < 1.0e-4f && !clockslot::CutsceneNow(now) &&
        StepUp(c, g_timeStepped, now - g_pageShownSince, sinceCall)) {
        g_timeStepped = true;
        keep = PreviewTime(c, true);
        Log("%s: the game did not pose its camera in %.1f s at the VR menu's x%.3f: x%.2f (Mushin's, known to keep "
            "it posing) while the page is shown, from now on this start (creator.txt preview_time)",
            kName, static_cast<double>(now - g_pageShownSince) / 1000.0, c.timeScale, keep);
        g_pageShownSince = now;
    }
    if (keep != g_keepAsked) {
        g_keepAsked = keep;
        ingamemenu::KeepPlayView(kPageName, keep);
    }
}

// --- The body (creator.txt `body heroine`; research 10.4 (a), 10.5 step 2) ---------------------------
// [static, v1053.9.1110.1020] +0x79C140() returns the hero model's package hash; its three callers
// (the hero's spawn +0x7072BD, the respawn path +0xA6C46F and the hero refresh state +0x91A8C0) take
// the registered model of it (+0x79C280). The hook returns the heroine's package instead of the
// hero's while `body heroine` is set, her model is registered in this session, and the VR body can
// run on her rig (RigMapGame.h SwapReady: the hero's own rig read first, no refusal of hers in this
// run). So she appears at the next load or respawn, never live; the flashback's young_hero and
// anything else the game picks are never changed. Nothing is written to the game's save.
constexpr uint32_t kPickModel = 0x79C140;
// push rbx; sub rsp,20h; lea rcx,[rip+..]; call +0x59A960; test al,al; je ..
constexpr uint8_t kPickCode[] = {0x40, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8D, 0x0D};
constexpr uint8_t kPickCode2[] = {0x84, 0xC0, 0x74, 0x2C, 0x48, 0x8D, 0x0D};  // at +0x12
safetyhook::InlineHook g_pickHook;
std::atomic<int> g_pickState{-1};  // -1 not tried, 0 refused, 1 in
std::atomic<int> g_pickSaid{-1};   // the last decision logged (a Pick value)
enum Pick : int { kGameOwn = 0, kSwapped, kNoRig, kNotRegistered, kNotHero };

// The first load of a run (the owner, 2026-12-18: the first spawn was always the hero's): his rig
// names, needed to map hers, were read only from his model worn. Before that, they are read from
// his registered model (+0x79C280's list, appearance::RegisteredModel), if it reads as his
// 655-joint rig (RigMapGame.h NoteHisRigEarly checks the count and the names).
bool ReadHisRigEarly() {
    static std::atomic<bool> tried{false};
    if (tried.exchange(true)) return false;
    const uintptr_t node = appearance::RegisteredModel(appearance::kHeroPackage);
    const bool ok = node && rigmap::NoteHisRigEarly(node);
    Log("%s: BODY: the hero's rig read early from his registered model (%llX): %s", kName,
        static_cast<unsigned long long>(node),
        ok ? "read (the first spawn can be hers)" : "NOT read (the first spawn stays the hero's; hers from the next load)");
    return ok;
}

uint64_t OnPickModel() {
    const uint64_t game = g_pickHook.call<uint64_t>();
    if (!g_heroineWanted.load(std::memory_order_relaxed)) return game;
    Pick pick = kSwapped;
    const char* why = "";
    if (game != appearance::kHeroPackage) {
        pick = kNotHero;  // young_hero (the flashback), her own already, or another
    } else if (!rigmap::SwapReady(&why) && !(ReadHisRigEarly() && rigmap::SwapReady(&why))) {
        pick = kNoRig;
    } else if (!appearance::ModelRegistered(appearance::kHeroinePackage)) {
        pick = kNotRegistered;
    }
    if (g_pickSaid.exchange(pick) != pick) {
        switch (pick) {
            case kSwapped:
                Log("%s: BODY: the game asked for the hero's model: the Legends heroine's given instead (creator.txt "
                    "body heroine or the Body row's Woman); the VR body runs on her rig by name (rigmap lines)",
                    kName);
                break;
            case kNoRig:
                Log("%s: BODY REFUSED: the heroine's model NOT given (%s): the hero's own model", kName, why);
                break;
            case kNotRegistered:
                Log("%s: BODY REFUSED: the heroine's model is not loaded in this session: the hero's own model", kName);
                break;
            default:
                Log("%s: BODY: the game picks a model that is not the hero's (%llX): left as it is", kName,
                    static_cast<unsigned long long>(game));
                break;
        }
    }
    return pick == kSwapped ? appearance::kHeroinePackage : game;
}

// The control thread, once `body heroine` is first read.
void HookPick() {
    if (g_pickState.load() >= 0) return;
    const uintptr_t base = reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
    uint8_t a[sizeof(kPickCode)] = {}, b[sizeof(kPickCode2)] = {};
    if (!Read(base + kPickModel, a, sizeof(a)) || !Read(base + kPickModel + 0x12, b, sizeof(b)) ||
        std::memcmp(a, kPickCode, sizeof(a)) != 0 || std::memcmp(b, kPickCode2, sizeof(b)) != 0) {
        g_pickState.store(0);
        Log("%s: BODY: the game's model pick (+0x%X) is NOT as expected (another game build?): body heroine "
            "refused, the hero's own model",
            kName, kPickModel);
        return;
    }
    g_pickHook = safetyhook::create_inline(reinterpret_cast<void*>(base + kPickModel), reinterpret_cast<void*>(&OnPickModel));
    g_pickState.store(g_pickHook ? 1 : 0);
    Log("%s: BODY: the game's model pick (+0x%X) %s", kName, kPickModel,
        g_pickHook ? "hooked: the heroine's model from the next load or respawn, if her rig maps (body heroine)"
                   : "NOT hooked: body heroine refused, the hero's own model");
}

// creator.txt (the control thread): the config, the page, the save, the slots, the sound hook.
void ReadSwitch(const std::wstring& dir) {
    classes::ReadSwitch(dir);  // classes.txt (the Class row on this page; ClassesGame.h)
    bool present = false;
    const std::string text = switches::SwitchText(dir, kSwitchFile, &present);
    const std::string key = present ? text : std::string("\x01");
    bool hook = false;
    {
        std::lock_guard lock(g_mu);
        g_dir = dir;
        if (!g_read || key != g_configText) {
            g_read = true;
            g_configText = key;
            g_config = ParseConfig(text, present);
            Log("%s: creator.txt %s: %s; preview %s (%.0f cm out, %.0f deg round from the front, the body %.0f "
                "deg %s of the view; the VR menu's pause x%.3f while the page is shown); the Sounds row %s; the "
                "game's hero voice: %s; the game hero's grunts: %s; the class efforts (classsounds): %s; %zu mesh "
                "set(s) from the file; the body: %s%s",
                kName, present ? "read" : "not there (the defaults)", g_config.on ? "ON" : "off",
                g_config.preview ? "on" : "off", g_config.distanceCm, g_config.orbitDeg, std::fabs(g_config.sideDeg),
                g_config.sideDeg >= 0.0f ? "left" : "right", g_config.timeScale,
                !g_config.sounds ? "off" : g_config.soundsTest ? "live, with the hero_outfit test" : "live",
                herovoice::ScopeName(VoiceScope(g_config)), herogrunts::ModeName(GruntsMode(g_config)),
                ClassSoundsMode(g_config) == 1   ? "ON (development: our own bank of the class efforts, with a class)"
                : ClassSoundsMode(g_config) == 2 ? "pack (development: the Legends sound package asked for, with a class)"
                                                 : "off (silence in place of the hero's efforts)",
                g_config.sets.size(),
                g_config.heroine ? "the Legends heroine's (from the next load, if her rig maps)" : "the hero's",
                g_config.unknown ? "; some lines not understood" : "");
            LoadLocked();
            Replan();
            if (g_config.on && g_config.sounds) Log("%s: the Sounds row: %s", kName, kSoundsWhy);
        }
        if (g_config.on && !g_pageAdded) {
            g_pageAdded = true;
            ingamemenu::AddPage(kPageName, Content, Row, 500);
        }
        hook = g_config.on && g_config.sounds && g_config.soundsTest && !g_soundHooked.load();
        if (g_config.on) FollowSlotsLocked();
        UpdateWantedLocked("creator.txt or a loaded slot");
        if (g_config.on) SyncBodyLocked("the model worn");
        g_previewEnabled.store(g_config.on && g_config.preview);
        g_bodyLive.store(g_config.on && g_config.bodyLive);
        g_previewDistance.store(g_config.distanceCm);
        g_previewSide.store(g_config.sideDeg);
        g_previewOrbit.store(g_config.orbitDeg);
    }
    if (g_heroineWanted.load()) HookPick();
    rigmap::KeepHisRig(dir, g_heroineWanted.load(), g_wornKnown.load());  // the first hero of a start hers too
    bool probe = false;
    {
        std::lock_guard lock(g_mu);
        probe = g_config.masakoProbe;
    }
    herovoice::SetMasakoProbe(probe);  // creator.txt `masako_probe`: log only (HeroineVoice.h)
    KeepTime(GetTickCount64());
    ApplyVoice();
    herovoice::Tick(GetTickCount64());
    herogrunts::Tick(GetTickCount64());
    FlushSave();
    if (hook) {
        // Watch hero_outfit from now on (the hero's sound object is learned at the game's next
        // set: a load or an armour change); nothing is forced until a class is chosen.
        const bool ok = gamesound::ForceSwitch(kHeroOutfit, 0);
        g_soundHooked.store(ok);
        Log("%s: class sounds: %s", kName,
            ok ? "the game's hero_outfit switch is watched" : "NOT possible (Wwise's SetSwitch differs): the row does nothing");
        g_planVersion.fetch_add(1, std::memory_order_relaxed);
    }
}

// --- The body bridge (creator.txt `body_live`; BodyBridge.h, research 13) ----------------------------
// [static, v1053.9.1110.1020] AutoSaveGameState's native (+0xD08F40) jumps to +0x987250 ("lea rcx,
// [the flow +0x1CF52B0]; jmp +0x525AA0"), which is "mov r8b, 1; xor edx, edx; jmp +0x525AB0": the
// game's autosave request (EquipmentGame.cpp hooks +0x525AB0 read only, so only these two are
// byte-checked). No argument; it queues the flow's save request when the flow allows a save, else
// nothing (the bridge then sees no auto.sav written and refuses).
constexpr uint32_t kAutoSaveAsk = 0x987250;
constexpr uint8_t kAutoSaveAskCode[] = {0x48, 0x8D, 0x0D, 0x59, 0xE0, 0x36, 0x01, 0xE9, 0x44, 0xE8, 0xB9, 0xFF};
constexpr uint32_t kAutoSaveFlag = 0x525AA0;
constexpr uint8_t kAutoSaveFlagCode[] = {0x41, 0xB0, 0x01, 0x33, 0xD2, 0xE9, 0x06, 0x00, 0x00, 0x00};
constexpr uintptr_t kHeroMatrix = 0x150;  // the hero's world matrix: x axis, y axis, z axis, place (cm)
constexpr uintptr_t kHeroMount = 0xAE8;   // the horse he rides, or 0 (AnimalKind.h kMount)
constexpr float kFightRadiusCm = 3500.0f;
constexpr uint64_t kFightLookMs = 1000;

bodybridge::Bridge g_bridge;  // the game's thread
int g_saveAskState = -1;      // -1 not checked, 0 not as expected, 1 checked

using AutoSaveFn = void(__fastcall*)();
bool CallAutoSave(uintptr_t fn) {
    __try {
        reinterpret_cast<AutoSaveFn>(fn)();
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// The game's autosave asked (the game's thread). False with `why`.
bool AskAutoSave(std::string* why) {
    const uintptr_t base = reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
    if (g_saveAskState < 0) {
        uint8_t a[sizeof(kAutoSaveAskCode)] = {}, b[sizeof(kAutoSaveFlagCode)] = {};
        const bool same = Read(base + kAutoSaveAsk, a, sizeof(a)) && Read(base + kAutoSaveFlag, b, sizeof(b)) &&
                          std::memcmp(a, kAutoSaveAskCode, sizeof(a)) == 0 &&
                          std::memcmp(b, kAutoSaveFlagCode, sizeof(b)) == 0;
        g_saveAskState = same ? 1 : 0;
        Log("%s: body bridge: the game's autosave request (+0x%X -> +0x%X) %s", kName, kAutoSaveAsk, kAutoSaveFlag,
            same ? "found" : "NOT as expected (another game build?): the bridge cannot swap in play");
    }
    if (g_saveAskState != 1) {
        *why = "the game's autosave request is not as expected";
        return false;
    }
    if (!CallAutoSave(base + kAutoSaveAsk)) {
        *why = "the call faulted";
        return false;
    }
    return true;
}

// The creator's record of auto.sav is the look now (so the load brings this look and body back).
bool AutoKept() {
    std::lock_guard lock(g_mu);
    for (const SlotLook& sl : g_saved.slots) {
        if (sl.slot == "auto.sav") return SameAs(g_saved, sl);
    }
    return false;
}

void PublishBridge() {
    const bodybridge::Status s = g_bridge.Now();
    g_bridgeStatus.store(static_cast<uint32_t>(s.phase) | static_cast<uint32_t>(s.wait) << 8 |
                             static_cast<uint32_t>(s.fail) << 16 | (s.closing ? 1u << 24 : 0u),
                         std::memory_order_relaxed);
    g_bridgeBusy.store(g_bridge.Busy(), std::memory_order_relaxed);
}

void BridgeTick(const feature::ImageCtx& c) {
    bodybridge::In in;
    in.now = c.nowMs;
    in.live = g_bodyLive.load(std::memory_order_relaxed);
    if (!in.live && g_bridge.phase() == bodybridge::Phase::Off) return;
    in.clicks = g_bodyClicks.load();  // before the choice: a click seen has its choice set
    const bodybridge::Phase phase = g_bridge.phase();
    in.hero = c.jin;
    in.wantHer = g_heroineWanted.load(std::memory_order_relaxed);
    in.wornKnown = g_wornKnown.load(std::memory_order_relaxed) && c.jin &&
                   g_wornPawn.load(std::memory_order_relaxed) == c.jin;
    in.wornHer = g_heroineWorn.load(std::memory_order_relaxed);
    const bool differs = in.wornKnown && in.wantHer != in.wornHer;
    if (phase == bodybridge::Phase::Idle && !differs) {
        (void)g_bridge.Tick(in);  // nothing to do: no reads of the game
        PublishBridge();
        return;
    }
    if (in.wantHer && differs) {
        const char* why = "";
        in.herNever = g_pickState.load() == 0;  // the pick is not as expected: another game build
        in.herReady = g_pickState.load() == 1 && rigmap::SwapReady(&why) &&
                      appearance::ModelRegistered(appearance::kHeroinePackage);
        in.herWhy = g_pickState.load() != 1                                       ? "the game's model pick is not hooked"
                    : *why                                                        ? why
                    : !appearance::ModelRegistered(appearance::kHeroinePackage) ? "her model is not loaded in this session"
                                                                                  : "";
    }
    if (c.jin) {
        float m[16] = {};
        if (Read(c.jin + kHeroMatrix, m, sizeof(m)) && std::isfinite(m[12]) && std::isfinite(m[13]) &&
            std::isfinite(m[14])) {
            in.at[0] = m[12];
            in.at[1] = m[13];
            in.at[2] = m[14];
            in.yawDeg = std::atan2(m[1], m[0]) * 57.2957795f;
            in.atKnown = true;
        }
        in.mounted = Get<uintptr_t>(c.jin + kHeroMount, 0) != 0;
    }
    in.play = c.gameplay && !c.cutscene && !c.menu;
    in.vrMenu = ingamemenu::Shown();
    in.gameMenu = mainmenu::GameMenuUp();
    in.down = realhit::JinIsDead() || realhit::JinIsDowned();
    in.placing = placejin::Busy();
    if (phase == bodybridge::Phase::Waiting || phase == bodybridge::Phase::Saving || phase == bodybridge::Phase::Keeping) {
        static uint64_t looked = 0;
        static bool fight = false;
        if (c.nowMs - looked >= kFightLookMs) {
            looked = c.nowMs;
            debugtools::NearFoe listed[32];
            debugtools::FoeCount count;
            debugtools::AllFoesNear(listed, 32, kFightRadiusCm, &count);
            fight = count.aware > 0;
        }
        in.fight = fight;
    }
    if (phase == bodybridge::Phase::Waiting || phase == bodybridge::Phase::Saving || phase == bodybridge::Phase::Keeping ||
        phase == bodybridge::Phase::Loading) {
        static uint32_t autoWrites = 0;
        const equipment::SlotFeed feed = equipment::SlotFeedNow();
        if (feed.lastWritten == "auto.sav") autoWrites = feed.writes;
        in.autoWrites = autoWrites;
        in.saveWatched = feed.hooked;
        in.otherSlot = !feed.lastRead.empty() && feed.lastRead != "auto.sav";
    }
    if (phase == bodybridge::Phase::Keeping) in.kept = AutoKept();
    const bodybridge::Out o = g_bridge.Tick(in);
    if (!o.line.empty()) Log("%s: body bridge: %s", kName, o.line.c_str());
    std::string why;
    switch (o.act) {
        case bodybridge::Act::AskSave: {
            const std::string said = g_bridge.Done(AskAutoSave(&why), why);
            if (!said.empty()) Log("%s: body bridge: %s", kName, said.c_str());
            break;
        }
        case bodybridge::Act::QueueLoad: {
            bool lasting = false;
            const bool ok = mainmenu::MenuQueueLoad(mainmenu::kSlotAuto, &why, &lasting);
            if (ok) Log("%s: body bridge: %s", kName, why.c_str());
            const std::string said = g_bridge.Done(ok, why);
            if (!said.empty()) Log("%s: body bridge: %s", kName, said.c_str());
            break;
        }
        case bodybridge::Act::PlaceBack:
            placejin::Request(o.placeAt[0], o.placeAt[1], o.placeAt[2], o.placeYawDeg, true, "the body bridge");
            break;
        case bodybridge::Act::CloseMenu:
            PublishBridge();  // busy before the menu is gone: the spirit start's moment stays open
            ingamemenu::Close("the body chosen on the Samurai page: a moment of dark, then the page again");
            break;
        case bodybridge::Act::OpenPage:
            ingamemenu::OpenPage(kPageName, "the body change is over");
            break;
        default:
            break;
    }
    PublishBridge();
}

class TableRowFeature final : public feature::Feature {
public:
    std::string_view Name() const override { return "creator"; }
    std::wstring_view Switch() const override { return kSwitchFile; }
    void ReadSwitch(const feature::SwitchView& v) override { creator::ReadSwitch(v.Dir()); }
    void OnImage(const feature::ImageCtx& c) override {
        if (!c.menu) OnImageGame(c.jin, c.nowMs);
        BridgeTick(c);
    }
};
TableRowFeature g_tableRow;

}  // namespace

bool PreviewView(uintptr_t jin, const float root[3], float front, const float centre[16], float pose[16],
                 uint64_t now) {
    g_cameraCall.store(now, std::memory_order_relaxed);
    const bool enabled = g_previewEnabled.load(std::memory_order_relaxed);
    const float distance = g_previewDistance.load(std::memory_order_relaxed);
    const float side = g_previewSide.load(std::memory_order_relaxed);
    const bool wanted = enabled && ingamemenu::PageShown(kPageName);
    if (g_previewHeld && now - g_previewLast > kPreviewFreshMs) {
        EndPreview("the play view was gone: a cutscene, a load or a game menu", now);
    }
    if (!wanted) {
        EndPreview(enabled ? "the page or the menu closed" : "creator.txt's preview is off", now);
        return false;
    }
    if (!jin) {
        EndPreview("the hero is not known", now);
        return false;
    }
    if (g_flickReset.exchange(false, std::memory_order_relaxed)) g_flick.Reset();
    float stickX = 0.0f, stickY = 0.0f;
    const int step = ingamemenu::Stick(&stickX, &stickY) ? g_flick.Update(stickX, stickY) : 0;
    const bool fresh = !g_previewHeld || jin != g_previewJin;
    if (fresh || step != 0) {
        const float orbit = fresh ? g_previewOrbit.load(std::memory_order_relaxed) : OrbitAfter(g_orbit, step);
        Preview p;
        if (!Latch(centre, root, front, distance, side, orbit, &p)) {
            EndPreview("the hero's place or facing could not be read", now);
            return false;
        }
        // A walk round latches again from the head as it is now (`centre`, before the preview's
        // move): the body is `side` left of where the player looks at that moment.
        g_preview = p;
        g_orbit = orbit;
        xr::NoteViewSnap();  // the quick fade: dark before the new place reaches the headset
        if (fresh) {
            g_previewJin = jin;
            g_previewHeld = true;
            g_previewSince = now;
            g_steps = 0;
            g_previewOn.store(true);
            Log("%s: preview ON (the quick fade): the view %.0f cm from the hero, %.0f deg round from the hero's "
                "front (%s), at the eyes' own height, the body %.0f deg %s of where you look (turned %.0f deg); the head, "
                "mask and helmet shown, nothing of the first-person body edits (the game's own pose); a stick "
                "pushed sideways walks round %.0f deg",
                kName, distance, std::fabs(orbit), orbit > 0.5f ? "its left" : orbit < -0.5f ? "its right" : "in front",
                std::fabs(side), side >= 0.0f ? "left" : "right", g_preview.turn * 57.2957795f, kOrbitStepDeg);
        } else {
            ++g_steps;
            Log("%s: preview: walked round to the %s (the quick fade): now %.0f deg round from the hero's front",
                kName, step > 0 ? "right" : "left", orbit);
        }
    }
    ApplyPreview(g_preview, pose);
    headwear::LeaveFirstPerson();  // his head drawn in the view at once (not 150 ms later)
    g_previewLast = now;
    g_previewTick.store(now);
    return true;
}

bool BodyChanging() { return g_bridgeBusy.load(std::memory_order_relaxed); }

bool PreviewActive() {
    const uint64_t tick = g_previewTick.load(std::memory_order_relaxed);
    const uint64_t now = GetTickCount64();
    return tick && now >= tick && now - tick <= kPreviewFreshMs;
}

feature::Feature& TableRow() { return g_tableRow; }

}  // namespace tsv::creator
