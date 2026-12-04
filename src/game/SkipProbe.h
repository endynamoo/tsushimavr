#pragma once

// The pure part of the skip probe (skip_probe.txt; the game side in SkipProbeGame.cpp, the design
// in docs/CUTSCENE-SKIP.md, "The skip probe"). Tested in tests/skip_probe_selftest.cpp.
//
// The owner (2026-12-04): "Right now we're fast-forwarding and we need to skip. Just figure out
// the wire to skip it." The game's own skip is driven by its scripts (a scene registers itself
// with OnRegisterSkippableCutsceneCandidate; the pause menu offers the skip), so the probe
// watches the two doors every script action goes through [static, build v1053.9.1110.1020]:
//
// - The script VM's native calls. The compiled script carries each native's function pointer
//   inline, 8-aligned in its code: +0x7120E0(vm, op, obj) reads a dword (the argument count),
//   then the function at Align8(Align8(ip) + 4); +0x711EB0(vm, op, obj) reads a signature
//   pointer at Align8(ip), then the function at Align8(ip) + 8 (ip = [vm + 0x10]). Every native
//   is named by its descriptor in .data: {name, signature, id, -1, type, function, ...}
//   (the registrar +0xE7070), so a call is logged by name (U_RAND takes two floats and returns
//   one; TRY_FAST_TRAVEL is +0xCEAC60, as RE-NOTES.md has it).
// - The script's member lookup by id, +0x8441B0(context, id, kind): every message a script sends
//   to another object by name, and every event the native code posts to a script (+0x7E0810:
//   the event's row at +0x1802B60, 198 rows of {id, 0, signature}), finds its handler there.
//
// While a window is open (the pause menu, a cutscene, the held A) every distinct native and
// lookup is noted once with the time of its first call and how many calls it had; at the
// window's end they are logged in order. "NEW" marks one never called before in this start of
// the game: the skip's own message and natives are the NEW ones in the window where the player
// picked the game's skip.

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <string>
#include <string_view>
#include <vector>

namespace tsv::skipprobe {

// --- The game's, build v1053.9.1110.1020 [static] -------------------------------------------
inline constexpr uintptr_t kNativeCountForm = 0x7120E0;  // count dword, then the function
inline constexpr uintptr_t kNativeSigForm = 0x711EB0;    // signature pointer, then the function
inline constexpr uintptr_t kLookup = 0x8441B0;           // (context, id, kind) -> handler or 0
inline constexpr uintptr_t kEventRows = 0x1802B60;       // {id, 0, signature} x 198
inline constexpr int kEventRowCount = 198;
inline constexpr uintptr_t kEventRowStride = 0x18;
inline constexpr uint64_t kEvent13Id = 0xAEC0D3FA174063B5ull;  // row 0x13: the melee hit event
// The descriptors lie between these (the registrar writes them at start; scanned at runtime).
inline constexpr uintptr_t kDescriptorsFrom = 0x1800000;
inline constexpr uintptr_t kDescriptorsTo = 0x1900000;
inline constexpr uintptr_t kVmIp = 0x10;  // [vm + 0x10]: the script's code pointer

// Their first bytes (mov [rsp+8], rbx; mov [rsp+0x10], rsi; push rdi; sub rsp, ...).
inline constexpr uint8_t kCountFormCode[] = {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x74,
                                             0x24, 0x10, 0x57, 0x48, 0x83, 0xEC, 0x30};
inline constexpr uint8_t kSigFormCode[] = {0x48, 0x89, 0x5C, 0x24, 0x10, 0x48, 0x89, 0x6C,
                                           0x24, 0x18, 0x48, 0x89, 0x74, 0x24, 0x20, 0x57};
inline constexpr uint8_t kLookupCode[] = {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x74,
                                          0x24, 0x10, 0x57, 0x48, 0x83, 0xEC, 0x20};

// Who called the lookup (the return offset), for the log [static].
inline const char* LookupCaller(uint32_t ret) {
    switch (ret) {
        case 0x71370A: return "a script reads a member by name";
        case 0x7E0858: return "the game posts an event to a script";
        case 0x7E06D7: return "the game asks if a script handles an event";
        case 0x7E0971: return "the game posts an event to a script (2)";
        case 0x7E0AB1: return "the game posts an event to a script (3)";
        default: return "another caller";
    }
}

inline constexpr uintptr_t Align8(uintptr_t p) { return (p + 7) & ~uintptr_t{7}; }

// Where the native's function pointer is in the script's code, for each form; `ip` is
// [vm + 0x10] at the function's entry.
inline constexpr uintptr_t CountFormFunctionAt(uintptr_t ip) { return Align8(Align8(ip) + 4); }
inline constexpr uintptr_t SigFormFunctionAt(uintptr_t ip) { return Align8(ip) + 8; }

// A native's name as the registrar writes them: upper case, digits and '_', 2 to 80 long,
// starting with a letter.
inline bool LooksLikeNativeName(const char* s, size_t room) {
    if (!s || room == 0) return false;
    size_t n = 0;
    while (n < room && n <= 80 && s[n]) {
        const char c = s[n];
        const bool ok = (c >= 'A' && c <= 'Z') || c == '_' || (n > 0 && c >= '0' && c <= '9');
        if (!ok) return false;
        ++n;
    }
    return n >= 2 && n <= 80 && n < room;
}

// The image's sections the descriptor check needs (absolute addresses).
struct Image {
    uintptr_t textFrom = 0, textTo = 0;
    uintptr_t rdataFrom = 0, rdataTo = 0;
};

// A native's descriptor (six qwords from its start): a name in .rdata, -1 at +0x18 and a
// function in .text at +0x28 (a property has 0 there and is not a native).
inline bool LooksLikeNative(const uint64_t q[6], const Image& image) {
    const auto in = [](uint64_t v, uintptr_t from, uintptr_t to) { return v >= from && v < to; };
    return in(q[0], image.rdataFrom, image.rdataTo) && q[3] == ~uint64_t{0} &&
           in(q[5], image.textFrom, image.textTo);
}

// --- Settings: skip_probe.txt ----------------------------------------------------------------
//
//   words SKIP END STOP FADE ...   # outside a window: natives with one of these in the name are
//                                  # logged at their first call (the defaults below)
//   all                            # outside a window: every native at its first call
//   after 10                       # s a pause-menu window stays open after the menu closes
//   tail 3                         # s a cutscene window stays open after the gameplay camera
//   lines 600                      # the most lines of one window's report
//   recent 8                       # s: a cutscene window reports what was first called this
//                                  # long before its end (and every NEW one)
struct Settings {
    std::vector<std::string> words{"SKIP",   "END",       "STOP",     "FADE",     "CUTSCENE",
                                   "CINEMA", "MOVIE",     "WARP",     "TANDEM",   "CONVERS",
                                   "TALK",   "LETTERBOX", "BLACK",    "SEQUENCE", "PAUSE",
                                   "MENU",   "INPUT",     "SCREEN",   "CHECKPOINT", "RESTART",
                                   "TELEPORT"};
    bool all = false;
    float afterSeconds = 10.0f;
    float tailSeconds = 3.0f;
    int lines = 600;
    float recentSeconds = 8.0f;
};

inline Settings Parse(std::string_view text, int* bad) {
    Settings s;
    int unknown = 0;
    size_t at = 0;
    while (at <= text.size()) {
        size_t end = text.find('\n', at);
        if (end == std::string_view::npos) end = text.size();
        std::string line(text.substr(at, end - at));
        at = end + 1;
        if (const size_t hash = line.find('#'); hash != std::string::npos) line.resize(hash);
        std::vector<std::string> tokens;
        size_t i = 0;
        while (i < line.size()) {
            while (i < line.size() && (line[i] == ' ' || line[i] == '\t' || line[i] == '\r')) ++i;
            size_t j = i;
            while (j < line.size() && line[j] != ' ' && line[j] != '\t' && line[j] != '\r') ++j;
            if (j > i) tokens.emplace_back(line.substr(i, j - i));
            i = j;
        }
        if (tokens.empty()) continue;
        const std::string& key = tokens[0];
        const auto number = [&](float lo, float hi, float* out) {
            if (tokens.size() != 2) return false;
            char* stop = nullptr;
            const float v = std::strtof(tokens[1].c_str(), &stop);
            if (!stop || *stop || !(v >= lo && v <= hi)) return false;
            *out = v;
            return true;
        };
        float v = 0.0f;
        if (key == "words" && tokens.size() >= 2) {
            s.words.assign(tokens.begin() + 1, tokens.end());
            for (auto& w : s.words) {
                for (auto& c : w) c = static_cast<char>(c >= 'a' && c <= 'z' ? c - 32 : c);
            }
        } else if (key == "all" && tokens.size() == 1) {
            s.all = true;
        } else if (key == "after" && number(0.0f, 120.0f, &v)) {
            s.afterSeconds = v;
        } else if (key == "tail" && number(0.0f, 60.0f, &v)) {
            s.tailSeconds = v;
        } else if (key == "lines" && number(10.0f, 5000.0f, &v)) {
            s.lines = static_cast<int>(v);
        } else if (key == "recent" && number(0.0f, 600.0f, &v)) {
            s.recentSeconds = v;
        } else {
            ++unknown;
        }
    }
    if (bad) *bad = unknown;
    return s;
}

// Whether a native's name has one of the words (outside a window, only these are logged).
inline bool Interesting(std::string_view name, const Settings& s) {
    if (s.all) return true;
    for (const auto& w : s.words) {
        if (!w.empty() && name.find(w) != std::string_view::npos) return true;
    }
    return false;
}

// --- The table of what was called: lock-free, fixed size --------------------------------------
//
// One slot per key (a native's function, or a lookup's id, kind and caller). The game's threads
// insert and count; the probe's thread reads. Keys are never 0.
class Seen {
public:
    static constexpr int kSize = 16384;  // a power of two

    struct Slot {
        std::atomic<uint64_t> key{0};
        std::atomic<uint32_t> count{0};
        std::atomic<uint32_t> window{0};       // the last window it was called in
        std::atomic<uint32_t> windowStart{0};  // `count` when that window first saw it
        std::atomic<uint64_t> firstMs{0};      // its first call in this start
        std::atomic<uint64_t> windowMs{0};     // its first call in `window`
        std::atomic<uint64_t> a{0}, b{0}, c{0};  // what it is (the caller's to say)
        std::atomic<uint32_t> reported{0};       // its first call was looked at by the log
    };

    // The slot of `key`, made if new (*fresh then true). Null when full.
    Slot* Touch(uint64_t key, bool* fresh) {
        *fresh = false;
        if (!key) return nullptr;
        uint64_t h = key * 0x9E3779B97F4A7C15ull;
        for (int probe = 0; probe < kSize; ++probe) {
            Slot& s = slots_[(h >> 40) & (kSize - 1)];
            uint64_t k = s.key.load(std::memory_order_acquire);
            if (k == key) return &s;
            if (k == 0) {
                if (s.key.compare_exchange_strong(k, key, std::memory_order_acq_rel)) {
                    *fresh = true;
                    used_.fetch_add(1, std::memory_order_relaxed);
                    return &s;
                }
                if (k == key) return &s;
            }
            h += uint64_t{1} << 40;
        }
        full_.fetch_add(1, std::memory_order_relaxed);
        return nullptr;
    }

    // Counts a call at `nowMs` in `window` (0: none). Returns the slot (null when full);
    // *fresh: never called before; *firstInWindow: its first call in this window.
    Slot* Call(uint64_t key, uint64_t nowMs, uint32_t window, bool* fresh, bool* firstInWindow) {
        *firstInWindow = false;
        Slot* s = Touch(key, fresh);
        if (!s) return nullptr;
        if (*fresh) s->firstMs.store(nowMs, std::memory_order_relaxed);
        const uint32_t before = s->count.fetch_add(1, std::memory_order_relaxed);
        if (window != 0) {
            uint32_t w = s->window.load(std::memory_order_relaxed);
            if (w != window && s->window.compare_exchange_strong(w, window,
                                                                 std::memory_order_relaxed)) {
                s->windowStart.store(before, std::memory_order_relaxed);
                s->windowMs.store(nowMs, std::memory_order_relaxed);
                *firstInWindow = true;
            }
        }
        return s;
    }

    Slot& at(int i) { return slots_[i]; }
    int used() const { return used_.load(std::memory_order_relaxed); }
    int missed() const { return full_.load(std::memory_order_relaxed); }

private:
    Slot slots_[kSize];
    std::atomic<int> used_{0};
    std::atomic<int> full_{0};
};

// --- The windows ---------------------------------------------------------------------------
enum class Kind : uint8_t { None, Cutscene, Menu, HoldA };

inline const char* KindText(Kind k) {
    switch (k) {
        case Kind::Cutscene: return "a cutscene";
        case Kind::Menu: return "the pause menu";
        case Kind::HoldA: return "the held A (the mod's skip)";
        default: return "none";
    }
}

struct WindowEvent {
    bool opened = false;
    bool closed = false;
    uint32_t closedId = 0;
    Kind closedKind = Kind::None;
    uint64_t closedFromMs = 0;
    const char* why = "";
    uint32_t openedId = 0;
    Kind openedKind = Kind::None;
    bool fromCutscene = false;  // the menu opened during a cutscene (or just after)
};

// One window at a time. Fed every image of the main view (the game's thread) with what the
// image was: a scripted camera (a cutscene), the gameplay camera, the menu camera.
class Windows {
public:
    static constexpr uint64_t kFreshMs = 300;      // a camera this recent is "now"
    static constexpr uint64_t kMaxMenuMs = 180000; // a menu window never runs longer

    // `afterSeconds`, `tailSeconds`: Settings' (a menu window's and a cutscene window's tail).
    WindowEvent Update(uint64_t now, bool scripted, bool gameplay, bool menu, float afterSeconds,
                       float tailSeconds) {
        WindowEvent ev;
        if (scripted) lastScripted_ = now;
        if (gameplay) lastGameplay_ = now;
        if (menu) lastMenu_ = now;
        const bool cutsceneNow = lastScripted_ && now - lastScripted_ <= kFreshMs;
        const bool menuNow = lastMenu_ && now - lastMenu_ <= kFreshMs;

        switch (kind_) {
            case Kind::None:
                if (menuNow) {
                    Open(&ev, now, Kind::Menu, lastScripted_ && now - lastScripted_ <= 2000);
                } else if (cutsceneNow) {
                    Open(&ev, now, Kind::Cutscene, false);
                }
                break;
            case Kind::Cutscene:
            case Kind::HoldA:
                if (menuNow) {
                    Close(&ev, "the pause menu opened");
                    Open(&ev, now, Kind::Menu, true);
                } else if (cutsceneNow) {
                    quietSince_ = 0;
                } else {
                    // The gameplay camera, or no camera image at all (a load, a black screen).
                    if (!quietSince_) quietSince_ = now;
                    if (now - quietSince_ >= static_cast<uint64_t>(tailSeconds * 1000.0f)) {
                        Close(&ev, "the gameplay camera is back");
                    }
                }
                break;
            case Kind::Menu:
                if (menuNow) {
                    quietSince_ = 0;
                } else if (!quietSince_) {
                    quietSince_ = now;
                }
                // The menu's own skip: the menu closes, a fade, a warp, play. A scene that goes
                // on (no skip) opens a cutscene window of its own after this one.
                if (quietSince_ && !menuNow &&
                    now - quietSince_ >= static_cast<uint64_t>(afterSeconds * 1000.0f)) {
                    Close(&ev, "the menu closed");
                } else if (now - openedMs_ >= kMaxMenuMs) {
                    Close(&ev, "it ran too long");
                }
                break;
        }
        return ev;
    }

    // The mod's held A fired (its skip): opens a window if none is open; else only marks.
    WindowEvent HoldA(uint64_t now) {
        WindowEvent ev;
        if (kind_ == Kind::None) Open(&ev, now, Kind::HoldA, true);
        return ev;
    }

    uint32_t id() const { return kind_ == Kind::None ? 0 : id_; }
    Kind kind() const { return kind_; }
    uint64_t openedMs() const { return openedMs_; }

private:
    void Open(WindowEvent* ev, uint64_t now, Kind k, bool fromCutscene) {
        kind_ = k;
        ++id_;
        openedMs_ = now;
        quietSince_ = 0;
        ev->opened = true;
        ev->openedId = id_;
        ev->openedKind = k;
        ev->fromCutscene = fromCutscene;
    }
    void Close(WindowEvent* ev, const char* why) {
        ev->closed = true;
        ev->closedId = id_;
        ev->closedKind = kind_;
        ev->closedFromMs = openedMs_;
        ev->why = why;
        kind_ = Kind::None;
        quietSince_ = 0;
    }

    Kind kind_ = Kind::None;
    uint32_t id_ = 0;
    uint64_t openedMs_ = 0;
    uint64_t quietSince_ = 0;
    uint64_t lastScripted_ = 0, lastGameplay_ = 0, lastMenu_ = 0;
};

// What a window's report lists: in a cutscene window only the NEW ones and those first called
// in its last `recent` seconds (a long scene calls many); in the others, everything.
inline bool Reported(Kind kind, bool fresh, uint64_t firstInWindowMs, uint64_t closedMs,
                     const Settings& s) {
    if (kind != Kind::Cutscene || fresh) return true;
    return firstInWindowMs + static_cast<uint64_t>(s.recentSeconds * 1000.0f) >= closedMs;
}

// Keys: a native by its function's offset; a lookup by its id, kind and caller.
inline constexpr uint64_t NativeKey(uint32_t fnRva) { return 0x4E00000000000000ull | fnRva; }
inline constexpr bool IsNativeKey(uint64_t key) {
    return (key & 0xFFFFFFFF00000000ull) == 0x4E00000000000000ull;
}
inline uint64_t LookupKey(uint64_t id, uint8_t kind, uint32_t callerRva) {
    uint64_t k = id ^ (uint64_t{kind} << 56) ^ (uint64_t{callerRva} * 0xC2B2AE3D27D4EB4Full);
    if (IsNativeKey(k)) k ^= 0x0100000000000000ull;  // never taken for a native's
    return k ? k : 1;
}

}  // namespace tsv::skipprobe
