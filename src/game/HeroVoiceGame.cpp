#include "game/HeroVoiceGame.h"

#include <windows.h>

#include <atomic>
#include <cstring>
#include <mutex>
#include <string>

#include <safetyhook.hpp>

#include "common/Log.h"
#include "game/ClassSounds.h"
#include "game/GameSound.h"
#include "game/HeroineVoice.h"
#include "game/LegendsBridgeGame.h"
#include "platform/CrashGuard.h"

namespace tsv::herovoice {
namespace {

constexpr const char* kName = "voice";

// The line resolver +0xAC8290(out, line, speaker, a4, pawn) [static, v1053.9.1110.1020]: the four
// register arguments spilled, eight pushes, a 0x108 frame. `out`: [out+8] the found file's name
// (a counted string: its characters at +4, empty when not found), [out+0x10] the found entry (-1
// when not), [out+0x30] the reason when not found. With a pawn of kind 0xE..0x11 whose
// [pawn+0x3EA0] is set, that voice replaces `speaker` (+0xAC8430: a Legends session's class voice).
constexpr uintptr_t kResolve = 0xAC8290;
constexpr uint8_t kResolveBytes[] = {0x4C, 0x89, 0x4C, 0x24, 0x20, 0x4C, 0x89, 0x44, 0x24, 0x18, 0x48,
                                     0x89, 0x54, 0x24, 0x10, 0x48, 0x89, 0x4C, 0x24, 0x08, 0x55, 0x53,
                                     0x56, 0x57, 0x41, 0x54, 0x41, 0x55, 0x41, 0x56, 0x41, 0x57, 0x48,
                                     0x8D, 0x6C, 0x24, 0xF8, 0x48, 0x81, 0xEC, 0x08, 0x01, 0x00, 0x00};
constexpr uintptr_t kOutName = 0x08, kOutEntry = 0x10;
constexpr uintptr_t kPawnVoice = 0x3EA0;
constexpr int kMostLineLogs = 300;  // one line each, then the minute's tally only
constexpr uint64_t kTallyMs = 60000;

std::atomic<int> g_option{0};
std::atomic<int> g_scope{static_cast<int>(Scope::Off)};
std::atomic<int> g_hookState{-1};  // -1 not tried, 0 refused, 1 in
safetyhook::InlineHook g_hook;
std::mutex g_installMu;

std::mutex g_tallyMu;
Tally g_tally;  // g_tallyMu
std::atomic<int> g_lineLogs{0};
uint64_t g_tallyFrom = 0;  // Tick's

// The Masako probe (HeroineVoice.h, creator.txt `masako_probe`): log only.
std::atomic<bool> g_probeOn{false};
std::mutex g_probeMu;
heroine::MasakoProbe g_probe;  // g_probeMu
bool g_probeSummed = false;    // g_probeMu: the summary logged

bool Read(uintptr_t address, void* out, size_t size) {
    if (address < 0x10000) return false;
    __try {
        std::memcpy(out, reinterpret_cast<const void*>(address), size);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// The found file's name ("<line>~<speaker>+<take>"), printable characters only; "" none.
void FoundName(uintptr_t out, char* name, size_t size) {
    name[0] = 0;
    uintptr_t str = 0;
    if (!Read(out + kOutName, &str, sizeof(str)) || str < 0x10000) return;
    char buf[96] = {};
    if (!Read(str + 4, buf, sizeof(buf) - 1)) return;
    size_t n = 0;
    for (; n + 1 < size && n < sizeof(buf) - 1 && buf[n]; ++n) {
        if (buf[n] < 0x20 || buf[n] > 0x7E) break;
        name[n] = buf[n];
    }
    name[n] = 0;
}

bool Found(uintptr_t out) {
    uint64_t entry = ~0ull;
    return Read(out + kOutEntry, &entry, sizeof(entry)) && entry != ~0ull;
}

const char* ActName(Act a) {
    switch (a) {
        case Act::Class: return "the class's voice";
        case Act::Silence: return "silence (no class chosen)";
        default: return "kept (the hero's own)";
    }
}

uintptr_t __fastcall OnResolve(uintptr_t out, uint64_t line, uint64_t speaker, uint64_t a4, uintptr_t pawn) {
    const Scope scope = static_cast<Scope>(g_scope.load(std::memory_order_relaxed));
    if (speaker != kHeroSpeaker || scope == Scope::Off) return g_hook.call<uintptr_t>(out, line, speaker, a4, pawn);
    const int option = g_option.load(std::memory_order_relaxed);
    const Decision d = Decide(line, speaker, option, scope);
    // The pawn's own voice field (a Legends class voice) would replace the speaker in the resolver.
    uint64_t pawnVoice = ~0ull;
    if (pawn) Read(pawn + kPawnVoice, &pawnVoice, sizeof(pawnVoice));
    // creator.txt `masako_probe` (HeroineVoice.h): the same line asked once with the speaker
    // `masako` BEFORE the real call, into the same `out` (the real call below writes it again, as
    // the silence's second ask already does); its answer only logged. Not with the pawn's own
    // voice field set (the resolver would use that voice, not hers).
    if (g_probeOn.load(std::memory_order_relaxed) && (!pawn || pawnVoice == ~0ull)) {
        const int at = heroine::EffortLineOf(line);
        bool ask = false;
        if (at >= 0) {
            std::lock_guard lock(g_probeMu);
            ask = g_probe.Wants(at);
        }
        if (ask) {
            g_hook.call<uintptr_t>(out, line, heroine::kMasakoHash, a4, pawn);
            char hers[96];
            FoundName(out, hers, sizeof(hers));
            const bool found = Found(out) && heroine::MasakoFile(hers);
            std::string note, sum;
            {
                std::lock_guard lock(g_probeMu);
                note = g_probe.Note(at, found);
                if (!note.empty() && g_probe.Done() && !g_probeSummed) {
                    g_probeSummed = true;
                    sum = g_probe.Summary();
                }
            }
            if (!note.empty()) Log("%s%s%s", note.c_str(), found ? ": " : "", found ? hers : "");
            if (!sum.empty()) Log("%s", sum.c_str());
        }
    }
    uintptr_t r = g_hook.call<uintptr_t>(out, d.line, d.speaker, a4, pawn);
    bool found = Found(out);
    char name[96];
    FoundName(out, name, sizeof(name));
    // The resolver's one-speaker fallback (HeroVoice.h): a line only the hero has comes back as his
    // file whatever the speaker. Asked again with a line no file has: the resolver releases the found
    // name and writes its own "not found", so the caller plays nothing.
    bool caught = false;
    char heroName[96] = {};
    if (MustSilence(d.act, found, IsHeroFile(name))) {
        std::memcpy(heroName, name, sizeof(heroName));
        r = g_hook.call<uintptr_t>(out, kNoLine, kSilentSpeaker, a4, pawn);
        found = Found(out);
        FoundName(out, name, sizeof(name));
        caught = true;
    }
    {
        std::lock_guard lock(g_tallyMu);
        ++g_tally.asked;
        if (d.act == Act::Keep) {
            ++g_tally.kept;
        } else if (d.act == Act::Class) {
            ++(found ? g_tally.classPlayed : g_tally.classNone);
        } else {
            ++g_tally.silenced;
        }
        if (caught) ++g_tally.heroCaught;
        // A file of the hero's own found for a line the mod took over: the swap did not hold.
        if (d.act != Act::Keep && found && IsHeroFile(name)) ++g_tally.heroPlayed;
    }
    if (g_lineLogs.fetch_add(1, std::memory_order_relaxed) < kMostLineLogs) {
        const char* lineName = LineName(line);
        const char* toName = d.renamed ? LineName(d.line) : nullptr;
        Log("%s: the hero's line %s%s%016llX%s: %s%s%s -> %s%s%s%s%s",
            kName, lineName ? lineName : "", lineName ? " (" : "", static_cast<unsigned long long>(line),
            lineName ? ")" : "", ActName(d.act), toName ? ", as " : "", toName ? toName : "",
            found ? "PLAYS " : d.act == Act::Keep ? "not found " : "SILENT (no such file)",
            found ? name : "",
            caught ? "; the resolver's one-speaker fallback gave the hero's own " : "", caught ? heroName : "",
            pawn && pawnVoice != ~0ull ? " [the pawn's own voice field is set: the game may use it]" : "");
    }
    return r;
}

void Install() {
    std::lock_guard lock(g_installMu);
    if (g_hookState.load() >= 0) return;
    if (crash::SafeMode()) {
        g_hookState.store(0);
        Log("%s: safe mode: the hero's lines are the game's own", kName);
        return;
    }
    const uintptr_t base = reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
    uint8_t bytes[sizeof(kResolveBytes)] = {};
    if (!Read(base + kResolve, bytes, sizeof(bytes)) || std::memcmp(bytes, kResolveBytes, sizeof(bytes)) != 0) {
        g_hookState.store(0);
        Log("%s: the game's line resolver +0x%X is NOT as expected (another game build?): the hero's lines are the "
            "game's own",
            kName, static_cast<unsigned>(kResolve));
        return;
    }
    g_hook = safetyhook::create_inline(reinterpret_cast<void*>(base + kResolve), reinterpret_cast<void*>(&OnResolve));
    g_hookState.store(g_hook ? 1 : 0);
    Log("%s: the game's line resolver +0x%X %s", kName, static_cast<unsigned>(kResolve),
        g_hook ? "hooked: each line in the hero's voice goes to the chosen class voice or to silence"
               : "NOT hooked (the hook could not go in): the hero's lines are the game's own");
}

}  // namespace

void Set(int option, Scope scope) {
    const int was = g_option.exchange(option);
    const int wasScope = g_scope.exchange(static_cast<int>(scope));
    if (scope != Scope::Off) Install();
    static std::atomic<bool> s_said{false};
    if (was != option || wasScope != static_cast<int>(scope) || !s_said.exchange(true)) {
        const char* speaker = option > 0 && option < kClassCount ? kClassSpeakers[option] : "";
        Log("%s: the hero's voice: %s; the onryō's voice: %s%s%s (the line resolver %s)", kName, ScopeName(scope),
            scope == Scope::Off ? "the game's hero" : *speaker ? "the class voice `" : "none: silence",
            scope != Scope::Off && *speaker ? speaker : "", scope != Scope::Off && *speaker ? "`" : "",
            g_hookState.load() == 1 ? "hooked" : g_hookState.load() == 0 ? "NOT hooked" : "not needed");
    }
}

void SetMasakoProbe(bool on) {
    if (g_probeOn.exchange(on) == on) return;
    std::string sum;
    {
        std::lock_guard lock(g_probeMu);
        sum = g_probe.Summary();
    }
    Log("%s: the Masako probe (creator.txt masako_probe) %s: %s", kName, on ? "ON" : "off",
        on ? "each of the hero's 17 effort lines asked once more with the speaker `masako` (log only, nothing "
             "played or changed), with the hero's voice taken by the mod (`voice` on or barks)"
           : sum.c_str());
}

void Tick(uint64_t nowMs) {
    if (!g_tallyFrom) g_tallyFrom = nowMs;
    if (nowMs - g_tallyFrom < kTallyMs) return;
    Tally t;
    {
        std::lock_guard lock(g_tallyMu);
        t = g_tally;
        g_tally = Tally{};
    }
    const unsigned seconds = static_cast<unsigned>((nowMs - g_tallyFrom) / 1000);
    g_tallyFrom = nowMs;
    if (g_hookState.load() != 1 || !t.Any()) return;
    Log("%s: %s", kName, TallyLine(t, seconds).c_str());
}

}  // namespace tsv::herovoice

namespace tsv::herogrunts {
namespace {

constexpr const char* kName = "grunts";
constexpr uint64_t kTallyMs = 60000;

std::atomic<int> g_mode{static_cast<int>(Mode::On)};  // the game's own until the creator says
std::atomic<int> g_option{0};
std::atomic<bool> g_set{false};
// Per watched event: posts and drops this period, and whether its first post was logged.
std::atomic<uint32_t> g_posted[kWatchedCount];
std::atomic<uint32_t> g_dropped[kWatchedCount];
std::atomic<bool> g_seen[kWatchedCount];
std::atomic<bool> g_classSaid{false};
uint64_t g_tallyFrom = 0;  // Tick's

// The class efforts (ClassSounds.h).
constexpr int kMostClassLogs = 20;  // the first posts one line each, then the minute's tally
std::atomic<bool> g_classOn{false};
std::atomic<int> g_classMode{0};
std::atomic<int> g_classOption{0};
std::atomic<uint64_t> g_pendingObject{0};  // the hero's effort's object, asked for (0: none)
std::atomic<uint64_t> g_pendingAt{0};
std::atomic<uint64_t> g_gameOwnAt{0};      // the game's own last post of the class effort
std::atomic<uint32_t> g_cAsked{0}, g_cPlayed{0}, g_cNotPlayed{0}, g_cGameOwn{0}, g_cSkipped{0}, g_cStale{0},
    g_cSwitchFails{0};
std::atomic<int> g_classLogs{0};
thread_local bool t_ourPost = false;  // PostPending's own post passing the PostEvent hook

bool ClassActive() {
    return g_classOn.load(std::memory_order_relaxed) && g_classOption.load(std::memory_order_relaxed) > 0 &&
           legendsbridge::ClassSoundsHeld();
}

}  // namespace

void SetClassSounds(int mode, int option) {
    const bool on = mode != 0;
    const bool wasOn = g_classOn.exchange(on);
    const int was = g_classOption.exchange(option);
    const int wasMode = g_classMode.exchange(mode);
    legendsbridge::SetClassSounds(option > 0 ? mode : 0);
    if (wasOn == on && was == option && wasMode == mode) return;
    Log("%s: the class efforts (creator.txt `classsounds`): %s%s%s", kName,
        classsounds::ModeName(static_cast<classsounds::Mode>(mode)),
        on ? (option > 0 ? ", the class " : ", no class chosen (nothing asked for)") : "",
        on && option > 0 ? classsounds::ArchetypeName(option) : "");
}

void Set(Mode mode, int option) {
    const int was = g_mode.exchange(static_cast<int>(mode));
    const int wasOption = g_option.exchange(option);
    if (was == static_cast<int>(mode) && wasOption == option && g_set.exchange(true)) return;
    g_classSaid.store(false);
    const char* speaker = option > 0 && option < herovoice::kClassCount ? herovoice::kClassSpeakers[option] : "";
    Log("%s: the game hero's efforts and breaths: %s; %d event(s) watched at PostEvent (each logged the first time it "
        "is posted, a %u s tally); the onryō's own efforts: %s",
        kName, ModeName(mode), kWatchedCount, static_cast<unsigned>(kTallyMs / 1000),
        mode == Mode::On ? "the game's hero's"
        : *speaker      ? "silence (the class's effort 0x0F446139 is in legends_mode_sound, which story does not load)"
                        : "silence (no class chosen)");
}

bool DropPosted(uint32_t event, uint64_t object) {
    const int i = Find(event);
    if (i < 0) return false;
    if (event == classsounds::kClassEffort && !t_ourPost) {
        g_gameOwnAt.store(GetTickCount64(), std::memory_order_relaxed);  // the game's own post
        g_cGameOwn.fetch_add(1, std::memory_order_relaxed);
    }
    const Mode mode = static_cast<Mode>(g_mode.load(std::memory_order_relaxed));
    const bool drop = Drops(mode, kWatched[i].kind);
    g_posted[i].fetch_add(1, std::memory_order_relaxed);
    if (drop) g_dropped[i].fetch_add(1, std::memory_order_relaxed);
    if (!g_seen[i].exchange(true, std::memory_order_relaxed)) {
        Log("%s: event 0x%08X (%s: %s) posted on object %llu: %s (the first time this session)", kName, event,
            KindName(kWatched[i].kind), kWatched[i].what, static_cast<unsigned long long>(object),
            drop ? "DROPPED" : "kept");
    }
    const bool classNow = drop && kWatched[i].kind == Kind::Effort && ClassActive();
    if (classNow && object) {
        g_pendingObject.store(object, std::memory_order_relaxed);
        g_pendingAt.store(GetTickCount64(), std::memory_order_relaxed);
        g_cAsked.fetch_add(1, std::memory_order_relaxed);
    }
    if (drop && kWatched[i].kind == Kind::Effort && g_option.load(std::memory_order_relaxed) > 0 &&
        !g_classSaid.exchange(true, std::memory_order_relaxed)) {
        if (classNow) {
            Log("%s: the hero's effort dropped with a class chosen: the class's own effort 0x0F446139 is asked for on "
                "object %llu (the class efforts are loaded: creator.txt `classsounds`)",
                kName, static_cast<unsigned long long>(object));
        } else {
            Log("%s: the hero's effort dropped with a class chosen: silence (the class's own effort 0x0F446139 is in "
                "legends_mode_sound, which story does not load; creator.txt `classsounds on` asks for it: %s)",
                kName,
                !g_classOn.load(std::memory_order_relaxed) ? "not on"
                                                           : "on, but neither our bank is loaded nor the package's request held (see the "
                                                             "`classbank:` and `classsounds:` lines)");
        }
    }
    return drop;
}

void PostPending(uint64_t nowMs) {
    const uint64_t object = g_pendingObject.exchange(0, std::memory_order_relaxed);
    if (!object) return;
    const uint64_t at = g_pendingAt.load(std::memory_order_relaxed);
    const int option = g_classOption.load(std::memory_order_relaxed);
    if (!ClassActive()) return;  // the class or the request went since it was asked
    if (at && nowMs > at && nowMs - at > classsounds::kStaleMs) {
        g_cStale.fetch_add(1, std::memory_order_relaxed);
        return;
    }
    if (classsounds::GameOwnRecent(nowMs, g_gameOwnAt.load(std::memory_order_relaxed))) {
        g_cSkipped.fetch_add(1, std::memory_order_relaxed);
        return;
    }
    const uint32_t value = classsounds::ArchetypeValue(option);
    const bool player = gamesound::SetSwitchNow(classsounds::kHeroPlayer, classsounds::kLocal, object);
    const bool archetype = gamesound::SetSwitchNow(classsounds::kArchetype, value, object);
    if (!player || !archetype) g_cSwitchFails.fetch_add(1, std::memory_order_relaxed);
    t_ourPost = true;
    const uint32_t playing = gamesound::PostEventNow(classsounds::kClassEffort, object);
    t_ourPost = false;
    g_cPlayed.fetch_add(playing ? 1 : 0, std::memory_order_relaxed);
    g_cNotPlayed.fetch_add(playing ? 0 : 1, std::memory_order_relaxed);
    if (g_classLogs.fetch_add(1, std::memory_order_relaxed) < kMostClassLogs) {
        Log("%s: the class effort 0x0F446139 (%s, value 0x%08X) on object %llu: %s (playing id %u; switches "
            "hero_player=local %s, hero_legends_archetype %s)",
            kName, classsounds::ArchetypeName(option), value, static_cast<unsigned long long>(object),
            playing ? "PLAYED" : "NOT played (Wwise gave no playing id: the event not in Wwise?)", playing,
            player ? "set" : "REFUSED", archetype ? "set" : "REFUSED");
    }
}

void Tick(uint64_t nowMs) {
    if (!g_tallyFrom) g_tallyFrom = nowMs;
    if (nowMs - g_tallyFrom < kTallyMs) return;
    Tally t;
    for (int i = 0; i < kWatchedCount; ++i) {
        t.posted[i] = g_posted[i].exchange(0, std::memory_order_relaxed);
        t.dropped[i] = g_dropped[i].exchange(0, std::memory_order_relaxed);
    }
    const unsigned seconds = static_cast<unsigned>((nowMs - g_tallyFrom) / 1000);
    g_tallyFrom = nowMs;
    classsounds::Tally c;
    c.asked = g_cAsked.exchange(0, std::memory_order_relaxed);
    c.played = g_cPlayed.exchange(0, std::memory_order_relaxed);
    c.notPlayed = g_cNotPlayed.exchange(0, std::memory_order_relaxed);
    c.gameOwn = g_cGameOwn.exchange(0, std::memory_order_relaxed);
    c.skipped = g_cSkipped.exchange(0, std::memory_order_relaxed);
    c.stale = g_cStale.exchange(0, std::memory_order_relaxed);
    c.switchFails = g_cSwitchFails.exchange(0, std::memory_order_relaxed);
    if (c.Any()) Log("%s: %s", kName, classsounds::TallyLine(c, seconds).c_str());
    if (!t.Any()) return;
    Log("%s: %s", kName, TallyLine(t, seconds).c_str());
}

}  // namespace tsv::herogrunts
