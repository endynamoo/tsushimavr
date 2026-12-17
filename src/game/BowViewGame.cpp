#include "game/BowViewGame.h"

#include <windows.h>

#include <atomic>
#include <cstring>

#include "common/Log.h"
#include "game/BowView.h"
#include "game/Headwear.h"
#include "game/HeadwearGame.h"

// The bow and the stowed shield on the back, out of the player's own view only (BowView.h,
// BowViewGame.h).
namespace tsv::bowview {
namespace {

constexpr uintptr_t kModelAt = headwear::kHeroModel;  // [thing +0x2E8], as a person's and the katana's
constexpr uintptr_t kModelResource = 0x48;  // its definition, the part count at +8 (the creator's)
constexpr uintptr_t kModelParts = 0x70;     // 0x20 bytes each, headwear::kPartSkin in it
constexpr uintptr_t kPartSize = 0x20;
constexpr int32_t kMostParts = 1024;
constexpr uint64_t kSummaryMs = 10000;
constexpr uint64_t kHealthMs = 1000;
constexpr uint32_t kMostChangeLines = 8;  // hide and show lines in 10 s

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

std::atomic<bool> g_on{true};
bool g_onSaid = false;  // the control thread's

// One for the bow and one for the stowed shield (Thing).
struct State {
    const char* name;
    // The draw hooks' view of it.
    std::atomic<uintptr_t> model{0};  // the stowed thing's model (0: not stowed, or not known)
    std::atomic<bool> outNow{false};
    // [pass][0 drawn, 1 skipped], and those at the twins, since the last line.
    std::atomic<uint32_t> draws[3][2] = {};
    std::atomic<uint32_t> twinDraws{0};
    std::atomic<uint32_t> skippedEver{0};
    // The pose's.
    Stowed stowed;
    uintptr_t item = 0;       // whose model was read
    uintptr_t itemModel = 0;  // its model, 0 not known
    int parts = 0, rigid = 0;
    bool saidOut = false;     // the last line said it is out of the view
    uint64_t changedAt = 0;
    uint32_t skippedAtHide = 0;
    bool healthSaid = false;
    uint64_t summaryTick = 0;
    uint64_t linesTick = 0;
    uint32_t lines = 0, quiet = 0;
};
State g_things[kThings] = {{"bow"}, {"shield"}};
std::atomic<bool> g_twins{false};

// A thing's model, checked to be its own ([model +0x68] is the thing), and its rigid parts.
uintptr_t ModelOf(uintptr_t item, int* parts, int* rigid) {
    uintptr_t model = 0, owner = 0, resource = 0, list = 0;
    int32_t count = 0;
    *parts = *rigid = 0;
    if (!ReadValue(item + kModelAt, &model) || model < 0x10000 ||
        !ReadValue(model + headwear::kBindingOwner, &owner) || owner != item) {
        return 0;
    }
    if (ReadValue(model + kModelResource, &resource) && ReadValue(resource + 8, &count) &&
        count > 0 && count <= kMostParts && ReadValue(model + kModelParts, &list)) {
        for (int32_t i = 0; i < count; ++i) {
            int16_t skin = 0;
            if (!ReadValue(list + i * kPartSize + headwear::kPartSkin, &skin)) break;
            ++*parts;
            if (skin < 0) ++*rigid;
        }
    }
    return model;
}

bool LineAllowed(State& t, uint64_t now) {
    if (now - t.linesTick >= kSummaryMs) {
        t.linesTick = now;
        t.lines = 0;
    }
    if (t.lines >= kMostChangeLines) {
        ++t.quiet;
        return false;
    }
    ++t.lines;
    return true;
}

struct Counts {
    uint32_t out = 0, drawn = 0, shadow = 0, other = 0, twins = 0;
};
Counts TakeCounts(State& t) {
    Counts c;
    c.out = t.draws[0][1].exchange(0, std::memory_order_relaxed);
    c.drawn = t.draws[0][0].exchange(0, std::memory_order_relaxed);
    c.shadow = t.draws[1][0].exchange(0, std::memory_order_relaxed);
    c.other = t.draws[2][0].exchange(0, std::memory_order_relaxed);
    c.twins = t.twinDraws.exchange(0, std::memory_order_relaxed);
    return c;
}

}  // namespace

void SetOn(bool on) {
    if (g_onSaid && g_on.load(std::memory_order_relaxed) == on) return;
    g_onSaid = true;
    g_on.store(on, std::memory_order_relaxed);
    Log("bow view: the bow on the back is %s (head_view.txt's word bow)",
        on ? "left out of your own view until a hand takes it; its shadow keeps it" : "shown");
}

void Update(Thing which, uintptr_t item, bool onBack, bool inHand, bool nearEye, uint64_t now) {
    State& t = g_things[static_cast<int>(which)];
    if (item != t.item || (item && !t.itemModel)) {
        // A new one, or one whose model was not there yet.
        const bool fresh = item != t.item;
        t.item = item;
        t.itemModel = item ? ModelOf(item, &t.parts, &t.rigid) : 0;
        if (t.itemModel) {
            Log("bow view: the %s %llX, its model %llX: %d parts, %d rigid%s",
                t.name, static_cast<unsigned long long>(item), static_cast<unsigned long long>(t.itemModel),
                t.parts, t.rigid,
                NeedsTwins(t.rigid, false) ? " (the instanced draw lists are watched too)" : "");
            if (NeedsTwins(t.rigid, false)) g_twins.store(true, std::memory_order_relaxed);
        } else if (item && fresh) {
            Log("bow view: the %s %llX has no model of its own at +0x2E8 yet: it stays in the view",
                t.name, static_cast<unsigned long long>(item));
        }
    } else if (item) {
        // The game may give the same thing another model (a skin): followed from this pose.
        uintptr_t model = 0;
        if (!ReadValue(item + kModelAt, &model) || model != t.itemModel) t.itemModel = 0;
    }
    Input in;
    in.on = g_on.load(std::memory_order_relaxed);
    in.ready = t.itemModel != 0 && headwear::SkipsReady();
    in.item = item;
    in.onBack = onBack;
    in.inHand = inHand;
    in.nearEye = nearEye;
    in.headOut = headwear::HeadLeftOut();
    in.now = now;
    const Why why = t.stowed.Update(in);
    const bool out = why == Why::Hidden;
    // The flag goes before the model on the way in and after it on the way out, so no draw of
    // another model is ever taken for this one's.
    const uintptr_t stowed = onBack && !inHand ? t.itemModel : 0;
    if (!out) t.outNow.store(false, std::memory_order_release);
    t.model.store(stowed, std::memory_order_release);
    if (out) t.outNow.store(true, std::memory_order_release);

    if (out != t.saidOut) {
        t.saidOut = out;
        const uint64_t since = t.changedAt ? now - t.changedAt : 0;
        t.changedAt = now;
        const Counts c = TakeCounts(t);
        t.summaryTick = now;
        if (out) {
            t.skippedAtHide = t.skippedEver.load(std::memory_order_relaxed);
            t.healthSaid = false;
        }
        if (LineAllowed(t, now)) {
            if (out) {
                Log("bow view: the %s HIDDEN from your view (%s; its shadow keeps it)%s", t.name, WhyName(why),
                    t.quiet ? "; some lines were left out" : "");
            } else {
                Log("bow view: the %s SHOWN (%s) after %llu ms; its main-view draws left out %u, its shadow's "
                    "drawn %u%s",
                    t.name, WhyName(why), static_cast<unsigned long long>(since), c.out, c.shadow,
                    t.quiet ? "; some lines were left out" : "");
            }
            t.quiet = 0;
        }
    }
    if (!out) return;
    if (!t.healthSaid && now - t.changedAt >= kHealthMs) {
        t.healthSaid = true;
        if (t.skippedEver.load(std::memory_order_relaxed) == t.skippedAtHide) {
            const bool had = g_twins.exchange(true, std::memory_order_relaxed);
            Log("bow view: hidden for a second and NO draw of the %s was left out: %s", t.name,
                had ? "its draws go another way, so it stays in the view"
                    : "the instanced draw lists are watched too from now");
        }
    }
    if (now - t.summaryTick >= kSummaryMs) {
        const uint64_t ms = now - t.summaryTick;
        t.summaryTick = now;
        const Counts c = TakeCounts(t);
        Log("bow view: hidden: in %.0f s %u of the %s's main-view draws left out, %u drawn; its "
            "shadow's %u drawn, %u by other cameras; %u at the instanced lists",
            ms * 0.001f, c.out, t.name, c.drawn, c.shadow, c.other, c.twins);
    }
}

int StowedThing(uintptr_t binding) {
    if (!binding) return -1;
    for (int i = 0; i < kThings; ++i) {
        if (g_things[i].model.load(std::memory_order_acquire) == binding) return i;
    }
    return -1;
}

bool Out(int thing) { return g_things[thing].outNow.load(std::memory_order_acquire); }

void NoteDraw(int thing, int pass, bool skipped, bool twin) {
    State& t = g_things[thing];
    t.draws[pass][skipped ? 1 : 0].fetch_add(1, std::memory_order_relaxed);
    if (skipped) t.skippedEver.fetch_add(1, std::memory_order_relaxed);
    if (twin) t.twinDraws.fetch_add(1, std::memory_order_relaxed);
}

bool TwinsWanted() { return g_twins.load(std::memory_order_relaxed); }

}  // namespace tsv::bowview
