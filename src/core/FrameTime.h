#pragma once

// Where a frame's time goes, measured in the game (docs/FRAME-TIME.md; 2026-12-28). The B13 line
// (game/StereoPerf.h) says the GPU holds the pairs back; it cannot say what the GPU does, nor
// whether a thread that takes 16 ms works or waits. The parts here, without Windows or D3D12
// (tests/frame_time_selftest.cpp); platform/FrameTimeMeter.cpp feeds them:
//
// - Stamps: the GPU's own clock at the start and the end of the mod's command lists (the headset's
//   eyes, the capture's copies). Always on; two queries a list.
// - Threads: each thread's CPU cycles over 10 s, so busy and waiting are told apart. Always on; read
//   every 10 s from a low-priority thread.
// - Lists: once every 10 s the GPU's clock between all the command lists of one pair, each list named by
//   what it draws into. Only with the word `lists` in perf_meter.txt: it puts lists of its own between
//   the game's, which no player's card has been asked to do yet.

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <utility>
#include <vector>

namespace tsv::frametime {

// perf_meter.txt's word `lists` (`off` stops this meter with the other one: core/PerfMeter.h).
inline bool WordIn(const std::string& text, const char* word) {
    const size_t n = std::strlen(word);
    for (size_t i = 0; i + n <= text.size(); ++i) {
        bool same = true;
        for (size_t k = 0; k < n && same; ++k) {
            same = std::tolower(static_cast<unsigned char>(text[i + k])) == word[k];
        }
        if (!same) continue;
        const bool startOk = i == 0 || !std::isalnum(static_cast<unsigned char>(text[i - 1]));
        const bool endOk = i + n == text.size() || !std::isalnum(static_cast<unsigned char>(text[i + n]));
        if (startOk && endOk) return true;
    }
    return false;
}

// --- Stamps ------------------------------------------------------------------------------------

// One kind of the mod's own command list, over a window.
struct GpuSum {
    uint64_t lists = 0;
    double ms = 0.0, worst = 0.0;
    uint64_t lost = 0;  // never read back
    void Add(double v) {
        ++lists;
        ms += v;
        worst = std::max(worst, v);
    }
    double Each() const { return lists ? ms / static_cast<double>(lists) : 0.0; }
    // The GPU's time for it as a share of the window.
    double Share(double seconds) const { return seconds > 0.0 ? ms / (seconds * 1000.0) : 0.0; }
};

// Two stamps read back: the milliseconds between them, or below 0 when they are not usable (not
// written yet, or out of order).
inline double StampMs(uint64_t begin, uint64_t end, uint64_t frequency) {
    if (!begin || !end || end < begin || !frequency) return -1.0;
    const double ms = 1000.0 * static_cast<double>(end - begin) / static_cast<double>(frequency);
    return ms < 1000.0 ? ms : -1.0;
}

// --- Threads -----------------------------------------------------------------------------------

struct ThreadUse {
    uint32_t id = 0;
    std::string name;   // its description, or module+offset of where it starts
    bool ours = false;  // started by the mod
    int priority = 0;
    double busyMs = 0.0;  // of the window
};

// Cycles to milliseconds: Windows counts a thread's cycles with the CPU's time stamp counter, so
// the counter's own rate over the window converts them.
inline double BusyMs(uint64_t before, uint64_t now, double cyclesPerMs) {
    return cyclesPerMs > 0.0 && now > before ? static_cast<double>(now - before) / cyclesPerMs : 0.0;
}

// The busiest `top` threads, and the mod's own apart, as shares of one core.
inline std::string DescribeThreads(std::vector<ThreadUse> threads, double windowMs, int top) {
    if (windowMs <= 0.0) return "no window";
    std::stable_sort(threads.begin(), threads.end(),
                     [](const ThreadUse& a, const ThreadUse& b) { return a.busyMs > b.busyMs; });
    double all = 0.0, ours = 0.0;
    int count = 0, oursCount = 0;
    for (const ThreadUse& t : threads) {
        all += t.busyMs;
        ++count;
        if (t.ours) {
            ours += t.busyMs;
            ++oursCount;
        }
    }
    char item[200];
    std::snprintf(item, sizeof(item), "%d threads keep %.2f cores busy, the mod's own %d of them %.3f; busiest (%% of a core):",
                  count, all / windowMs, oursCount, ours / windowMs);
    std::string out = item;
    for (int i = 0; i < top && i < count; ++i) {
        const ThreadUse& t = threads[static_cast<size_t>(i)];
        std::snprintf(item, sizeof(item), "%s %s %.0f%%", i ? "," : "", t.name.c_str(), 100.0 * t.busyMs / windowMs);
        out += item;
    }
    out += "; the mod's:";
    int shown = 0;
    for (const ThreadUse& t : threads) {
        if (!t.ours || shown >= top) continue;
        std::snprintf(item, sizeof(item), "%s %s %.1f%% (priority %d)", shown ? "," : "", t.name.c_str(),
                      100.0 * t.busyMs / windowMs, t.priority);
        out += item;
        ++shown;
    }
    if (!shown) out += " none seen";
    return out;
}

// --- Lists -------------------------------------------------------------------------------------

// What a command list draws into, by its draws' targets (the biggest share of its draws).
struct Target {
    uint32_t width = 0, height = 0;  // of the colour target, or of the depth without one
    uint32_t colour = 0, depth = 0;  // DXGI formats, 0 none
    bool operator==(const Target& o) const {
        return width == o.width && height == o.height && colour == o.colour && depth == o.depth;
    }
};

struct ListNote {
    uint32_t draws = 0;       // in all
    Target most;              // the target most of them went to
    uint32_t mostDraws = 0;
    Target now;               // while recording
    uint32_t nowDraws = 0;

    void Bind(const Target& t) {
        if (t == now) return;
        Settle();
        now = t;
        nowDraws = 0;
    }
    void Draw() {
        ++draws;
        ++nowDraws;
    }
    void Settle() {
        if (nowDraws > mostDraws) {
            most = now;
            mostDraws = nowDraws;
        }
    }
};

enum class Work : int {
    Shadow,    // depth only, square: a shadow map
    View,      // the render size with depth: the world itself
    Full,      // the render size, colour only: lighting, fog, masks, post before the upscaler
    Reduced,   // smaller than the render: half-size effects, blurs
    Output,    // larger than the render: the upscaled image, the UI
    Compute,   // no draw in it: compute (the upscaler, culling, lighting) and copies
    Eyes,      // the mod: the headset's eyes
    Capture,   // the mod: the image taken for the headset
    Count
};
inline constexpr int kWorks = static_cast<int>(Work::Count);
inline constexpr const char* kWorkNames[kWorks] = {
    "shadow maps", "the world (render size, depth)", "render-size passes", "smaller passes",
    "output-size passes", "no draws (compute, copies)", "the mod's eyes", "the mod's capture"};

inline uint64_t Area(uint32_t w, uint32_t h) { return static_cast<uint64_t>(w) * h; }

inline Work WorkOf(const ListNote& n, uint32_t renderW, uint32_t renderH) {
    if (n.mostDraws == 0) return Work::Compute;
    const Target& t = n.most;
    if (!t.colour && t.depth && t.width == t.height) return Work::Shadow;
    const uint64_t a = Area(t.width, t.height), r = Area(renderW, renderH);
    if (r && a > r) return Work::Output;
    if (r && a < r) return Work::Reduced;
    return t.depth ? Work::View : Work::Full;
}

// One list run in the sampled pair, on the GPU's clock (ms from the pair's first stamp).
struct ListRun {
    int queue = 0;       // which queue, in order of first use
    bool right = false;  // submitted for the right image
    double begin = 0.0, end = 0.0;
    bool noted = false;  // its note is its own (else what it draws is not known)
    ListNote note;
    Work ours = Work::Count;  // Eyes or Capture when it is the mod's own
};

// The size the world is drawn at: the target with depth and colour that takes the most draws.
inline void RenderSize(const std::vector<ListRun>& runs, uint32_t* width, uint32_t* height) {
    *width = *height = 0;
    std::vector<std::pair<Target, uint32_t>> seen;
    for (const ListRun& r : runs) {
        if (r.ours != Work::Count || !r.note.most.colour || !r.note.most.depth) continue;
        bool found = false;
        for (auto& s : seen) {
            if (s.first == r.note.most) {
                s.second += r.note.mostDraws;
                found = true;
            }
        }
        if (!found) seen.emplace_back(r.note.most, r.note.mostDraws);
    }
    uint32_t best = 0;
    for (const auto& s : seen) {
        if (s.second > best) {
            best = s.second;
            *width = s.first.width;
            *height = s.first.height;
        }
    }
}

struct PairSummary {
    double image[2][kWorks] = {};  // ms by kind, left and right
    double imageMs[2] = {};        // all of the game's lists of the image
    int lists[2] = {};
    double spanMs = 0.0;    // the pair's first stamp to its last
    double coveredMs = 0.0; // of it, with any list of this process running
    uint32_t renderW = 0, renderH = 0;
};

// The time covered by at least one of the runs.
inline double Covered(const std::vector<ListRun>& runs) {
    std::vector<std::pair<double, double>> v;
    for (const ListRun& r : runs) {
        if (r.end > r.begin) v.emplace_back(r.begin, r.end);
    }
    std::sort(v.begin(), v.end());
    double sum = 0.0, from = 0.0, to = -1.0;
    for (const auto& p : v) {
        if (p.first > to) {
            if (to > from) sum += to - from;
            from = p.first;
            to = p.second;
        } else {
            to = std::max(to, p.second);
        }
    }
    if (to > from) sum += to - from;
    return sum;
}

inline PairSummary Summarize(const std::vector<ListRun>& runs) {
    PairSummary s;
    RenderSize(runs, &s.renderW, &s.renderH);
    double first = 1e30, last = -1e30;
    for (const ListRun& r : runs) {
        const double ms = std::max(0.0, r.end - r.begin);
        const int eye = r.right ? 1 : 0;
        const Work w = r.ours != Work::Count ? r.ours : WorkOf(r.note, s.renderW, s.renderH);
        s.image[eye][static_cast<int>(w)] += ms;
        if (r.ours == Work::Count) s.imageMs[eye] += ms;
        ++s.lists[eye];
        first = std::min(first, r.begin);
        last = std::max(last, r.end);
    }
    s.spanMs = last > first ? last - first : 0.0;
    s.coveredMs = Covered(runs);
    return s;
}

inline std::string DescribePair(const PairSummary& s) {
    char part[256];
    std::snprintf(part, sizeof(part),
                  "%.2f ms from the pair's first list to its last, %.2f of them with a list of this process on the "
                  "GPU; the world at %ux%u;",
                  s.spanMs, s.coveredMs, s.renderW, s.renderH);
    std::string out = part;
    for (int eye = 0; eye < 2; ++eye) {
        std::snprintf(part, sizeof(part), " the %s image %.2f ms in %d lists (", eye ? "right" : "left",
                      s.imageMs[eye], s.lists[eye]);
        out += part;
        bool some = false;
        for (int w = 0; w < kWorks; ++w) {
            if (s.image[eye][w] < 0.005) continue;
            std::snprintf(part, sizeof(part), "%s%s %.2f", some ? ", " : "", kWorkNames[w], s.image[eye][w]);
            out += part;
            some = true;
        }
        out += eye ? ")" : ");";
    }
    return out;
}

// The `top` longest lists of the pair, each with its place in the submission.
inline std::string DescribeLongest(const std::vector<ListRun>& runs, int top) {
    std::vector<int> order;
    for (int i = 0; i < static_cast<int>(runs.size()); ++i) order.push_back(i);
    std::stable_sort(order.begin(), order.end(), [&runs](int a, int b) {
        const ListRun &x = runs[static_cast<size_t>(a)], &y = runs[static_cast<size_t>(b)];
        return x.end - x.begin > y.end - y.begin;
    });
    std::string out;
    char part[200];
    for (int k = 0; k < top && k < static_cast<int>(order.size()); ++k) {
        const int i = order[static_cast<size_t>(k)];
        const ListRun& r = runs[static_cast<size_t>(i)];
        const Target& t = r.note.most;
        char what[96];
        if (r.ours != Work::Count) {
            std::snprintf(what, sizeof(what), "%s", kWorkNames[static_cast<int>(r.ours)]);
        } else if (!r.noted) {
            std::snprintf(what, sizeof(what), "not noted");
        } else if (!r.note.mostDraws) {
            std::snprintf(what, sizeof(what), "no draws");
        } else {
            std::snprintf(what, sizeof(what), "%u of %u draws into %ux%u colour %u depth %u", r.note.mostDraws,
                          r.note.draws, t.width, t.height, t.colour, t.depth);
        }
        std::snprintf(part, sizeof(part), "%s #%d %s q%d %.2f ms (%s)", k ? "," : "", i, r.right ? "R" : "L", r.queue,
                      r.end - r.begin, what);
        out += part;
    }
    return out.empty() ? " none" : out;
}

// --- When a pair is sampled ----------------------------------------------------------------------

// The steps of a sample, driven by the presents (the present after a right image ends a pair).
enum class Phase : int {
    Idle,    // nothing; every kSampleMs a sample starts
    Noting,  // the lists being recorded are noted; they run a present or two later
    Taking,  // the submissions of one whole pair get their stamps
    Reading  // the GPU finishes; the meter's thread reads
};
inline constexpr uint64_t kSampleMs = 10000;
inline constexpr int kNotePairs = 2;

class Sampler {
public:
    Phase Now() const { return phase_; }
    // The present of an image returned. True when the phase changed.
    bool OnPresent(bool right, uint64_t ms, bool wanted) {
        if (!wanted && phase_ != Phase::Reading) {
            const bool was = phase_ != Phase::Idle;
            phase_ = Phase::Idle;
            return was;
        }
        if (!right) return false;
        if (phase_ == Phase::Idle) {
            if (!wanted || ms - last_ < kSampleMs) return false;
            last_ = ms;
            pairs_ = 0;
            phase_ = Phase::Noting;
            return true;
        }
        if (phase_ == Phase::Noting) {
            if (++pairs_ < kNotePairs) return false;
            phase_ = Phase::Taking;
            return true;
        }
        if (phase_ == Phase::Taking) {
            phase_ = Phase::Reading;
            return true;
        }
        return false;
    }
    void Read() {
        if (phase_ == Phase::Reading) phase_ = Phase::Idle;
    }

private:
    Phase phase_ = Phase::Idle;
    uint64_t last_ = 0;
    int pairs_ = 0;
};

}  // namespace tsv::frametime
