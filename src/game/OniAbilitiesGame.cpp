#include "game/OniAbilitiesGame.h"

#include <windows.h>

#include <atomic>
#include <cmath>
#include <cstring>

#include "common/Log.h"
#include "game/AnimalKind.h"
#include "game/IntroHorde.h"
#include "game/OniAbilities.h"
#include "game/SmokeAtPointGame.h"
#include "game/TorsoGadgets.h"

// The Oni's abilities, the game's side (OniAbilitiesGame.h; the rules in OniAbilities.h).
namespace tsv::oniabilities {
namespace {

constexpr int kMostOni = 32;
constexpr uint64_t kForgetMs = 2000;    // an Oni not offered this long is gone (dead, unloaded)
constexpr uint64_t kSummaryMs = 10000;
constexpr int kMostFailLines = 6;
// The person's target (NoGlints.h): [+0x9C8] his comp, [comp+0x510] his target spec, +0x30 its
// kind (0, 1 and 7 a person), +0x38 the person.
constexpr uintptr_t kPersonComp = 0x9C8, kCompTarget = 0x510, kSpecKind = 0x30, kSpecPerson = 0x38;
constexpr uintptr_t kAmmoGravity = 0x370;  // the ammo's (0, 0, -980)

struct Oni {
    uintptr_t person = 0;
    int32_t archetype = -1;
    uint64_t firstMs = 0;
    uint64_t offeredMs = 0;
    uint64_t lastUseMs = 0;  // 0: never
    int uses = 0;
};

std::atomic<bool> g_on{false};
bool g_saidOn = false, g_saidOff = false;
Oni g_oni[kMostOni];
uint64_t g_lastAnyMs = 0, g_lastSummary = 0;
uint64_t g_uses[3] = {}, g_legendsShots = 0, g_standInShots = 0, g_failed = 0;
uint64_t g_why[static_cast<int>(Why::Count)] = {};
int g_failLines = 0;
float g_turn = 0.0f;
bool g_saidTemplates = false;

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
    T value{};
    return Read(address, &value, sizeof(T)) ? value : fallback;
}

bool Alive(uintptr_t who) {
    return Get<int32_t>(who + horde::kLife, -1) == 0 && Get<float>(who + horde::kHealth, 0.0f) > 0.0f;
}

uintptr_t TargetOf(uintptr_t person) {
    const uintptr_t comp = Get<uintptr_t>(person + kPersonComp, 0);
    const uintptr_t spec = comp ? Get<uintptr_t>(comp + kCompTarget, 0) : 0;
    const int32_t kind = spec ? Get<int32_t>(spec + kSpecKind, -1) : -1;
    if (kind != 0 && kind != 1 && kind != 7) return 0;
    return Get<uintptr_t>(spec + kSpecPerson, 0);
}

const char* TemplateText(int state) {
    return state > 0 ? "loaded" : state == 0 ? "NOT loaded" : "not known";
}

void SayTemplates() {
    if (g_saidTemplates) return;
    g_saidTemplates = true;
    Log("%s: abilities: the game's ammo templates here: OniArrowMortar %s (its stand-in FireArrow %s), "
        "OniShieldMolotov %s (its stand-in ThrowingBottleMongol %s)",
        kName, TemplateText(smokeatpoint::TemplateLoaded(kAmmoOniArrowMortar)),
        TemplateText(smokeatpoint::TemplateLoaded(kAmmoFireArrow)),
        TemplateText(smokeatpoint::TemplateLoaded(kAmmoOniShieldMolotov)),
        TemplateText(smokeatpoint::TemplateLoaded(kAmmoBottleMongol)));
}

// One projectile of a use: true if made and launched.
bool Shoot(Oni& o, Ability a, int ammo, const float from[3], const float to[3], float groundZ,
           smokeatpoint::ThrowMade* out) {
    const Rule& r = RuleOf(a);
    float v[3] = {};
    if (!Lob(from, to, -980.0f, r.seconds, v)) {
        out->fail = "no lob to the samurai";
        return false;
    }
    smokeatpoint::ThrowAsk ask;
    ask.ammo = ammo;
    std::memcpy(ask.place, from, sizeof(ask.place));
    std::memcpy(ask.line, v, sizeof(ask.line));
    ask.exactSpeed = std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
    ask.groundZ = groundZ;
    ask.thrower = o.person;
    ask.bulletDamage = kArrowDamage;
    ask.label = a == Ability::ArrowMortar ? "oni arrow mortar" : "oni shield molotov";
    *out = smokeatpoint::Throw(ask);
    // The ammo's own gravity, if not the one the lob was solved for: solved again and given.
    if (out->object) {
        float gravity[3] = {};
        if (Read(out->object + kAmmoGravity, gravity, sizeof(gravity)) && std::isfinite(gravity[2]) &&
            gravity[2] < -1.0f && std::fabs(gravity[2] + 980.0f) > 1.0f) {
            out->fail = "its gravity is not the lob's (it lands short or long)";
        }
    }
    return out->object != 0 && out->launched;
}

void Use(Oni& o, Ability a, const float oniAt[3], const float jinAt[3], float distM, uint64_t now) {
    const int legends = smokeatpoint::TemplateLoaded(LegendsAmmo(a));
    // Not loaded: the stand-in; not known: the Legends one tried, then the stand-in.
    int ammo = legends == 0 ? StandInAmmo(a) : LegendsAmmo(a);
    const Rule& r = RuleOf(a);
    float from[3] = {};
    HandOf(oniAt, jinAt, from);
    int made = 0, launched = 0;
    const char* fail = "";
    smokeatpoint::ThrowMade m;
    g_turn += 1.3f;
    const int shots = ammo == LegendsAmmo(a) ? 1 : r.shots;  // the Legends mortar rains on its own
    for (int i = 0; i < shots; ++i) {
        float to[3] = {};
        LandingOf(jinAt, i, shots, r.spreadCm, g_turn, to);
        const bool ok = Shoot(o, a, ammo, from, to, jinAt[2], &m);
        if (!m.object && i == 0 && ammo == LegendsAmmo(a) && legends != 1) {
            ammo = StandInAmmo(a);  // the Legends one made nothing: its stand-in
            const bool again = Shoot(o, a, ammo, from, to, jinAt[2], &m);
            made += m.object ? 1 : 0;
            launched += again ? 1 : 0;
        } else {
            made += m.object ? 1 : 0;
            launched += ok ? 1 : 0;
        }
        if (m.fail && *m.fail) fail = m.fail;
        if (!smokeatpoint::ThrowReady()) break;
    }
    o.lastUseMs = now;
    g_lastAnyMs = now;
    ++o.uses;
    g_uses[static_cast<int>(a)] += 1;
    if (ammo == LegendsAmmo(a)) {
        g_legendsShots += static_cast<uint64_t>(launched);
    } else {
        g_standInShots += static_cast<uint64_t>(launched);
    }
    if (launched == 0) ++g_failed;
    if (launched > 0 || g_failLines < kMostFailLines) {
        if (launched == 0) ++g_failLines;
        Log("%s: abilities: %s %p, %.0f m from the samurai, used the %s: %d of %d %s %s (%s), "
            "%d launched at %.0f cm/s, landing in %.1f s%s%s",
            kName, animal::Name(o.archetype), reinterpret_cast<void*>(o.person),
            static_cast<double>(distM), AbilityName(a), made, shots,
            torsogadgets::AmmoName(ammo), "made",
            ammo == LegendsAmmo(a) ? "the Legends ammo"
                                   : (legends == 0 ? "its stand-in: the Legends template is not loaded here"
                                                   : "its stand-in: the Legends one made nothing"),
            launched, static_cast<double>(m.speed), static_cast<double>(r.seconds),
            *fail ? "; " : "", fail);
    }
}

void Summary(uint64_t now) {
    int archers = 0, shields = 0;
    for (const Oni& o : g_oni) {
        if (!o.person) continue;
        const Ability a = AbilityOf(o.archetype);
        archers += a == Ability::ArrowMortar ? 1 : 0;
        shields += a == Ability::ShieldMolotov ? 1 : 0;
    }
    if (archers + shields == 0 && g_uses[1] + g_uses[2] == 0) return;
    Log("%s: abilities: %d Oni archer(s) and %d Oni shieldman/men in reach of the look; uses so far: "
        "arrow mortar %llu, shield molotov %llu (%llu Legends and %llu stand-in projectiles launched, %llu "
        "uses made nothing); not now: %llu too near, %llu too far, %llu not targeting the samurai, %llu "
        "resting, %llu another's just now, %llu just became Oni",
        kName, archers, shields, static_cast<unsigned long long>(g_uses[1]),
        static_cast<unsigned long long>(g_uses[2]), static_cast<unsigned long long>(g_legendsShots),
        static_cast<unsigned long long>(g_standInShots), static_cast<unsigned long long>(g_failed),
        static_cast<unsigned long long>(g_why[static_cast<int>(Why::Near)]),
        static_cast<unsigned long long>(g_why[static_cast<int>(Why::Far)]),
        static_cast<unsigned long long>(g_why[static_cast<int>(Why::NotTargeting)]),
        static_cast<unsigned long long>(g_why[static_cast<int>(Why::Resting)]),
        static_cast<unsigned long long>(g_why[static_cast<int>(Why::Gap)]),
        static_cast<unsigned long long>(g_why[static_cast<int>(Why::Waking)]));
    (void)now;
}

}  // namespace

void SetOn(bool on) {
    const bool was = g_on.exchange(on, std::memory_order_relaxed);
    if (on && (!was || !g_saidOn)) {
        g_saidOn = true;
        g_saidOff = false;
        Log("%s: abilities on: the Oni archers lob the arrow mortar at the samurai (%.0f to %.0f m, once "
            "each %.0f s), the Oni shieldmen throw the shield molotov (%.0f to %.0f m, once each %.0f s), "
            "only while they target the samurai, %.0f s apart at least; the game's own ammo, else its "
            "story stand-in (fire arrows, the fire bottle). OniCharge and OniAura are not given (see "
            "docs/LEGENDS-ENEMIES.md Phase 4)",
            kName, static_cast<double>(kMortar.nearM), static_cast<double>(kMortar.farM),
            kMortar.everyMs / 1000.0, static_cast<double>(kMolotov.nearM),
            static_cast<double>(kMolotov.farM), kMolotov.everyMs / 1000.0, kGapMs / 1000.0);
    } else if (!on && was && !g_saidOff) {
        g_saidOff = true;
        g_saidOn = false;
        Log("%s: abilities off (`abilities 0` in oni.txt, or oni.txt off): the Oni fight with their "
            "weapons only",
            kName);
    }
}

void Offer(uintptr_t person, int32_t archetype, uint64_t nowMs) {
    if (!g_on.load(std::memory_order_relaxed) || !person || AbilityOf(archetype) == Ability::None) return;
    Oni* slot = nullptr;
    for (Oni& o : g_oni) {
        if (o.person == person) {
            o.offeredMs = nowMs;
            if (o.archetype != archetype) {
                o.archetype = archetype;
                o.firstMs = nowMs;
            }
            return;
        }
        if (!slot && (!o.person || nowMs - o.offeredMs > kForgetMs)) slot = &o;
    }
    if (!slot) return;
    *slot = Oni{person, archetype, nowMs, nowMs, 0, 0};
}

void Tick(uintptr_t jin, const float jinAt[3], uint64_t nowMs) {
    if (!g_on.load(std::memory_order_relaxed) || !jin || !jinAt) return;
    if (nowMs - g_lastSummary >= kSummaryMs) {
        g_lastSummary = nowMs;
        Summary(nowMs);
    }
    if (!smokeatpoint::ThrowReady()) return;
    Oni* pick = nullptr;
    float pickDist = 0.0f;
    float pickAt[3] = {};
    for (Oni& o : g_oni) {
        if (!o.person) continue;
        if (nowMs - o.offeredMs > kForgetMs || !Alive(o.person)) {
            o = Oni{};
            continue;
        }
        if (o.archetype != Get<int32_t>(o.person + horde::kArchetype, -1)) continue;  // restored
        float at[3] = {};
        if (!Read(o.person + horde::kPlace, at, sizeof(at)) || !std::isfinite(at[0])) continue;
        const float distM = std::hypot(at[0] - jinAt[0], at[1] - jinAt[1]) / 100.0f;
        const Why why = May(AbilityOf(o.archetype), distM, TargetOf(o.person) == jin,
                            o.lastUseMs ? nowMs - o.lastUseMs : UINT64_MAX,
                            g_lastAnyMs ? nowMs - g_lastAnyMs : UINT64_MAX, nowMs - o.firstMs);
        ++g_why[static_cast<int>(why)];
        if (why != Why::Yes) continue;
        if (!pick || distM < pickDist) {
            pick = &o;
            pickDist = distM;
            std::memcpy(pickAt, at, sizeof(pickAt));
        }
    }
    if (!pick) return;
    SayTemplates();
    Use(*pick, AbilityOf(pick->archetype), pickAt, jinAt, pickDist, nowMs);
}

void Clear() {
    for (Oni& o : g_oni) o = Oni{};
    g_lastAnyMs = 0;
    g_saidTemplates = false;  // a new world: its slots said again at the first use
}

}  // namespace tsv::oniabilities
