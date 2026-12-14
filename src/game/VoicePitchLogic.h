#pragma once
// The pure part of the voice probe (sound_probe.txt with the word "voices"): the table of the
// game's playing Wwise voices and their pitch, as seen by a read-only hook on Wwise's pitch
// node (GameSound.cpp), and the maths of Wwise's resampler. docs/VOICE-SLOWDOWN-RESEARCH.md.
// Header only, no Windows: tested in tests/game_sound_selftest.cpp.

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <vector>

namespace tsv::gamesound {

// --- Wwise's resampler (static RE, build v1053.9.1110.1020; +0xFB7630) ------------------------
//
// The voice's pitch in cents becomes a 16.16 fixed-point step through the source:
// step = 2^(cents / 1200) * (source rate / output rate) * 65536 + 0.5, then at least 1 and at
// most 0x7FFFFFFF. Nothing else limits it: the smallest playback rate is 1/65536 of the
// source's (a step of 1), about -19200 cents at equal rates.

inline uint32_t ResamplerStep(float cents, float rateRatio = 1.0f) {
    const double step = std::pow(2.0, cents / 1200.0) * rateRatio * 65536.0 + 0.5;
    if (!(step < 2147483647.0)) return 0x7FFFFFFFu;
    const uint32_t s = static_cast<uint32_t>(step);
    return s < 1u ? 1u : s;
}

// The playback rate the resampler really gives for `cents` (its step / 65536).
inline double ResamplerRate(float cents, float rateRatio = 1.0f) {
    return ResamplerStep(cents, rateRatio) / 65536.0;
}

// The pitch, in cents, that plays a voice at `scale` times its speed (0.1 -> about -3986).
// The scale is kept within [1/65536, 1]: the mod only ever slows a voice.
inline float CentsForScale(float scale) {
    if (!std::isfinite(scale) || scale >= 1.0f) return 0.0f;
    const float s = std::max(scale, 1.0f / 65536.0f);
    return 1200.0f * std::log2(s);
}

// --- The table of playing voices --------------------------------------------------------------
//
// Filled by the hook on Wwise's audio thread (Touch: lock-free, no allocation), read by the
// game's thread (Snapshot). A voice is its pitch node's address; the node is reused for another
// voice when its PBI (the playing instance) changes.

struct VoiceView {
    uintptr_t node = 0;
    uintptr_t pbi = 0;
    float cents = 0.0f;
    uint64_t firstMs = 0;
    uint64_t lastMs = 0;
};

template <size_t N = 1024>
class VoiceTable {
public:
    static constexpr uint64_t kStaleMs = 2000;  // a slot unseen this long is free again
    static constexpr int kProbes = 16;

    // Returns the voice's slot (for MarkAt), or -1 when the table had no room for it. A new
    // voice in a slot (a new node, or the node's PBI changed) starts with mark 0.
    int Touch(uintptr_t node, uintptr_t pbi, float cents, uint64_t ms) {
        if (!node) return -1;
        const size_t h = Hash(node);
        for (int i = 0; i < kProbes; ++i) {
            const size_t at = (h + static_cast<size_t>(i)) % N;
            Slot& s = slots_[at];
            uintptr_t cur = s.node.load(std::memory_order_acquire);
            if (cur == node) {
                if (s.pbi.load(std::memory_order_relaxed) != pbi) {
                    s.mark.store(0, std::memory_order_relaxed);
                    s.pbi.store(pbi, std::memory_order_relaxed);
                    s.firstMs.store(ms, std::memory_order_relaxed);
                }
                s.cents.store(cents, std::memory_order_relaxed);
                s.lastMs.store(ms, std::memory_order_release);
                return static_cast<int>(at);
            }
            const bool free = cur == 0 || s.lastMs.load(std::memory_order_relaxed) + kStaleMs < ms;
            if (free && s.node.compare_exchange_strong(cur, node, std::memory_order_acq_rel)) {
                s.mark.store(0, std::memory_order_relaxed);
                s.pbi.store(pbi, std::memory_order_relaxed);
                s.cents.store(cents, std::memory_order_relaxed);
                s.firstMs.store(ms, std::memory_order_relaxed);
                s.lastMs.store(ms, std::memory_order_release);
                return static_cast<int>(at);
            }
        }
        missed_.fetch_add(1, std::memory_order_relaxed);
        return -1;
    }

    // The mark the game thread gave the voice in slot `at` (VoiceSlowLogic.h MarkOf; 0 none).
    uint32_t MarkAt(int at) const {
        return at >= 0 && static_cast<size_t>(at) < N
                   ? slots_[at].mark.load(std::memory_order_acquire)
                   : 0u;
    }

    // Marks the voice (node, pbi) if it still plays there. False when it is gone.
    bool SetMark(uintptr_t node, uintptr_t pbi, uint32_t mark) {
        if (!node) return false;
        const size_t h = Hash(node);
        for (int i = 0; i < kProbes; ++i) {
            Slot& s = slots_[(h + static_cast<size_t>(i)) % N];
            if (s.node.load(std::memory_order_acquire) != node) continue;
            if (s.pbi.load(std::memory_order_relaxed) != pbi) return false;
            s.mark.store(mark, std::memory_order_release);
            return true;
        }
        return false;
    }

    // The mark of the voice (node, pbi); 0 when it is not in the table (or plays another PBI).
    uint32_t MarkOf(uintptr_t node, uintptr_t pbi) const {
        if (!node) return 0;
        const size_t h = Hash(node);
        for (int i = 0; i < kProbes; ++i) {
            const Slot& s = slots_[(h + static_cast<size_t>(i)) % N];
            if (s.node.load(std::memory_order_acquire) != node) continue;
            if (s.pbi.load(std::memory_order_relaxed) != pbi) return 0;
            return s.mark.load(std::memory_order_acquire);
        }
        return 0;
    }

    // The voices seen within `activeMs` of `now`.
    std::vector<VoiceView> Snapshot(uint64_t now, uint64_t activeMs = 250) const {
        std::vector<VoiceView> out;
        for (const Slot& s : slots_) {
            VoiceView v;
            v.node = s.node.load(std::memory_order_acquire);
            if (!v.node) continue;
            v.lastMs = s.lastMs.load(std::memory_order_acquire);
            if (v.lastMs + activeMs < now) continue;
            v.pbi = s.pbi.load(std::memory_order_relaxed);
            v.cents = s.cents.load(std::memory_order_relaxed);
            v.firstMs = s.firstMs.load(std::memory_order_relaxed);
            out.push_back(v);
        }
        return out;
    }

    uint32_t missed() const { return missed_.load(std::memory_order_relaxed); }

private:
    struct Slot {
        std::atomic<uintptr_t> node{0};
        std::atomic<uintptr_t> pbi{0};
        std::atomic<float> cents{0.0f};
        std::atomic<uint64_t> firstMs{0};
        std::atomic<uint64_t> lastMs{0};
        std::atomic<uint32_t> mark{0};  // the voice slowdown's (VoiceSlowLogic.h); 0 none
    };
    static size_t Hash(uintptr_t p) {
        uint64_t x = static_cast<uint64_t>(p) >> 4;
        x ^= x >> 17;
        x *= 0xED5AD4BBull;
        x ^= x >> 11;
        return static_cast<size_t>(x % N);
    }
    Slot slots_[N];
    std::atomic<uint32_t> missed_{0};
};

// --- What the slow motion did to the voices ---------------------------------------------------

struct PitchStats {
    int count = 0;
    float min = 0.0f, median = 0.0f, max = 0.0f;
};

inline PitchStats StatsOf(std::vector<float> v) {
    PitchStats s;
    s.count = static_cast<int>(v.size());
    if (v.empty()) return s;
    std::sort(v.begin(), v.end());
    s.min = v.front();
    s.max = v.back();
    s.median = v[v.size() / 2];
    return s;
}

// A voice whose pitch fell by at least this much at the slow motion was slowed by the game's
// own state; one that did not (or that started during it at 0) was not.
inline constexpr float kLoweredCents = -50.0f;

struct DropSplit {
    std::vector<float> lowered;    // each lowered voice's change, in cents (negative)
    std::vector<float> unchanged;  // each other voice's pitch now
    int startedDuring = 0;         // voices with no "before" (counted in `unchanged` or lowered by
                                   // their pitch alone)
};

// `before`: (node, pbi, cents) from just before the drop; `now`: the voices at the report.
inline DropSplit SplitByDrop(const std::vector<VoiceView>& before,
                             const std::vector<VoiceView>& now) {
    DropSplit out;
    for (const VoiceView& v : now) {
        const VoiceView* b = nullptr;
        for (const VoiceView& x : before) {
            if (x.node == v.node && x.pbi == v.pbi) {
                b = &x;
                break;
            }
        }
        if (!b) ++out.startedDuring;
        const float delta = b ? v.cents - b->cents : v.cents;
        if (delta <= kLoweredCents) {
            out.lowered.push_back(delta);
        } else {
            out.unchanged.push_back(v.cents);
        }
    }
    return out;
}

// --- Finding a value inside the game's structures ---------------------------------------------

// The offsets (multiples of `align`) in `buf` where the `size`-byte `value` sits.
inline std::vector<uint32_t> FindValue(const uint8_t* buf, size_t n, uint64_t value, size_t size,
                                       size_t align) {
    std::vector<uint32_t> out;
    for (size_t off = 0; off + size <= n; off += align) {
        uint64_t v = 0;
        std::memcpy(&v, buf + off, size);
        if (v == value) out.push_back(static_cast<uint32_t>(off));
    }
    return out;
}

// A user-mode heap pointer worth following (8-aligned, above the first 64 KB).
inline bool LooksLikePointer(uint64_t v) {
    return v >= 0x10000ull && v < 0x00007FFFFFFFFFFFull && (v & 7) == 0;
}

}  // namespace tsv::gamesound
