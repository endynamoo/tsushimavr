// The big jump, the double jump and no fall damage (jump.txt): BigJump.h's rules put in the
// game (docs/JUMP.md). The owner, 2026-12-10: "make Jin jump about 2.5 times higher, and then let
// him double jump 1 time higher after that ... we're going to disable fall damage."
//
// The jump skill may run on a job thread: the hooks read atomics and the game's memory under SEH
// only. The XR thread's gate (XrA) and the hooks meet through atomics.

#include "core/PerfHook.h"  // perf/game-thread
#include "game/BigJumpGame.h"

#include <windows.h>

#include <atomic>
#include <cmath>
#include <cstring>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include <safetyhook.hpp>

#include "common/Log.h"
#include "core/SwitchFiles.h"
#include "feature/Feature.h"
#include "game/AirAssassin.h"
#include "game/AirDash.h"
#include "game/BigJump.h"
#include "game/CombatArbiter.h"
#include "game/MoveSolveGame.h"
#include "game/MushinGame.h"
#include "game/RealHit.h"

namespace tsv::bigjump {
namespace {

std::atomic<uintptr_t> g_base{0};
std::mutex g_installMutex;
bool g_installTried = false;  // g_installMutex
bool g_in[kPlaceCount] = {};   // g_installMutex; read after g_installed
std::atomic<bool> g_installed{false};
SafetyHookMid g_plainHook, g_launchHook, g_airHook;
SafetyHookInline g_levelHook, g_damageHook;

// The live settings: immutable copies, the old ones kept (a handful per launch).
const Settings kOff{};
std::atomic<const Settings*> g_live{&kOff};
std::vector<std::unique_ptr<Settings>> g_kept;  // control thread

// The plain launch's branch was taken (+0xC1E2A5) on this thread with this frame.
std::atomic<uint32_t> g_plainThread{0};
std::atomic<uintptr_t> g_plainFrame{0};
// The current jump: its id (a new one each launch of Jin's), the game's own launch speed, the
// height he left from, and the flight's last update.
std::atomic<uint32_t> g_jumpId{0};
std::atomic<float> g_gameVz{0.0f};
std::atomic<float> g_lastPlainVz{0.0f};  // a plain jump's game launch: the double jump's base
std::atomic<float> g_launchZ{0.0f};
std::atomic<uint64_t> g_airTick{0};
std::atomic<uint32_t> g_airJump{0};
// The XR thread's ask (BigJump.h DoubleGate): for this jump, at this tick; taken once.
std::atomic<uint32_t> g_askId{0};
std::atomic<uint64_t> g_askTick{0};
std::atomic<uint32_t> g_doneId{0};
std::atomic<uint64_t> g_launchTick{0};  // Jin's last take-off
std::atomic<float> g_airVz{0.0f};       // his vertical speed in the flight's last update
// The forward speed the flight holds (BigJump.h HoldSpeed), for this jump id; his ground speed
// (OnImage, from his place: the arm sprint's stretch counts).
std::atomic<float> g_hold{0.0f};
std::atomic<uint32_t> g_holdId{0};
std::atomic<float> g_groundSpeed{0.0f};
// The double jump's turn to the gaze (BigJump.h AimDirection): for this jump id, from this tick,
// from the way he flew, to this heading. The flight's thread only.
uint32_t g_aimId = 0;
uint64_t g_aimStart = 0;
float g_aimFrom[2] = {};
float g_aimHeading = 0.0f;
// A game jump's launch when none was seen yet (bout of 14:31:05: about 89 cm under the skill's
// gravity; replaced by the first plain launch seen).
constexpr float kFallbackVz = 600.0f;

uintptr_t Jin() {
    const uintptr_t base = g_base.load(std::memory_order_relaxed);
    if (!base) return 0;
    const uintptr_t jin = *reinterpret_cast<const volatile uintptr_t*>(base + kLocalHero);
    return jin >= 0x10000 ? jin : 0;
}

// In Mushin's focus only when his jump flies on his own clock (MoveSolveGame.h AirOnClock,
// JumpClock.h; the owner, 2026-12-14: the jump in Mushin must be the jump outside it): then the
// big jump, the carry and the double jump are the same; else the game's slowed jump as before.
bool Free() {
    return (!mushin::Active() || movesolve::AirOnClock()) && !arbiter::GameHasBody();
}

bool ReadVec(uintptr_t at, float out[3]) {
    if (at < 0x10000) return false;
    __try {
        std::memcpy(out, reinterpret_cast<const void*>(at), 3 * sizeof(float));
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool WriteFloat(uintptr_t at, float v) {
    if (at < 0x10000) return false;
    __try {
        *reinterpret_cast<float*>(at) = v;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

float ReadFloat(uintptr_t at) {
    float v[3] = {NAN, NAN, NAN};
    return ReadVec(at, v) ? v[0] : NAN;
}

// +0xC1E2A5: the plain jump (no target) works out its vertical from here; rdi the skill.
void OnPlain(safetyhook::Context& ctx) {
    g_plainThread.store(GetCurrentThreadId(), std::memory_order_relaxed);
    g_plainFrame.store(ctx.rbp, std::memory_order_relaxed);
}

// +0xC1E328: [rbp-0x50] the launch velocity, r14 the person (vtable +0x178 makes it his).
void OnLaunch(safetyhook::Context& ctx) {
    const bool plain = g_plainThread.load(std::memory_order_relaxed) == GetCurrentThreadId() &&
                       g_plainFrame.load(std::memory_order_relaxed) == ctx.rbp;
    if (plain) g_plainFrame.store(0, std::memory_order_relaxed);
    const uintptr_t jin = Jin();
    if (!jin || ctx.r14 != jin) return;
    const uintptr_t velAt = ctx.rbp - 0x50;
    float vel[3] = {};
    if (!ReadVec(velAt, vel)) return;
    const uint32_t id = g_jumpId.fetch_add(1, std::memory_order_relaxed) + 1;
    g_launchTick.store(GetTickCount64(), std::memory_order_relaxed);
    float pos[3] = {};
    // [rbp-0x40]: his place, read at the state's start (+0xC1E01E).
    g_launchZ.store(ReadVec(ctx.rbp - 0x40, pos) ? pos[2] : NAN, std::memory_order_relaxed);
    g_gameVz.store(vel[2], std::memory_order_relaxed);
    if (plain && vel[2] > 0.0f) g_lastPlainVz.store(vel[2], std::memory_order_relaxed);
    g_hold.store(0.0f, std::memory_order_relaxed);
    g_holdId.store(id, std::memory_order_relaxed);
    const Settings* s = g_live.load(std::memory_order_acquire);
    if (!s->on || !plain) return;
    if (!Free()) {
        Log("jump: #%u the game's launch %.0f cm/s kept (a game move, or Mushin with the jump "
            "not on his clock)",
            id,
            static_cast<double>(vel[2]));
        return;
    }
    const float vz = ScaleLaunch(vel[2], s->height);
    if (vz != vel[2] && WriteFloat(velAt + 8, vz)) {
        Log("jump: x%.1f launch %.0f cm/s (game's %.0f)", static_cast<double>(s->height),
            static_cast<double>(vz), static_cast<double>(vel[2]));
    }
    // The forward speed: his ground speed carried (and boosted) into the flight.
    const float ground = g_groundSpeed.load(std::memory_order_relaxed);
    const float launchH = Horizontal(vel);
    const float hold = LaunchHold(ground, launchH, s->carry, s->boost);
    if (!(hold > 0.0f)) return;
    g_hold.store(hold, std::memory_order_relaxed);
    float h[2] = {vel[0], vel[1]};
    float held = hold;
    const bool raised = HoldSpeed(h, &held) && WriteFloat(velAt, h[0]) && WriteFloat(velAt + 4, h[1]);
    const float base = std::fmax(ground * s->carry, launchH);
    Log("jump: carried %.0f cm/s forward (+%.0f boost; ground %.0f, the game's launch %.0f%s)",
        static_cast<double>(base), static_cast<double>(hold - base), static_cast<double>(ground),
        static_cast<double>(launchH), raised ? "" : ", held from the next update");
}

// The air assassination's gentle pull (AirAssassin.h): the flight's forward speed bent toward
// coming down on the enemy the camera update chose, a little each update. What it leaves is the
// speed the flight holds from here (else HoldSpeed would put the old one back).
void SteerToEnemy(safetyhook::Context& ctx, uint32_t id, uint64_t now) {
    static LARGE_INTEGER last{}, frequency{};  // the flight's thread only
    if (!frequency.QuadPart) QueryPerformanceFrequency(&frequency);
    LARGE_INTEGER time{};
    QueryPerformanceCounter(&time);
    const float dt = static_cast<float>(static_cast<double>(time.QuadPart - last.QuadPart) /
                                        static_cast<double>(frequency.QuadPart));
    last = time;
    float feet[3] = {}, accel = 0.0f;
    if (!airassassin::Steering(now, feet, &accel) || !Free()) return;
    float at[3] = {}, vel[3] = {}, out[2] = {};
    if (!ReadVec(ctx.r8, at) || !ReadVec(ctx.r9, vel) || !(vel[2] < 0.0f) ||
        !airassassin::SteerVelocity(at, vel, feet, accel, dt, out)) {
        return;
    }
    if (!WriteFloat(ctx.r9, out[0]) || !WriteFloat(ctx.r9 + 4, out[1])) return;
    if (g_holdId.load(std::memory_order_relaxed) == id && g_hold.load(std::memory_order_relaxed) > 0.0f) {
        g_hold.store(std::hypot(out[0], out[1]), std::memory_order_relaxed);
    }
    static uint32_t saidFor = 0;
    if (saidFor != id) {
        saidFor = id;
        Log("jump: the landing pulled onto the enemy under it (%.0f cm off on the flat, %.0f under; forward "
            "speed %.0f -> %.0f cm/s in this update, at most %.0f cm/s2)",
            static_cast<double>(std::hypot(feet[0] - at[0], feet[1] - at[1])),
            static_cast<double>(at[2] - feet[2]), static_cast<double>(Horizontal(vel)),
            static_cast<double>(std::hypot(out[0], out[1])), static_cast<double>(accel));
    }
}

// The air dash (AirDash.h): this update of the flight goes straight at the point the camera update
// said, in real time whatever the flight's own dt is, and the game's sweep still stops it at a
// wall. At the hook (static, +0xC21494..+0xC214C1): xmm0 the damping toward the air steer (0 here: the
// plain ballistic branch), xmm1 the flight's dt, [rsp+0x20] the acceleration. True: it flew.
bool DashFlight(safetyhook::Context& ctx, uint64_t now) {
    static LARGE_INTEGER last{}, frequency{};  // the flight's thread only
    static bool dashed = false;
    if (!frequency.QuadPart) QueryPerformanceFrequency(&frequency);
    LARGE_INTEGER time{};
    QueryPerformanceCounter(&time);
    const float real = static_cast<float>(static_cast<double>(time.QuadPart - last.QuadPart) /
                                          static_cast<double>(frequency.QuadPart));
    last = time;
    airdash::Live().flightAt.store(now, std::memory_order_relaxed);
    float to[3] = {}, speed = 0.0f, at[3] = {}, vel[3] = {}, out[3] = {};
    if (!ReadVec(ctx.r8, at) || !ReadVec(ctx.r9, vel)) return false;
    const bool flies = airdash::Flying(now, to, &speed) && Free();
    if (flies) {
        float stack[3] = {}, move[3] = {}, accel[3] = {};
        uintptr_t accelAt = 0;
        if (ReadVec(ctx.rsp + 0x20, stack)) std::memcpy(&accelAt, stack, sizeof(accelAt));
        if (!ReadVec(accelAt, accel)) accel[2] = -airassassin::kGravity;
        airdash::StepTo(at, to, speed, real, move);
        if (!airdash::VelocityFor(move, ctx.xmm1.f32[0], accel[2], out)) return false;
        ctx.xmm0.f32[0] = 0.0f;
        airdash::Live().byFlight.fetch_add(1, std::memory_order_relaxed);
    } else if (dashed) {
        airdash::Rest(vel, out);
    } else {
        return false;
    }
    dashed = flies;
    for (int k = 0; k < 3; ++k) WriteFloat(ctx.r9 + 4 * k, out[k]);
    g_hold.store(0.0f, std::memory_order_relaxed);  // the jump's carried speed is over
    g_aimId = 0;
    return flies;
}

// +0xC214C6, the jump's flight (state 2), before +0xC1B450 integrates it: r9 his velocity (a
// copy the flight steps and writes back with SetNextPosVel), r8 his place, r14 the person, rdi
// the skill (+0x88 its gravity, the z of +0x80).
void OnAir(safetyhook::Context& ctx) {
    const uintptr_t jin = Jin();
    if (!jin || ctx.r14 != jin) return;
    const uint32_t id = g_jumpId.load(std::memory_order_relaxed);
    const uint64_t now = GetTickCount64();
    g_airJump.store(id, std::memory_order_relaxed);
    g_airTick.store(now, std::memory_order_relaxed);
    {
        float v[3] = {};
        if (ReadVec(ctx.r9, v)) g_airVz.store(v[2], std::memory_order_relaxed);
    }
    if (DashFlight(ctx, now)) return;
    // No bleed-off: the flight's forward speed held (BigJump.h HoldSpeed; a wall lowers it).
    if (g_holdId.load(std::memory_order_relaxed) == id) {
        float hold = g_hold.load(std::memory_order_relaxed);
        float h[3] = {};
        if (hold > 0.0f && ReadVec(ctx.r9, h)) {
            const float was = hold;
            if (HoldSpeed(h, &hold)) {
                WriteFloat(ctx.r9, h[0]);
                WriteFloat(ctx.r9 + 4, h[1]);
            }
            if (hold != was) {
                g_hold.store(hold, std::memory_order_relaxed);
                Log("jump: forward speed %.0f -> %.0f cm/s (the game's contacts: a wall)",
                    static_cast<double>(was), static_cast<double>(hold));
            }
        }
    }
    // The double jump's turn toward the gaze, over kAimTime s.
    if (g_aimId == id) {
        const float f = static_cast<float>(now - g_aimStart) / (kAimTime * 1000.0f);
        float v[3] = {};
        float dir[2] = {};
        if (ReadVec(ctx.r9, v) && AimDirection(g_aimFrom, g_aimHeading, f, dir)) {
            const float hold = g_holdId.load(std::memory_order_relaxed) == id
                                   ? g_hold.load(std::memory_order_relaxed)
                                   : 0.0f;
            const float speed = std::fmax(Horizontal(v), hold);
            WriteFloat(ctx.r9, dir[0] * speed);
            WriteFloat(ctx.r9 + 4, dir[1] * speed);
        }
        if (f >= 1.0f) g_aimId = 0;  // turned: the game's steering from here
    }
    SteerToEnemy(ctx, id, now);
    if (g_askId.load(std::memory_order_relaxed) != id || g_doneId.load(std::memory_order_relaxed) == id)
        return;
    g_doneId.store(id, std::memory_order_relaxed);
    const uint64_t askedAt = g_askTick.load(std::memory_order_relaxed);
    if (now - askedAt > kAskFreshMs || askedAt < g_launchTick.load(std::memory_order_relaxed)) return;
    const Settings* s = g_live.load(std::memory_order_acquire);
    if (!s->on || !s->dbl || !Free()) return;
    float vel[3] = {}, pos[3] = {};
    if (!ReadVec(ctx.r9, vel)) return;
    const bool posKnown = ReadVec(ctx.r8, pos);
    const float vz = DoubleSpeed(g_lastPlainVz.load(std::memory_order_relaxed), s->doubleHeight,
                                 kFallbackVz);
    if (!WriteFloat(ctx.r9 + 8, vz)) return;
    // It keeps his forward speed and adds the boost again, along the way he flies (the game's air
    // steer follows the stick).
    const float speedNow = Horizontal(vel);
    float hold = DoubleHold(speedNow, g_holdId.load(std::memory_order_relaxed) == id
                                          ? g_hold.load(std::memory_order_relaxed)
                                          : 0.0f,
                            s->boost);
    if (hold > 0.0f) {
        g_holdId.store(id, std::memory_order_relaxed);
        g_hold.store(hold, std::memory_order_relaxed);
        float h[2] = {vel[0], vel[1]};
        if (HoldSpeed(h, &hold)) {
            WriteFloat(ctx.r9, h[0]);
            WriteFloat(ctx.r9 + 4, h[1]);
        }
        Log("jump: carried %.0f cm/s forward (+%.0f boost) into the double jump",
            static_cast<double>(speedNow), static_cast<double>(hold - speedNow));
    }
    // double_aim gaze: it turns toward where the player looks, over kAimTime s (not for a turn
    // under kAimLeast: he already flies the way he looks).
    float heading = 0.0f;
    if (s->aimGaze && realhit::Gaze(&heading)) {
        const float turn = AimTurn(vel, heading);
        const bool turns = turn >= kAimLeast;
        if (turns) {
            g_aimId = id;
            g_aimStart = now;
            g_aimFrom[0] = vel[0];
            g_aimFrom[1] = vel[1];
            g_aimHeading = heading;
        }
        Log("jump: the double jump %s %.0f deg to the gaze%s (velocity heading %.0f, gaze %.0f deg)",
            turns ? "turns" : "does not turn", static_cast<double>(turn * 57.29578f),
            turns ? " over 0.1 s" : ": under 15", static_cast<double>(VelocityHeading(vel) * 57.29578f),
            static_cast<double>(heading * 57.29578f));
    }
    const float launchZ = g_launchZ.load(std::memory_order_relaxed);
    const float g = std::fabs(ReadFloat(ctx.rdi + 0x88));
    Log("jump: double jump at %.0f cm (above the take-off; going %.0f cm/s, now %.0f up; %.0f cm "
        "more by the skill's gravity %.0f)",
        posKnown && std::isfinite(launchZ) ? static_cast<double>(pos[2] - launchZ) : -1.0,
        static_cast<double>(vel[2]), static_cast<double>(vz), static_cast<double>(Apex(vz, g)),
        static_cast<double>(g));
}

// +0x693290(person, drop cm): the fall's level; held under a deadly one for Jin.
int __fastcall LevelDetour(uintptr_t person, float drop) {
    const int level = g_levelHook.unsafe_call<int>(person, drop);
    const Settings* s = g_live.load(std::memory_order_acquire);
    // A kill from the air lands safely whatever `fall_damage` says (AirAssassin.h).
    if (!s->on || level < kDeadlyLevel || person != Jin() ||
        (s->fallDamage && !airassassin::LandsSafe(GetTickCount64()))) {
        return level;
    }
    const int safe = SafeFallLevel(
        [person](float d) { return g_levelHook.unsafe_call<int>(person, d); }, drop);
    static std::atomic<uint64_t> said{0};
    const uint64_t now = GetTickCount64();
    if (safe != level && now - said.load(std::memory_order_relaxed) >= 2000) {
        said.store(now, std::memory_order_relaxed);
        Log("jump: fall of %.1f m: level %d kept at %d, no death (fall_damage off)",
            static_cast<double>(drop) / 100.0, level, safe);
    }
    return safe;
}

// +0x692700(person, drop cm, request out, flag): the fall's damage; none for Jin.
bool __fastcall DamageDetour(uintptr_t person, float drop, void* out, uint8_t flag) {
    const Settings* s = g_live.load(std::memory_order_acquire);
    if (!s->on || person != Jin() || (s->fallDamage && !airassassin::LandsSafe(GetTickCount64()))) {
        return g_damageHook.unsafe_call<bool>(person, drop, out, flag);
    }
    // Each landing that asks is said (owner, 2026-12-10: falls need testing); two asks of one
    // landing within 300 ms once.
    static std::atomic<uint64_t> said{0};
    const uint64_t now = GetTickCount64();
    if (now - said.load(std::memory_order_relaxed) >= 300) {
        said.store(now, std::memory_order_relaxed);
        Log("jump: fall of %.1f m, no damage (fall_damage off)", static_cast<double>(drop) / 100.0);
    }
    return false;
}

void Install() {
    std::lock_guard lock(g_installMutex);
    if (g_installTried) return;
    g_installTried = true;
    const uintptr_t base = reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
    g_base.store(base, std::memory_order_relaxed);
    int in = 0;
    for (int i = 0; i < kPlaceCount; ++i) {
        const Place& p = kPlaces[i];
        void* at = reinterpret_cast<void*>(base + p.at);
        if (std::memcmp(at, p.bytes, sizeof(p.bytes)) != 0) {
            Log("jump: %s NOT hooked (other bytes: another build?)", p.what);
            continue;
        }
        bool ok = false;
        switch (p.site) {
            case Site::PlainLaunch: g_plainHook = safetyhook::create_mid(at, TSV_PERF_MID(OnPlain, "BigJumpGame: OnPlain")); ok = static_cast<bool>(g_plainHook); break;
            case Site::Launch: g_launchHook = safetyhook::create_mid(at, TSV_PERF_MID(OnLaunch, "BigJumpGame: OnLaunch")); ok = static_cast<bool>(g_launchHook); break;
            case Site::AirMove: g_airHook = safetyhook::create_mid(at, TSV_PERF_MID(OnAir, "BigJumpGame: OnAir")); ok = static_cast<bool>(g_airHook); break;
            case Site::FallLevel:
                g_levelHook = safetyhook::create_inline(at, reinterpret_cast<void*>(&LevelDetour));
                ok = static_cast<bool>(g_levelHook);
                break;
            case Site::FallDamage:
                g_damageHook = safetyhook::create_inline(at, reinterpret_cast<void*>(&DamageDetour));
                ok = static_cast<bool>(g_damageHook);
                break;
        }
        g_in[i] = ok;
        if (ok) ++in;
        Log("jump: %s %s", p.what, ok ? "hooked" : "the hook FAILED");
    }
    g_installed.store(true, std::memory_order_release);
    Log("jump: %d of %d places hooked%s", in, kPlaceCount,
        g_in[0] && g_in[1] ? "" : "; the big jump is NOT in (its launch places are missing)");
}

}  // namespace

void ReadSwitch(const std::wstring& dir) {
    static std::string lastText = "?";
    static bool lastOn = false;
    bool on = false;
    const std::string text = switches::SwitchText(dir, L"jump.txt", &on);
    if (text == lastText && on == lastOn) return;
    lastText = text;
    lastOn = on;
    int bad = 0;
    auto s = std::make_unique<Settings>(Parse(text, on, &bad));
    if (s->on) Install();
    Log("jump: jump.txt %s (%d words not understood)", Describe(*s).c_str(), bad);
    g_live.store(s.get(), std::memory_order_release);
    g_kept.push_back(std::move(s));
}

// Each image of the main view, on the game's thread: his ground speed from his place, and each
// jump's landing (the flight's end) with the drop from its top.
void NoteImage(uintptr_t jin, bool gameplay) {
    static SpeedMeter meter;
    static bool flying = false;
    static float top = 0.0f;
    if (!jin) jin = Jin();
    if (!jin || !gameplay) return;
    float pos[3] = {};
    if (!ReadVec(jin + 0x120, pos)) return;
    const uint64_t now = GetTickCount64();
    const uint64_t air = g_airTick.load(std::memory_order_relaxed);
    const bool inFlight = air != 0 && now - air <= kAirFreshMs;
    meter.Note(pos[0], pos[1], static_cast<double>(now) / 1000.0, !inFlight);
    g_groundSpeed.store(meter.speed(), std::memory_order_relaxed);
    if (inFlight) {
        if (!flying || pos[2] > top) top = pos[2];
        flying = true;
    } else if (flying) {
        flying = false;
        const Settings* s = g_live.load(std::memory_order_acquire);
        if (s->on) {
            Log("jump: landed %.1f m below the top of the jump (fall_damage %s)",
                static_cast<double>(top - pos[2]) / 100.0, s->fallDamage ? "on" : "off");
        }
    }
}

bool XrA(bool a) {
    static DoubleGate gate;  // the XR thread only
    const Settings* s = g_live.load(std::memory_order_acquire);
    GateIn in;
    in.a = a;
    in.jumpId = g_airJump.load(std::memory_order_relaxed);
    const uint64_t now = GetTickCount64();
    const uint64_t air = g_airTick.load(std::memory_order_relaxed);
    in.inAir = air != 0 && now - air <= kAirFreshMs;
    const uint64_t launch = g_launchTick.load(std::memory_order_relaxed);
    in.sinceLaunch = launch && now >= launch ? static_cast<float>(now - launch) / 1000.0f : 0.0f;
    in.vz = g_airVz.load(std::memory_order_relaxed);
    in.after = s->doubleAfter;
    in.rise = s->doubleRise;
    // Only on the press (Free() reads the arbiter and Mushin): a press anywhere else goes as is.
    in.allowed = s->on && s->dbl && g_installed.load(std::memory_order_acquire) && in.inAir &&
                 a && !gate.taking() && Free();
    const GateOut out = gate.Update(in);
    static uint32_t saidFor = 0;  // a press that did not count: said once a jump
    if (out.notYet != NotYet::None && saidFor != in.jumpId) {
        saidFor = in.jumpId;
        Log("jump: double jump not yet (%.2f s after take-off; wait %.2f; going up %.0f cm/s, at most "
            "%.0f; %s): still there for a later press",
            static_cast<double>(in.sinceLaunch), static_cast<double>(in.after),
            static_cast<double>(in.vz), static_cast<double>(in.rise), NotYetName(out.notYet));
    }
    if (out.ask) {
        g_askTick.store(now, std::memory_order_relaxed);
        g_askId.store(in.jumpId, std::memory_order_relaxed);
    }
    return out.aToGame;
}

namespace {

class TableRowFeature final : public feature::Feature {
public:
    std::string_view Name() const override { return "bigjump"; }
    std::wstring_view Switch() const override { return L"jump.txt"; }
    void ReadSwitch(const feature::SwitchView& v) override {
        bigjump::ReadSwitch(v.Dir());
    }
    void OnImage(const feature::ImageCtx& c) override { bigjump::NoteImage(c.jin, c.gameplay); }
};
TableRowFeature g_tableRow;

}  // namespace

feature::Feature& TableRow() { return g_tableRow; }

}  // namespace tsv::bigjump
