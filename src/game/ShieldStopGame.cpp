#include "game/ShieldStopGame.h"

#include "game/ShieldSoundGame.h"

#include <windows.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <mutex>

#include "common/Log.h"
#include "debug/DebugTools.h"  // AllFoesNear
#include "game/EnemyWeaponProbe.h"
#include "game/FakeAttack.h"  // GuardWindow
#include "game/RealHit.h"  // ShieldStands
#include "game/WeaponTypes.h"

namespace tsv::shieldstop {
namespace {

constexpr float kReach = 350.0f;        // cm from the samurai to a bearer
constexpr float kNearShield = 160.0f;   // cm from the weapon's middle to a shield's: worth a look
constexpr uint64_t kScanMs = 100;
constexpr uint64_t kFreshMs = 250;      // a list older than this: none (a pause, a load)
constexpr int kMostShields = 6;

// No C++ objects here: they must not need unwinding.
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

struct Shield {
    uintptr_t thing = 0, bearer = 0;
    int32_t type = 0;
    bool stands = false;
    bool up = false;  // his guard window is open
    weaponcollide::Plate plate;
};

std::mutex g_lock;  // all below
Config g_config;
bool g_said = false;
Shield g_shields[kMostShields];
int g_count = 0;
uint64_t g_tick = 0;

struct Weapon {
    weaponcollide::Pair pair;
    uintptr_t thing = 0;  // the shield it is at
    LARGE_INTEGER last{};
    float tip[3] = {};    // the blade's tip at the last image, the samurai's space
    bool tipKnown = false;
    bool known = false;   // `fix` is this image's
    bladetouch::Correction fix;
    float pivot[3] = {};
    uint64_t tick = 0;
    float world[16] = {};  // the samurai's root at that image
    float back = 0.0f;     // s the blade has been held back
    uint64_t since = 0;    // the log's last line
};
Weapon g_weapons[kSlots];
struct Tally {
    unsigned touches = 0, clashes = 0, through = 0;
    unsigned refused = 0;  // blows
    float most = 0.0f;
    // The looks: people near and shields at most, and things refused (why none was ever found, bouts 370 to 376).
    int people = 0, shields = 0;
    unsigned looks = 0, noHolder = 0, notHis = 0, badBox = 0;
};
Tally g_tally;

std::atomic<bool> g_on{false};

// The game's frame of it, its axes 1 long. False: not one.
bool FrameOf(uintptr_t thing, float out[16]) {
    if (!Read(thing + enemyweapons::kMatrix, out, 16 * sizeof(float))) return false;
    for (int row = 0; row < 3; ++row) {
        float* r = out + row * 4;
        const float l = std::sqrt(r[0] * r[0] + r[1] * r[1] + r[2] * r[2]);
        if (!(l > 0.5f && l < 2.0f)) return false;
        for (int k = 0; k < 3; ++k) r[k] /= l;
        r[3] = 0.0f;
    }
    out[15] = 1.0f;
    return std::isfinite(out[12] + out[13] + out[14]);
}

void Say(const Shield& s, const float low[3], const float high[3], bool measured, bool plate) {
    static int32_t said[8] = {};
    for (int32_t& t : said) {
        if (t == s.type) return;
        if (t == 0) {
            t = s.type;
            Log("shield stop: type %d: its box x %.1f..%.1f, y %.1f..%.1f, z %.1f..%.1f cm; its board%s %.0f by %.0f cm "
                "(%s), at y %.1f, %.1f thick (`face`, `thick`, `grow`)",
                s.type, low[0], high[0], low[1], high[1], low[2], high[2],
                measured ? " (the mesh's measures)" : plate ? " (its box's)" : ": NONE, not a shield's box:",
                2.0f * s.plate.halfX, 2.0f * s.plate.halfZ, s.plate.round ? "round" : "long", s.plate.y,
                2.0f * s.plate.half);
            return;
        }
    }
}

int Scan(const Config& c, Shield* out, Tally* seen) {
    debugtools::NearFoe foes[16];
    const int n = debugtools::AllFoesNear(foes, 16, kReach, nullptr);
    int count = 0;
    ++seen->looks;
    seen->people = n;
    for (int i = 0; i < n && count < kMostShields; ++i) {
        uintptr_t holder = 0, owner = 0, items = 0;
        int32_t things = 0;
        const uintptr_t who = foes[i].who;
        if (!ReadValue(who + deathprobe::kHolder, &holder) ||
            !ReadValue(holder + deathprobe::kHolderOwner, &owner) || owner != who ||
            !ReadValue(holder + deathprobe::kItems, &items) || !ReadValue(holder + deathprobe::kItemCount, &things) ||
            things <= 0 || things > enemyweapons::kMostThings) {
            ++seen->noHolder;
            continue;
        }
        for (int32_t k = 0; k < things && count < kMostShields; ++k) {
            uintptr_t thing = 0, def = 0, its = 0, whose = 0;
            int32_t type = 0;
            float box[8];
            if (!ReadValue(items + static_cast<uintptr_t>(k) * 8, &thing) || !ReadValue(thing + enemyweapons::kDef, &def) ||
                !ReadValue(def + enemyweapons::kDefType, &type) || !weapontypes::IsShield(type)) {
                continue;
            }
            if (!ReadValue(thing + enemyweapons::kHolderOf, &its) || !ReadValue(its + deathprobe::kHolderOwner, &whose) ||
                whose != who || !Read(def + enemyweapons::kDefBox, box, sizeof(box))) {
                ++seen->notHis;
                continue;
            }
            Shield s;
            s.thing = thing;
            s.bearer = who;
            s.type = type;
            const bool measured = MeasuredPlate(type, c, &s.plate);
            const bool plate = measured || PlateOf(box, box + 4, c, &s.plate);
            Say(s, box, box + 4, measured, plate);
            if (!plate) {
                ++seen->badBox;
                continue;
            }
            out[count++] = s;
        }
    }
    seen->shields = count;
    return count;
}

}  // namespace

void SetFile(bool exists, const std::string& text) {
    const Config next = Parse(exists, text);
    std::lock_guard guard(g_lock);
    if (g_said && Same(next, g_config)) return;
    g_said = true;
    g_config = next;
    g_tick = 0;
    g_on.store(next.on, std::memory_order_relaxed);
    if (next.on) {
        Log("shield stop: ON: an enemy's shield stops the drawn blade at any speed, the hand at most %.0f cm and %.1f s; "
            "his guard down, a swing that crosses it %s; his guard broken, %s (shield_stop.txt)",
            next.most, next.hold, next.low ? "is stopped by the wood" : "lands",
            next.broken ? "the wood still stops it" : "it lands");
    } else {
        Log("shield stop: off%s", exists ? "" : " (no shield_stop.txt)");
    }
}

void Step(uintptr_t jin) {
    static uint64_t scanned = 0;
    static Shield shields[kMostShields];
    static int count = 0;
    if (!jin || !g_on.load(std::memory_order_relaxed)) {
        count = 0;
        return;
    }
    const uint64_t now = GetTickCount64();
    Tally seen;
    static Config c;
    if (now - scanned >= kScanMs) {
        scanned = now;
        {
            std::lock_guard guard(g_lock);
            c = g_config;
        }
        count = Scan(c, shields, &seen);
    }
    for (int i = 0; i < count; ++i) {
        shields[i].stands = realhit::ShieldStands(shields[i].bearer, c.broken);
        shields[i].up = fakeattack::GuardWindow(shields[i].bearer) == 1;
    }
    static uint64_t saidAt = 0;
    Tally said;
    {
        std::lock_guard guard(g_lock);
        std::memcpy(g_shields, shields, sizeof(shields));
        g_count = count;
        g_tick = now;
        g_tally.people = (std::max)(g_tally.people, seen.people);
        g_tally.shields = (std::max)(g_tally.shields, seen.shields);
        g_tally.looks += seen.looks;
        g_tally.noHolder += seen.noHolder;
        g_tally.notHis += seen.notHis;
        g_tally.badBox += seen.badBox;
        if (now - saidAt >= 10000) {
            saidAt = now;
            said = g_tally;
            g_tally = Tally{};
        }
    }
    if (said.people > 0) {
        Log("shield stop: the last 10 s: %d people within %.1f m, %d shield(s) (%u looks; refused: %u people with no "
            "holder, %u shields not theirs, %u with no board); %u slow touches and %u fast ones held, at most %.1f cm "
            "from the hand; let through %u; %u blow(s) refused",
            said.people, kReach / 100.0f, said.shields, said.looks, said.noHolder, said.notHis, said.badBox,
            said.touches, said.clashes, said.most, said.through, said.refused);
    }
}

bool Stop(int slot, const float world[16], const float frame[16], const weaponcollide::Shape& shape, float hands,
          bool active, float turnLength, bladetouch::Correction* fix, float pivot[3], float* push) {
    *push = 0.0f;
    if (slot < 0 || slot >= kSlots) return false;
    std::lock_guard guard(g_lock);
    Weapon& w = g_weapons[slot];
    w.known = false;
    const uint64_t now = GetTickCount64();
    const bool fresh = g_config.on && g_tick != 0 && now - g_tick <= kFreshMs;
    // The shield it is at, while it is held there or glides back; else the nearest one.
    float middle[3], board[16] = {};
    bladetouch::ToWorld(shape.local[2], frame, middle);
    const Shield* at = nullptr;
    float least = kNearShield;
    for (int i = 0; fresh && i < g_count; ++i) {
        const Shield& s = g_shields[i];
        float there[16], model[16];
        if (!FrameOf(s.thing, there)) continue;
        // Into his model space (`world`: the samurai's root, its rows 1 long).
        for (int row = 0; row < 3; ++row) {
            for (int k = 0; k < 3; ++k) {
                model[row * 4 + k] = there[row * 4] * world[k * 4] + there[row * 4 + 1] * world[k * 4 + 1] +
                                     there[row * 4 + 2] * world[k * 4 + 2];
            }
            model[row * 4 + 3] = 0.0f;
        }
        weaponcollide::LocalIn(there + 12, world, model + 12);
        model[15] = 1.0f;
        const float apart = bladetouch::Distance(middle, model + 12);
        const bool same = s.thing == w.thing && w.pair.touching();
        if (!(same || apart < least)) continue;
        at = &s;
        least = apart;
        std::memcpy(board, model, sizeof(board));
        if (same) break;
    }
    LARGE_INTEGER time{}, frequency{};
    QueryPerformanceCounter(&time);
    QueryPerformanceFrequency(&frequency);
    const float dt = static_cast<float>(static_cast<double>(time.QuadPart - w.last.QuadPart) /
                                        static_cast<double>(frequency.QuadPart));
    w.last = time;
    float tip[3];
    bladetouch::ToWorld(shape.local[weaponcollide::kPoints - 1], frame, tip);
    const float speed = w.tipKnown && dt > 0.0f && dt < 0.2f ? bladetouch::Distance(tip, w.tip) / dt : 0.0f;
    std::memcpy(w.tip, tip, sizeof(tip));
    w.tipKnown = true;
    if (!at) {
        w.pair.Reset();
        w.thing = 0;
        w.back = 0.0f;
        return false;
    }
    if (at->thing != w.thing) {
        w.pair.Reset();
        w.thing = at->thing;
        w.back = 0.0f;
    }
    const weaponcollide::Result r = w.pair.Update(frame, shape, hands, board, ShapeOf(at->plate), 1.0f,
                                                  active && at->stands && Holds(g_config, at->up, w.pair.touching(), speed), dt, turnLength);
    const bool moved = r.push > 0.05f;
    const float hand = std::sqrt(bladetouch::Dot(r.fix[0].move, r.fix[0].move));
    w.back = r.touching && r.push > kRest ? w.back + (dt < 0.5f ? dt : 0.0f) : 0.0f;
    const bool over = r.touching && Over(g_config, hand, w.back);
    if (r.event == weaponcollide::Event::Clash) {
        ++g_tally.clashes;
        float board[16];
        if (at && FrameOf(at->thing, board)) shieldsound::Struck(at->type, at->bearer, board + 12, 600.0f);
    }
    if (r.event == weaponcollide::Event::Touch) ++g_tally.touches;
    if (r.event == weaponcollide::Event::Through) {
        ++g_tally.through;
        Log("shield stop: let through the shield of %llX: turned more than 100 deg from the stopped blade",
            static_cast<unsigned long long>(at->bearer));
    } else if (over) {
        ++g_tally.through;
        Log("shield stop: let through the shield of %llX: the hand %.0f cm from the player's, held back %.2f s (`most`, "
            "`hold`)",
            static_cast<unsigned long long>(at->bearer), hand, w.back);
        w.pair.Pass();
        w.back = 0.0f;
    } else if (r.event != weaponcollide::Event::None && now - w.since >= 500) {
        w.since = now;
        Log("shield stop: %s at the shield of %llX (type %d), %.0f cm along the blade, %.0f cm/s: held %.1f cm from "
            "the hand",
            r.event == weaponcollide::Event::Clash ? "a fast blade" : "a slow blade",
            static_cast<unsigned long long>(at->bearer), at->type, r.along, r.speed, r.push);
    }
    if (r.touching) g_tally.most = std::fmax(g_tally.most, r.push);
    if (!moved) return false;
    w.known = true;
    std::memcpy(w.world, world, sizeof(w.world));
    w.tick = now;
    w.fix = *fix = r.fix[0];
    std::memcpy(w.pivot, r.pivot[0], sizeof(w.pivot));
    std::memcpy(pivot, r.pivot[0], sizeof(w.pivot));
    *push = r.touching ? r.push : 0.0f;
    return true;
}

void Unstop(int slot, float point[3]) {
    if (slot < 0 || slot >= kSlots) return;
    std::lock_guard guard(g_lock);
    const Weapon& w = g_weapons[slot];
    if (!w.known || GetTickCount64() - w.tick > 100) return;
    float out[3];
    Unstopped(w.fix, w.pivot, point, out);
    std::memcpy(point, out, sizeof(out));
}

bool Meets(int slot, const float hilt[3], const float from[3], const float at[3], uint32_t swing, uintptr_t target,
           Board* out) {
    if (!g_on.load(std::memory_order_relaxed)) return false;
    std::lock_guard guard(g_lock);
    const uint64_t now = GetTickCount64();
    if (!g_config.low || g_tick == 0 || now - g_tick > kFreshMs) return false;
    const char* how = nullptr;
    const Shield* board = nullptr;
    float place[16];
    for (int i = 0; i < g_count && !board; ++i) {
        const Shield& s = g_shields[i];
        if (!s.stands || !FrameOf(s.thing, place)) continue;
        float h[3], f[3], a[3];
        weaponcollide::LocalIn(hilt, place, h);
        weaponcollide::LocalIn(from, place, f);
        weaponcollide::LocalIn(at, place, a);
        if (Crosses(s.plate, h, a)) how = "between the hand and the blow";
        else if (Crosses(s.plate, f, a)) how = "on the blade's way to it";
        if (how) board = &s;
    }
    // Held at a board since an earlier image: what the player's blade meets beyond it is not met.
    if (!board && slot >= 0 && slot < kSlots) {
        const Weapon& w = g_weapons[slot];
        if (w.known && now - w.tick <= 100 && w.pair.touching()) {
            float model[3], drawn[3];
            weaponcollide::LocalIn(at, w.world, model);
            bladetouch::Place(w.fix, w.pivot, model, drawn);
            for (int i = 0; i < g_count && !board && bladetouch::Distance(model, drawn) >= 12.0f; ++i) {
                if (g_shields[i].thing != w.thing || !FrameOf(w.thing, place)) continue;
                board = &g_shields[i];
                how = "which holds the drawn blade";
            }
        }
    }
    if (!board) return false;
    out->bearer = board->bearer;
    out->type = board->type;
    std::memcpy(out->at, at, sizeof(out->at));
    std::memcpy(out->shield, place + 12, sizeof(out->shield));
    static uint32_t said = 0;
    if (said != swing) {
        said = swing;
        ++g_tally.refused;
        Log("shield stop: swing %u at %llX: the board of %llX (type %d) was met first, %s: the hit is refused, his guard "
            "%s",
            swing, static_cast<unsigned long long>(target), static_cast<unsigned long long>(board->bearer), board->type,
            how, board->up ? "up" : "down");
    }
    return true;
}

}  // namespace tsv::shieldstop
