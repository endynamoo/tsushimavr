#pragma once

// perf/game-thread (2026-12-14, the owner: "check the algorithm speed and refactor it first"):
// the mod's own cost on the game's thread, per frame and per feature. A scope (Scope, or the
// TSV_PERF macro) around a feature's entry point or a hook's body adds its time to a named slot;
// once every 10 s the game's thread writes one line (Tick): the ticks, the mod's total on the
// game's thread per tick (first half and second render apart under native stereo), the other
// threads' total, the meter's own cost, and the top 15 slots by their own ms per tick.
//
// Cheap by design (under 0.05 ms a tick): the time is the CPU's time stamp counter (rdtsc, a few
// ns), the game's thread adds with plain stores to its own counters (no lock prefix), other
// threads with relaxed atomic adds. Nested scopes: a slot's own time ("self") leaves out its
// child scopes, so the top list adds up; the total counts only the outermost scopes.
//
// perf_meter.txt with the word `off` stops it (no file: measuring). Pure: no game or Windows
// code, so perf_meter_selftest builds it on its own.

#include <algorithm>
#include <atomic>
#include <cctype>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <deque>
#include <mutex>
#include <string>
#include <vector>

#if defined(_MSC_VER)
#include <intrin.h>
#endif

namespace tsv::perf {

inline uint64_t Now() {
#if defined(_MSC_VER) && (defined(_M_X64) || defined(_M_IX86))
    return __rdtsc();
#else
    return static_cast<uint64_t>(std::chrono::steady_clock::now().time_since_epoch().count());
#endif
}

constexpr int kSlots = 1024;
constexpr int kTop = 15;
constexpr uint64_t kReportMs = 10000;

// perf_meter.txt: on unless its text has the word `off` (a missing file is on).
inline bool OnFromText(const std::string& text) {
    for (size_t i = 0; i + 3 <= text.size(); ++i) {
        if (text.compare(i, 3, "off") != 0) continue;
        const bool startOk = i == 0 || !std::isalnum(static_cast<unsigned char>(text[i - 1]));
        const bool endOk = i + 3 == text.size() || !std::isalnum(static_cast<unsigned char>(text[i + 3]));
        if (startOk && endOk) return false;
    }
    return true;
}

struct Slot {
    std::atomic<const char*> name{nullptr};
    // The game's thread only writes these (load + store: no lock prefix).
    std::atomic<uint64_t> self{0}, total{0}, calls{0}, worst{0};
    // Other threads (relaxed adds).
    std::atomic<uint64_t> otherSelf{0}, otherCalls{0};
};

class Meter;
Meter& Global();

class Meter {
public:
    // The slot for `name` (copied: it need not outlive the call); the same name gives the same
    // slot. -1 when the table is full.
    int Register(const char* name) {
        if (!name) return -1;
        std::lock_guard lock(mutex_);
        const int used = used_.load(std::memory_order_relaxed);
        for (int i = 0; i < used; ++i) {
            const char* n = slots_[i].name.load(std::memory_order_relaxed);
            if (n == name || std::strcmp(n, name) == 0) return i;
        }
        if (used >= kSlots) return -1;
        names_.emplace_back(name);
        slots_[used].name.store(names_.back().c_str(), std::memory_order_relaxed);
        used_.store(used + 1, std::memory_order_release);
        return used;
    }

    void SetOn(bool on) { on_.store(on, std::memory_order_relaxed); }
    bool On() const { return on_.load(std::memory_order_relaxed); }

    // The calling thread is the game's (the main view's camera update).
    static void MarkGameThread() { GameFlag() = true; }
    static bool OnGameThread() { return GameFlag(); }

    // Under native stereo: whether the game's thread is in the second render now (the hub's
    // syncstereo::InSecondRender), asked when an outermost scope ends. Null: never.
    void SetSecondProbe(bool (*probe)()) { second_.store(probe, std::memory_order_relaxed); }

    // A scope ended: `d` ticks in all, `self` of them its own, `outer` when no scope held it.
    void Add(int slot, uint64_t d, uint64_t self, bool outer) {
        Slot& s = slots_[slot];
        if (GameFlag()) {
            Bump(s.self, self);
            Bump(s.total, d);
            Bump(s.calls, 1);
            if (d > s.worst.load(std::memory_order_relaxed)) s.worst.store(d, std::memory_order_relaxed);
            Bump(gameScopes_, 1);
            if (outer) {
                bool (*probe)() = second_.load(std::memory_order_relaxed);
                Bump(probe && probe() ? gameSecond_ : gameFirst_, d);
            }
        } else {
            s.otherSelf.fetch_add(self, std::memory_order_relaxed);
            s.otherCalls.fetch_add(1, std::memory_order_relaxed);
            if (outer) otherOuter_.fetch_add(d, std::memory_order_relaxed);
        }
    }

    // The game's thread, once a tick (the main view's first render). `nowMs` a steady clock in
    // ms (GetTickCount64). True when `line` holds the 10 s line to write (without "perf: ").
    bool Tick(uint64_t nowMs, std::string* line) {
        MarkGameThread();
        const uint64_t t = Now();
        const auto wall = std::chrono::steady_clock::now();
        if (!started_) {
            started_ = true;
            windowStartMs_ = nowMs;
            windowTsc_ = t;
            windowWall_ = wall;
            ticks_ = 0;
            Calibrate();
            ResetCounters();
            return false;
        }
        ++ticks_;
        if (nowMs - windowStartMs_ < kReportMs) return false;
        const double seconds = std::chrono::duration<double>(wall - windowWall_).count();
        const double tscPerMs = seconds > 0.0 ? static_cast<double>(t - windowTsc_) / (seconds * 1000.0) : 0.0;
        if (line && On() && tscPerMs > 0.0) *line = Format(tscPerMs, seconds);
        windowStartMs_ = nowMs;
        windowTsc_ = t;
        windowWall_ = wall;
        ticks_ = 0;
        ResetCounters();
        return line && !line->empty();
    }

    // For the selftest: what one scope costs in ticks (measured once, at the first Tick).
    double ScopeCost() const { return scopeCost_; }
    int Used() const { return used_.load(std::memory_order_acquire); }
    const Slot& At(int i) const { return slots_[i]; }
    void ResetForTest() {
        ResetCounters();
        std::lock_guard lock(mutex_);
        for (int i = 0; i < kSlots; ++i) slots_[i].name.store(nullptr);
        used_.store(0);
        names_.clear();
        started_ = false;
    }

    // The 10 s line, from the counters as they are (also the selftest's seam).
    std::string Format(double tscPerMs, double seconds) const {
        const double ticks = ticks_ > 0 ? static_cast<double>(ticks_) : 1.0;
        auto ms = [&](uint64_t v) { return static_cast<double>(v) / tscPerMs / ticks; };
        const uint64_t first = gameFirst_.load(std::memory_order_relaxed);
        const uint64_t second = gameSecond_.load(std::memory_order_relaxed);
        const double tickMs = ticks_ > 0 ? seconds * 1000.0 / static_cast<double>(ticks_) : 0.0;
        const double ours = ms(first + second);
        const double scopes = static_cast<double>(gameScopes_.load(std::memory_order_relaxed)) / ticks;
        const double meter = scopes * scopeCost_ / tscPerMs;
        struct Row {
            int slot;
            uint64_t self;
        };
        std::vector<Row> rows;
        std::vector<Row> others;
        const int used = used_.load(std::memory_order_acquire);
        for (int i = 0; i < used; ++i) {
            const uint64_t self = slots_[i].self.load(std::memory_order_relaxed);
            if (self > 0) rows.push_back({i, self});
            const uint64_t other = slots_[i].otherSelf.load(std::memory_order_relaxed);
            if (other > 0) others.push_back({i, other});
        }
        auto bySelf = [](const Row& a, const Row& b) { return a.self > b.self || (a.self == b.self && a.slot < b.slot); };
        std::sort(rows.begin(), rows.end(), bySelf);
        std::sort(others.begin(), others.end(), bySelf);
        char head[512];
        std::snprintf(head, sizeof(head),
                      "10 s: %llu ticks, %.2f ms a tick; ours on the game's thread %.3f ms a tick (%.1f%%; first "
                      "half %.3f, second render %.3f); other threads %.3f ms a tick; the meter itself ~%.4f ms a "
                      "tick (%.0f scopes); top %d (own ms a tick, calls a tick, worst ms):",
                      static_cast<unsigned long long>(ticks_), tickMs, ours,
                      tickMs > 0.0 ? 100.0 * ours / tickMs : 0.0, ms(first), ms(second),
                      ms(otherOuter_.load(std::memory_order_relaxed)), meter, scopes, kTop);
        std::string out = head;
        for (size_t k = 0; k < rows.size() && k < static_cast<size_t>(kTop); ++k) {
            const Slot& s = slots_[rows[k].slot];
            char item[192];
            std::snprintf(item, sizeof(item), "%s %s %.3f (%.1f, %.2f)", k ? "," : "",
                          s.name.load(std::memory_order_relaxed), ms(rows[k].self),
                          static_cast<double>(s.calls.load(std::memory_order_relaxed)) / ticks,
                          static_cast<double>(s.worst.load(std::memory_order_relaxed)) / tscPerMs);
            out += item;
        }
        if (rows.empty()) out += " none";
        if (!others.empty()) {
            out += "; other threads' top:";
            for (size_t k = 0; k < others.size() && k < 5; ++k) {
                const Slot& s = slots_[others[k].slot];
                char item[160];
                std::snprintf(item, sizeof(item), "%s %s %.3f (%.1f)", k ? "," : "", s.name.load(std::memory_order_relaxed),
                              ms(others[k].self),
                              static_cast<double>(s.otherCalls.load(std::memory_order_relaxed)) / ticks);
                out += item;
            }
        }
        return out;
    }

    void SetTicksForTest(uint64_t ticks) { ticks_ = ticks; }

private:
    static bool& GameFlag() {
        thread_local bool game = false;
        return game;
    }
    static void Bump(std::atomic<uint64_t>& a, uint64_t v) {
        a.store(a.load(std::memory_order_relaxed) + v, std::memory_order_relaxed);
    }
    void ResetCounters() {
        const int used = used_.load(std::memory_order_acquire);
        for (int i = 0; i < used; ++i) {
            Slot& s = slots_[i];
            s.self.store(0, std::memory_order_relaxed);
            s.total.store(0, std::memory_order_relaxed);
            s.calls.store(0, std::memory_order_relaxed);
            s.worst.store(0, std::memory_order_relaxed);
            s.otherSelf.exchange(0, std::memory_order_relaxed);
            s.otherCalls.exchange(0, std::memory_order_relaxed);
        }
        gameFirst_.store(0, std::memory_order_relaxed);
        gameSecond_.store(0, std::memory_order_relaxed);
        gameScopes_.store(0, std::memory_order_relaxed);
        otherOuter_.exchange(0, std::memory_order_relaxed);
    }
    // One scope's cost (two reads of the clock and the adds), measured on a private slot.
    void Calibrate();

    Slot slots_[kSlots];
    std::atomic<int> used_{0};
    std::deque<std::string> names_;  // the slots' names (a deque: they never move)
    std::mutex mutex_;
    std::atomic<bool> on_{true};
    std::atomic<bool (*)()> second_{nullptr};
    std::atomic<uint64_t> gameFirst_{0}, gameSecond_{0}, gameScopes_{0}, otherOuter_{0};
    bool started_ = false;
    uint64_t windowStartMs_ = 0, windowTsc_ = 0, ticks_ = 0;
    std::chrono::steady_clock::time_point windowWall_{};
    double scopeCost_ = 0.0;
};

inline Meter& Global() {
    static Meter meter;
    return meter;
}

// One timed region. Slot -1 (or the meter stopped) does nothing but one load.
class Scope {
public:
    explicit Scope(int slot) {
        if (slot < 0 || !Global().On()) return;
        slot_ = slot;
        parent_ = Top();
        Top() = this;
        start_ = Now();
    }
    ~Scope() {
        if (slot_ < 0) return;
        const uint64_t d = Now() - start_;
        Top() = parent_;
        if (parent_) parent_->child_ += d;
        Global().Add(slot_, d, d > child_ ? d - child_ : 0, parent_ == nullptr);
    }
    Scope(const Scope&) = delete;
    Scope& operator=(const Scope&) = delete;

private:
    static Scope*& Top() {
        thread_local Scope* top = nullptr;
        return top;
    }
    int slot_ = -1;
    Scope* parent_ = nullptr;
    uint64_t start_ = 0;
    uint64_t child_ = 0;
};

inline void Meter::Calibrate() {
    // Both the scope's own work and its adds, on the calling (game) thread, on a private slot
    // whose counts are then cleared with the rest.
    static const char kName[] = "(the meter's calibration)";
    const int slot = Register(kName);
    if (slot < 0) return;
    const bool was = On();
    SetOn(true);
    constexpr int kN = 2000;
    const uint64_t t0 = Now();
    for (int i = 0; i < kN; ++i) {
        Scope s(slot);
    }
    const uint64_t t1 = Now();
    SetOn(was);
    scopeCost_ = static_cast<double>(t1 - t0) / kN;
}

// A literal as a template argument (for Mid's slot name).
template <size_t N>
struct Name {
    char text[N];
    constexpr Name(const char (&s)[N]) {
        for (size_t i = 0; i < N; ++i) text[i] = s[i];
    }
};

// The slot of a literal name, registered at the first use.
template <Name N>
int SlotOf() {
    static const int slot = Global().Register(N.text);
    return slot;
}

}  // namespace tsv::perf

#define TSV_PERF_CAT2(a, b) a##b
#define TSV_PERF_CAT(a, b) TSV_PERF_CAT2(a, b)
// TSV_PERF("name"): times the rest of the enclosing block into the slot "name".
#define TSV_PERF(name) \
    ::tsv::perf::Scope TSV_PERF_CAT(tsvPerfScope_, __LINE__)(::tsv::perf::SlotOf<::tsv::perf::Name(name)>())
