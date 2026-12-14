#pragma once

// The feature table (docs/FEATURE-BASE.md "Registry"): one row per feature, in an explicit
// table (Features.cpp), never self-registered. The table's order is the run order of every
// hook; `after` names the features a row must come after (today's ordering comments, such as
// "enemydefend before fakeattack"), and Validate checks them.
//
// Built once at the start, before the threads run; then only the installed flags change.
// No game or Windows code (Registry.cpp), so the selftest links it as is.

#include <atomic>
#include <deque>
#include <string>
#include <string_view>
#include <vector>

#include "core/PerfMeter.h"
#include "feature/Feature.h"

namespace tsv::feature {

struct Order {
    std::vector<std::string> after;  // names of rows that must come earlier in the table
    // Which of the hub's Start() points installs the row (Feature.h InstallStage). Install order
    // is by stage, then table order; every other hook runs in table order.
    InstallStage stage = InstallStage::BeforeHooks;
    // Which of OnSetPose's body points runs the row's OnBody (Feature.h BodyPoint); in table
    // order within a point. Only rows with an OnBody name one.
    BodyPoint body = BodyPoint::AfterJin;
    // Which of the XR frame's points runs the row's OnXr (Feature.h XrPoint); in table order
    // within a point. Only rows with an OnXr name one.
    XrPoint xr = XrPoint::AfterViews;
    // Which of the control thread's points run the row's ReadSwitch (Feature.h SwitchPoint), in
    // table order within a point; SwitchView::Point() says which. AfterViewNear when none named.
    std::vector<SwitchPoint> reads = {SwitchPoint::AfterViewNear};
};

class Registry {
public:
    // False (and not added): null, or a name already in the table.
    bool Add(Feature* feature, Order order = {});

    // Every broken `after` (unknown, or not earlier in the table), one line each; empty: fine.
    std::vector<std::string> Validate() const;

    // Install the rows of ctx.stage, in table order; the count that said yes. `refused`, if
    // given, gets the names whose Install said no.
    int InstallAll(const InstallCtx& ctx, std::vector<std::string>* refused = nullptr);
    // Remove every installed feature, in the reverse of the order they were installed.
    void RemoveAll();

    // Control thread: the switch view (its own file in `dir`, and `point`) of each installed row
    // that reads at `point`, in table order.
    void ReadSwitches(const std::wstring& dir, SwitchPoint point);
    // Game thread: each installed feature, in table order.
    void Image(const ImageCtx& ctx);
    void BlendFirst(const BlendCtx& ctx);
    void Blend(const BlendCtx& ctx);
    // Game thread: OnBody of each installed row of `point`, in table order.
    void Body(const BodyCtx& ctx, BodyPoint point);
    // XR thread only: OnXr of each installed row of `point`, in table order.
    void Xr(const XrCtx& ctx, XrPoint point);

    // The table's names in run order (the golden order test pins this).
    std::vector<std::string> OrderNames() const;

    struct HealthRow {
        std::string name;
        FeatureHealth health;
    };
    std::vector<HealthRow> Healths() const;

    size_t Size() const { return entries_.size(); }

private:
    struct Entry {
        Feature* feature = nullptr;
        std::string name;
        Order order;
        std::atomic<bool> installed{false};
        // perf/game-thread: the perf meter's slots of its game-thread hooks (core/PerfMeter.h),
        // named "<row> image", "<row> blend first", "<row> blend", "<row> body".
        int perfSlots[4] = {-1, -1, -1, -1};
    };
    std::deque<Entry> entries_;          // a deque: entries never move (their atomics)
    std::vector<size_t> installOrder_;   // the indices as installed, for RemoveAll
};

}  // namespace tsv::feature
