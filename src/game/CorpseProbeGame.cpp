#include "game/CorpseProbeGame.h"

#include <windows.h>

#include <atomic>
#include <cmath>
#include <cstring>
#include <mutex>
#include <string>

#include "common/Log.h"
#include "debug/DebugTools.h"
#include "feature/Feature.h"
#include "game/CorpseProbe.h"

namespace tsv::corpseprobe {
namespace {

constexpr wchar_t kSwitch[] = L"corpse_probe.txt";
constexpr int kMostBodies = 24;
constexpr int kMostWatched = 48;
constexpr uint64_t kScanMs = 200;    // the living near the player, looked for this often
constexpr uint64_t kFieldsMs = 100;  // a body's fields, compared this often

uintptr_t g_base = 0;
std::atomic<bool> g_ready{false};  // the code is as read (CorpseProbe.h kCode)

std::mutex g_configLock;
Config g_config;  // g_configLock
bool g_said = false;

// No C++ objects here: it must not need unwinding.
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
bool ReadValue(uintptr_t address, T* out) {
    return Read(address, out, sizeof(T));
}

double Seconds() {
    static const double perTick = [] {
        LARGE_INTEGER f{};
        QueryPerformanceFrequency(&f);
        return 1.0 / static_cast<double>(f.QuadPart);
    }();
    LARGE_INTEGER now{};
    QueryPerformanceCounter(&now);
    return static_cast<double>(now.QuadPart) * perTick;
}

World ReadWorld() {
    World w;
    ReadValue(g_base + kClock, &w.clock);
    ReadValue(g_base + kPaused, &w.paused);
    ReadValue(g_base + kPeople, &w.people);
    uintptr_t camera = 0;
    w.camera = ReadValue(g_base + kCamera, &camera) && Read(camera + kCameraPlace, w.cameraAt, sizeof(w.cameraAt)) &&
               std::isfinite(w.cameraAt[0] + w.cameraAt[1] + w.cameraAt[2]);
    return w;
}

// The cleanup's entry of a person: the second list holds his queue thing, the first the person
// himself. A copy of the list in small blocks; an entry that moves meanwhile is seen next time.
void ReadQueue(uintptr_t person, Fields* f) {
    uintptr_t owner = 0, thing = 0;
    if (ReadValue(person + kQueueOwner, &owner)) ReadValue(owner + kQueueThing, &thing);
    for (int l = 0; l < 2; ++l) {
        uintptr_t entries = 0;
        int32_t count = 0;
        const uintptr_t list = g_base + kCleanup + kLists[l];
        if (!ReadValue(list, &entries) || !ReadValue(list + 8, &count) || !entries || count <= 0 || count > kMostEntries) {
            continue;
        }
        struct Entry {
            uintptr_t thing;
            int32_t deadline;
            float distance;
        } block[32];
        static_assert(sizeof(Entry) == kEntrySize);
        for (int i = 0; i < count; i += 32) {
            const int n = count - i < 32 ? count - i : 32;
            if (!Read(entries + static_cast<uintptr_t>(i) * kEntrySize, block, sizeof(Entry) * static_cast<size_t>(n))) break;
            for (int k = 0; k < n; ++k) {
                if (block[k].thing != (l ? thing : person) || !block[k].thing) continue;
                f->list = l + 1;
                f->deadline = block[k].deadline;
                f->distance = block[k].distance;
                return;
            }
        }
    }
}

bool ReadFields(uintptr_t person, Fields* f) {
    *f = Fields{};
    uintptr_t palette = 0;
    if (!ReadValue(person + deathprobe::kLifeState, &f->life) || !ReadValue(person + kLifeChanged, &f->lifeChanged) ||
        !ReadValue(person + kDeferRule, &f->rule) || !ReadValue(person + kFlags, &f->flags) ||
        !ReadValue(person + deathprobe::kPalette, &palette) || !Read(person + deathprobe::kPlace, f->at, sizeof(f->at))) {
        return false;
    }
    f->palette = palette >= 0x10000;
    uintptr_t member = 0, named = 0, roster = 0, encounter = 0, director = 0;
    f->member = ReadValue(person + kMember, &member) && ReadValue(member + kMemberPerson, &named) && named == person &&
                ReadValue(member + kMemberState, &f->memberState) && ReadValue(member + kMemberRoster, &roster) &&
                ReadValue(roster + kRosterEncounter, &encounter) && ReadValue(encounter + kState, &f->state) &&
                ReadValue(encounter + kDeferAfter, &f->deferAfter) && ReadValue(encounter + kForceAfter, &f->forceAfter);
    if (f->member && ReadValue(encounter + kDirector, &director)) ReadValue(director + kDirectorState, &f->director);
    ReadQueue(person, f);
    return true;
}

// --- The living near the player (the game's thread only) ----------------------------------------------
struct Watched {
    uintptr_t person = 0;
    int32_t life = -1;
    uint64_t seen = 0;
};
Watched g_watched[kMostWatched];
uint64_t g_lastScan = 0;
bool g_wasOn = false;

void Watch(uintptr_t person, uint64_t tick) {
    Watched* free = nullptr;
    for (Watched& w : g_watched) {
        if (w.person == person) {
            w.seen = tick;
            return;
        }
        if (!w.person && !free) free = &w;
    }
    if (free) *free = {person, -1, tick};
}

// --- The dead (g_lock: the image's step and the take hook) ---------------------------------------------
struct Body {
    std::atomic<uintptr_t> person{0};  // read without the lock by Follows
    double died = 0.0;
    double lastLine = 0.0;
    bool changed = false;
    World world;
    Fields fields;
    History history;
    // Taken: written by the hook, its line by the next step.
    bool taken = false;
    double takenAt = 0.0;
    Cause cause = Cause::NoNotice;
    int frames = 0;
    uint32_t fn[kMostFrames] = {};
    uint32_t ret[kMostFrames] = {};
};
std::mutex g_lock;
Body g_bodies[kMostBodies];
std::atomic<int> g_following{0};
uint64_t g_lastFields = 0;
uint64_t g_deaths = 0, g_unfollowed = 0, g_gone = 0;

unsigned long long U(uintptr_t p) { return static_cast<unsigned long long>(p); }

void Free(Body& b) {
    if (!b.person.load(std::memory_order_relaxed)) return;
    b.person.store(0, std::memory_order_release);
    g_following.fetch_sub(1, std::memory_order_acq_rel);
}

void Died(uintptr_t person, double now) {
    ++g_deaths;
    for (Body& b : g_bodies) {
        if (b.person.load(std::memory_order_relaxed)) continue;
        if (!ReadFields(person, &b.fields)) return;
        b.died = b.lastLine = now;
        b.changed = b.taken = false;
        b.world = ReadWorld();
        b.history = History{};
        b.cause = Cause::NoNotice;
        b.frames = 0;
        b.person.store(person, std::memory_order_release);
        g_following.fetch_add(1, std::memory_order_acq_rel);
        char words[512];
        DescribeFields(b.world, b.fields, words, sizeof(words));
        Log("%s: %llX dead: %s", kName, U(person), words);
        return;
    }
    ++g_unfollowed;
    Log("%s: %llX dead, NOT followed (%d bodies are)", kName, U(person), kMostBodies);
}

void SayGone(Body& b, double now) {
    char words[512], order[512], stack[320];
    DescribeFields(b.world, b.fields, words, sizeof(words));
    DescribeHistory(b.history, order, sizeof(order));
    size_t at = 0;
    stack[0] = 0;
    for (int i = 0; i < b.frames; ++i) {
        Add(stack, sizeof(stack), &at, "%s+0x%X in +0x%X", i ? " <- " : "", b.ret[i], b.fn[i]);
    }
    ++g_gone;
    Log("%s: %llX GONE %.1f s after his death (%.0f ms ago): %s; %s; at the end %s", kName,
        U(b.person.load(std::memory_order_relaxed)), b.takenAt - b.died, (now - b.takenAt) * 1000.0,
        CauseText(b.cause), order, words);
    if (b.frames) Log("%s: %llX was taken by %s", kName, U(b.person.load(std::memory_order_relaxed)), stack);
}

void StepBodies(const Config& c, double now, uint64_t tick) {
    const bool look = tick - g_lastFields >= kFieldsMs;
    if (look) g_lastFields = tick;
    World world;
    if (look) world = ReadWorld();
    const bool hooked = debugtools::WorldHooked();
    std::lock_guard guard(g_lock);
    for (Body& b : g_bodies) {
        const uintptr_t person = b.person.load(std::memory_order_relaxed);
        if (!person) continue;
        if (b.taken) {
            SayGone(b, now);
            Free(b);
            continue;
        }
        if (!look) continue;
        Fields f;
        // No notice: he is not in the game's world any more, or (without the hooks) unreadable or ended.
        if ((hooked && !debugtools::InWorld(person)) || !ReadFields(person, &f) || (!hooked && (f.flags & 8))) {
            b.takenAt = now;
            SayGone(b, now);
            Free(b);
            continue;
        }
        if (f.life != kDead) {
            Log("%s: %llX is not dead any more (life %d): let go", kName, U(person), f.life);
            Free(b);
            continue;
        }
        if (Compare(b.world, b.fields, world, f, static_cast<float>(now - b.died), &b.history)) b.changed = true;
        b.world = world;
        b.fields = f;
        if (!LineDue(now, b.lastLine, b.changed, c.every)) continue;
        char words[512], last[96] = "";
        DescribeFields(world, f, words, sizeof(words));
        if (b.changed) {
            size_t at = 0;
            Add(last, sizeof(last), &at, " CHANGED %s:", WhatText(b.history.Last().what));
        }
        Log("%s: %llX at %.1f s:%s %s", kName, U(person), now - b.died, last, words);
        b.lastLine = now;
        b.changed = false;
    }
}

void Install(uintptr_t base) {
    g_base = base;
    const char* wrong = base ? nullptr : "the game's base";
    for (const Code& code : kCode) {
        uint8_t now[sizeof(code.bytes)] = {};
        if (wrong) break;
        if (!Read(base + code.rva, now, static_cast<size_t>(code.size)) ||
            std::memcmp(now, code.bytes, static_cast<size_t>(code.size)) != 0) {
            wrong = code.what;
        }
    }
    g_ready.store(!wrong, std::memory_order_release);
    if (wrong) Log("%s: NOT ready: the game's code for %s is not as read (another build?)", kName, wrong);
}

void Remove() {
    g_ready.store(false, std::memory_order_release);
    std::lock_guard guard(g_lock);
    for (Body& b : g_bodies) Free(b);
}

void ReadSwitch(const std::wstring& dir) {
    bool there = false;
    const std::string text = switches::SwitchText(dir, kSwitch, &there);
    const Config next = Parse(there, text);
    std::lock_guard guard(g_configLock);
    if (g_said && next == g_config) return;
    const bool quiet = !g_said && !next.on;  // off from the start: nothing to say
    g_said = true;
    g_config = next;
    if (quiet) return;
    if (!next.on) {
        Log("%s: off", kName);
        return;
    }
    Log("%s: on (read only): deaths within %.0f m, a line a body at a change and every %.0f s; %s; the notice of "
        "a body's end %s",
        kName, static_cast<double>(next.range / 100.0f), static_cast<double>(next.every),
        g_ready.load(std::memory_order_acquire) ? "the game's code is as read" : "NOT READY: nothing is followed",
        debugtools::WorldHooked() ? "is ready" : "is NOT ready: ends are found late, with no reason");
}

// Each image, on the game's thread, whatever the view (a body taken by a reload is told of after it).
void NoteImage() {
    Config c;
    {
        std::lock_guard guard(g_configLock);
        c = g_config;
    }
    if (!c.on || !g_ready.load(std::memory_order_acquire)) {
        if (g_wasOn) {
            g_wasOn = false;
            for (Watched& w : g_watched) w = Watched{};
            std::lock_guard guard(g_lock);
            Log("%s: stopped: %llu deaths, %llu gone, %d still followed, %llu not followed", kName,
                static_cast<unsigned long long>(g_deaths), static_cast<unsigned long long>(g_gone),
                g_following.load(std::memory_order_relaxed), static_cast<unsigned long long>(g_unfollowed));
            for (Body& b : g_bodies) Free(b);
        }
        return;
    }
    g_wasOn = true;
    const double now = Seconds();
    const uint64_t tick = GetTickCount64();
    if (g_following.load(std::memory_order_acquire)) StepBodies(c, now, tick);
    if (tick - g_lastScan >= kScanMs) {
        g_lastScan = tick;
        debugtools::NearFoe foes[kMostWatched];
        const int n = debugtools::AllFoesNear(foes, kMostWatched, c.range, nullptr);
        for (int i = 0; i < n; ++i) Watch(foes[i].who, tick);
    }
    for (Watched& w : g_watched) {
        if (!w.person) continue;
        int32_t life = -1;
        if (!ReadValue(w.person + deathprobe::kLifeState, &life)) {
            w = Watched{};
            continue;
        }
        const bool died = life == kDead && w.life >= 0 && w.life < kDead;
        w.life = life;
        if (died && (!debugtools::WorldHooked() || debugtools::InWorld(w.person))) {
            std::lock_guard guard(g_lock);
            Died(w.person, now);
        }
        // Downed ones are kept (they are no longer listed as living): their death may be minutes away.
        const bool downed = life > 0 && life < kDead;
        if (life == kDead || tick - w.seen > (downed ? 120000u : 5000u)) w = Watched{};
    }
}

class TableRowFeature final : public feature::Feature {
public:
    std::string_view Name() const override { return "corpseprobe"; }
    std::wstring_view Switch() const override { return kSwitch; }
    bool Install(const feature::InstallCtx& c) override {
        corpseprobe::Install(c.base);
        return true;
    }
    void Remove() override {
        corpseprobe::Remove();
    }
    void ReadSwitch(const feature::SwitchView& v) override {
        corpseprobe::ReadSwitch(v.Dir());
    }
    void OnImage(const feature::ImageCtx&) override {
        corpseprobe::NoteImage();
    }
};
TableRowFeature g_tableRow;

}  // namespace

bool Follows(uintptr_t person) {
    if (!g_following.load(std::memory_order_acquire)) return false;
    for (const Body& b : g_bodies) {
        if (b.person.load(std::memory_order_acquire) == person) return true;
    }
    return false;
}

void Taken(uintptr_t person, const uint32_t* fn, const uint32_t* ret, int frames) {
    const double now = Seconds();
    std::lock_guard guard(g_lock);
    for (Body& b : g_bodies) {
        if (b.person.load(std::memory_order_relaxed) != person || b.taken) continue;
        const World world = ReadWorld();
        Fields f;
        if (ReadFields(person, &f)) {
            Compare(b.world, b.fields, world, f, static_cast<float>(now - b.died), &b.history);
            b.world = world;
            b.fields = f;
        }
        b.frames = frames < kMostFrames ? frames : kMostFrames;
        for (int i = 0; i < b.frames; ++i) {
            b.fn[i] = fn[i];
            b.ret[i] = ret[i];
        }
        b.cause = CauseOf(b.fn, b.frames);
        b.takenAt = now;
        b.taken = true;
        return;
    }
}

feature::Feature& TableRow() { return g_tableRow; }

}  // namespace tsv::corpseprobe
