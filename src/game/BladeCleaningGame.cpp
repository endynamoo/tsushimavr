#include "game/BladeCleaningGame.h"

#include <windows.h>

#include <cmath>
#include <cstdio>
#include <cstring>
#include <mutex>

#include "common/Log.h"
#include "game/GashGame.h"
#include "xr/HeadTracking.h"

namespace tsv::bladeclean {
namespace {

constexpr uint64_t kHitQuietMs = 250;   // a landed hit this recent: the move was a swing
constexpr uint64_t kRefuseLineMs = 1000;
constexpr float kFlickPulse = 0.35f;    // the holding hand's pulse for a flick
constexpr float kArmPulse = 0.6f;       // and for an arm wipe

std::mutex g_lock;
Config g_config;           // g_lock
CleanTable g_table;        // g_lock
uint64_t g_hitTick[3] = {};  // by BladeId: the last landed hit (g_lock)

struct HandRun {
    Key key;
    FlickDetector flick;
    ArmWiper arm;
};
HandRun g_hands[2];        // g_lock
LARGE_INTEGER g_last{};    // g_lock
uint64_t g_refuseSaid = 0;
uint8_t g_noSetterSaid = 0;  // by BladeId bit

const char* SideName(int side) { return side == 0 ? "left" : "right"; }

// The blade's profile as it is shown (WeaponBlood.h LiveProfile: the tanto's tip from its box, as
// its hits fit it), or null (no profile: an enemy's weapon). Under g_lock (Step, Wiped).
const weapon::BloodProfile* ProfileOf(weapon::BladeId id) {
    static weapon::BloodProfile live[weapon::kBloodBlades];
    const int i = static_cast<int>(id);
    if (i < 0 || i >= weapon::kBloodBlades || !weapon::LiveProfile(weapon::Blood(), id, &live[i])) {
        return nullptr;
    }
    return &live[i];
}

// "the katana's" for the lines.
void Possessive(const char* name, char* out, size_t size) {
    std::snprintf(out, size, "%s's", name && *name ? name : "the weapon");
}

// No setter for this weapon (no blood profile): said once per kind.
bool HasSetter(weapon::BladeId id, const char* name, const char* what) {
    if (ProfileOf(id)) return true;
    const uint8_t bit = static_cast<uint8_t>(1u << (static_cast<unsigned>(id) & 7u));
    if (!(g_noSetterSaid & bit)) {
        g_noSetterSaid |= bit;
        Log("clean: %s (%s): no blood setter for it (no blood profile in the weapon table, "
            "WeaponBlood.h): nothing taken off; said once",
            what, name);
    }
    return false;
}

// The blade and the hilt cleaned by a wipe (the hand's or the arm's), through the game's setters:
// the hilt's strips, then the game's clean of the whole model, twice (wipe_amount 1), or strips
// over the blade at wipe_amount.
void ApplyWipe(const weapon::BloodProfile& p, float amount, bool clean) {
    float z[32];
    const int hilt = HiltStrips(p.hiltZ, p.guardZ, z, 32);
    for (int i = 0; i < hilt; ++i) gash::QueueWipe(p.id, z[i], Clamp01(amount));
    if (amount >= 0.999f && clean) {
        gash::QueueClean(p.id, true);
        return;
    }
    const int blade = FlickStrips(p.guardZ - kClearOfHilt, p.tipZ, z, 32);
    for (int i = 0; i < blade; ++i) gash::QueueWipe(p.id, z[i], Clamp01(amount));
}

void Point(const float frame[16], float z, float out[3]) {
    for (int k = 0; k < 3; ++k) out[k] = frame[12 + k] + z * frame[8 + k];
}

}  // namespace

void SetConfig(const Config& c) {
    std::lock_guard guard(g_lock);
    if (c != g_config) {
        if (c.on) {
            Log("clean: the blade cleaning system ON (blade_wipe.txt): flick %s (%.0f deg/s at its "
                "peak, %.0f deg or more of arc, the tip down, the wrist's; takes %.0f%% of the "
                "blade's blood, the hilt kept), arm wipe %s (the spine to the other arm's bicep or "
                "forearm, %.0f%% of the blade drawn over it), a wipe takes %.0f%% of the blade's "
                "and the hilt's%s",
                c.flick ? "on" : "off", c.flickSpeed, c.flickArc, c.flickAmount * 100.0f,
                c.arm ? "on" : "off", kArmStroke * 100.0f, c.wipeAmount * 100.0f,
                c.wipeAmount >= 0.999f ? " (the game's clean of the whole model, twice)" : "");
        } else {
            Log("clean: the blade cleaning system off (no blade_wipe.txt)");
        }
    }
    g_config = c;
}

Config Current() {
    std::lock_guard guard(g_lock);
    return g_config;
}

void NoteHit(weapon::BladeId blade, bool killed) {
    const int i = static_cast<int>(blade);
    if (i < 0 || i > 2) return;
    std::lock_guard guard(g_lock);
    g_hitTick[i] = GetTickCount64();
    g_table.Of(Key{i, 0}).Hit(killed);
}

void Step(const HeldWeapon* held, int count, const ArmPoints arms[2]) {
    std::lock_guard guard(g_lock);
    LARGE_INTEGER time{}, frequency{};
    QueryPerformanceCounter(&time);
    QueryPerformanceFrequency(&frequency);
    const float dt = g_last.QuadPart != 0
                         ? static_cast<float>(static_cast<double>(time.QuadPart - g_last.QuadPart) /
                                              static_cast<double>(frequency.QuadPart))
                         : 0.0f;
    g_last = time;
    const uint64_t now = GetTickCount64();
    const Config c = g_config;
    bool seen[2] = {};
    for (int n = 0; n < count && n < 4; ++n) {
        const HeldWeapon& h = held[n];
        if (h.side < 0 || h.side > 1 || seen[h.side]) continue;
        seen[h.side] = true;
        HandRun& run = g_hands[h.side];
        const Key key{static_cast<int>(h.id), h.instance};
        if (!(run.key == key)) {
            run = HandRun{};
            run.key = key;
        }
        const weapon::BloodProfile* p = ProfileOf(h.id);
        char whose[64];
        Possessive(h.name, whose, sizeof(whose));
        // FLICK.
        FlickInput fin;
        fin.allowed = h.allowed && !h.wiping;
        fin.dt = dt;
        for (int k = 0; k < 3; ++k) {
            fin.axis[k] = h.frame[8 + k];
            fin.hand[k] = h.frame[12 + k];
        }
        fin.length = std::fmax(10.0f, h.tipZ);
        const int bladeNo = static_cast<int>(h.id);
        fin.hit = bladeNo >= 0 && bladeNo <= 2 && g_hitTick[bladeNo] != 0 &&
                  now - g_hitTick[bladeNo] <= kHitQuietMs;
        const FlickEvent fe = run.flick.Update(fin, c);
        const FlickShape& f = run.flick.last();
        if (fe == FlickEvent::Flick) {
            CleanState& st = g_table.Of(key);
            const float was = st.blade;
            st.Flick(c.flickAmount);
            if (HasSetter(h.id, h.name, "a flick")) {
                float z[32];
                const int strips = FlickStrips(p->guardZ, p->tipZ, z, 32);
                for (int i = 0; i < strips; ++i) gash::QueueWipe(h.id, z[i], c.flickAmount);
                Log("clean: FLICK (%s hand, %.0f deg/s, %.0f deg arc): %s blade %.2f -> %.2f (the "
                    "mod's count; %d strip(s) of the game's blood at %.0f%% from Z %.0f to the tip "
                    "%.1f cm, the hilt kept; the tip %.0f -> %.0f deg in %.2f s, the wrist's %.2f)",
                    SideName(h.side), f.peak, f.arc, whose, was, st.blade, strips,
                    c.flickAmount * 100.0f, strips > 0 ? z[0] : 0.0f, p->tipZ, f.from, f.to,
                    f.time, f.wrist);
            } else {
                Log("clean: FLICK (%s hand, %.0f deg/s, %.0f deg arc): %s blade (no blood setter: "
                    "nothing taken off)",
                    SideName(h.side), f.peak, f.arc, whose);
            }
            xr::PunchPulse(h.side, kFlickPulse);
        } else if (fe == FlickEvent::Refused && now - g_refuseSaid >= kRefuseLineMs) {
            g_refuseSaid = now;
            Log("clean: not a flick (%s hand, %s, %.0f deg/s, %.0f deg arc in %.2f s, the tip %.0f "
                "-> %.0f deg, the wrist's %.2f): %s",
                SideName(h.side), h.name, f.peak, f.arc, f.time, f.from, f.to, f.wrist,
                run.flick.why());
        }
        // ARM WIPE: the blade along the OTHER arm, its spine to it.
        const ArmPoints& other = arms[1 - h.side];
        ArmInput ain;
        ain.allowed = h.allowed && !h.wiping && !h.twoHanded;
        ain.dt = dt;
        Point(h.frame, h.guardZ, ain.guard);
        Point(h.frame, h.tipZ, ain.tip);
        ain.guardZ = h.guardZ;
        ain.tipZ = h.tipZ;
        const float katanaEdge[3] = {0.0f, -1.0f, 0.0f};  // no profile: as the katana's
        const float* edgeLocal = p && (p->edge[0] != 0.0f || p->edge[1] != 0.0f || p->edge[2] != 0.0f)
                                     ? p->edge
                                     : katanaEdge;
        if (!EdgeOf(h.frame, edgeLocal, ain.edge)) {
            ain.allowed = false;
        }
        ain.armKnown = other.known;
        std::memcpy(ain.shoulder, other.shoulder, sizeof(ain.shoulder));
        std::memcpy(ain.elbow, other.elbow, sizeof(ain.elbow));
        std::memcpy(ain.wrist, other.wrist, sizeof(ain.wrist));
        const ArmEvent ae = run.arm.Update(ain, c);
        const char* armSide = SideName(1 - h.side);
        switch (ae) {
            case ArmEvent::Touch:
                Log("clean: arm wipe: %s spine on the %s %s at %.0f cm along it",
                    whose, armSide, run.arm.part(), run.arm.z());
                break;
            case ArmEvent::EdgeIn:
                Log("clean: arm wipe: %s EDGE faces the %s %s (%.2f): no wipe; turn the blade over, "
                    "the spine to the arm",
                    whose, armSide, run.arm.part(), run.arm.facingDot());
                break;
            case ArmEvent::Strip:
                if (p) gash::QueueWipe(h.id, run.arm.stripZ(), 1.0f);
                break;
            case ArmEvent::Done: {
                CleanState& st = g_table.Of(key);
                const float blade = st.blade, hilt = st.hilt;
                st.Wipe(c.wipeAmount);
                if (HasSetter(h.id, h.name, "an arm wipe")) {
                    ApplyWipe(*p, c.wipeAmount, true);
                }
                Log("clean: arm wipe (spine to the %s %s): %s blade %.2f -> %.2f, its hilt %.2f -> "
                    "%.2f (the mod's count; Z %.0f to %.0f cm drawn over it in %.2f s)%s",
                    armSide, run.arm.part(), whose, blade, st.blade, hilt, st.hilt, run.arm.low(),
                    run.arm.high(), run.arm.time(),
                    p && c.wipeAmount >= 0.999f ? "; the game's clean of the whole model, twice" : "");
                xr::PunchPulse(h.side, kArmPulse);
                break;
            }
            case ArmEvent::Lost:
                Log("clean: arm wipe: %s left the %s arm after %.0f of %.0f cm (no wipe)", whose,
                    armSide, run.arm.high() - run.arm.low(), kArmStroke * (h.tipZ - h.guardZ));
                break;
            default:
                break;
        }
    }
    for (int s = 0; s < 2; ++s) {
        if (!seen[s]) g_hands[s] = HandRun{};
    }
}

void Wiped(weapon::BladeId blade, int side, bool clean) {
    std::lock_guard guard(g_lock);
    const Config c = g_config;
    const weapon::BloodProfile* p = ProfileOf(blade);
    CleanState& st = g_table.Of(Key{static_cast<int>(blade), 0});
    const float was = st.blade, hilt = st.hilt;
    st.Wipe(c.on ? c.wipeAmount : 1.0f);
    if (!p) {
        HasSetter(blade, weapon::BladeName(blade), "a wipe");
        return;
    }
    ApplyWipe(*p, c.on ? c.wipeAmount : 1.0f, clean);
    Log("clean: wipe: blade and hilt -> %.2f and %.2f (%s, the %s hand; %.2f and %.2f before, the "
        "mod's count): the hilt's strips from Z %.0f to the guard %.0f (the blade %.0f..%.1f)%s",
        st.blade, st.hilt, p->name, SideName(side), was, hilt, p->hiltZ, p->guardZ, p->guardZ,
        p->tipZ,
        clean && (!c.on || c.wipeAmount >= 0.999f)
            ? ", then the game's clean of the whole model, twice"
            : clean ? ", and strips over the blade (wipe_amount below 1)"
                    : " (no clean: blade_wipe.txt `none`)");
}

}  // namespace tsv::bladeclean
