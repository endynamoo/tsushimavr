#include "game/TaskGraphGateGame.h"

#include <windows.h>

#include <atomic>
#include <cstdio>
#include <string>

#include "common/Log.h"
#include "game/OccupationGame.h"

namespace tsv::taskgate {
namespace {

using feature::taskgraph::Decision;
using feature::taskgraph::Gate;
using feature::taskgraph::Verdict;

Gate g_gate;
std::atomic<bool> g_held{false};  // as the story stamp last said (for the log's edges)

// The task's own id: the runtime task's first qword (SystemicDump.h kTaskId; StoryProbeGame.cpp
// RuntimeTask checks it the same way). 0 when it does not read.
uint64_t TaskIdOf(uintptr_t graphTask) {
    if (graphTask < 0x10000 || (graphTask & 7) != 0) return 0;
    __try {
        return *reinterpret_cast<const uint64_t*>(graphTask);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}

void Note(Writer who, const Decision& d, const char* what, uint64_t taskId = 0) {
    if (d.why == feature::taskgraph::Why::Forbidden) {
        // Every one: these must never happen.
        Log("task graph gate: %s's %s on %s (0x%016llX) REFUSED: %s", feature::taskgraph::WriterName(who), what,
            feature::taskgraph::Forbidden(taskId), static_cast<unsigned long long>(taskId),
            feature::taskgraph::WhyText(d.why));
        return;
    }
    if (d.granted() || !d.firstOfKind) return;
    Log("task graph gate: %s's %s %s: %s (held by %s); more like it this hold are not logged",
        feature::taskgraph::WriterName(who), what, feature::taskgraph::VerdictName(d.verdict),
        feature::taskgraph::WhyText(d.why),
        d.holder ? feature::taskgraph::WriterName(*d.holder) : "nobody");
}

class Row : public feature::Feature {
public:
    std::string_view Name() const override { return "taskgraphgate"; }
    feature::FeatureHealth Health() const override {
        feature::FeatureHealth h;
        h.active = g_held.load(std::memory_order_relaxed);
        const Gate::Totals t = g_gate.Counts();
        if (t.refused > 0) h.lastError = std::to_string(t.refused) + " writes refused";
        if (t.forbidden > 0) h.lastError += " (" + std::to_string(t.forbidden) + " on forbidden story tasks)";
        return h;
    }
};
Row g_row;

}  // namespace

void Hold(bool on) {
    const uint64_t now = GetTickCount64();
    const bool was = g_held.exchange(on, std::memory_order_relaxed);
    if (on) {
        g_gate.Hold(Writer::StoryStamp, now, now + kHoldLeaseMs);
        if (!was) Log("task graph gate: held by the story stamp (the spirit start is armed or runs)");
    } else if (was) {
        g_gate.Release(Writer::StoryStamp);
        const Gate::Totals t = g_gate.Counts();
        Log("task graph gate: released by the story stamp (%u writes refused so far)", t.refused);
    }
}

bool Allows(Writer who) { return g_gate.Allows(who, GetTickCount64()); }

bool Admit(Writer who, uintptr_t graphTask, int state) {
    const uint64_t id = TaskIdOf(graphTask);
    const Decision d = g_gate.Request(who, graphTask, state, GetTickCount64(), feature::taskgraph::Wait::Refuse, 0, id);
    Note(who, d, "state request", id);
    return d.granted();
}

bool AdmitRun(Writer who) {
    const Decision d = g_gate.RequestRun(who, GetTickCount64());
    Note(who, d, "queue run");
    return d.granted();
}

bool RequestState(Writer who, uintptr_t graphTask, int state) {
    return Admit(who, graphTask, state) && occupation::RequestState(graphTask, state);
}

bool RunRequests(Writer who) { return AdmitRun(who) && occupation::RunRequests(); }

feature::Feature& TableRow() { return g_row; }

}  // namespace tsv::taskgate
