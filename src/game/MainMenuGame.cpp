#include "game/MainMenuGame.h"

#include <windows.h>

#include <atomic>
#include <cstdio>
#include <cstring>
#include <deque>
#include <fstream>
#include <iterator>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include <safetyhook.hpp>

#include "common/Log.h"
#include "game/MainMenu.h"
#include "xr/ViGEmGamepad.h"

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

// --- The title world (docs/MAIN-MENU.md, "The background") ---------------------------------
// +0x50FD50 is IsTitleWorld(game): mov rax, <ghost_title's hash>; cmp [rcx + 0x1E9C8], rax;
// sete al; ret. Its caller at +0x659EF9 loads the game object: lea rcx, [rip + ...]
// (+0x1ED1FD0). Both are checked; the global is read from the lea, not assumed.
constexpr uintptr_t kIsTitleAt = 0x50FD50;
constexpr uint8_t kIsTitleCode[] = {0x48, 0xB8, 0xEA, 0x0A, 0xD6, 0xA3, 0x19, 0xF5, 0x62, 0x03, 0x48,
                                    0x39, 0x81, 0xC8, 0xE9, 0x01, 0x00, 0x0F, 0x94, 0xC0, 0xC3};
constexpr uintptr_t kGameLeaAt = 0x659EF9;  // 48 8D 0D <rel32>, then call +0x50FD50
constexpr uintptr_t kWorldHash = 0x1E9C8;

// --- The probe (main_menu.txt "probe") ------------------------------------------------------
constexpr size_t kDump = 0x300;       // bytes logged and watched of each object
constexpr uintptr_t kParent = 0x38;   // the scene object's parent (+0x93B370 reads it)
constexpr int kChain = 8;             // parents followed
constexpr size_t kMaxWatched = 24;
constexpr uint64_t kWatchEveryMs = 100;
constexpr int kNoisyAfter = 4;        // a byte that changed this often is noise (animation)
constexpr int kWatchLineBudget = 800; // lines a launch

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

std::atomic<bool> g_on{false};      // main_menu.txt
std::atomic<bool> g_autoOn{false};  // auto_continue.txt
std::atomic<bool> g_ready{false};   // the hook is in (the checks passed)
bool g_installed = false;
safetyhook::MidHook g_hook;

std::atomic<uintptr_t> g_game{0};          // the game object (0: the title check is not there)
std::atomic<bool> g_worldTrusted{true};    // false once a title row came outside "the title"

std::atomic<uint64_t> g_lastMenu{0};      // the menu camera's last image
std::atomic<bool> g_gameplaySeen{false};  // the gameplay camera since this start

std::mutex g_mutex;  // all below
Settings g_settings = Defaults();
std::vector<std::string> g_seen;    // the keys of the labels laid out in this menu
std::vector<std::string> g_logged;  // "<key>|<action>" logged in this menu
std::deque<std::string> g_texts;    // the new texts given to the game: kept for good
AutoSettings g_auto;
AutoState g_autoState;

struct Watched {
    uintptr_t at = 0;
    std::string name;  // "Continue box", "Continue box's parent 1", ...
    uint8_t last[kDump] = {};
    uint8_t changes[kDump] = {};  // how often each byte changed (to kNoisyAfter)
};
std::deque<Watched> g_watched;      // the probe's objects
std::vector<uintptr_t> g_dumped;    // objects already dumped this launch
int g_watchLines = 0;
uint64_t g_lastWatch = 0;

const char* Keep(const std::string& text) {
    for (const std::string& t : g_texts) {
        if (t == text) return t.c_str();
    }
    g_texts.push_back(text);
    return g_texts.back().c_str();
}

// The title world is loaded (the game object's world hash), when the check is there.
bool TitleWorld(bool* known) {
    const uintptr_t game = g_game.load(std::memory_order_relaxed);
    uint64_t hash = 0;
    *known = game && g_worldTrusted.load(std::memory_order_relaxed) &&
             Copy(game + kWorldHash, &hash, sizeof(hash));
    return *known && hash == kTitleWorldHash;
}

// The menu camera now or a moment ago, or no gameplay yet since the start (the title's labels
// are laid out before its camera's first image): the first version's test, kept for when the
// title world cannot be read.
bool MenuUp(uint64_t now) {
    const uint64_t last = g_lastMenu.load(std::memory_order_relaxed);
    if (last && now - last < kMenuGapMs) return true;
    return !g_gameplaySeen.load(std::memory_order_relaxed);
}

// The rules act on the title only: the title world when it can be read (the pause menu and
// the game's other screens are never touched), else the menu camera as before.
bool OnTitle(uint64_t now) {
    bool known = false;
    const bool title = TitleWorld(&known);
    return known ? title : MenuUp(now);
}

std::string RvaText(uintptr_t p) {
    char buffer[48];
    const uintptr_t base = Base();
    if (p >= base && p < base + 0x4000000) {
        std::snprintf(buffer, sizeof(buffer), "+0x%llX", static_cast<unsigned long long>(p - base));
    } else {
        std::snprintf(buffer, sizeof(buffer), "%p", reinterpret_cast<void*>(p));
    }
    return buffer;
}

// One object's vtable and type id (read from its slot +0x20's code, never called).
std::string Describe(uintptr_t object) {
    uintptr_t vtable = 0, slot = 0;
    uint8_t code[6] = {};
    uint32_t type = 0;
    std::string out = "vtable ";
    if (!Copy(object, &vtable, sizeof(vtable))) return "unreadable";
    out += RvaText(vtable);
    if (Copy(vtable + 0x20, &slot, sizeof(slot)) && Copy(slot, code, sizeof(code)) &&
        TypeIdOf(code, &type)) {
        char buffer[32];
        std::snprintf(buffer, sizeof(buffer), ", type 0x%X", type);
        out += buffer;
    }
    return out;
}

// Logs kDump bytes of `object`, once a launch per object (g_mutex held).
void Dump(uintptr_t object, const std::string& name) {
    for (uintptr_t d : g_dumped) {
        if (d == object) return;
    }
    if (g_dumped.size() >= 64) return;
    g_dumped.push_back(object);
    uint8_t bytes[kDump];
    if (!Copy(object, bytes, kDump)) {
        Log("mainmenu: probe: %s %p not readable", name.c_str(), reinterpret_cast<void*>(object));
        return;
    }
    Log("mainmenu: probe: %s %p (%s), 0x%zX bytes:", name.c_str(), reinterpret_cast<void*>(object),
        Describe(object).c_str(), kDump);
    for (size_t i = 0; i < kDump; i += 32) {
        Log("mainmenu: probe:   +%03zX %s", i, Hex(bytes + i, 32).c_str());
    }
}

void Watch(uintptr_t object, const std::string& name) {
    for (const Watched& w : g_watched) {
        if (w.at == object) return;
    }
    if (g_watched.size() >= kMaxWatched) return;
    Watched w;
    w.at = object;
    w.name = name;
    if (!Copy(object, w.last, kDump)) return;
    g_watched.push_back(w);
}

// A title row laid out with "probe": the box, its parent chain (+0x38), the first two
// parents in full; all three watched while the title is up (g_mutex held).
void ProbeRow(uintptr_t box, const std::string& label, uint64_t tbid) {
    for (uintptr_t d : g_dumped) {
        if (d == box) return;  // once a box (a re-layout is not logged again)
    }
    const std::string name = "\"" + label + "\" box (text id " + [&] {
        char b[24];
        std::snprintf(b, sizeof(b), "0x%llX", static_cast<unsigned long long>(tbid));
        return std::string(b);
    }() + ")";
    Dump(box, name);
    Watch(box, name);
    uintptr_t p = box;
    std::string chain;
    for (int i = 1; i <= kChain; ++i) {
        uintptr_t parent = 0;
        if (!Copy(p + kParent, &parent, sizeof(parent)) || parent < 0x10000) break;
        char b[40];
        std::snprintf(b, sizeof(b), " -> [%d] %p ", i, reinterpret_cast<void*>(parent));
        chain += b;
        chain += "(" + Describe(parent) + ")";
        if (i <= 2) {
            const std::string pname = "\"" + label + "\" box's parent " + std::to_string(i);
            Dump(parent, pname);
            Watch(parent, pname);
        }
        p = parent;
    }
    Log("mainmenu: probe: \"%s\" box %p (%s) parents (+0x38):%s", label.c_str(),
        reinterpret_cast<void*>(box), Describe(box).c_str(), chain.empty() ? " none" : chain.c_str());
}

// Every kWatchEveryMs on the title: what changed in the watched objects (the cursor's field
// is what changes when the player moves up and down). Bytes that keep changing are noise.
void WatchTick(uint64_t now, bool title) {
    std::lock_guard lock(g_mutex);
    if (g_watched.empty()) return;
    if (!title) {
        Log("mainmenu: probe: the title is gone: %zu objects no longer watched", g_watched.size());
        g_watched.clear();
        return;
    }
    if (now - g_lastWatch < kWatchEveryMs) return;
    g_lastWatch = now;
    for (size_t k = 0; k < g_watched.size();) {
        Watched& w = g_watched[k];
        uint8_t bytes[kDump];
        if (!Copy(w.at, bytes, kDump)) {
            Log("mainmenu: probe: %s no longer readable", w.name.c_str());
            g_watched.erase(g_watched.begin() + static_cast<long long>(k));
            continue;
        }
        for (const Span& s : Changed(w.last, bytes, kDump, 3)) {
            bool quiet = true;
            for (size_t i = s.from; i < s.to; ++i) {
                if (w.last[i] != bytes[i] && w.changes[i] < 255) ++w.changes[i];
                quiet = quiet && w.changes[i] <= kNoisyAfter;
            }
            if (!quiet || g_watchLines >= kWatchLineBudget) continue;
            ++g_watchLines;
            const size_t n = s.to - s.from > 16 ? 16 : s.to - s.from;
            Log("mainmenu: probe: changed %s +%03zX..+%03zX: %s -> %s", w.name.c_str(), s.from,
                s.to, Hex(w.last + s.from, n).c_str(), Hex(bytes + s.from, n).c_str());
        }
        std::memcpy(w.last, bytes, kDump);
        ++k;
    }
}

// Presses the confirm once: the virtual pad's A in VR, else the key (flat), and only into the
// game's own window.
bool PressConfirm(ConfirmKey key, const char** how) {
    if (input::Active()) {
        input::PressA();
        *how = "the virtual pad's A";
        return true;
    }
    HWND window = GetForegroundWindow();
    DWORD process = 0;
    if (!window || !GetWindowThreadProcessId(window, &process) || process != GetCurrentProcessId()) {
        *how = "nothing: the game's window is not in front";
        return false;
    }
    const WORD scan = key == ConfirmKey::Enter ? 0x1C : key == ConfirmKey::Space ? 0x39 : 0x12;
    const WORD vk = key == ConfirmKey::Enter ? VK_RETURN : key == ConfirmKey::Space ? VK_SPACE : 'E';
    INPUT in[2] = {};
    for (INPUT& i : in) {
        i.type = INPUT_KEYBOARD;
        i.ki.wVk = vk;
        i.ki.wScan = scan;
    }
    in[1].ki.dwFlags = KEYEVENTF_KEYUP;
    // Down now, up a moment later (the game reads the key's state once a frame).
    SendInput(1, &in[0], sizeof(INPUT));
    static INPUT up;
    up = in[1];
    std::thread([] {
        Sleep(90);
        SendInput(1, &up, sizeof(INPUT));
    }).detach();
    *how = key == ConfirmKey::Enter ? "the Enter key" : key == ConfirmKey::Space ? "the Space key" : "the E key";
    return true;
}

void AutoTick(uint64_t now, bool title) {
    if (!g_autoOn.load(std::memory_order_relaxed)) return;
    LASTINPUTINFO info{sizeof(info), 0};
    uint64_t lastInput = 0;
    if (GetLastInputInfo(&info)) {
        // GetTickCount's 32 bits, against GetTickCount64 (the same clock).
        const uint32_t ago = static_cast<uint32_t>(now) - info.dwTime;
        lastInput = ago < now ? now - ago : 0;
    }
    std::lock_guard lock(g_mutex);
    if (g_autoState.finished) return;
    const int before = g_autoState.pressed;
    const AutoStep step = AutoNext(g_auto, &g_autoState, now, title,
                                   g_gameplaySeen.load(std::memory_order_relaxed), lastInput);
    if (step == AutoStep::Done) {
        Log("mainmenu: auto-continue: done (%s; %d press%s)", g_autoState.why, g_autoState.pressed,
            g_autoState.pressed == 1 ? "" : "es");
    } else if (step == AutoStep::Press) {
        const char* how = "";
        const bool sent = PressConfirm(g_auto.key, &how);
        if (!sent) g_autoState.pressed = before;  // not a try: again when the window is in front
        Log("mainmenu: auto-continue: Continue on the title for %.1f s: confirm %s (try %d of %d)",
            (now - g_autoState.continueAt) / 1000.0, how, g_autoState.pressed, g_auto.presses);
    }
}

void OnLayout(safetyhook::Context& ctx) {
    const bool rules = g_on.load(std::memory_order_relaxed);
    const bool autoOn = g_autoOn.load(std::memory_order_relaxed);
    if (!rules && !autoOn) return;
    const uint64_t now = GetTickCount64();
    const uintptr_t box = static_cast<uintptr_t>(ctx.rdi);
    uint64_t tbid = ~0ull;
    Copy(box + kBoxTbid, &tbid, sizeof(tbid));
    bool known = false;
    const bool titleWorld = TitleWorld(&known);
    if (known && !titleWorld && IsTitleOnlyRow(tbid) && !g_gameplaySeen.load(std::memory_order_relaxed)) {
        // A title row outside the title world, before any gameplay: the world check is wrong
        // for this build; the menu camera decides from here on.
        g_worldTrusted.store(false, std::memory_order_relaxed);
        Log("mainmenu: a title row (text id 0x%llX) outside the title world: the world check is "
            "not used from here on (the menu camera instead)",
            static_cast<unsigned long long>(tbid));
    }
    if (!OnTitle(now)) return;
    std::string label;
    if (!ReadLabel(static_cast<uintptr_t>(ctx.r8), &label) || Key(label).empty()) return;
    std::lock_guard lock(g_mutex);
    if (autoOn && !g_autoState.continueAt && !g_autoState.finished &&
        (tbid == kTbidContinue || Key(label) == "CONTINUE")) {
        g_autoState.continueAt = now;
        Log("mainmenu: auto-continue: the title shows Continue (a save): confirming it in %.1f s "
            "unless the player uses the keyboard or mouse first",
            g_auto.delayMs / 1000.0);
    }
    if (rules && g_settings.probe && IsTitleRow(tbid)) ProbeRow(box, label, tbid);
    if (!rules) return;
    const Decision d = Decide(g_settings, label, g_seen);
    const std::string key = Key(label);
    bool seen = false;
    for (const std::string& k : g_seen) seen = seen || k == key;
    if (!seen && g_seen.size() < 256) g_seen.push_back(key);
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
    if (d.action == Action::Rename) {
        Log("mainmenu: label \"%s\" (text id 0x%llX, box %p) renamed \"%s\" (%s)", label.c_str(),
            static_cast<unsigned long long>(tbid), reinterpret_cast<void*>(box), d.to.c_str(), d.why);
    } else if (d.action == Action::Small) {
        Log("mainmenu: label \"%s\" (text id 0x%llX, box %p) made small: font x%.2f (%s)",
            label.c_str(), static_cast<unsigned long long>(tbid), reinterpret_cast<void*>(box),
            d.scale, d.why);
    } else {
        Log("mainmenu: label \"%s\" (text id 0x%llX, box %p) %s (%s)", label.c_str(),
            static_cast<unsigned long long>(tbid), reinterpret_cast<void*>(box),
            ActionText(d.action), d.why);
    }
}

void Install() {
    g_installed = true;
    // The title world check first (the hook reads it from its first call).
    int32_t rel = 0;
    uint8_t lea[3] = {};
    const bool isTitle = Same(kIsTitleAt, kIsTitleCode, sizeof(kIsTitleCode));
    const bool leaOk = Copy(Base() + kGameLeaAt, lea, sizeof(lea)) && lea[0] == 0x48 &&
                       lea[1] == 0x8D && lea[2] == 0x0D &&
                       Copy(Base() + kGameLeaAt + 3, &rel, sizeof(rel));
    uint8_t call = 0;
    int32_t callRel = 0;
    const bool callOk = Copy(Base() + kGameLeaAt + 7, &call, 1) && call == 0xE8 &&
                        Copy(Base() + kGameLeaAt + 8, &callRel, sizeof(callRel)) &&
                        kGameLeaAt + 12 + callRel == kIsTitleAt;
    if (isTitle && leaOk && callOk) {
        g_game.store(Base() + kGameLeaAt + 7 + rel, std::memory_order_relaxed);
        Log("mainmenu: the title world check is there (game object %s, world hash +0x%X)",
            RvaText(g_game.load(std::memory_order_relaxed)).c_str(), static_cast<unsigned>(kWorldHash));
    } else {
        Log("mainmenu: the title world check is NOT there (IsTitleWorld +0x%X %s, its caller +0x%X "
            "%s): the menu camera decides what the title is",
            static_cast<unsigned>(kIsTitleAt), isTitle ? "matches" : "DIFFERS",
            static_cast<unsigned>(kGameLeaAt), leaOk && callOk ? "matches" : "DIFFERS");
    }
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

std::string ReadFile(const std::wstring& path, bool* there) {
    std::ifstream file(path);
    *there = static_cast<bool>(file);
    return *there ? std::string(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>())
                  : std::string();
}

}  // namespace

void NoteImage(bool gameplay, bool menu) {
    const uint64_t now = GetTickCount64();
    if (gameplay) g_gameplaySeen.store(true, std::memory_order_relaxed);
    if (g_ready.load(std::memory_order_relaxed)) {
        const bool title = OnTitle(now) && !g_gameplaySeen.load(std::memory_order_relaxed);
        if (g_on.load(std::memory_order_relaxed)) WatchTick(now, OnTitle(now));
        AutoTick(now, title);
    }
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
    bool on = false;
    const std::string text = ReadFile(dir + L"main_menu.txt", &on);
    static std::string lastText = "?";
    if (on && text != lastText) {
        int bad = 0;
        Settings s = Parse(text, &bad);
        Log("mainmenu: rules (main_menu.txt): %zu, labels logged %s%s; %d lines not understood",
            s.rules.size(), s.log ? "all" : "only the changed ones",
            s.probe ? ", probe on (the title rows' memory)" : "", bad);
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

    bool autoOn = false;
    const std::string autoText = ReadFile(dir + L"auto_continue.txt", &autoOn);
    static std::string lastAuto = "?";
    if (autoOn && autoText != lastAuto) {
        int bad = 0;
        const AutoSettings a = ParseAuto(autoText, &bad);
        Log("mainmenu: auto-continue (auto_continue.txt): %.1f s after Continue shows, up to %d "
            "tr%s %.1f s apart, %s in flat (the pad's A in VR); %d lines not understood",
            a.delayMs / 1000.0, a.presses, a.presses == 1 ? "y" : "ies", a.gapMs / 1000.0,
            KeyText(a.key), bad);
        std::lock_guard lock(g_mutex);
        g_auto = a;
    }
    lastAuto = autoOn ? autoText : "?";

    if ((on || autoOn) && !g_installed) Install();
    if (on != g_on.load(std::memory_order_relaxed)) {
        g_on.store(on, std::memory_order_relaxed);
        Log("mainmenu: %s", on ? (g_ready.load(std::memory_order_relaxed)
                                      ? "ON (main_menu.txt): the title menu's labels, by its rules"
                                      : "ON (main_menu.txt) but NOT available: nothing is changed")
                               : "off: the menu's labels are the game's again from their next "
                                 "layout");
    }
    if (autoOn != g_autoOn.load(std::memory_order_relaxed)) {
        g_autoOn.store(autoOn, std::memory_order_relaxed);
        Log("mainmenu: auto-continue %s", autoOn ? (g_ready.load(std::memory_order_relaxed)
                                                        ? "ON (auto_continue.txt): once this launch"
                                                        : "ON but NOT available: nothing is pressed")
                                                 : "off");
    }
}

}  // namespace tsv::mainmenu
