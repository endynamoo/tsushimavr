#include "game/MainMenuGame.h"

#include <windows.h>

#include <atomic>
#include <cstring>
#include <deque>
#include <fstream>
#include <iterator>
#include <mutex>
#include <string>
#include <vector>

#include <safetyhook.hpp>

#include "common/Log.h"
#include "game/MainMenu.h"

namespace tsv::mainmenu {
namespace {

// --- The text boxes' layout (docs/MAIN-MENU.md, "Where the text is laid out") ---------------
//
// +0x97AA30 is CTextBox::Layout(box): the text is the box's text id (+0x1B8, a tbid, -1 none)
// looked up in the language package (+0x4F1EF0), or else its own string (+0x1C0); it is given
// as UTF-8 to the layout at +0x5A8610 (r8 = the string + 4, set at +0x97AC21), with the font
// size in xmm6 (stored to the stack at +0x97AC4B). The hook sits at +0x97AC41, after r8 is set
// and before xmm6 is stored: r8 and xmm6 may be changed there, rdi is the box.
constexpr uintptr_t kHookAt = 0x97AC41;
constexpr uintptr_t kCheckFrom = 0x97AC0A;  // the code around the hook, up to the layout call
constexpr uint8_t kCheckCode[] = {
    0xF3, 0x0F, 0x10, 0x87, 0x40, 0x02, 0x00, 0x00, 0x48, 0x8D, 0x8F, 0x48, 0x01, 0x00,
    0x00, 0xF3, 0x0F, 0x10, 0x9F, 0x3C, 0x02, 0x00, 0x00, 0x4C, 0x8D, 0x43, 0x04, 0xF3,
    0x0F, 0x5C, 0x87, 0x38, 0x02, 0x00, 0x00, 0x8B, 0x87, 0x50, 0x02, 0x00, 0x00, 0xF3,
    0x0F, 0x5C, 0x9F, 0x34, 0x02, 0x00, 0x00, 0x8B, 0x97, 0xF0, 0x01, 0x00, 0x00, 0x89,
    0x44, 0x24, 0x38, 0xF3, 0x0F, 0x11, 0x7C, 0x24, 0x30, 0xF3, 0x0F, 0x11, 0x74, 0x24,
    0x28, 0xF3, 0x0F, 0x11, 0x44, 0x24, 0x20, 0xE8, 0xB4, 0xD9, 0xC2, 0xFF};
// The box's text id, read by the same function (+0x97AA3D: mov rbp, [rcx + 0x1B8]).
constexpr uintptr_t kTbidCheckAt = 0x97AA3D;
constexpr uint8_t kTbidCode[] = {0x48, 0x8B, 0xA9, 0xB8, 0x01, 0x00, 0x00};
constexpr uintptr_t kBoxTbid = 0x1B8;

constexpr uint64_t kMenuGapMs = 3000;  // the menu camera gone this long: a new menu next time
constexpr size_t kMaxLabel = 120;      // longer texts are not labels: never touched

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

bool Same(uintptr_t rva, const uint8_t* bytes, size_t n) {
    uint8_t now[128] = {};
    return n <= sizeof(now) && Copy(Base() + rva, now, n) && std::memcmp(now, bytes, n) == 0;
}

// The text at `p` (UTF-8, zero-ended), up to kMaxLabel bytes. False if it cannot be read or is
// longer (a body text, not a label).
bool ReadLabel(uintptr_t p, std::string* out) {
    char buffer[kMaxLabel + 1] = {};
    for (size_t i = 0; i <= kMaxLabel; ++i) {
        if (!Copy(p + i, &buffer[i], 1)) return false;
        if (buffer[i] == '\0') {
            out->assign(buffer, i);
            return true;
        }
    }
    return false;
}

std::atomic<bool> g_on{false};
std::atomic<bool> g_ready{false};  // the hook is in (the checks passed)
bool g_installed = false;
safetyhook::MidHook g_hook;

std::atomic<uint64_t> g_lastMenu{0};      // the menu camera's last image
std::atomic<bool> g_gameplaySeen{false};  // the gameplay camera since this start

std::mutex g_mutex;  // all below
Settings g_settings = Defaults();
std::vector<std::string> g_seen;    // the keys of the labels laid out in this menu
std::vector<std::string> g_logged;  // "<key>|<action>" logged in this menu
std::deque<std::string> g_texts;    // the new texts given to the game: kept for good

const char* Keep(const std::string& text) {
    for (const std::string& t : g_texts) {
        if (t == text) return t.c_str();
    }
    g_texts.push_back(text);
    return g_texts.back().c_str();
}

// The menu is up: its camera now or a moment ago, or no gameplay yet since the start (the
// title's labels are laid out before its camera's first image).
bool MenuUp(uint64_t now) {
    const uint64_t last = g_lastMenu.load(std::memory_order_relaxed);
    if (last && now - last < kMenuGapMs) return true;
    return !g_gameplaySeen.load(std::memory_order_relaxed);
}

void OnLayout(safetyhook::Context& ctx) {
    if (!g_on.load(std::memory_order_relaxed)) return;
    const uint64_t now = GetTickCount64();
    if (!MenuUp(now)) return;
    std::string label;
    if (!ReadLabel(static_cast<uintptr_t>(ctx.r8), &label) || Key(label).empty()) return;
    std::lock_guard lock(g_mutex);
    const Decision d = Decide(g_settings, label, g_seen);
    const std::string key = Key(label);
    bool known = false;
    for (const std::string& k : g_seen) known = known || k == key;
    if (!known && g_seen.size() < 256) g_seen.push_back(key);
    switch (d.action) {
        case Action::Rename: ctx.r8 = reinterpret_cast<uintptr_t>(Keep(d.to)); break;
        case Action::Hide: ctx.r8 = reinterpret_cast<uintptr_t>(kBlank); break;
        case Action::Small: ctx.xmm6.f32[0] *= d.scale; break;
        case Action::Keep: break;
    }
    if (!g_settings.log && d.action == Action::Keep) return;
    const std::string mark = key + "|" + ActionText(d.action);
    for (const std::string& m : g_logged) {
        if (m == mark) return;
    }
    if (g_logged.size() >= 256) return;
    g_logged.push_back(mark);
    uint64_t tbid = ~0ull;
    Copy(static_cast<uintptr_t>(ctx.rdi) + kBoxTbid, &tbid, sizeof(tbid));
    if (d.action == Action::Rename) {
        Log("mainmenu: label \"%s\" (text id 0x%llX, box %p) renamed \"%s\" (%s)", label.c_str(),
            static_cast<unsigned long long>(tbid), reinterpret_cast<void*>(ctx.rdi), d.to.c_str(),
            d.why);
    } else if (d.action == Action::Small) {
        Log("mainmenu: label \"%s\" (text id 0x%llX, box %p) made small: font x%.2f (%s)",
            label.c_str(), static_cast<unsigned long long>(tbid),
            reinterpret_cast<void*>(ctx.rdi), d.scale, d.why);
    } else {
        Log("mainmenu: label \"%s\" (text id 0x%llX, box %p) %s (%s)", label.c_str(),
            static_cast<unsigned long long>(tbid), reinterpret_cast<void*>(ctx.rdi),
            ActionText(d.action), d.why);
    }
}

void Install() {
    g_installed = true;
    const bool layout = Same(kCheckFrom, kCheckCode, sizeof(kCheckCode));
    const bool tbid = Same(kTbidCheckAt, kTbidCode, sizeof(kTbidCode));
    if (!layout || !tbid) {
        Log("mainmenu: NOT available: the text boxes' layout at +0x%X %s, its text id read at "
            "+0x%X %s (another game build?); the menu is left as the game has it",
            static_cast<unsigned>(kCheckFrom), layout ? "matches" : "DIFFERS",
            static_cast<unsigned>(kTbidCheckAt), tbid ? "matches" : "DIFFERS");
        return;
    }
    g_hook = safetyhook::create_mid(reinterpret_cast<void*>(Base() + kHookAt), &OnLayout);
    g_ready.store(static_cast<bool>(g_hook), std::memory_order_relaxed);
    Log("mainmenu: hook on the text boxes' layout +0x%X %s",
        static_cast<unsigned>(kHookAt),
        g_hook ? "ready" : "NOT (the hook failed); the menu is left as the game has it");
}

}  // namespace

void NoteImage(bool gameplay, bool menu) {
    const uint64_t now = GetTickCount64();
    if (gameplay) g_gameplaySeen.store(true, std::memory_order_relaxed);
    if (!menu) return;
    const uint64_t last = g_lastMenu.exchange(now, std::memory_order_relaxed);
    if (last && now - last >= kMenuGapMs) {
        // A new menu: its labels are noted afresh (not at the first: the title's labels
        // are laid out before its camera's first image, and belong to it).
        std::lock_guard lock(g_mutex);
        g_seen.clear();
        g_logged.clear();
    }
}

void ReadSwitch(const std::wstring& dir) {
    std::ifstream file(dir + L"main_menu.txt");
    const bool on = static_cast<bool>(file);
    const std::string text = on ? std::string(std::istreambuf_iterator<char>(file),
                                              std::istreambuf_iterator<char>())
                                : std::string();
    static std::string lastText = "?";
    if (on && text != lastText) {
        int bad = 0;
        Settings s = Parse(text, &bad);
        Log("mainmenu: rules (main_menu.txt): %zu, labels logged %s; %d lines not understood",
            s.rules.size(), s.log ? "all" : "only the changed ones", bad);
        for (const Rule& r : s.rules) {
            if (r.action == Action::Rename) {
                Log("mainmenu:   \"%s\" -> \"%s\"%s%s%s", r.label.c_str(), r.to.c_str(),
                    r.unless.empty() ? "" : " (blanked instead when \"",
                    r.unless.empty() ? "" : r.unless.c_str(),
                    r.unless.empty() ? "" : "\" is in the same menu)");
            } else if (r.action == Action::Small) {
                Log("mainmenu:   \"%s\" small: font x%.2f", r.label.c_str(), r.scale);
            } else {
                Log("mainmenu:   \"%s\" %s", r.label.c_str(), ActionText(r.action));
            }
        }
        std::lock_guard lock(g_mutex);
        g_settings = std::move(s);
        g_logged.clear();
    }
    lastText = on ? text : "?";
    if (on != g_on.load(std::memory_order_relaxed)) {
        if (on && !g_installed) Install();
        g_on.store(on, std::memory_order_relaxed);
        Log("mainmenu: %s", on ? (g_ready.load(std::memory_order_relaxed)
                                      ? "ON (main_menu.txt): the title menu's labels, by its rules"
                                      : "ON (main_menu.txt) but NOT available: nothing is changed")
                               : "off: the menu's labels are the game's again from their next "
                                 "layout");
    }
}

}  // namespace tsv::mainmenu
