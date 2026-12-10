#include "game/SkipProbeGame.h"
#include "core/SwitchFiles.h"
#include "feature/Feature.h"

#include <windows.h>

#include <intrin.h>

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

#include <safetyhook.hpp>

#include "common/Log.h"
#include "game/SkipProbe.h"

namespace tsv::skipprobe {
namespace {

uintptr_t Base() { return reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr)); }

bool Copy(uintptr_t from, void* to, size_t bytes) {
    if (from < 0x10000) return false;
    __try {
        std::memcpy(to, reinterpret_cast<const void*>(from), bytes);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool ReadQ(uintptr_t from, uint64_t* out) { return Copy(from, out, sizeof(*out)); }

std::atomic<bool> g_on{false};
std::atomic<uint32_t> g_window{0};  // the open window's id, 0 none (the hooks read it)
Image g_image;
Seen g_seen;

std::mutex g_settingsMutex;
Settings g_settings;
std::atomic<float> g_after{Settings{}.afterSeconds}, g_tail{Settings{}.tailSeconds};
Settings CurrentSettings() {
    std::lock_guard lock(g_settingsMutex);
    return g_settings;
}

// fn offset -> name(s), from the descriptors (filled once, before the hooks go in).
std::unordered_map<uint32_t, std::string> g_names;
uint64_t g_rows[kEventRowCount] = {};
bool g_rowsOk = false;

safetyhook::MidHook g_countHook, g_sigHook;
safetyhook::InlineHook g_lookupHook;
bool g_installed = false;

// --- The hooks (the game's threads) -----------------------------------------------------------

void Native(uintptr_t vm, uintptr_t obj, bool sigForm) {
    uint64_t ip = 0, fn = 0;
    if (!ReadQ(vm + kVmIp, &ip) || ip < 0x10000) return;
    const uintptr_t at = sigForm ? SigFormFunctionAt(ip) : CountFormFunctionAt(ip);
    if (!ReadQ(at, &fn) || fn < g_image.textFrom || fn >= g_image.textTo) return;
    const uint32_t rva = static_cast<uint32_t>(fn - Base());
    bool fresh = false, first = false;
    Seen::Slot* s = g_seen.Call(NativeKey(rva), GetTickCount64(),
                                g_window.load(std::memory_order_relaxed), &fresh, &first);
    if (s && (fresh || first)) {
        s->a.store(rva, std::memory_order_relaxed);
        s->b.store(sigForm ? 1 : 0, std::memory_order_relaxed);
        s->c.store(obj, std::memory_order_relaxed);
    }
}

void OnCountForm(safetyhook::Context& ctx) {
    if (g_on.load(std::memory_order_relaxed)) Native(ctx.rcx, ctx.r8, false);
}
void OnSigForm(safetyhook::Context& ctx) {
    if (g_on.load(std::memory_order_relaxed)) Native(ctx.rcx, ctx.r8, true);
}

uintptr_t __fastcall OnLookup(uintptr_t context, uint64_t id, uint64_t kind) {
    const uintptr_t found = g_lookupHook.call<uintptr_t>(context, id, kind);
    if (g_on.load(std::memory_order_relaxed)) {
        const uintptr_t ret = reinterpret_cast<uintptr_t>(_ReturnAddress());
        const uintptr_t base = Base();
        const uint32_t retRva =
            ret >= base && ret < base + 0x4000000 ? static_cast<uint32_t>(ret - base) : 0;
        const uint8_t k = static_cast<uint8_t>(kind);
        bool fresh = false, first = false;
        Seen::Slot* s = g_seen.Call(LookupKey(id, k, retRva), GetTickCount64(),
                                    g_window.load(std::memory_order_relaxed), &fresh, &first);
        if (s) {
            if (fresh || first) {
                s->a.store(id, std::memory_order_relaxed);
                s->c.store(context, std::memory_order_relaxed);
            }
            // b: the caller's offset (high), the kind, and 0x100 once a handler was found.
            const uint64_t b = (uint64_t{retRva} << 32) | k | (found ? 0x100 : 0);
            if (fresh || (found && !(s->b.load(std::memory_order_relaxed) & 0x100))) {
                s->b.fetch_or(b, std::memory_order_relaxed);
            }
        }
    }
    return found;
}

// --- The windows -------------------------------------------------------------------------------

struct Entry {
    int slot = 0;
    uint64_t windowMs = 0;
    uint32_t calls = 0;
    bool fresh = false;  // first called in this window: never before in this start
};

struct Report {
    uint32_t id = 0;
    Kind kind = Kind::None;
    uint64_t fromMs = 0, toMs = 0;
    const char* why = "";
    std::vector<Entry> entries;
};

std::mutex g_winMutex;
Windows g_windows;
std::vector<Report> g_reports;  // closed, not logged yet
bool g_lastScripted = false, g_lastMenu = false;

// Under g_winMutex: what the window called, read now (a later window takes the slots over).
void Collect(const WindowEvent& ev, uint64_t now) {
    Report r;
    r.id = ev.closedId;
    r.kind = ev.closedKind;
    r.fromMs = ev.closedFromMs;
    r.toMs = now;
    r.why = ev.why;
    for (int i = 0; i < Seen::kSize; ++i) {
        Seen::Slot& s = g_seen.at(i);
        if (!s.key.load(std::memory_order_relaxed) ||
            s.window.load(std::memory_order_relaxed) != ev.closedId) {
            continue;
        }
        Entry e;
        e.slot = i;
        e.windowMs = s.windowMs.load(std::memory_order_relaxed);
        e.calls = s.count.load(std::memory_order_relaxed) -
                  s.windowStart.load(std::memory_order_relaxed);
        e.fresh = s.firstMs.load(std::memory_order_relaxed) >= ev.closedFromMs;
        r.entries.push_back(e);
    }
    std::sort(r.entries.begin(), r.entries.end(),
              [](const Entry& a, const Entry& b) { return a.windowMs < b.windowMs; });
    g_reports.push_back(std::move(r));
}

// Under g_winMutex.
void Apply(const WindowEvent& ev, uint64_t now) {
    if (ev.closed) {
        g_window.store(0, std::memory_order_relaxed);
        Collect(ev, now);
    }
    if (ev.opened) {
        g_window.store(ev.openedId, std::memory_order_relaxed);
        Log("skipprobe: window %u opened: %s%s", ev.openedId, KindText(ev.openedKind),
            ev.openedKind == Kind::Menu && ev.fromCutscene ? " (a cutscene was playing)" : "");
    }
}

std::string NameOf(uint32_t rva) {
    const auto it = g_names.find(rva);
    return it == g_names.end() ? std::string("(no descriptor)") : it->second;
}

int EventRow(uint64_t id) {
    if (!g_rowsOk) return -1;
    for (int i = 0; i < kEventRowCount; ++i) {
        if (g_rows[i] == id) return i;
    }
    return -1;
}

// One line for a slot.
void LogSlot(const char* prefix, int index, uint32_t calls) {
    Seen::Slot& s = g_seen.at(index);
    const uint64_t key = s.key.load(std::memory_order_relaxed);
    if (IsNativeKey(key)) {
        const uint32_t rva = static_cast<uint32_t>(s.a.load(std::memory_order_relaxed));
        Log("%s native %s +0x%X (%s) x%u", prefix, NameOf(rva).c_str(), rva,
            s.b.load(std::memory_order_relaxed) ? "signature form" : "count form", calls);
        return;
    }
    const uint64_t id = s.a.load(std::memory_order_relaxed);
    const uint64_t b = s.b.load(std::memory_order_relaxed);
    const uint32_t caller = static_cast<uint32_t>(b >> 32);
    const int row = EventRow(id);
    char rowText[32] = "";
    if (row >= 0) std::snprintf(rowText, sizeof(rowText), ", event row 0x%02X", row);
    Log("%s lookup id 0x%016llX kind 0x%02X %s, from +0x%X (%s)%s, context 0x%llX x%u", prefix,
        static_cast<unsigned long long>(id), static_cast<unsigned>(b & 0xFF),
        (b & 0x100) ? "found" : "none", caller, LookupCaller(caller), rowText,
        static_cast<unsigned long long>(s.c.load(std::memory_order_relaxed)), calls);
}

void LogReports(const Settings& settings) {
    std::vector<Report> reports;
    {
        std::lock_guard lock(g_winMutex);
        reports.swap(g_reports);
    }
    for (const Report& r : reports) {
        int natives = 0, lookups = 0, fresh = 0;
        for (const Entry& e : r.entries) {
            const uint64_t key = g_seen.at(e.slot).key.load(std::memory_order_relaxed);
            (IsNativeKey(key) ? natives : lookups)++;
            fresh += e.fresh ? 1 : 0;
        }
        Log("skipprobe: window %u (%s) closed after %.1f s (%s): %d natives and %d lookups were "
            "called, %d of them NEW (never before in this start); in the order of their first "
            "call%s:",
            r.id, KindText(r.kind), (r.toMs - r.fromMs) / 1000.0, r.why, natives, lookups, fresh,
            r.kind == Kind::Cutscene ? " (a cutscene: only the NEW ones and those of its end)"
                                     : "");
        int lines = 0, skipped = 0;
        for (const Entry& e : r.entries) {
            if (!Reported(r.kind, e.fresh, e.windowMs, r.toMs, settings)) continue;
            if (lines >= settings.lines) {
                ++skipped;
                continue;
            }
            ++lines;
            char prefix[64];
            std::snprintf(prefix, sizeof(prefix), "skipprobe: w%u +%.3f s %s", r.id,
                          (e.windowMs - r.fromMs) / 1000.0, e.fresh ? "NEW" : "   ");
            LogSlot(prefix, e.slot, e.calls);
        }
        if (skipped) {
            Log("skipprobe: w%u: %d more not logged (\"lines\" in skip_probe.txt)", r.id, skipped);
        }
    }
}

// Outside the windows: the first call of a native with one of the words (or all).
void LogFirstCalls(const Settings& settings) {
    for (int i = 0; i < Seen::kSize; ++i) {
        Seen::Slot& s = g_seen.at(i);
        const uint64_t key = s.key.load(std::memory_order_relaxed);
        if (!key || s.reported.load(std::memory_order_relaxed)) continue;
        const uint64_t first = s.firstMs.load(std::memory_order_relaxed);
        if (!first) continue;  // being made: next time
        s.reported.store(1, std::memory_order_relaxed);
        if (!IsNativeKey(key)) continue;
        const uint32_t rva = static_cast<uint32_t>(s.a.load(std::memory_order_relaxed));
        const std::string name = NameOf(rva);
        if (!Interesting(name, settings)) continue;
        char prefix[64];
        std::snprintf(prefix, sizeof(prefix), "skipprobe: first call (window %u)",
                      s.window.load(std::memory_order_relaxed));
        LogSlot(prefix, i, s.count.load(std::memory_order_relaxed));
    }
}

// --- Installing ---------------------------------------------------------------------------------

bool FindImage() {
    const uintptr_t base = Base();
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(base + dos->e_lfanew);
    const IMAGE_SECTION_HEADER* sec = IMAGE_FIRST_SECTION(nt);
    for (int i = 0; i < nt->FileHeader.NumberOfSections; ++i, ++sec) {
        char name[9] = {};
        std::memcpy(name, sec->Name, 8);
        const uintptr_t from = base + sec->VirtualAddress;
        const uintptr_t to = from + sec->Misc.VirtualSize;
        if (std::strcmp(name, ".text") == 0) {
            g_image.textFrom = from;
            g_image.textTo = to;
        } else if (std::strcmp(name, ".rdata") == 0) {
            g_image.rdataFrom = from;
            g_image.rdataTo = to;
        }
    }
    return g_image.textFrom && g_image.rdataFrom;
}

// Every native's descriptor in .data: fn offset -> name. Returns how many.
int ScanDescriptors() {
    const uintptr_t from = Base() + kDescriptorsFrom;
    const size_t bytes = kDescriptorsTo - kDescriptorsFrom;
    std::vector<uint64_t> q(bytes / 8 + 6, 0);
    for (size_t off = 0; off < bytes; off += 0x10000) {
        Copy(from + off, reinterpret_cast<uint8_t*>(q.data()) + off,
             std::min<size_t>(0x10000, bytes - off));
    }
    int count = 0;
    for (size_t i = 0; i + 6 <= q.size(); ++i) {
        if (!LooksLikeNative(&q[i], g_image)) continue;
        char name[96] = {};
        if (!Copy(q[i], name, sizeof(name) - 1) || !LooksLikeNativeName(name, sizeof(name) - 1)) {
            continue;
        }
        const uint32_t rva = static_cast<uint32_t>(q[i + 5] - Base());
        std::string& at = g_names[rva];
        if (at.empty()) {
            at = name;
        } else if (at.size() < 200) {
            at += "|";
            at += name;
        }
        ++count;
    }
    return count;
}

bool Same(uintptr_t rva, const uint8_t* bytes, size_t n) {
    uint8_t now[16] = {};
    return n <= sizeof(now) && Copy(Base() + rva, now, n) && std::memcmp(now, bytes, n) == 0;
}

void Install() {
    g_installed = true;
    if (!FindImage()) {
        Log("skipprobe: NOT available: the game's sections were not found");
        return;
    }
    const bool count = Same(kNativeCountForm, kCountFormCode, sizeof(kCountFormCode));
    const bool sig = Same(kNativeSigForm, kSigFormCode, sizeof(kSigFormCode));
    const bool lookup = Same(kLookup, kLookupCode, sizeof(kLookupCode));
    const int natives = ScanDescriptors();
    for (int i = 0; i < kEventRowCount; ++i) {
        ReadQ(Base() + kEventRows + i * kEventRowStride, &g_rows[i]);
    }
    g_rowsOk = g_rows[0x13] == kEvent13Id;
    if (count) {
        g_countHook = safetyhook::create_mid(reinterpret_cast<void*>(Base() + kNativeCountForm),
                                             &OnCountForm);
    }
    if (sig) {
        g_sigHook =
            safetyhook::create_mid(reinterpret_cast<void*>(Base() + kNativeSigForm), &OnSigForm);
    }
    if (lookup) {
        g_lookupHook =
            safetyhook::create_inline(reinterpret_cast<void*>(Base() + kLookup), &OnLookup);
    }
    Log("skipprobe: hooks: the VM's native calls +0x%X %s, +0x%X %s; the script's member lookup "
        "+0x%X %s; %d native descriptors named (%zu functions); the event rows %s",
        static_cast<unsigned>(kNativeCountForm),
        !count ? "NOT (the code differs)" : g_countHook ? "ready" : "NOT (the hook failed)",
        static_cast<unsigned>(kNativeSigForm),
        !sig ? "NOT (the code differs)" : g_sigHook ? "ready" : "NOT (the hook failed)",
        static_cast<unsigned>(kLookup),
        !lookup ? "NOT (the code differs)" : g_lookupHook ? "ready" : "NOT (the hook failed)",
        natives, g_names.size(), g_rowsOk ? "read (198)" : "NOT as expected (no event rows)");
}

}  // namespace

void ReadSwitch(const std::wstring& dir) {
    switches::Stream file(dir, L"skip_probe.txt");
    const bool on = static_cast<bool>(file);
    const std::string text = on ? std::string(std::istreambuf_iterator<char>(file),
                                              std::istreambuf_iterator<char>())
                                : std::string();
    static std::string lastText = "?";
    if (on && text != lastText) {
        int bad = 0;
        const Settings s = Parse(text, &bad);
        {
            std::lock_guard lock(g_settingsMutex);
            g_settings = s;
        }
        g_after.store(s.afterSeconds, std::memory_order_relaxed);
        g_tail.store(s.tailSeconds, std::memory_order_relaxed);
        Log("skipprobe: settings: %zu words%s, a menu window stays %.1f s after the menu, a "
            "cutscene window %.1f s after the scene (reporting its last %.1f s), at most %d "
            "lines a window; %d lines not understood",
            s.words.size(), s.all ? " (and every native: \"all\")" : "", s.afterSeconds,
            s.tailSeconds, s.recentSeconds, s.lines, bad);
    }
    lastText = on ? text : "?";
    if (on != g_on.load(std::memory_order_relaxed)) {
        if (on && !g_installed) Install();
        g_on.store(on, std::memory_order_relaxed);
        Log("skipprobe: %s", on ? "ON (skip_probe.txt): logging the scripts' native calls and "
                                  "member lookups in windows (the pause menu, a cutscene, the "
                                  "held A)"
                                : "off");
    }
    if (!g_on.load(std::memory_order_relaxed)) return;
    const Settings settings = CurrentSettings();
    {
        // No image for a while (a load, a movie without the camera): the windows still close.
        std::lock_guard lock(g_winMutex);
        const uint64_t now = GetTickCount64();
        Apply(g_windows.Update(now, false, false, false, settings.afterSeconds, settings.tailSeconds),
              now);
    }
    LogFirstCalls(settings);
    LogReports(settings);
    static uint64_t lastCount = 0;
    const uint64_t now = GetTickCount64();
    if (now - lastCount >= 30000) {
        lastCount = now;
        Log("skipprobe: %d natives and lookups seen in this start (%d not kept: the table is "
            "full)",
            g_seen.used(), g_seen.missed());
    }
}

void NoteImage(bool scripted, bool gameplay, bool menu) {
    if (!g_on.load(std::memory_order_relaxed)) return;
    const uint64_t now = GetTickCount64();
    std::lock_guard lock(g_winMutex);
    if (scripted != g_lastScripted || menu != g_lastMenu) {
        Log("skipprobe: the main view now: %s%s%s (window %u)", scripted ? "a scripted camera" : "",
            menu ? (scripted ? ", the menu camera" : "the menu camera") : "",
            !scripted && !menu ? (gameplay ? "the gameplay camera" : "another camera") : "",
            g_window.load(std::memory_order_relaxed));
        g_lastScripted = scripted;
        g_lastMenu = menu;
    }
    Apply(g_windows.Update(now, scripted, gameplay, menu, g_after.load(std::memory_order_relaxed),
                           g_tail.load(std::memory_order_relaxed)),
          now);
}

void NoteHoldA() {
    if (!g_on.load(std::memory_order_relaxed)) return;
    const uint64_t now = GetTickCount64();
    std::lock_guard lock(g_winMutex);
    const uint32_t open = g_window.load(std::memory_order_relaxed);
    Log("skipprobe: the held A fired (the mod's fast-forward starts)%s",
        open ? " in the open window" : "");
    Apply(g_windows.HoldA(now), now);
}

// The feature table's row (docs/FEATURE-BASE.md P2): the hub's calls, unchanged, from the table.
namespace {

class TableRowFeature final : public feature::Feature {
public:
    std::string_view Name() const override { return "skipprobe"; }
    std::wstring_view Switch() const override { return L"skip_probe.txt"; }
    void ReadSwitch(const feature::SwitchView& v) override {
        skipprobe::ReadSwitch(v.Dir());
    }
};
TableRowFeature g_tableRow;

}  // namespace

feature::Feature& TableRow() { return g_tableRow; }

}  // namespace tsv::skipprobe
