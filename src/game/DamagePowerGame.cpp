#include "game/DamagePowerGame.h"

#include <windows.h>

#include <atomic>
#include <cmath>
#include <cstring>
#include <fstream>
#include <iterator>
#include <mutex>
#include <string>

#include "common/Log.h"
#include "feature/Feature.h"

namespace tsv::damagepower {
namespace {

std::atomic<bool> g_known{false};  // the getter is as expected: the stats are at kStatsAt
std::mutex g_lock;
Config g_config;  // g_lock
bool g_said = false;

// No C++ objects here: it must not need unwinding.
bool ReadFloat(uintptr_t address, float* out) {
    if (address < 0x10000) {
        return false;
    }
    __try {
        std::memcpy(out, reinterpret_cast<const void*>(address), sizeof(float));
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

}  // namespace

void Install(uintptr_t base) {
    const bool same = std::memcmp(reinterpret_cast<const void*>(base + kGetter), kGetterBytes,
                                  sizeof(kGetterBytes)) == 0;
    g_known.store(same, std::memory_order_relaxed);
    if (same) {
        Log("damage: the game's MeleeDamage is Jin's stat 0x%X (+0x%X; the getter +0x%X is as "
            "expected): real hits do it by power and body part (damage_power.txt)",
            kMeleeDamage, kMeleeDamageAt, kGetter);
    } else {
        Log("damage: the stat getter +0x%X is NOT as expected: real hits by power and body part "
            "use the weapon's own amount",
            kGetter);
    }
}

void SetFile(bool exists, const std::string& text) {
    const Config next = exists ? Parse(text) : Config{};
    std::lock_guard guard(g_lock);
    if (g_said && next == g_config) {
        return;
    }
    g_said = true;
    g_config = next;
    if (!next.on) {
        Log("damage: by power and body part off (damage_power.txt says off): the weapon's own "
            "amount by how hard and where (Damage.h)");
        return;
    }
    Log("damage: by power and body part ON%s: a firm body cut %.2f of the game's MeleeDamage, a "
        "soft one %.2f of that, a hard one %.2f, heavy up to %.2f; head x%.2f, neck x%.2f, legs "
        "x%.2f; at most x%.2f",
        exists ? " (damage_power.txt)" : "", next.strength, next.soft, next.most, next.heavy,
        next.head, next.neck, next.legs, next.cap);
}

Config Current() {
    std::lock_guard guard(g_lock);
    return g_config;
}

void ReadMelee(uintptr_t jin, float* damage, float* scale) {
    *damage = NAN;
    *scale = NAN;
    if (!g_known.load(std::memory_order_relaxed) || !jin) {
        return;
    }
    float value = 0.0f;
    if (ReadFloat(jin + kMeleeDamageAt, &value)) {
        *damage = value;
    }
    if (ReadFloat(jin + kMeleeDamageScaleAt, &value)) {
        *scale = value;
    }
}

// The feature table's row (docs/FEATURE-BASE.md P3): the hub's calls, unchanged, from the table.
namespace {

class TableRowFeature final : public feature::Feature {
public:
    std::string_view Name() const override { return "damagepower"; }
    // damage_power.txt: Jin's MeleeDamage, if the stat getter is as expected.
    bool Install(const feature::InstallCtx& c) override {
        damagepower::Install(c.base);
        return true;
    }
    // The control thread's reads of this feature's files (P7), at its points (Features.cpp
    // `.reads`), moved from the hub as they were.
    void ReadSwitch(const feature::SwitchView& v) override {
        // damage_power.txt: on without it, `off` in it turns it off, and its words tune it
        // (DamagePower.h): real hits do the game's MeleeDamage by power and body part.
        {
            switches::Stream file(v.Dir(), L"damage_power.txt");
            const bool exists = static_cast<bool>(file);
            std::string text;
            if (exists) {
                text.assign(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
                if (text.size() > 4096) {
                    text.resize(4096);
                }
            }
            damagepower::SetFile(exists, text);
        }
    }
};
TableRowFeature g_tableRow;

}  // namespace

feature::Feature& TableRow() { return g_tableRow; }

}  // namespace tsv::damagepower
