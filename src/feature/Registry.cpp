#include "feature/Registry.h"

namespace tsv::feature {

bool Registry::Add(Feature* feature, Order order) {
    if (!feature) return false;
    const std::string name(feature->Name());
    if (name.empty()) return false;
    for (const Entry& e : entries_) {
        if (e.name == name) return false;
    }
    Entry& e = entries_.emplace_back();
    e.feature = feature;
    e.name = name;
    e.order = std::move(order);
    // perf/game-thread: a perf meter slot per game-thread hook (core/PerfMeter.h).
    static const char* const kHooks[4] = {" image", " blend first", " blend", " body"};
    for (int k = 0; k < 4; ++k) e.perfSlots[k] = perf::Global().Register((name + kHooks[k]).c_str());
    return true;
}

std::vector<std::string> Registry::Validate() const {
    std::vector<std::string> errors;
    for (size_t i = 0; i < entries_.size(); ++i) {
        for (const std::string& a : entries_[i].order.after) {
            size_t at = entries_.size();
            for (size_t j = 0; j < entries_.size(); ++j) {
                if (entries_[j].name == a) at = j;
            }
            if (at == entries_.size()) {
                errors.push_back(entries_[i].name + " runs after " + a + ", which is not in the table");
            } else if (at >= i) {
                errors.push_back(entries_[i].name + " must run after " + a + ", but comes before it");
            }
        }
    }
    return errors;
}

int Registry::InstallAll(const InstallCtx& ctx, std::vector<std::string>* refused) {
    int n = 0;
    for (size_t i = 0; i < entries_.size(); ++i) {
        Entry& e = entries_[i];
        if (e.order.stage != ctx.stage) continue;
        if (e.installed.load(std::memory_order_acquire)) continue;
        if (!e.feature->Install(ctx)) {
            if (refused) refused->push_back(e.name);
            continue;
        }
        e.installed.store(true, std::memory_order_release);
        installOrder_.push_back(i);
        ++n;
    }
    return n;
}

void Registry::RemoveAll() {
    for (auto it = installOrder_.rbegin(); it != installOrder_.rend(); ++it) {
        Entry& e = entries_[*it];
        e.installed.store(false, std::memory_order_release);
        e.feature->Remove();
    }
    installOrder_.clear();
}

void Registry::ReadSwitches(const std::wstring& dir, SwitchPoint point) {
    for (Entry& e : entries_) {
        bool reads = false;
        for (SwitchPoint p : e.order.reads) reads = reads || p == point;
        if (!reads || !e.installed.load(std::memory_order_acquire)) continue;
        e.feature->ReadSwitch(SwitchView(dir, std::wstring(e.feature->Switch()), point));
    }
}

void Registry::Image(const ImageCtx& ctx) {
    for (Entry& e : entries_) {
        if (!e.installed.load(std::memory_order_acquire)) continue;
        perf::Scope timed(e.perfSlots[0]);  // perf/game-thread
        e.feature->OnImage(ctx);
    }
}

void Registry::BlendFirst(const BlendCtx& ctx) {
    for (Entry& e : entries_) {
        if (!e.installed.load(std::memory_order_acquire)) continue;
        perf::Scope timed(e.perfSlots[1]);  // perf/game-thread
        e.feature->OnBlendFirst(ctx);
    }
}

void Registry::Blend(const BlendCtx& ctx) {
    for (Entry& e : entries_) {
        if (!e.installed.load(std::memory_order_acquire)) continue;
        perf::Scope timed(e.perfSlots[2]);  // perf/game-thread
        e.feature->OnBlend(ctx);
    }
}

void Registry::Body(const BodyCtx& ctx, BodyPoint point) {
    for (Entry& e : entries_) {
        if (e.order.body != point || !e.installed.load(std::memory_order_acquire)) continue;
        perf::Scope timed(e.perfSlots[3]);  // perf/game-thread
        e.feature->OnBody(ctx);
    }
}

void Registry::Xr(const XrCtx& ctx, XrPoint point) {
    for (Entry& e : entries_) {
        if (e.order.xr == point && e.installed.load(std::memory_order_acquire)) e.feature->OnXr(ctx);
    }
}

std::vector<std::string> Registry::OrderNames() const {
    std::vector<std::string> names;
    names.reserve(entries_.size());
    for (const Entry& e : entries_) names.push_back(e.name);
    return names;
}

std::vector<Registry::HealthRow> Registry::Healths() const {
    std::vector<HealthRow> rows;
    rows.reserve(entries_.size());
    for (const Entry& e : entries_) {
        HealthRow r;
        r.name = e.name;
        r.health = e.feature->Health();
        r.health.installed = e.installed.load(std::memory_order_acquire);
        rows.push_back(std::move(r));
    }
    return rows;
}

}  // namespace tsv::feature
