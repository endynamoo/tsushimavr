#include "game/BodyViewGame.h"

#include <windows.h>

#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <string>

#include "common/Log.h"
#include "debug/DebugTools.h"
#include "game/Dismember.h"
#include "game/CombatArbiter.h"
#include "game/RoomMove.h"

// Other people's bodies against the view (BodyView.h, BodyViewGame.h).
namespace tsv::bodyview {
namespace {

constexpr int kMostTracked = 16;
constexpr int kMostHidden = kMostTracked * 2;  // each person and his model
constexpr uint64_t kRosterMs = 100;     // the roster read this often
constexpr uint64_t kForgetMs = 8000;    // kept this long after the roster last listed him (a
                                        // corpse in an assassination is no longer "living")
constexpr float kRosterCm = 300.0f;     // on the flat from Jin
constexpr float kFarCm = 400.0f;        // dropped beyond this from the eye
constexpr uint64_t kHiddenFreshMs = 200;  // the draw hooks trust the list this long
constexpr uint32_t kMostChangeLines = 6;  // hide lines a second

// Jin's joints whose names find the same joints in another rig (BONE-MAP.md).
constexpr int kJinHips = 3;
constexpr int kJinNeck = 12;
constexpr int kJinHead = 18;
constexpr uint32_t kModelAt = 0x2E8;  // as Jin's (Headwear.h kHeroModel) [a guess for others]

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

bool Rig(uintptr_t def, int32_t* count, uintptr_t* hashes) {
    uintptr_t skeleton = 0, rig = 0;
    return def >= 0x10000 && ReadValue(def + dismember::kSkeletonAt, &skeleton) &&
           skeleton >= 0x10000 && ReadValue(skeleton + 0x18, &rig) && rig >= 0x10000 &&
           ReadValue(rig + 0x18, count) && *count > 0 && *count <= dismember::kMostJoints &&
           ReadValue(rig + 0x20, hashes) && *hashes >= 0x10000;
}

uint64_t JointHash(uintptr_t hashes, int32_t count, int joint) {
    uint64_t h = 0;
    return joint >= 0 && joint < count && ReadValue(hashes + joint * 8, &h) ? h : 0;
}

bool JointPlace(uintptr_t palette, int32_t count, int joint, float out[3]) {
    return joint >= 0 && joint < count &&
           Read(palette + static_cast<uintptr_t>(joint + 1) * 0x40 + 0x30, out, 12) &&
           Finite3(out);
}

// --- The control thread's settings ---------------------------------------------------------
std::mutex g_settingsLock;
Settings g_settings;  // g_settingsLock
bool g_settingsSaid = false;
std::atomic<bool> g_hideWanted{true};
// The view's follow of his turn in a kill move (MoveFollow.h): head_view.txt's move_follow words.
movefollow::Settings g_follow;  // g_settingsLock
bool g_followSaid = false;

// --- The draw hooks' list --------------------------------------------------------------------
std::atomic<int> g_hiddenCount{0};
std::atomic<uint64_t> g_hidden[kMostHidden] = {};
std::atomic<uint64_t> g_hiddenTick{0};
std::atomic<uint32_t> g_skipped{0};

// --- The camera thread's -----------------------------------------------------------------------
struct Known {
    uintptr_t def = 0;
    int32_t count = 0;
    int hips = -1, neck = -1, head = -1;
};
Known g_known[16];
int g_knownNext = 0;
uintptr_t g_jinSeen = 0;
uint64_t g_jinNames[3] = {};  // hips, neck, head

struct Tracked {
    uintptr_t who = 0;
    uint64_t model = 0;
    uint64_t listed = 0;  // the tick the roster last had him
    HideWhy hidden = HideWhy::None;
    uint64_t hiddenSince = 0;
    uint32_t skippedAtHide = 0;
    bool healthSaid = false;
    bool pushing = false;
};
Tracked g_tracked[kMostTracked];
uint64_t g_rosterTick = 0;
PushEase g_ease;
LARGE_INTEGER g_last{};
uint64_t g_logTick = 0, g_changeTick = 0;
uint32_t g_changeLines = 0;
uint32_t g_images = 0, g_pushedImages = 0, g_cappedImages = 0;
float g_mostPush = 0.0f;
bool g_rigSaid = false;

// One pair move's summary (2026-12-11): logged when it lets go.
struct PairMove {
    bool on = false;
    uint64_t since = 0;
    float nearest = 1.0e9f;  // the eye's least distance to anyone's surface (before the push)
    uintptr_t nearestWho = 0;
    Piece nearestPiece = Piece::None;
    float mostPush = 0.0f;
    uint32_t images = 0, pushedImages = 0;
    int hides = 0;
};
PairMove g_pairMove;

void EndPairMove(uint64_t now, const Settings& s) {
    if (!g_pairMove.on) return;
    const PairMove& p = g_pairMove;
    if (p.nearestWho) {
        Log("view: in the pair move (%llu ms) the eye came within %.0f cm of 0x%llX's surface "
            "(%s; before the push); %d hid (within %.0f cm, held to the end); the view pushed "
            "in %u of %u images, up to %.1f cm (at most %.0f in a pair move)",
            static_cast<unsigned long long>(now - p.since), p.nearest,
            static_cast<unsigned long long>(p.nearestWho), PieceName(p.nearestPiece), p.hides,
            s.hideCm, p.pushedImages, p.images, p.mostPush, s.pairPushCm);
    } else {
        Log("view: in the pair move (%llu ms) nobody near the eye was read (the roster's people "
            "within 3 m of Jin, by their joints)",
            static_cast<unsigned long long>(now - p.since));
    }
    g_pairMove = PairMove{};
}

Settings CurrentSettings() {
    std::lock_guard guard(g_settingsLock);
    return g_settings;
}

// Jin's joint names, once per Jin.
bool JinNames(uintptr_t jin) {
    if (jin == g_jinSeen && g_jinNames[0]) return true;
    g_jinSeen = 0;
    g_jinNames[0] = g_jinNames[1] = g_jinNames[2] = 0;
    for (Known& k : g_known) k = Known{};
    uintptr_t def = 0, hashes = 0;
    int32_t count = 0;
    if (!jin || !ReadValue(jin + dismember::kDefAt, &def) || !Rig(def, &count, &hashes)) {
        return false;
    }
    g_jinNames[0] = JointHash(hashes, count, kJinHips);
    g_jinNames[1] = JointHash(hashes, count, kJinNeck);
    g_jinNames[2] = JointHash(hashes, count, kJinHead);
    g_jinSeen = jin;
    return g_jinNames[0] && g_jinNames[1];
}

// A rig's hips, neck and head, by Jin's names (once per definition).
const Known* RigOf(uintptr_t def) {
    for (const Known& k : g_known) {
        if (k.def == def) return &k;
    }
    Known k;
    k.def = def;
    uintptr_t hashes = 0;
    if (Rig(def, &k.count, &hashes)) {
        int* const want[3] = {&k.hips, &k.neck, &k.head};
        for (int j = 0; j < k.count; ++j) {
            const uint64_t h = JointHash(hashes, k.count, j);
            if (!h) break;
            for (int n = 0; n < 3; ++n) {
                if (*want[n] < 0 && h == g_jinNames[n]) *want[n] = j;
            }
            if (k.hips >= 0 && k.neck >= 0 && k.head >= 0) break;
        }
    }
    if ((k.hips < 0 || k.neck < 0) && !g_rigSaid) {
        g_rigSaid = true;
        Log("view: a rig (definition 0x%llX, %d joints) has no hips or neck by Jin's names: its "
            "people do not push the view (logged once)",
            static_cast<unsigned long long>(def), k.count);
    }
    g_known[g_knownNext] = k;
    const Known* out = &g_known[g_knownNext];
    g_knownNext = (g_knownNext + 1) % 16;
    return out;
}

bool JointsOf(uintptr_t who, Joints* j) {
    uintptr_t def = 0, palette = 0;
    if (!ReadValue(who + dismember::kDefAt, &def) || def < 0x10000) return false;
    const Known* k = RigOf(def);
    if (!k || k->hips < 0 || k->neck < 0) return false;
    if (!ReadValue(who + dismember::kJointsAt, &palette) || palette < 0x10000) return false;
    if (!JointPlace(palette, k->count, k->hips, j->hips) ||
        !JointPlace(palette, k->count, k->neck, j->neck)) {
        return false;
    }
    j->headKnown = JointPlace(palette, k->count, k->head, j->head);
    // A torn or unposed palette (all joints at one place, or far apart) is not a body.
    const float d[3] = {j->neck[0] - j->hips[0], j->neck[1] - j->hips[1], j->neck[2] - j->hips[2]};
    const float len = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
    return len > 10.0f && len < 120.0f;
}

// The roster: who is near Jin now (foes and allies), merged into the tracked list.
void ReadRoster(uintptr_t jin, uint64_t now) {
    debugtools::NearFoe roster[kMostTracked];
    int n = debugtools::AllFoesNear(roster, kMostTracked, kRosterCm, nullptr);
    if (n < kMostTracked) {
        n += debugtools::AlliesNear(roster + n, kMostTracked - n, kRosterCm, nullptr);
    }
    for (int i = 0; i < n; ++i) {
        const uintptr_t who = roster[i].who;
        if (!who || who == jin) continue;
        Tracked* slot = nullptr;
        for (Tracked& t : g_tracked) {
            if (t.who == who) {
                slot = &t;
                break;
            }
        }
        if (!slot) {
            for (Tracked& t : g_tracked) {
                if (!t.who) {
                    slot = &t;
                    break;
                }
            }
        }
        if (!slot) {  // full: the one listed longest ago
            slot = &g_tracked[0];
            for (Tracked& t : g_tracked) {
                if (t.listed < slot->listed && t.hidden == HideWhy::None) slot = &t;
            }
        }
        if (slot->who != who) {
            *slot = Tracked{};
            slot->who = who;
            ReadValue(who + kModelAt, &slot->model);
        }
        slot->listed = now;
    }
}

void Publish(uint64_t now) {
    int n = 0;
    for (const Tracked& t : g_tracked) {
        if (!t.who || t.hidden == HideWhy::None || n + 2 > kMostHidden) continue;
        g_hidden[n++].store(t.who, std::memory_order_relaxed);
        if (t.model >= 0x10000) g_hidden[n++].store(t.model, std::memory_order_relaxed);
    }
    g_hiddenCount.store(n, std::memory_order_release);
    g_hiddenTick.store(n ? now : 0, std::memory_order_relaxed);
}

void ClearHidden(uint64_t now, const char* why) {
    for (Tracked& t : g_tracked) {
        if (t.who && t.hidden != HideWhy::None) {
            if (g_changeLines < kMostChangeLines) {
                ++g_changeLines;
                Log("view: 0x%llX shown again (%s)", static_cast<unsigned long long>(t.who), why);
            }
            t.hidden = HideWhy::None;
        }
    }
    Publish(now);
}

void PiecesText(const Near& n, char* out, size_t size) {
    std::snprintf(out, size, "%s%s%s%s%s", n.head ? "head" : "",
                  n.head && (n.chest || n.hips) ? (n.chest && n.hips ? ", " : " and ") : "",
                  n.chest ? "chest" : "", n.chest && n.hips ? " and " : "", n.hips ? "hips" : "");
    if (!out[0]) std::snprintf(out, size, "body");
}

}  // namespace

void SetFile(bool exists, const std::string& text) {
    int bad = 0;
    const Settings next = exists ? Parse(text, &bad) : Settings{};
    bool changed = false;
    {
        std::lock_guard guard(g_settingsLock);
        if (!g_settingsSaid || next != g_settings) {
            changed = true;
            g_settingsSaid = true;
            g_settings = next;
        }
    }
    g_hideWanted.store(next.hides(), std::memory_order_relaxed);
    int followBad = 0;
    const movefollow::Settings follow =
        exists ? movefollow::Parse(text, &followBad) : movefollow::Settings{};
    bool followChanged = false;
    {
        std::lock_guard guard(g_settingsLock);
        if (!g_followSaid || follow != g_follow) {
            followChanged = true;
            g_followSaid = true;
            g_follow = follow;
        }
    }
    if (followChanged) {
        Log("move follow: %s: %s in the game's kill moves (finishers, executions, assassinations, "
            "backstabs) the view's heading follows his turn by a snap once it is %.0f deg or "
            "more (the player's gaze aligned to him at the start the same way; a gaze %.0f deg "
            "or more from him aligned in the move and at its end)%s; its "
            "position on his neck base (the bubble), then %.0f cm back and %.0f up with the room "
            "%.0f deg down (move_back_cm, move_up_cm, move_tilt_deg)%s%s%s",
            follow.on ? "ON" : "off (head_view.txt move_follow off)",
            follow.Still() ? "STILL, the view's heading is only the player's, and he is turned to it as "
                             "the view comes back; without that (move_follow_mid on):"
                           : "",
            follow.turnDeg,
            follow.backDeg,
            follow.fade ? ", with the quick fade" : ", no fade (move_follow_fade off)",
            follow.viewBackCm, follow.viewUpCm, follow.viewTiltDeg,
            follow.head ? ", plus his head's own motion from it (the head lead)"
                        : ", without his head's own motion (move_follow_head off)",
            exists ? " (head_view.txt)" : " (the default)",
            followBad ? "; a value of a move_follow word NOT understood" : "");
    }
    if (changed) {
        Log("view: other people's bodies against the view: %s (push from %.0f cm of a body, at "
            "most %.0f cm, %.0f cm in a pair move; hide within %.0f cm in a pair move, held to "
            "its end, or when the push cannot take the eye out)%s%s",
            ModeName(next.mode), next.marginCm, next.mostPushCm, next.pairPushCm, next.hideCm,
            exists ? " (head_view.txt)" : " (the default)",
            bad ? "; a value of a bodies word NOT understood" : "");
    }
}

movefollow::Settings MoveFollow() {
    std::lock_guard guard(g_settingsLock);
    return g_follow;
}

bool HideWanted() {
    return g_hideWanted.load(std::memory_order_relaxed);
}

bool Hidden(uint64_t owner) {
    const int n = g_hiddenCount.load(std::memory_order_acquire);
    if (n <= 0 || !owner) return false;
    if (GetTickCount64() - g_hiddenTick.load(std::memory_order_relaxed) > kHiddenFreshMs) {
        return false;
    }
    for (int i = 0; i < n && i < kMostHidden; ++i) {
        if (g_hidden[i].load(std::memory_order_relaxed) == owner) return true;
    }
    return false;
}

void NoteSkipped() {
    g_skipped.fetch_add(1, std::memory_order_relaxed);
}

bool PushView(uintptr_t jin, bool onFoot, const float centre[16], float eye[16], uint64_t now) {
    const Settings s = CurrentSettings();
    LARGE_INTEGER time{}, frequency{};
    QueryPerformanceCounter(&time);
    QueryPerformanceFrequency(&frequency);
    const float dt = g_last.QuadPart == 0
                         ? 1.0f
                         : static_cast<float>(static_cast<double>(time.QuadPart - g_last.QuadPart) /
                                              static_cast<double>(frequency.QuadPart));
    g_last = time;
    if (now - g_changeTick >= 1000) {
        g_changeTick = now;
        g_changeLines = 0;
    }
    const float zero[3] = {0.0f, 0.0f, 0.0f};
    if (s.mode == Mode::Off || !jin || !JinNames(jin)) {
        EndPairMove(now, s);
        ClearHidden(now, s.mode == Mode::Off ? "bodies off" : "Jin not known");
        g_ease.Update(zero, dt);
        const float* v = g_ease.value();
        if (!(std::fabs(v[0]) + std::fabs(v[1]) + std::fabs(v[2]) > 0.01f)) return false;
        for (int i = 0; i < 3; ++i) eye[12 + i] += v[i];
        return true;
    }
    if (now - g_rosterTick >= kRosterMs) {
        g_rosterTick = now;
        ReadRoster(jin, now);
    }
    // The game has Jin's body: its own move (an assassination, a finisher: realhit::Finishing,
    // "combat: ... body game move" in the log) or a pair (the arbiter's, or room scale's pair
    // state). The 14:30:44 backstab of 2026-12-10 showed "a pair moved him in 0" on the pace
    // line, so room scale's pair state alone is not enough.
    const bool pair = arbiter::GameHasBody() || roommove::Read().game;
    if (pair && !g_pairMove.on) {
        g_pairMove = PairMove{};
        g_pairMove.on = true;
        g_pairMove.since = now;
    } else if (!pair) {
        EndPairMove(now, s);
    }
    const float* at = centre + 12;
    const float back[3] = {-centre[0], -centre[1], -centre[2]};  // the view's back
    Near nears[kMostTracked];
    int nearCount = 0;
    Near byTracked[kMostTracked];
    for (int i = 0; i < kMostTracked; ++i) {
        Tracked& t = g_tracked[i];
        if (!t.who) continue;
        if (now - t.listed > kForgetMs) {
            if (t.hidden != HideWhy::None && g_changeLines < kMostChangeLines) {
                ++g_changeLines;
                Log("view: 0x%llX shown again (left the roster)",
                    static_cast<unsigned long long>(t.who));
            }
            t = Tracked{};
            continue;
        }
        Joints j;
        if (!JointsOf(t.who, &j)) continue;
        byTracked[i] = Measure(at, j, back, s.hideCm + kShowMoreCm);
        if (!byTracked[i].valid || byTracked[i].surface > kFarCm) {
            byTracked[i] = Near{};
            continue;
        }
        nears[nearCount++] = byTracked[i];
        if (pair && byTracked[i].surface < g_pairMove.nearest) {
            g_pairMove.nearest = byTracked[i].surface;
            g_pairMove.nearestWho = t.who;
            g_pairMove.nearestPiece = byTracked[i].piece;
        }
    }
    // (a) The push: on foot; in a pair move (the game's finisher, assassination) only gently,
    // up to body_pair_push and eased in slower, the view alone (the game keeps Jin's body).
    const float most = pair ? s.pairPushCm : s.mostPushCm;
    const bool pushing = s.pushes() && onFoot && most > 0.0f;
    float goal[3] = {0.0f, 0.0f, 0.0f};
    bool capped = false;
    float wanted = 0.0f;
    if (pushing) {
        wanted = PushGoal(nears, nearCount, s.marginCm, most, goal, &capped);
    }
    const float* push = g_ease.Update(goal, dt, pair ? kPairEaseInS : kEaseInS);
    const float size = std::sqrt(push[0] * push[0] + push[1] * push[1] + push[2] * push[2]);
    if (pair && dt > 0.0f) {
        ++g_pairMove.images;
        if (size > 0.5f) ++g_pairMove.pushedImages;
        g_pairMove.mostPush = std::fmax(g_pairMove.mostPush, size);
    }
    ++g_images;
    if (size > 0.5f) ++g_pushedImages;
    if (capped) ++g_cappedImages;
    g_mostPush = std::fmax(g_mostPush, size);
    const float pushedEye[3] = {at[0] + push[0], at[1] + push[1], at[2] + push[2]};
    // (b) The hide, person by person; the push's first moment named once.
    bool changed = false;
    for (int i = 0; i < kMostTracked; ++i) {
        Tracked& t = g_tracked[i];
        const Near& raw = byTracked[i];
        if (!t.who) continue;
        if (!raw.valid) {
            if (t.hidden != HideWhy::None) {
                t.hidden = HideWhy::None;
                changed = true;
            }
            t.pushing = false;
            continue;
        }
        const bool pushingNow = pushing && raw.surface < s.marginCm;
        if (pushingNow && !t.pushing && g_changeLines < kMostChangeLines) {
            ++g_changeLines;
            Log("view: pushed %.0f cm out of 0x%llX (%s; the eye %.0f cm from his surface%s%s)",
                std::fmin(s.marginCm - raw.surface, most),
                static_cast<unsigned long long>(t.who), PieceName(raw.piece), raw.surface,
                capped ? "; the push is at its most" : "", pair ? "; a pair move" : "");
        }
        t.pushing = pushingNow;
        float pushedSurface = raw.surface;
        if (size > 0.01f) {
            Joints j;
            if (JointsOf(t.who, &j)) {
                const Near after = Measure(pushedEye, j, back, 0.0f);
                if (after.valid) pushedSurface = after.surface;
            }
        }
        const HideWhy why = Hide(s, pair, raw.surface, pushedSurface, t.hidden != HideWhy::None);
        if (why != HideWhy::None && t.hidden == HideWhy::None) {
            t.hiddenSince = now;
            t.skippedAtHide = g_skipped.load(std::memory_order_relaxed);
            t.healthSaid = false;
            if (pair) ++g_pairMove.hides;
            if (g_changeLines < kMostChangeLines) {
                ++g_changeLines;
                char pieces[48];
                PiecesText(raw, pieces, sizeof(pieces));
                Log("view: hid 0x%llX's %s from the view (%s; the eye %.0f cm from his surface; "
                    "his shadow keeps him)",
                    static_cast<unsigned long long>(t.who), pieces, HideWhyName(why), raw.surface);
            }
        } else if (why == HideWhy::None && t.hidden != HideWhy::None &&
                   g_changeLines < kMostChangeLines) {
            ++g_changeLines;
            Log("view: 0x%llX shown again after %llu ms (%s)",
                static_cast<unsigned long long>(t.who),
                static_cast<unsigned long long>(now - t.hiddenSince),
                pair ? "the eye left him" : "the pair move let go, or the eye left him");
        }
        if ((why != HideWhy::None) != (t.hidden != HideWhy::None)) changed = true;
        t.hidden = why;
        // The hide's health: hidden a second and none of his draws skipped (the draw's owner
        // is taken as the person or his model: a guess for people other than Jin).
        if (why != HideWhy::None && !t.healthSaid && now - t.hiddenSince >= 1000) {
            t.healthSaid = true;
            if (g_skipped.load(std::memory_order_relaxed) == t.skippedAtHide) {
                Log("view: 0x%llX hidden for a second and NO draw of his was skipped: the draw "
                    "hooks are not in, or his draws' owner is not him (model 0x%llX): he stays "
                    "in the view",
                    static_cast<unsigned long long>(t.who),
                    static_cast<unsigned long long>(t.model));
            }
        }
    }
    if (changed || g_hiddenCount.load(std::memory_order_relaxed) > 0) Publish(now);
    if (now - g_logTick >= 1000) {
        if (g_pushedImages && !pair) {
            Log("view: the push held the eye out of bodies in %u of %u images, up to %.1f cm "
                "(wanted %.1f now; at its most in %u)",
                g_pushedImages, g_images, g_mostPush, wanted, g_cappedImages);
        }
        g_logTick = now;
        g_images = g_pushedImages = g_cappedImages = 0;
        g_mostPush = 0.0f;
    }
    if (!(size > 0.01f)) return false;
    for (int i = 0; i < 3; ++i) eye[12 + i] += push[i];
    return true;
}

}  // namespace tsv::bodyview
