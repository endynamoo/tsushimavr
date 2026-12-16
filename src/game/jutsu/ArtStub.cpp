#include "game/jutsu/ArtStub.h"

#include <windows.h>

#include <cstdio>
#include <string>

#include "common/Log.h"
#include "core/SwitchFiles.h"
#include "game/JutsuGame.h"
#include "game/KiGame.h"
#include "game/TrainingYardGame.h"

namespace tsv::jutsu::artstub {
namespace {

constexpr const char* kName = "jutsu";
constexpr uint64_t kReadEveryMs = 1000;

// The XR thread's (ReadSwitches): each art's last text seen.
std::string g_seen[kMostArts];
bool g_read[kMostArts] = {};
uint64_t g_lastRead = 0;

// The cost, taken (the XR thread). Ki while on: the pool's drain (it has no row for the arts of the
// stub yet: A1's Ki abilities replace it); else the game's Resolve, the old path.
bool PayNow(const Art& art, float need, float* before, float* after) {
    const uintptr_t base = jutsu::Base();
    ki::Read(base, before);
    bool paid = false;
    if (ki::On()) {
        paid = ki::The().Drain(ki::Ability::Count, need) + kSlack >= need;
    } else {
        paid = ki::Spend(base, ki::Ability::Count, need);
    }
    ki::Read(base, after);
    (void)art;
    return paid;
}

}  // namespace

bool Ask(const std::string& id, bool empowered, bool* known) {
    const Art* art = Table().Find(id);
    if (known) *known = art != nullptr;
    if (!art) return false;
    training::Note(training::Skill::Jutsu);  // the sign made (cast or refused)
    const float power = empowered && art->power ? art->power() : 1.0f;
    const float cost = art->cost ? art->cost() : 1.0f;
    float have = 0.0f;
    const bool free = ki::Free();
    const bool read = !free && ki::Read(jutsu::Base(), &have);
    const Decision d = Decide(cost, empowered, free, read, have);
    if (d.pay == Pay::Refused) {
        ki::Refuse(art->name, ki::Refusal::NotEnough, have, d.need);
        Log("%s: %s REFUSED: not enough %s (it needs %.2f%s; %.2f)", kName, art->name, ki::Unit(), d.need,
            empowered ? ", x1.25 for two hands" : "", have);
        return false;
    }
    if (!art->start(power)) {
        Log("%s: %s did not go (the art refused it): nothing spent", kName, art->name);
        return false;
    }
    char paid[128];
    if (d.pay == Pay::Ki) {
        float before = have, after = have;
        const bool ok = PayNow(*art, d.need, &before, &after);
        std::snprintf(paid, sizeof(paid), "%.2f %s%s (%.2f -> %.2f)", d.need, ki::Unit(),
                      ok ? " spent" : " NOT all spent (the spend failed)", before, after);
    } else {
        std::snprintf(paid, sizeof(paid), "%s", PayName(d.pay));
    }
    Log("%s: %s CAST %s x%.2f: the cost %s%s [the arts' stub: no loadout gate]", kName, art->name,
        empowered ? "EMPOWERED (two hands)" : "plain", power, paid, empowered ? " (x1.25 for two hands)" : "");
    return true;
}

void ReadSwitches(const std::wstring& dir) {
    const uint64_t now = GetTickCount64();
    if (g_lastRead != 0 && now - g_lastRead < kReadEveryMs) return;
    g_lastRead = now;
    const Arts& arts = Table();
    for (int i = 0; i < arts.Count(); ++i) {
        const Art* art = arts.At(i);
        if (!art || !art->settings || !art->file || !*art->file) continue;
        bool on = false;
        const std::string text = switches::SwitchText(dir, art->file, &on);
        const std::string key = (on ? "1" : "0") + text;
        if (g_read[i] && key == g_seen[i]) continue;
        g_read[i] = true;
        g_seen[i] = key;
        art->settings(on, text);
    }
}

void GameStep(uintptr_t jin, bool dead, uint64_t now) {
    const Arts& arts = Table();
    for (int i = 0; i < arts.Count(); ++i) {
        const Art* art = arts.At(i);
        if (art && art->gameStep) art->gameStep(jin, dead, now);
    }
}

}  // namespace tsv::jutsu::artstub
