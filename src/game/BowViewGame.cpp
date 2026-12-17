#include "game/BowViewGame.h"

#include <windows.h>

#include <atomic>
#include <cstring>

#include "common/Log.h"
#include "game/BowView.h"
#include "game/Headwear.h"
#include "game/HeadwearGame.h"

// The bow on the back, out of the player's own view only (BowView.h, BowViewGame.h).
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

// The draw hooks' view of it.
std::atomic<uintptr_t> g_model{0};  // the stowed bow's model (0: not stowed, or not known)
std::atomic<bool> g_out{false};
std::atomic<bool> g_twins{false};
// [pass][0 drawn, 1 skipped], and those at the twins, since the last line.
std::atomic<uint32_t> g_draws[3][2] = {};
std::atomic<uint32_t> g_twinDraws{0};
std::atomic<uint32_t> g_skippedEver{0};

// The pose's.
Stowed g_stowed;
uintptr_t g_item = 0;       // whose model was read
uintptr_t g_itemModel = 0;  // its model, 0 not known
int g_parts = 0, g_rigid = 0;
bool g_saidOut = false;     // the last line said it is out of the view
uint64_t g_changedAt = 0;
uint32_t g_skippedAtHide = 0;
bool g_healthSaid = false;
uint64_t g_summaryTick = 0;
uint64_t g_linesTick = 0;
uint32_t g_lines = 0, g_quiet = 0;

// The bow's model, checked to be its own ([model +0x68] is the bow), and its rigid parts.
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

bool LineAllowed(uint64_t now) {
    if (now - g_linesTick >= kSummaryMs) {
        g_linesTick = now;
        g_lines = 0;
    }
    if (g_lines >= kMostChangeLines) {
        ++g_quiet;
        return false;
    }
    ++g_lines;
    return true;
}

struct Counts {
    uint32_t out = 0, drawn = 0, shadow = 0, other = 0, twins = 0;
};
Counts TakeCounts() {
    Counts c;
    c.out = g_draws[0][1].exchange(0, std::memory_order_relaxed);
    c.drawn = g_draws[0][0].exchange(0, std::memory_order_relaxed);
    c.shadow = g_draws[1][0].exchange(0, std::memory_order_relaxed);
    c.other = g_draws[2][0].exchange(0, std::memory_order_relaxed);
    c.twins = g_twinDraws.exchange(0, std::memory_order_relaxed);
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

void Update(uintptr_t item, bool onBack, bool inHand, uint64_t now) {
    if (item != g_item || (item && !g_itemModel)) {
        // A new bow, or one whose model was not there yet.
        const bool fresh = item != g_item;
        g_item = item;
        g_itemModel = item ? ModelOf(item, &g_parts, &g_rigid) : 0;
        if (g_itemModel) {
            Log("bow view: the bow %llX, its model %llX: %d parts, %d rigid%s",
                static_cast<unsigned long long>(item), static_cast<unsigned long long>(g_itemModel),
                g_parts, g_rigid,
                NeedsTwins(g_rigid, false) ? " (the instanced draw lists are watched too)" : "");
            if (NeedsTwins(g_rigid, false)) g_twins.store(true, std::memory_order_relaxed);
        } else if (item && fresh) {
            Log("bow view: the bow %llX has no model of its own at +0x2E8 yet: it stays in the view",
                static_cast<unsigned long long>(item));
        }
    } else if (item) {
        // The game may give the same bow another model (a skin): followed from this pose.
        uintptr_t model = 0;
        if (!ReadValue(item + kModelAt, &model) || model != g_itemModel) g_itemModel = 0;
    }
    Input in;
    in.on = g_on.load(std::memory_order_relaxed);
    in.ready = g_itemModel != 0 && headwear::SkipsReady();
    in.item = item;
    in.onBack = onBack;
    in.inHand = inHand;
    in.headOut = headwear::HeadLeftOut();
    in.now = now;
    const Why why = g_stowed.Update(in);
    const bool out = why == Why::Hidden;
    // The flag goes before the model on the way in and after it on the way out, so no draw of
    // another model is ever taken for the bow's.
    const uintptr_t stowed = onBack && !inHand ? g_itemModel : 0;
    if (!out) g_out.store(false, std::memory_order_release);
    g_model.store(stowed, std::memory_order_release);
    if (out) g_out.store(true, std::memory_order_release);

    if (out != g_saidOut) {
        g_saidOut = out;
        const uint64_t since = g_changedAt ? now - g_changedAt : 0;
        g_changedAt = now;
        const Counts c = TakeCounts();
        g_summaryTick = now;
        if (out) {
            g_skippedAtHide = g_skippedEver.load(std::memory_order_relaxed);
            g_healthSaid = false;
        }
        if (LineAllowed(now)) {
            if (out) {
                Log("bow view: HIDDEN from your view (%s; its shadow keeps it)%s", WhyName(why),
                    g_quiet ? "; some lines were left out" : "");
            } else {
                Log("bow view: SHOWN (%s) after %llu ms; its main-view draws left out %u, its shadow's "
                    "drawn %u%s",
                    WhyName(why), static_cast<unsigned long long>(since), c.out, c.shadow,
                    g_quiet ? "; some lines were left out" : "");
            }
            g_quiet = 0;
        }
    }
    if (!out) return;
    if (!g_healthSaid && now - g_changedAt >= kHealthMs) {
        g_healthSaid = true;
        if (g_skippedEver.load(std::memory_order_relaxed) == g_skippedAtHide) {
            const bool had = g_twins.exchange(true, std::memory_order_relaxed);
            Log("bow view: hidden for a second and NO draw of the bow was left out: %s",
                had ? "its draws go another way, so it stays in the view"
                    : "the instanced draw lists are watched too from now");
        }
    }
    if (now - g_summaryTick >= kSummaryMs) {
        const uint64_t ms = now - g_summaryTick;
        g_summaryTick = now;
        const Counts c = TakeCounts();
        Log("bow view: hidden: in %.0f s %u of the bow's main-view draws left out, %u drawn; its "
            "shadow's %u drawn, %u by other cameras; %u at the instanced lists",
            ms * 0.001f, c.out, c.drawn, c.shadow, c.other, c.twins);
    }
}

bool IsStowedBow(uintptr_t binding) {
    return binding && g_model.load(std::memory_order_acquire) == binding;
}

bool Out() { return g_out.load(std::memory_order_acquire); }

void NoteDraw(int pass, bool skipped, bool twin) {
    g_draws[pass][skipped ? 1 : 0].fetch_add(1, std::memory_order_relaxed);
    if (skipped) g_skippedEver.fetch_add(1, std::memory_order_relaxed);
    if (twin) g_twinDraws.fetch_add(1, std::memory_order_relaxed);
}

bool TwinsWanted() { return g_twins.load(std::memory_order_relaxed); }

}  // namespace tsv::bowview
