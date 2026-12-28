// A man killed by the player's blade, sliced: the game's side (SliceKillGame.h).
#include "game/SliceKillGame.h"

#include <windows.h>

#include <cstdio>
#include <memory>

#include "common/Log.h"
#include "game/DismemberGame.h"  // his gore
#include "game/GroundRay.h"
#include "game/RagdollDrive.h"  // ShiftGround
#include "game/RealHit.h"       // HeldBladeEnds

namespace tsv::slicekill {
namespace {

constexpr const char* kName = "slice kill";
constexpr int kPool = kMostInPieces + 4;  // and those our worker still has (Place)
constexpr int kRaysAnUpdate = 5;
constexpr float kRayAbove = 150.0f, kRayBelow = 400.0f;                    // cm, as the ragdoll's
constexpr uintptr_t kDef = 0x2F8, kDefSkin = 0x660, kInverseBinds = 0xA8;  // DecapFragmentGame.cpp BindOf

Man g_men[kPool];
meshcut::Scratch g_scratch;  // our worker's, for all men: 30 bytes and more a vertex, once
std::atomic<size_t> g_scratchBytes{0};
std::atomic<bool> g_installed{false}, g_on{false};
std::mutex g_wordsLock;
Words g_words;       // g_wordsLock
std::string g_text;  // g_wordsLock
bool g_saidLate = false;
Images g_images;                         // the camera's
pieces::BladeImage g_now[pieces::kBlades], g_was[pieces::kBlades];  // the camera's: this image's and the last's

bool Read(uintptr_t at, void* out, size_t size) {
    if (at < 0x10000) return false;
    __try {
        std::memcpy(out, reinterpret_cast<const void*>(at), size);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
double Seconds() {
    static const double period = [] {
        LARGE_INTEGER f{};
        QueryPerformanceFrequency(&f);
        return 1.0 / static_cast<double>(f.QuadPart);
    }();
    LARGE_INTEGER now{};
    QueryPerformanceCounter(&now);
    return static_cast<double>(now.QuadPart) * period;
}

double Mb(size_t bytes) { return static_cast<double>(bytes) / 1048576.0; }
void Weigh(Man& m) {  // our worker
    m.cutterBytes.store(m.cutter.Bytes(), std::memory_order_relaxed);
    g_scratchBytes.store(g_scratch.Bytes(), std::memory_order_relaxed);
}
// What he holds and what all of them do, for a line of the log.
void Holds(const Man& m, const slicedraw::State& st, char* out, size_t size) {
    int open = 0, settled = 0;
    size_t cpu = g_scratchBytes.load(std::memory_order_relaxed), gpu = 0;
    for (const Man& o : g_men) {
        if (!o.place.In()) continue;
        (o.settled.load(std::memory_order_relaxed) ? settled : open) += 1;
        const slicedraw::State s = slicedraw::Look(o.person);
        cpu += s.cpu + o.cutterBytes.load(std::memory_order_relaxed);
        gpu += s.gpu;
    }
    const size_t cutter = m.cutterBytes.load(std::memory_order_relaxed);
    std::snprintf(out, size,
                  "he holds %.1f MB of CPU memory (his meshes %.1f, the cutter's %.1f) and %.1f MB of the GPU's; all: %d open, "
                  "%d settled, %.1f MB (the worker's own %.1f in it) and %.1f MB",
                  Mb(st.cpu + cutter), Mb(st.cpu), Mb(cutter), Mb(st.gpu), open, settled, Mb(cpu),
                  Mb(g_scratchBytes.load(std::memory_order_relaxed)), Mb(gpu));
}
bool Cancelled(void* m) { return static_cast<Man*>(m)->cancel.load(std::memory_order_relaxed); }

// Our worker, once: who goes with whom, and a body to cut for each detail class.
bool Prepare(void* context, slicedraw::Body& body, const float* rows, char* why, size_t size) {
    Man& m = *static_cast<Man*>(context);
    const char* no = "";
    if (body.joints != static_cast<int>(m.owner.size())) no = "his skin has another count of joints than his skeleton";
    if (no[0] || !m.rig.Make(rows, m.binds.data(), body.joints, m.owner.data(), m.roleJoint, &no)) {
        std::snprintf(why, size, "%s", no);
        return false;
    }
    m.posing.rig = m.rig;
    const bool ready = body.made != nullptr;
    if (ready) {
        m.cutter = std::move(*static_cast<Cutter*>(body.made.get()));
        body.made.reset();
    }
    m.cutter.cancelled = Cancelled;
    m.cutter.cancelledArg = &m;
    m.cutter.scratch = &g_scratch;
    if (ready) {
        m.cutter.Adopt(body, m.first);
    } else if (!m.cutter.Build(&body, body.joints, m.first, &no)) {
        std::snprintf(why, size, "%s", no);
        return false;
    }
    Weigh(m);
    std::snprintf(why, size, "%s%d detail classes, %d joints (%d of them given to the nearest limb)", ready ? "made ready before he died: " : "",
                  m.cutter.classes(), m.rig.joints, m.rig.adopted);
    return true;
}
// Our worker, for one who still lives.
std::shared_ptr<void> MakeReady(slicedraw::Body& body) {
    auto cutter = std::make_shared<Cutter>();
    cutter->scratch = &g_scratch;
    const char* why = "";
    if (!cutter->Build(&body, body.joints, 0, &why)) return nullptr;
    return cutter;
}
// Our worker, when he is prepared: the stroke that killed him has cut him already.
bool Waits(void* context) {
    Man& m = *static_cast<Man*>(context);
    if (!m.bled.load(std::memory_order_acquire)) return false;
    std::lock_guard guard(m.orderLock);
    return m.done < m.orders.size();
}

// Our worker: every order that is not done yet, each in the pose it was cut in.
bool CutBody(void* context, slicedraw::Body& body, uint32_t, const float*, char* why, size_t size) {
    Man& m = *static_cast<Man*>(context);
    if (!m.cutter.built()) {
        std::snprintf(why, size, "his meshes are not prepared");
        return false;
    }
    int cuts = 0, open = 0, closed = 0;
    for (;;) {
        Order o;
        {
            std::lock_guard guard(m.orderLock);
            if (m.done >= m.orders.size()) break;
            o = m.orders[m.done++];
        }
        const double t = Seconds();
        Report r;
        if (!m.cutter.Apply(body, o, m.rig, &r)) {
            std::snprintf(why, size, "given up: he was let go");
            return false;
        }
        ++cuts;
        open += r.Open();
        closed += r.Closed();
        char line[500];
        r.Print(o.cut, line, sizeof(line));
        Log("%s: %llX mesh %s (%.1f ms on the worker)", kName, static_cast<unsigned long long>(m.person), line, (Seconds() - t) * 1000.0);
    }
    if (cuts == 0) {
        std::snprintf(why, size, "no cut waits");
        return false;
    }
    m.cutter.gore = m.bloody.load(std::memory_order_acquire);
    m.cutter.Emit(&body);
    Weigh(m);
    if (m.cutter.full()) m.full.store(true, std::memory_order_release);
    std::snprintf(why, size, "%d cut(s) at once, %d lines capped, %d left open", cuts, closed, open);
    return true;
}

bool PoseOf(void* context, uint32_t piece, const uint16_t* joint, int n, const float* his, int hisJoints, float* out) {
    return PieceRows(&static_cast<Man*>(context)->posing, piece, joint, n, his, hisJoints, out);
}
uint32_t ParentOf(void* context, uint32_t piece) {
    const Man& m = *static_cast<const Man*>(context);
    uint32_t parent = 0;
    return m.posing.line.Parent(piece, &parent) && parent != m.first ? parent : 0u;
}
slicedraw::Use UseOf(Man& m) {
    slicedraw::Use u;
    u.prepare = Prepare;
    u.cut = CutBody;
    u.pose = PoseOf;
    u.parent = ParentOf;
    u.waits = Waits;
    u.context = &m;
    u.gore[0] = m.gorePart[0];
    u.gore[1] = m.gorePart[1];
    u.hold = slicedraw::Hold(&m.place.holds);
    return u;
}

// His own gore for the faces, shown at his first cut; from then on it is drawn only as our faces.
void Bleed(Man& m, bool wanted) {
    const char* why = "";
    if (!m.goreAsked && wanted && m.goreGroup >= 0) {
        m.goreAsked = true;
        dismember::Gore gore;
        gore.group = m.goreGroup;
        gore.part[0] = static_cast<uint16_t>(m.gorePart[0]);
        gore.part[1] = static_cast<uint16_t>(m.gorePart[1]);
        m.goreShown = dismember::ShowGore(m.person, gore, &why);
        Log("%s: %llX his cut faces %s (group #%d, parts %d to %d)%s%s", kName, static_cast<unsigned long long>(m.person),
            m.goreShown ? "show HIS OWN GORE: an arm's cap, shown by the game's group worker" : "have the look of the skin and the cloth beside them",
            m.goreGroup, m.gorePart[0], m.gorePart[1] - 1, m.goreShown ? "" : ": ", why);
    }
    m.bloody.store(m.goreShown && wanted && dismember::BloodOn(), std::memory_order_release);
    m.bled.store(true, std::memory_order_release);
}

void SayWords(const Words& w) {
    Log("%s: slice.txt `kill` %s: at most %d men take cuts at once, %d lie in pieces; the death's throw x%.2f when the killing stroke cuts; a stroke "
        "cuts from %.1f m/s, through %.0f%% of what it crosses; blood %s; its faces %s; a firm killing stroke (from %.1f m/s) %s%s%s",
        kName, w.on ? "ON" : "off", w.bodies, kMostInPieces, w.thrown, w.tuning.speed, w.tuning.cover * 100.0f, w.blood ? "on" : "off",
        w.flesh ? "flesh (with the game's Blood option on)" : "as the skin beside them", w.firm, w.through ? "goes all the way through him" : "cuts as far as it went",
        w.unknown[0] ? "; NOT understood: " : "", w.unknown);
}

}  // namespace

// --- slice.txt -------------------------------------------------------------------------------------------

void Start(const std::string& text) {
    std::lock_guard guard(g_wordsLock);
    g_text = text;
    g_words = ParseWords(text);
    if (!g_words.on) return;
    slicedraw::Enable();
    g_installed.store(true, std::memory_order_release);
    g_on.store(true, std::memory_order_release);
    SayWords(g_words);
}

void SetFile(bool exists, const std::string& text) {
    std::lock_guard guard(g_wordsLock);
    const std::string now = exists ? text : std::string();
    if (now == g_text) return;
    g_text = now;
    const Words w = ParseWords(now);
    if (!g_installed.load(std::memory_order_acquire)) {
        if (w.on && !g_saidLate) {
            g_saidLate = true;
            Log("%s: slice.txt has `kill` now, but it was not there at the start: restart the game for it", kName);
        }
        return;
    }
    g_words = w;
    g_on.store(w.on, std::memory_order_release);
    SayWords(w);
}

bool On() { return g_on.load(std::memory_order_acquire); }
Words Now() {
    std::lock_guard guard(g_wordsLock);
    return g_words;
}

// --- The camera update -------------------------------------------------------------------------------------

void NoteBlades(double now) {
    if (!On()) return;
    for (int b = 0; b < pieces::kBlades; ++b) {
        pieces::BladeImage& i = g_now[b];
        g_was[b] = i;
        i = pieces::BladeImage{};
        i.t = now;
        float first[3], last[3];
        if (realhit::HeldBladeEnds(b == 1, first, last)) {
            i.hilt = ragdoll::V3(first[0], first[1], first[2]) * 0.01f;
            i.tip = ragdoll::V3(last[0], last[1], last[2]) * 0.01f;
            i.ok = ragdoll::Finite(i.hilt) && ragdoll::Finite(i.tip);
        }
        g_images.Add(b, i);
    }
}
bool Swinging() {
    if (!On()) return false;
    for (int b = 0; b < pieces::kBlades; ++b) {
        const float dt = static_cast<float>(g_now[b].t - g_was[b].t);
        if (g_now[b].ok && g_was[b].ok && dt > 1.0e-4f && ragdoll::Length(g_now[b].tip - g_was[b].tip) >= 3.0f * dt) return true;
    }
    return false;
}
void Threaten(uintptr_t person, const float feet[3]) {
    if (!On() || !slicedraw::MayReady(person)) return;
    if (feet) {
        const Vec3 at = ragdoll::V3(feet[0], feet[1], feet[2]) * 0.01f;
        if (!ComesAt(g_was[0], g_now[0], at) && !ComesAt(g_was[1], g_now[1], at)) return;
    }
    dismember::Gore gore;
    const char* none = "";
    int parts[2] = {0, 0};
    if (dismember::GoreOf(person, &gore, &none)) parts[0] = gore.part[0], parts[1] = gore.part[1];
    slicedraw::Ready(person, parts, MakeReady);
}
bool Blade(int blade, Vec3* hilt, Vec3* tip) {
    if (blade < 0 || blade >= pieces::kBlades || !g_now[blade].ok) return false;
    *hilt = g_now[blade].hilt;
    *tip = g_now[blade].tip;
    return true;
}

int Open() {
    int n = 0;
    for (const Man& m : g_men) n += m.place.In() && !m.settled.load(std::memory_order_relaxed) ? 1 : 0;
    return n;
}
int MostOpen() { return Now().bodies; }

void SeatOf(Man& m, Seat* s) {
    s->used = m.place.In();
    s->settled = m.settled.load(std::memory_order_relaxed);
    s->lastCut = m.lastCut;
    s->quiet = Seconds() - m.lastCut;
    size_t waiting = 0;
    {
        std::lock_guard guard(m.orderLock);
        waiting = m.orders.size() - m.done;
    }
    const slicedraw::State st = slicedraw::Look(m.person);
    // One hold: the draw's own. No job of his waits or runs, and only the camera's thread (this one) posts another.
    s->idle = st.there && st.ready && st.on && (waiting == 0 || m.closed.load(std::memory_order_relaxed)) &&
              m.place.holds.load(std::memory_order_acquire) == 1;
}
bool Settle(Man& m, const char* why) {
    Seat s;
    SeatOf(m, &s);
    if (!s.idle || s.settled || !slicedraw::Settle(m.person)) return false;
    const size_t had = m.cutterBytes.exchange(0, std::memory_order_relaxed);
    m.closed.store(true, std::memory_order_release);
    m.settled.store(true, std::memory_order_release);
    m.pieces.store(0, std::memory_order_relaxed);  // of those the physics has to move
    slicedraw::Discard(std::make_shared<Cutter>(std::move(m.cutter)));
    m.cutter = Cutter{};
    char holds[320];
    Holds(m, slicedraw::Look(m.person), holds, sizeof(holds));
    Log("%s: %llX SETTLES (%s): he lies as he is, in his pieces, and takes no more cuts; the cutter's %.1f MB and his meshes' given "
        "back; %s",
        kName, static_cast<unsigned long long>(m.person), why, Mb(had), holds);
    return true;
}

Man* Claim(uintptr_t person, bool late, const KillBlow& kill, char* why, size_t size) {
    for (Man& m : g_men) {
        if (!m.place.Free()) continue;
        m.place.Take();
        m.person = person;
        m.begun = m.apart = false;
        m.readKill = late;
        m.resting = false;
        m.opened = m.saidOpen = m.saidShown = m.saidFull = false;
        m.reader = pieces::StrokeReader{};
        m.first = 0;
        m.records = m.refusals = 0;
        m.goreGroup = -1;
        m.gorePart[0] = m.gorePart[1] = 0;
        m.goreShown = m.goreAsked = false;
        m.kill = late ? KillBlow{} : kill;
        m.firm = Firm::Unknown;
        m.carried = false;
        m.saidKill = late;
        m.killedAt = Seconds();
        m.bled.store(false, std::memory_order_relaxed);
        m.bloody.store(false, std::memory_order_relaxed);
        m.beganAt = m.lastNo = m.lastNudge = -1e9;
        m.again = 0;
        m.againAt = 0.0;
        m.cutAt = m.lastCut = 0.0;
        for (int& h : m.heavy) h = -1;
        m.grid = Man::Grid{};
        m.posing.frames.Clear();
        m.posing.line.Clear();
        m.posing.shown.store(false, std::memory_order_relaxed);
        m.posing.stuck.store(false, std::memory_order_relaxed);
        m.owner.clear();
        m.orders.clear();
        m.orders.reserve(pieces::kMostCuts);
        m.done = 0;
        m.closed.store(false, std::memory_order_relaxed);
        m.full.store(false, std::memory_order_relaxed);
        m.cancel.store(false, std::memory_order_relaxed);
        m.settled.store(false, std::memory_order_relaxed);
        m.pieces.store(1, std::memory_order_relaxed);
        m.awake.store(0, std::memory_order_relaxed);
        m.cutterBytes.store(0, std::memory_order_relaxed);
        return &m;
    }
    std::snprintf(why, size, "the last ones are still being let go");
    return nullptr;
}

int Strokes(Man& m, double now, pieces::Verdict* out, int most) {
    if (!m.begun || m.closed.load(std::memory_order_relaxed)) return 0;
    const Words w = Now();
    // Room for one stroke through many pieces: a record is never written over.
    int others = 0;
    for (const Man& o : g_men) others += o.place.In() && &o != &m ? o.pieces.load(std::memory_order_relaxed) : 0;
    pieces::Tuning t = w.tuning;
    if (!w.gravitySet) t.gravity = m.body.tuning().gravity;
    t.most = std::min(t.most, std::max(m.body.Pieces(), t.mostAll - others));
    m.body.Tune(t);
    const bool kill = !m.readKill;
    if (kill) {
        m.readKill = true;
        m.beganAt = now;
        g_images.Feed(now, m.anchor, &m.reader);
    } else {
        for (int b = 0; b < pieces::kBlades; ++b) m.reader.Feed(b, Images::Local(g_now[b], m.anchor));
    }
    if (m.full.load(std::memory_order_acquire)) return 0;
    int n = 0;
    for (int b = 0; b < pieces::kBlades && n < most; ++b) {
        const int room = std::min(most - n, pieces::kMostCuts - m.body.Records());
        if (room <= 0) break;
        n += kill ? m.reader.ReadKill(b, &m.body, out + n, room) : m.reader.Read(b, &m.body, out + n, room);
    }
    if (kill) {
        Vec3 normal;
        m.firm = IsFirm(m.kill, w.through, w.firm, &normal);
        m.carried = m.firm == Firm::Yes && n < most && m.body.Records() < pieces::kMostCuts &&
                    CarryThrough(&m.body, m.kill, normal, m.anchor, m.reader.Stroke(m.kill.blade), now, out + n);
        n += m.carried ? 1 : 0;
    }
    for (int i = 0; i < n; ++i) {
        if (out[i].why != pieces::Why::Cut) continue;
        const pieces::CutResult& r = out[i].result;
        for (int k = 0; k < r.count; ++k) m.posing.line.Add(r.piece[k], r.parent);
        if (m.cutAt == 0.0) m.cutAt = now;
        m.lastCut = now;
    }
    if (m.body.Records() > m.records) {
        std::lock_guard guard(m.orderLock);
        for (; m.records < m.body.Records(); ++m.records) m.orders.push_back(OrderOf(m.body.record(m.records)));
    }
    if (n) m.pieces.store(m.body.Pieces(), std::memory_order_relaxed);
    return n;
}

const char* Follow(Man& m) {
    static char why[160];  // the camera's
    why[0] = '\0';
    if (m.readKill && !m.saidKill) {
        m.saidKill = true;
        Log("%s: %llX the killing stroke %s, %.0f ms after his death%s%s", kName, static_cast<unsigned long long>(m.person),
            m.carried                ? "is CARRIED THROUGH him"
            : m.body.Records() > 0   ? "cut him by itself"
            : m.firm == Firm::Yes    ? "cuts NOTHING (it met no part of him that would come off)"
                                     : "does not go through him",
            (Seconds() - m.killedAt) * 1000.0, m.firm == Firm::Yes ? "" : ": ", m.firm == Firm::Yes ? "" : FirmName(m.firm));
    }
    size_t orders = 0;
    {
        std::lock_guard guard(m.orderLock);
        orders = m.orders.size() - m.done;
    }
    if (!m.opened) {
        if (m.owner.empty()) return nullptr;  // his first jobs have not run
        uintptr_t def = 0, skin = 0, binds = 0;
        m.binds.assign(m.owner.size() * 12, 0.0f);
        if (!Read(m.person + kDef, &def, 8) || !Read(def + kDefSkin, &skin, 8) || !Read(skin + kInverseBinds, &binds, 8) ||
            !Read(binds, m.binds.data(), m.binds.size() * sizeof(float))) {
            return "his bind pose could not be read";
        }
        dismember::Gore gore;
        const char* none = "";
        if (dismember::GoreOf(m.person, &gore, &none)) {
            m.goreGroup = gore.group;
            m.gorePart[0] = gore.part[0];
            m.gorePart[1] = gore.part[1];
        } else {
            Log("%s: %llX his cut faces will look like the skin and the cloth beside them: %s", kName, static_cast<unsigned long long>(m.person), none);
        }
        if (orders) Bleed(m, Now().flesh);  // the cut is made in the same job
        if (!slicedraw::Open(m.person, UseOf(m), why, sizeof(why))) return why;
        m.opened = true;
        return nullptr;
    }
    const slicedraw::State st = slicedraw::Look(m.person);
    if (!st.there) {
        return m.posing.shown.load(std::memory_order_acquire) ? "his pieces are no longer drawn"
                                                              : "the draw refused him (its own line says why)";
    }
    if (st.settled) return nullptr;
    if (st.ready && !m.saidOpen) {
        m.saidOpen = true;
        char holds[320];
        Holds(m, st, holds, sizeof(holds));
        Log("%s: %llX is open: %s", kName, static_cast<unsigned long long>(m.person), holds);
    }
    if (st.refusals > m.refusals) {  // a later cut; a refused first one has no `there`
        m.refusals = st.refusals;
        m.closed.store(true, std::memory_order_release);
        m.posing.stuck.store(true, std::memory_order_release);
        Log("%s: %llX a later cut could not be drawn (the draw's line says why): he stays in the pieces he is in, and is cut no more",
            kName, static_cast<unsigned long long>(m.person));
    }
    if (st.on && !m.saidShown) {
        m.saidShown = true;
        char holds[320];
        Holds(m, st, holds, sizeof(holds));
        const double now = Seconds();
        Log("%s: %llX his first cut is ON THE SCREEN %.0f ms after it was made, %.0f ms after his death; %s", kName,
            static_cast<unsigned long long>(m.person), (now - m.cutAt) * 1000.0, (now - m.killedAt) * 1000.0, holds);
    }
    if (m.full.load(std::memory_order_acquire) && !m.saidFull) {
        m.saidFull = true;
        Log("%s: %llX is cut as far as the game's meshes allow: no more cuts", kName, static_cast<unsigned long long>(m.person));
    }
    if (!st.ready || m.closed.load(std::memory_order_relaxed)) return nullptr;
    const size_t waiting = orders;
    if (!waiting && !st.on && st.missing > 0 && m.again < 3 && Seconds() >= m.againAt) {
        // Not cut yet, and some of what he shows was not there to copy: a little later it is.
        const double wait[] = {0.4, 1.0, 3.0};
        m.againAt = Seconds() + wait[m.again];
        if (m.again++ && slicedraw::Open(m.person, UseOf(m), why, sizeof(why))) {
            Log("%s: %llX is opened again: %d part(s) he shows were not streamed in", kName, static_cast<unsigned long long>(m.person), st.missing);
            m.saidOpen = false;
        }
        return nullptr;
    }
    if (waiting) Bleed(m, Now().flesh);
    if (waiting && !slicedraw::Cut(m.person, slicedraw::kAnyPiece, UseOf(m), why, sizeof(why))) {
        Log("%s: %llX %zu cut(s) NOT drawn: %s", kName, static_cast<unsigned long long>(m.person), waiting, why);
        m.closed.store(true, std::memory_order_release);
        m.posing.stuck.store(true, std::memory_order_release);
        if (!st.on) return "the draw did not take his first cut";
    }
    return nullptr;
}

void Ground(Man& m, std::mutex& slot, uintptr_t ignore) {
    Man::Grid& g = m.grid;
    if (!groundray::CanCast()) return;
    if (!g.on) {
        Vec3 centre;
        float reach = 0.0f;
        {
            std::lock_guard guard(slot);
            if (!m.apart || !m.body.GroundNeed(&centre, &reach)) return;
        }
        centre = centre + m.anchor;
        if (g.had && ragdoll::Length(centre - g.centre) < 0.4f && reach < g.reach * 1.3f) return;
        g.on = true;
        g.ray = 0;
        g.centre = centre;
        g.reach = reach;
        g.spacing = std::clamp((reach + 0.3f) * 2.0f / static_cast<float>(kGrid - 1), 0.5f, 1.2f) * 100.0f;
    }
    const float cx = g.centre.x * 100.0f, cy = g.centre.y * 100.0f, z = g.centre.z * 100.0f;
    for (int k = 0; k < kRaysAnUpdate && g.ray < kGrid * kGrid; ++k, ++g.ray) {
        const float x = cx + static_cast<float>(g.ray % kGrid - kGrid / 2) * g.spacing;
        const float y = cy + static_cast<float>(g.ray / kGrid - kGrid / 2) * g.spacing;
        const float from[3] = {x, y, z + kRayAbove}, to[3] = {x, y, z - kRayBelow};
        float at[3], normal[3];
        int surface = -1;
        g.height[g.ray] = groundray::CastSolid(from, to, ignore, groundray::kGroundFlags, at, normal, &surface) ? at[2] : NAN;
    }
    if (g.ray < kGrid * kGrid) return;
    g.on = false;
    g.had = true;
    ragdoll::Ground field;
    if (!FieldOf(g.height, cx, cy, g.spacing, &field)) return;  // the one before stays
    ragdoll::ShiftGround(&field, m.anchor * -1.0f);
    std::lock_guard guard(slot);
    if (m.apart) m.body.SetGround(field);
}

void End(Man* m, const char* why) {
    if (!m || !m->place.End()) return;
    m->closed.store(true, std::memory_order_relaxed);
    m->cancel.store(true, std::memory_order_relaxed);
    if (m->opened) slicedraw::Drop(m->person, why);
    m->pieces.store(0, std::memory_order_relaxed);
    m->awake.store(0, std::memory_order_relaxed);
}

void Sweep() {
    for (Man& m : g_men) {
        if (!m.place.Sweep()) continue;
        if (m.cutter.built()) slicedraw::Discard(std::make_shared<Cutter>(std::move(m.cutter)));
        m.cutter = Cutter{};
        m.cutterBytes.store(0, std::memory_order_relaxed);
        m.body.End();
    }
    // Nobody can be cut: our worker's scratch goes too. The worker itself frees it, between two jobs.
    if (g_scratchBytes.load(std::memory_order_relaxed) && Open() == 0) {
        g_scratchBytes.store(0, std::memory_order_relaxed);
        slicedraw::Discard(std::shared_ptr<void>(&g_scratch, [](void*) { g_scratch = meshcut::Scratch{}; }));
    }
}

// --- The pose job -----------------------------------------------------------------------------------------

bool Begin(Man& m, const ragdoll::Ragdoll& rd, Vec3 anchor, float gravity) {
    const Words w = Now();
    pieces::Tuning t = w.tuning;
    if (!w.gravitySet) t.gravity = gravity;
    if (!m.body.Begin(rd, t)) return false;
    m.anchor = anchor;
    for (int i = 0; i < pieces::kMostPieces; ++i) {
        if (m.body.at(i).used) m.first = m.body.at(i).id;
    }
    m.begun = true;
    return true;
}
void Carry(Man& m, const ragdoll::Ragdoll& rd) { m.body.Carry(rd); }

bool GoApart(Man& m, const ragdoll::Ground& local) {
    if (m.apart) return true;
    if (!m.begun || !m.body.sliced() || !m.posing.shown.load(std::memory_order_acquire)) return false;
    m.body.SetGround(local);
    m.apart = true;
    return true;
}
void StepApart(Man& m, float dt) {
    int awake = 0;
    for (const Man& o : g_men) awake += o.awake.load(std::memory_order_relaxed);
    m.body.Step(dt, pieces::RateFor(awake));
    m.awake.store(m.body.stats().awakeRigids, std::memory_order_relaxed);
    // Each body's heaviest solid: what the player's hands and feet, and other corpses, meet.
    for (int& h : m.heavy) h = -1;
    for (int i = 0; i < pieces::kMostCells; ++i) {
        const auto& c = m.body.cell(i);
        if (c.used && c.body >= 0 && (m.heavy[c.body] < 0 || c.mass > m.body.cell(m.heavy[c.body]).mass)) m.heavy[c.body] = i;
    }
}
bool Compose(Man& m, const Pose& anim, float weight, Pose* out) {
    Frame& f = m.posing.frames.Begin();
    Publish(m.body, m.anchor, anim, &anim, weight, false, &f);
    return f.Gather(m.posing.line, 0, false, out);
}
void Show(Man& m, const Pose& drawn) {
    m.posing.frames.Current().drawn = drawn;
    m.posing.frames.End();
}
void ShowTogether(Man& m, const Pose& drawn) {
    if (!m.begun || !m.body.sliced()) return;
    Publish(m.body, m.anchor, drawn, nullptr, 1.0f, true, &m.posing.frames.Begin());
    m.posing.frames.End();
}
bool Shape(Man& m, int b, Vec3* a, Vec3* z, float* radius, Vec3* va, Vec3* vz, float* mass) {
    const int c = m.heavy[b];
    if (c < 0 || !m.body.Capsule(c, a, z, radius, va, vz)) return false;
    *mass = m.body.cell(c).mass;
    return true;
}
bool Push(Man& m, int b, Vec3 at, Vec3 impulse) {
    const int c = m.heavy[b];
    if (c < 0 || !m.body.cell(c).used || m.body.cell(c).piece < 0) return false;
    return m.body.Push(m.body.at(m.body.cell(c).piece).id, at, impulse);
}
int Nudge(Man& m, const Toucher* by, int n, float push) {
    if (!m.apart) return 0;
    const int pushed = slicekill::Nudge(&m.body, m.heavy, by, n, m.anchor, push);
    if (!pushed) return 0;
    const double now = Seconds();
    if (now - m.lastNudge >= 1.0) {
        m.lastNudge = now;
        Log("%s: %llX a small piece of his is PUSHED by the player's foot, hand or blade", kName, static_cast<unsigned long long>(m.person));
    }
    return pushed;
}

}  // namespace tsv::slicekill
