#include "game/LungeGame.h"

#include <mutex>
#include <string>

#include "common/Log.h"
#include "core/SwitchFiles.h"
#include "feature/Feature.h"

namespace tsv::attacklunge {
namespace {

std::mutex g_lock;
lunge::Config g_config;  // under g_lock
bool g_read = false;     // under g_lock

bool Same(const lunge::Config& a, const lunge::Config& b) {
    return a.on == b.on && a.least == b.least && a.most == b.most && a.quick == b.quick &&
           a.slow == b.slow && a.bladeMin == b.bladeMin && a.fistMin == b.fistMin &&
           a.bladeHard == b.bladeHard && a.fistHard == b.fistHard && a.stopShort == b.stopShort &&
           a.fistStopShort == b.fistStopShort &&
           a.cooldown == b.cooldown && a.reach == b.reach;
}

}  // namespace

void ReadSwitch(const std::wstring& dir) {
    bool present = false;
    const std::string text = switches::SwitchText(dir, L"lunge.txt", &present);
    const lunge::Config c = lunge::Parse(text, present);
    bool changed = false;
    {
        std::lock_guard guard(g_lock);
        changed = !g_read || !Same(c, g_config);
        g_config = c;
        g_read = true;
    }
    if (!changed) {
        return;
    }
    if (!c.on) {
        Log("lunge: off (lunge.txt %s): swings do not push Jin", present ? "says off" : "none");
        return;
    }
    Log("lunge: on: each melee swing pushes Jin %.2f to %.2f m toward his target over %.2f to "
        "%.2f s (blade %.0f to %.0f cm/s, fists %.0f to %.0f), %.2f m short of him (fists "
        "%.2f m), a target within %.1f m, %.2f s between lunges",
        c.least / 100.0f, c.most / 100.0f, c.quick, c.slow, c.bladeMin, c.bladeHard, c.fistMin,
        c.fistHard, c.stopShort / 100.0f, c.fistStopShort / 100.0f, c.reach / 100.0f, c.cooldown);
}

lunge::Config Settings() {
    std::lock_guard guard(g_lock);
    return g_config;
}

// The feature table's row (docs/FEATURE-BASE.md): the switch's read from the table.
namespace {

class TableRowFeature final : public feature::Feature {
public:
    std::string_view Name() const override { return "lunge"; }
    std::wstring_view Switch() const override { return L"lunge.txt"; }
    void ReadSwitch(const feature::SwitchView& v) override {
        attacklunge::ReadSwitch(v.Dir());
    }
};
TableRowFeature g_tableRow;

}  // namespace

feature::Feature& TableRow() { return g_tableRow; }

}  // namespace tsv::attacklunge
