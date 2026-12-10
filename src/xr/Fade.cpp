#include "xr/Fade.h"

#include <windows.h>

#include <atomic>
#include <mutex>

#include "common/Log.h"
#include "feature/Feature.h"

namespace tsv::fade {

static_assert(feature::fadearb::kLeaseMs == kMostHoldMs, "the arbiter's hold lapses with the fader's cap");

namespace {

std::mutex g_mutex;
// The fader, with one owner at a time (Fade.h OwnedFader, feature/FadeArbiter.h): every
// ToBlack and FromBlack asks the arbiter first.
OwnedFader g_owned;
Fader& g_fader = g_owned.fader();
std::atomic<bool> g_wanted{false};
std::atomic<bool> g_any{false};  // a fade was ever asked for (Now's quick path)

// The safety cap (g_mutex held): a black held too long is let go, loudly.
void CheckStuck(uint64_t now) {
    if (!g_fader.Stuck(now, kMostHoldMs)) return;
    const char* first = g_fader.Reason(0);
    char name[40] = {};
    strncpy_s(name, first, _TRUNCATE);
    const int n = g_fader.ReleaseAll(1.0f, now);
    Log("fade: the black was held over %.0f s (%d reason(s), the first \"%s\"): LET GO, the view "
        "comes back (a sequence did not end its fade)",
        kMostHoldMs / 1000.0, n, name);
}

void LogRefused(const char* ask, Owner who, const char* reason, const feature::fadearb::Decision& d) {
    if (d.granted || !d.firstOfKind) return;
    Log("fade: %s from %s (\"%s\") REFUSED: %s holds the fade (logged once per kind and holder)", ask,
        feature::fadearb::OwnerName(who), reason ? reason : "?",
        d.holder ? feature::fadearb::OwnerName(*d.holder) : "?");
}

}  // namespace

void ToBlack(float seconds, const char* reason, Owner who) {
    const uint64_t now = GetTickCount64();
    g_wanted.store(true, std::memory_order_relaxed);
    g_any.store(true, std::memory_order_relaxed);
    std::lock_guard lock(g_mutex);
    bool dropped = false;
    const feature::fadearb::Decision d = g_owned.ToBlack(who, reason, seconds, now, &dropped);
    LogRefused("ToBlack", who, reason, d);
    if (d.took) {
        Log("fade: %s (\"%s\") took the fade over from %s%s", feature::fadearb::OwnerName(who),
            reason ? reason : "?", feature::fadearb::OwnerName(*d.took), dropped ? " (its reason dropped)" : "");
    }
}

void FromBlack(float seconds, const char* reason, Owner who) {
    const uint64_t now = GetTickCount64();
    std::lock_guard lock(g_mutex);
    LogRefused("FromBlack", who, reason, g_owned.FromBlack(who, reason, seconds, now));
}

void Prepare() { g_wanted.store(true, std::memory_order_relaxed); }

float Now() {
    if (!g_any.load(std::memory_order_relaxed)) return 0.0f;
    const uint64_t now = GetTickCount64();
    std::lock_guard lock(g_mutex);
    CheckStuck(now);
    return g_fader.Level(now);
}

bool FullBlack() {
    if (!g_any.load(std::memory_order_relaxed)) return false;
    const uint64_t now = GetTickCount64();
    std::lock_guard lock(g_mutex);
    return g_fader.FullBlack(now);
}

bool Wanted() { return g_wanted.load(std::memory_order_relaxed); }

// The feature table's row (docs/FEATURE-BASE.md P6): the XR frame's fade check, after the
// seamless boot's (which may already cover the view: then the fade is not asked, as before).
namespace {

class TableRowFeature final : public feature::Feature {
public:
    std::string_view Name() const override { return "fade"; }
    void OnXr(const feature::XrCtx& c) override {
        if (!c.out->cover) c.out->fadeBlack = fade::FullBlack();
    }
    feature::FeatureHealth Health() const override {
        feature::FeatureHealth h;
        std::lock_guard lock(g_mutex);
        h.active = g_fader.Held();
        return h;
    }
};
TableRowFeature g_tableRow;

}  // namespace

feature::Feature& TableRow() { return g_tableRow; }

}  // namespace tsv::fade
