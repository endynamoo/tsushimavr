#include "game/GameMenuGame.h"

#include <windows.h>

#include <atomic>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <mutex>
#include <string>
#include <vector>

#include "common/Log.h"
#include "core/SwitchFiles.h"
#include "game/GameMenu.h"
#include "game/ItemBanner.h"
#include "game/ItemBannerGame.h"
#include "game/Progression.h"
#include "game/SkillTreeGame.h"
#include "game/ProgressionXpGame.h"
#include "xr/FlatUi.h"
#include "xr/ViGEmGamepad.h"

namespace tsv::gamemenu {
namespace {

// [static, build v1053.9.1110.1020; docs/GAME-MENU.md 1]
constexpr uintptr_t kUiMaps = 0x348F7F8;       // 88 pointers, one per screen (REGISTER_UI)
constexpr uintptr_t kUiMapGetter = 0x99A600;   // cmp edx, 57h; ja; movsxd rax, edx; lea rcx, [maps]
constexpr uint8_t kUiMapGetterBytes[] = {0x83, 0xFA, 0x57, 0x77, 0x0F, 0x48,
                                         0x63, 0xC2, 0x48, 0x8D, 0x0D};
constexpr uintptr_t kShow = 0x6F7D80;          // CUi Show: cmp byte [rcx+75Eh], 0 ...
constexpr uint8_t kShowBytes[] = {0x40, 0x53, 0x48, 0x83, 0xEC, 0x30, 0x80,
                                  0xB9, 0x5E, 0x07, 0x00, 0x00, 0x00};
// CMenu SetActive +0x7D7D10 from +0x7D7D31: mov rdi, rcx; cmp [rcx+810h], dl; je; ...;
// mov [rcx+810h], dl; test dl, dl; je; cmp byte [rcx+7FBh], 0.
constexpr uintptr_t kSetActiveAt = 0x7D7D31;
constexpr uint8_t kSetActiveBytes[] = {
    0x48, 0x8B, 0xF9, 0x38, 0x91, 0x10, 0x08, 0x00, 0x00, 0x0F, 0x84, 0xA8, 0x02, 0x00, 0x00,
    0x49, 0x89, 0x5B, 0x10, 0x49, 0x89, 0x73, 0x18, 0x88, 0x91, 0x10, 0x08, 0x00, 0x00, 0x84,
    0xD2, 0x0F, 0x84, 0x87, 0x01, 0x00, 0x00, 0x80, 0xB9, 0xFB, 0x07, 0x00, 0x00};
// Pause(game, reasons) +0x59B390: inc dword [rbx+80F24h] at +0x59B46B; reason 4 at +0x59B4CF.
constexpr uintptr_t kPauseAllAt = 0x59B46B;
constexpr uint8_t kPauseAllBytes[] = {0xFF, 0x83, 0x24, 0x0F, 0x08, 0x00};
constexpr uintptr_t kPause4At = 0x59B4CF;
constexpr uint8_t kPause4Bytes[] = {0x40, 0xF6, 0xC6, 0x04, 0x48, 0x8B, 0xB4, 0x24, 0x80, 0x00,
                                    0x00, 0x00, 0x74, 0x06, 0xFF, 0x83, 0x40, 0x0F, 0x08, 0x00};
// GetText +0x4F1EF0 at +0x4F1F7A: mov rdx, rdi; lea rcx, [+0x149BE08]; call +0x4F1C50 (the
// lookup: each package's sorted {id, text} rows, a signed compare, +0x4F1AC0).
constexpr uintptr_t kGetTextAt = 0x4F1F7A;
constexpr uint8_t kGetTextBytes[] = {0x48, 0x8B, 0xD7, 0x48, 0x8D, 0x0D, 0x84, 0x9E,
                                     0xFA, 0x00, 0xE8, 0xC7, 0xFC, 0xFF, 0xFF};
constexpr uintptr_t kLookupAt = 0x4F1C64;
constexpr uint8_t kLookupBytes[] = {0x48, 0x8B, 0xF2, 0x48, 0x83, 0xFA, 0xFF, 0x74, 0x5C, 0x48,
                                    0x8B, 0x19, 0x48, 0x63, 0x41, 0x08, 0x48, 0x8D, 0x3C, 0xC3};
constexpr uintptr_t kTextDict = 0x149BE08;     // {packages, count}; a package +0x18 rows, +0x20 count
constexpr uintptr_t kScreenNameTable = 0x17BB800;  // 88 pointers to the names

constexpr uintptr_t kGame = 0x1ED1FD0;  // the game object (SetActive's lea, MainMenuGame.cpp)
constexpr uintptr_t kPausesAll = 0x80F24, kPauses1 = 0x80F38, kPauses2 = 0x80F3C,
                    kPauses4 = 0x80F40;

constexpr uintptr_t kMenuVtable = 0x11502A8;     // CMenu (its constructor +0x7D6750)
constexpr uintptr_t kUiVtable = 0x1142260;       // CUi (+0x6DF580)
constexpr uintptr_t kTextBoxVtable = 0x121E728;  // CTextBox (+0x97A5D0)

// The game's own Hide (+0x6F9220, its TRIGGER_UI's opposite; CameraProbe.cpp hides the reticles
// with it) and a menu's SetActive (+0x7D7D10, checked by CodeReady at +0x7D7D31): the
// progression cards' close (Progression.h).
constexpr uintptr_t kHide = 0x6F9220;
constexpr uint8_t kHideBytes[] = {0x40, 0x57, 0x48, 0x83, 0xEC, 0x30, 0x80,
                                  0xB9, 0x5E, 0x07, 0x00, 0x00, 0x00};
constexpr uintptr_t kSetActive = 0x7D7D10;
using HideFn = void(__fastcall*)(uintptr_t ui);
using SetActiveFn = void(__fastcall*)(uintptr_t menu, bool on);

// A CUi's fields.
constexpr uintptr_t kShown = 0x75E, kActive = 0x75F;
// A CMenu's.
constexpr uintptr_t kJoystick = 0x7F8, kRemoveActions = 0x7FA, kOptionsMenu = 0x7FB,
                    kPauseKind = 0x7FC, kInput = 0x800, kMenuActive = 0x810;
// Any node: parent, next and previous sibling [live, bout 190]. The first child's offset is
// found at run time (FindChildOffset): a pointer whose +0x38 is the node itself.
constexpr uintptr_t kParent = 0x38, kNext = 0x40, kPrev = 0x48;
// A text box's: text id (-1: its own string), own string, colour; its local place.
constexpr uintptr_t kTextId = 0x1B8, kOwnText = 0x1C0, kColour = 0x1FC, kLocalX = 0x120,
                    kLocalY = 0x124;

uintptr_t Base() { return reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr)); }

// The only place memory is touched; no C++ objects here (__try).
bool Rd(uintptr_t address, void* out, size_t size) {
    if (address < 0x10000) return false;
    __try {
        std::memcpy(out, reinterpret_cast<const void*>(address), size);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

template <typename T>
bool R(uintptr_t address, T* out) {
    return Rd(address, out, sizeof(T));
}

uintptr_t P(uintptr_t address) {
    uintptr_t v = 0;
    return R(address, &v) && v >= 0x10000 && (v & 7) == 0 ? v : 0;
}

// A pointer to a string (any alignment).
uintptr_t PS(uintptr_t address) {
    uintptr_t v = 0;
    return R(address, &v) && v >= 0x10000 ? v : 0;
}

bool Same(uintptr_t address, const uint8_t* bytes, size_t size) {
    uint8_t buffer[64] = {};
    return size <= sizeof(buffer) && Rd(address, buffer, size) &&
           std::memcmp(buffer, bytes, size) == 0;
}

// A NUL-terminated string at `address`, up to `most` bytes.
std::string Str(uintptr_t address, size_t most = 160) {
    std::string out;
    char chunk[16];
    while (address && out.size() < most) {
        if (!Rd(address, chunk, sizeof(chunk))) {
            // Near the end of a page: byte by byte.
            char c = 0;
            while (out.size() < most && Rd(address, &c, 1) && c) {
                out += c;
                ++address;
            }
            return out;
        }
        for (char c : chunk) {
            if (!c) return out;
            out += c;
        }
        address += sizeof(chunk);
    }
    return out;
}

std::mutex g_settingsMutex;
Settings g_settings;
std::wstring g_dir;
FailHold g_failHold;                  // the fail screen (GameMenu.h FailHold), the game's thread
std::atomic<bool> g_failUp{false};
std::atomic<bool> g_on{false};
std::atomic<bool> g_menuRead{false};  // the menu screens were read (this build's table)
std::atomic<int> g_menuUp{0};         // how many menu screens are up
std::atomic<int> g_menuFirst{-1};     // the first of them, for the log
std::atomic<int> g_modalFirst{-1};    // the first modal screen up (flat_ui.txt), -1 none
std::atomic<int> g_menuFocus{-1};     // the focused menu screen (FocusScreen), -1 none
std::atomic<uint64_t> g_menuMask[2]{};  // each menu screen up (ScreenUp): bit id, ids 0..127

int g_code = -1;      // -1 not checked, 0 not this build's, 1 ready (the game's thread)
bool g_textOk = false;
uintptr_t g_childOffset = 0;  // 0: not found yet
int g_childTries = 0;

bool CodeReady() {
    if (g_code >= 0) return g_code == 1;
    const uintptr_t b = Base();
    bool names = true;
    for (int i = 0; i < kScreenCount && names; ++i) {
        names = Str(PS(b + kScreenNameTable + i * 8), 64) == kScreenNames[i];
    }
    const bool same = names && Same(b + kUiMapGetter, kUiMapGetterBytes, sizeof(kUiMapGetterBytes)) &&
                      Same(b + kShow, kShowBytes, sizeof(kShowBytes)) &&
                      Same(b + kSetActiveAt, kSetActiveBytes, sizeof(kSetActiveBytes)) &&
                      Same(b + kPauseAllAt, kPauseAllBytes, sizeof(kPauseAllBytes)) &&
                      Same(b + kPause4At, kPause4Bytes, sizeof(kPause4Bytes));
    g_textOk = Same(b + kGetTextAt, kGetTextBytes, sizeof(kGetTextBytes)) &&
               Same(b + kLookupAt, kLookupBytes, sizeof(kLookupBytes));
    g_code = same ? 1 : 0;
    Log(same ? "game menu: probe: the game's 88 screens (+0x%X), their menus and the pause counts "
               "found; the language lookup %s"
             : "game menu: probe: NOT this build's screen table or menu code (+0x%X; %s): the probe "
               "does nothing",
        static_cast<unsigned>(kUiMaps), g_textOk ? "found" : "NOT found (ids only)");
    return same;
}

// The text of a text id from the loaded language packages (as +0x4F1C50 finds it; the PC
// remap of +0x4F1EF0 is not applied). Empty when not found.
std::string LookupText(uint64_t id) {
    if (!g_textOk || id == ~0ull) return {};
    const uintptr_t dict = Base() + kTextDict;
    const uintptr_t packages = P(dict);
    int32_t count = 0;
    if (!packages || !R(dict + 8, &count) || count <= 0 || count > 64) return {};
    const int64_t key = static_cast<int64_t>(id);
    for (int i = 0; i < count; ++i) {
        const uintptr_t package = P(packages + i * 8);
        if (!package) continue;
        const uintptr_t rows = P(package + 0x18);
        int32_t n = 0;
        if (!rows || !R(package + 0x20, &n) || n <= 0 || n > 4000000) continue;
        int lo = 0, hi = n - 1;
        while (lo <= hi) {
            const int mid = lo + (hi - lo) / 2;
            int64_t at = 0;
            if (!R(rows + static_cast<uintptr_t>(mid) * 16, &at)) break;
            if (at == key) return Str(PS(rows + static_cast<uintptr_t>(mid) * 16 + 8));
            if (at < key) {
                lo = mid + 1;
            } else {
                hi = mid - 1;
            }
        }
    }
    return {};
}

std::string BoxText(uintptr_t box, uint64_t id, bool lookup) {
    if (id != ~0ull) {
        std::string t = lookup ? LookupText(id) : std::string();
        return t.empty() ? std::string() : Clean(t);
    }
    const uintptr_t own = PS(box + kOwnText);  // refcounted: count at +0, UTF-8 from +4
    return own ? Clean(Str(own + 4)) : std::string();
}

std::string Rva(uintptr_t v) {
    char buffer[40];
    const uintptr_t b = Base();
    if (v >= b && v < b + 0x4000000) {
        std::snprintf(buffer, sizeof(buffer), "+0x%llX", static_cast<unsigned long long>(v - b));
    } else {
        std::snprintf(buffer, sizeof(buffer), "%016llX", static_cast<unsigned long long>(v));
    }
    return buffer;
}

uintptr_t VtableOf(uintptr_t node) {
    uintptr_t v = 0;
    return R(node, &v) ? v : 0;
}

// The first child's offset: a pointer in the node whose own +0x38 (parent) is the node. Tried
// on each shown screen until found; the result is logged once.
void FindChildOffset(uintptr_t root) {
    if (g_childOffset || g_childTries > 200) return;
    ++g_childTries;
    for (uintptr_t off = 0x08; off <= 0x130; off += 8) {
        if (off == kParent || off == kNext || off == kPrev) continue;
        const uintptr_t c = P(root + off);
        if (c && c != root && P(c + kParent) == root) {
            g_childOffset = off;
            Log("game menu: probe: a node's first child is at +0x%llX (found on %s, vtable %s)",
                static_cast<unsigned long long>(off), Rva(root).c_str(), Rva(VtableOf(root)).c_str());
            return;
        }
    }
    if (g_childTries == 200) {
        Log("game menu: probe: no child pointer found in a screen's first 0x130 bytes: the lit "
            "rows cannot be read (the screens and pauses still are)");
    }
}

struct Node {
    uintptr_t node;
    int depth;
};

// Every node under `root` (itself first), depth first, at most `most`. A child list is walked
// from its head: back along +0x48 from the first child pointer, then on along +0x40.
void Walk(uintptr_t root, int most, std::vector<Node>* out) {
    out->clear();
    if (!g_childOffset || !root) return;
    std::vector<Node> stack{{root, 0}};
    while (!stack.empty() && static_cast<int>(out->size()) < most) {
        const Node n = stack.back();
        stack.pop_back();
        out->push_back(n);
        if (n.depth >= 40) continue;
        uintptr_t c = P(n.node + g_childOffset);
        if (!c || P(c + kParent) != n.node) continue;
        for (int k = 0; k < most; ++k) {  // to the head
            const uintptr_t prev = P(c + kPrev);
            if (!prev || prev == c || P(prev + kParent) != n.node) break;
            c = prev;
        }
        std::vector<uintptr_t> kids;
        for (int k = 0; c && k < most; ++k) {
            kids.push_back(c);
            const uintptr_t next = P(c + kNext);
            if (!next || next == c || P(next + kParent) != n.node) break;
            c = next;
        }
        for (auto it = kids.rbegin(); it != kids.rend(); ++it) stack.push_back({*it, n.depth + 1});
    }
}

bool IsTextBox(uintptr_t node) { return VtableOf(node) == Base() + kTextBoxVtable; }

Box ReadBox(uintptr_t node) {
    Box b;
    b.box = node;
    b.parent = P(node + kParent);
    b.list = b.parent ? P(b.parent + kParent) : 0;
    R(node + kTextId, &b.textId);
    R(node + kColour, &b.colour);
    return b;
}

// A row's place in its list (0 the head) and the list's length, by its siblings.
void PlaceInList(uintptr_t row, int* index, int* count) {
    *index = 0;
    *count = 1;
    const uintptr_t list = P(row + kParent);
    uintptr_t c = row;
    for (int k = 0; k < 500; ++k) {
        const uintptr_t prev = P(c + kPrev);
        if (!prev || prev == c || P(prev + kParent) != list) break;
        ++*index;
        c = prev;
    }
    c = row;
    *count = *index + 1;
    for (int k = 0; k < 500; ++k) {
        const uintptr_t next = P(c + kNext);
        if (!next || next == c || P(next + kParent) != list) break;
        ++*count;
        c = next;
    }
}

Screen ReadScreen(int id) {
    Screen s;
    const uintptr_t object = P(Base() + kUiMaps + id * 8);
    if (!object) return s;
    s.present = true;
    s.object = object;
    uint8_t flags[2] = {};
    if (Rd(object + kShown, flags, 2)) {
        s.shown = flags[0] != 0;
        s.active = flags[1] != 0;
    }
    if (VtableOf(object) == Base() + kMenuVtable) {
        s.menu = true;
        uint8_t m[5] = {};
        if (Rd(object + kJoystick, m, sizeof(m))) {
            s.options = m[kOptionsMenu - kJoystick] != 0;
        }
        int32_t kind = -1;
        if (R(object + kPauseKind, &kind)) s.pauseKind = kind;
        s.input = P(object + kInput) != 0;
        uint8_t on = 0;
        if (R(object + kMenuActive, &on)) s.menuActive = on != 0;
    }
    return s;
}

Pauses ReadPauses() {
    Pauses p;
    const uintptr_t game = Base() + kGame;
    R(game + kPausesAll, &p.all);
    R(game + kPauses1, &p.reason1);
    R(game + kPauses2, &p.reason2);
    R(game + kPauses4, &p.reason4);
    return p;
}

// --- The game's thread -----------------------------------------------------------------

Screen g_screens[kScreenCount];
bool g_seen = false;
Pauses g_pauses;
FocusOrder g_focus;
std::string g_litKey[kScreenCount];
std::string g_tab[kScreenCount];
uint64_t g_lastRead = 0;
bool g_keyWas = false;
int g_dumps = 0;
int g_session = 0;
std::vector<Node> g_nodes;

bool KeyPressed() {
    const bool down = (GetAsyncKeyState(VK_F10) & 0x8000) != 0 &&
                      (GetAsyncKeyState(VK_CONTROL) & 0x8000) != 0;
    const bool edge = down && !g_keyWas;
    g_keyWas = down;
    if (!edge) return false;
    DWORD pid = 0;
    GetWindowThreadProcessId(GetForegroundWindow(), &pid);
    return pid == GetCurrentProcessId();
}

const char* Kind(uintptr_t vtable) {
    const uintptr_t b = Base();
    if (vtable == b + kMenuVtable) return "CMenu";
    if (vtable == b + kUiVtable) return "CUi";
    if (vtable == b + kTextBoxVtable) return "CTextBox";
    return "node";
}

std::string Hex(uint64_t v) {
    char buffer[24];
    std::snprintf(buffer, sizeof(buffer), "0x%llX", static_cast<unsigned long long>(v));
    return buffer;
}

std::string Ptr(uintptr_t v) {
    char buffer[24];
    std::snprintf(buffer, sizeof(buffer), "%016llX", static_cast<unsigned long long>(v));
    return buffer;
}

// The lit rows of one shown screen, logged when they change.
void ReadLit(int id, const Screen& s, const Settings& settings) {
    FindChildOffset(s.object);
    Walk(s.object, settings.nodes, &g_nodes);
    std::vector<Box> boxes;
    for (const Node& n : g_nodes) {
        if (IsTextBox(n.node)) boxes.push_back(ReadBox(n.node));
    }
    const std::vector<size_t> lit = Lit(boxes);
    std::string key;
    for (size_t i : lit) key += Ptr(boxes[i].box) + Hex(boxes[i].colour) + ";";
    const KnownLabel* tab = LitLabel(boxes, lit, "tabs");
    const KnownLabel* page = LitLabel(boxes, lit, "options");
    const KnownLabel* legends = LitLabel(boxes, lit, "legends");
    std::string tabText = std::string(tab ? tab->name : "-") + "/" + (page ? page->name : "-") +
                          "/" + (legends ? legends->name : "-");
    if (tabText != g_tab[id] && !(g_tab[id].empty() && tabText == "-/-/-")) {
        g_tab[id] = tabText;
        Log("game menu: %s (%d): tab %s, options page %s, legends tab %s (%zu text boxes, %zu "
            "nodes)",
            ScreenName(id), id, tab ? tab->name : "none lit", page ? page->name : "none lit",
            legends ? legends->name : "none lit", boxes.size(), g_nodes.size());
    }
    if (key == g_litKey[id]) return;
    g_litKey[id] = key;
    if (lit.empty()) {
        Log("game menu: %s (%d): no lit row (%zu text boxes)", ScreenName(id), id, boxes.size());
        return;
    }
    for (size_t i : lit) {
        const Box& b = boxes[i];
        int index = 0, count = 0;
        PlaceInList(b.parent, &index, &count);
        const std::string text = BoxText(b.box, b.textId, settings.text);
        // The row's other text boxes (its data: a count, a value, a description).
        std::string data;
        int shown = 0;
        for (const Box& o : boxes) {
            if (o.parent != b.parent || o.box == b.box || shown >= 6) continue;
            const std::string t = BoxText(o.box, o.textId, settings.text);
            if (t.empty()) continue;
            data += (shown++ ? " | " : "") + t;
        }
        Log("game menu: %s (%d): lit \"%s\" (text id %s, colour %08X, box %s, row %s %d of %d in "
            "list %s)%s%s",
            ScreenName(id), id, text.c_str(), b.textId == ~0ull ? "none" : Hex(b.textId).c_str(),
            b.colour, Ptr(b.box).c_str(), Ptr(b.parent).c_str(), index + 1, count,
            Ptr(b.list).c_str(), data.empty() ? "" : "; its row: ", data.c_str());
    }
}

void Dump(const Settings& settings, uint64_t now, const std::wstring& dir) {
    std::string out;
    char line[512];
    std::snprintf(line, sizeof(line), "# game_menu dump %d at %.1f s (Ctrl+F10; docs/GAME-MENU.md)\n",
                  g_dumps, now / 1000.0);
    out += line;
    out += "# " + Describe(ReadPauses()) + "\n# focus (newest active menu first):";
    for (int f : g_focus.Order()) out += std::string(" ") + ScreenName(f);
    out += "\n# child pointer at " + Hex(g_childOffset) + "\n\n## screens\n";
    for (int id = 0; id < kScreenCount; ++id) {
        const Screen s = ReadScreen(id);
        std::snprintf(line, sizeof(line), "%2d %-28s %s %s\n", id, ScreenName(id), Ptr(s.object).c_str(),
                      Describe(s).c_str());
        out += line;
    }
    for (int id = 0; id < kScreenCount; ++id) {
        const Screen s = ReadScreen(id);
        if (!s.present || !s.shown) continue;
        FindChildOffset(s.object);
        Walk(s.object, settings.nodes, &g_nodes);
        std::snprintf(line, sizeof(line), "\n## %d %s (%zu nodes)\n", id, ScreenName(id), g_nodes.size());
        out += line;
        for (const Node& n : g_nodes) {
            const uintptr_t vt = VtableOf(n.node);
            std::string row = std::string(static_cast<size_t>(n.depth) * 2, ' ') + Ptr(n.node) + " " +
                              Kind(vt) + " " + Rva(vt);
            if (vt == Base() + kUiVtable || vt == Base() + kMenuVtable) {
                uint8_t f[2] = {};
                Rd(n.node + kShown, f, 2);
                row += f[0] ? " shown" : " hidden";
                if (f[1]) row += " active";
            }
            float xy[2] = {};
            if (Rd(n.node + kLocalX, xy, sizeof(xy))) {
                std::snprintf(line, sizeof(line), " at (%.0f, %.0f)", xy[0], xy[1]);
                row += line;
            }
            if (vt == Base() + kTextBoxVtable) {
                const Box b = ReadBox(n.node);
                row += " text id " + (b.textId == ~0ull ? std::string("none") : Hex(b.textId));
                std::snprintf(line, sizeof(line), " colour %08X", b.colour);
                row += line;
                row += " \"" + BoxText(n.node, b.textId, settings.text) + "\"";
            }
            out += row + "\n";
        }
    }
    if (!g_session) {
        g_session = 1;
        while (g_session < 100000 &&
               GetFileAttributesW((dir + L"game_menu_dump_" + std::to_wstring(g_session) + L".log").c_str()) !=
                   INVALID_FILE_ATTRIBUTES) {
            ++g_session;
        }
    }
    std::ofstream file(dir + L"game_menu_dump_" + std::to_wstring(g_session) + L".log",
                       std::ios::binary | std::ios::app);
    file << out << "\n";
    Log("game menu: dump %d written to game_menu_dump_%d.log (%zu bytes)", g_dumps, g_session, out.size());
}

// --- The flat game's progression cards (progression.txt, Progression.h) -----------------------

std::atomic<int> g_progressionMode{static_cast<int>(progression::Mode::StampOut)};
progression::Watch g_cards;  // the game's thread only
int g_cardsClosed = 0;

bool CallHide(uintptr_t ui) {
    __try {
        reinterpret_cast<HideFn>(Base() + kHide)(ui);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool CallSetActiveOff(uintptr_t menu) {
    __try {
        reinterpret_cast<SetActiveFn>(Base() + kSetActive)(menu, false);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

void WatchCards(uint64_t now) {
    static int hideOk = -1;
    if (hideOk < 0) {
        hideOk = Same(Base() + kHide, kHideBytes, sizeof(kHideBytes)) ? 1 : 0;
        if (!hideOk) {
            Log("progression: NOT this build's Hide (+0x%X): the cards are confirmed with A only",
                static_cast<unsigned>(kHide));
        }
    }
    const auto mode = static_cast<progression::Mode>(g_progressionMode.load(std::memory_order_relaxed));
    Screen screens[kScreenCount];
    for (int id = 0; id < kScreenCount; ++id) {
        if (progression::IsCardScreen(id) || id == progression::kHeroUpgrades ||
            id == progression::kGameMenu) {
            screens[id] = ReadScreen(id);
        }
    }
    // item_banner.txt on: a new item's or tool's card goes at once, no A, and a banner says so.
    const bool quick = mode == progression::Mode::StampOut && itembanner::On();
    const progression::Decision d = g_cards.Update(screens, kScreenCount, now, mode, quick);
    if (d.seen >= 0) {
        Log("progression: the game put up a card: screen %d %s (%s)%s", d.seen, ScreenName(d.seen),
            Describe(screens[d.seen]).c_str(),
            quick && progression::QuickCard(d.seen)
                ? ": closed at once, no A, no pause (item_banner.txt on: a banner instead)"
            : g_cards.Closing(d.seen)
                ? ": closed at once, no A (it does not pause: a reward card waits for nobody; the "
                  "headset keeps the player's view, no floating screen)"
            : mode == progression::Mode::StampOut
                ? (progression::Pausing(screens[d.seen]) && d.seen != progression::kHeroUpgrades
                       ? ": A pressed for it, then closed (progression.txt off)"
                       : ": closed (progression.txt off)")
                : mode == progression::Mode::Game ? ": the game's (progression.txt on; the floating "
                                                    "screen and the player's buttons)"
                                                  : ": logged only (progression.txt probe)");
        if (quick) itembanner::NoteScreen(d.seen);  // 83 and 85 only: "Got: new item" / "new tool"
        // A reward card: a find's Tama, unless it is a fight's own reward (SkillTree.h CardIsFind).
        if (itembanner::IsItemScreen(d.seen)) skills::EarnCard(ScreenName(d.seen));
    }
    if (d.gone >= 0) {
        Log("progression: screen %d %s gone after %.1f s", d.gone, ScreenName(d.gone),
            d.goneAfter / 1000.0);
    }
    if (d.tapFor >= 0) {
        input::PressA(input::PressWho::GameMenu);
        Log("progression: A pressed for screen %d %s (%d of %d)", d.tapFor, ScreenName(d.tapFor),
            d.tapNumber, progression::kMostTaps);
    }
    if (d.hide >= 0) {
        const bool ok = hideOk == 1 && CallHide(screens[d.hide].object);
        if (ok) ++g_cardsClosed;
        Log("progression: screen %d %s still up: the game's Hide %s (try %d of %d; %d closed so far)",
            d.hide, ScreenName(d.hide), ok ? "called" : "NOT called (not this build's, or failed)",
            d.closeNumber, progression::kMostCloses, g_cardsClosed);
    }
    if (d.deactivate >= 0) {
        const bool ok = CallSetActiveOff(screens[d.deactivate].object);
        Log("progression: screen %d %s hidden but its menu still active: its SetActive(0) %s (the "
            "game's unpause; try %d of %d)",
            d.deactivate, ScreenName(d.deactivate), ok ? "called" : "FAILED (an exception)",
            d.closeNumber, progression::kMostCloses);
    }
    if (d.givenUp >= 0) {
        Log("progression: screen %d %s would not close: left to the player (it counts as a game "
            "menu: the floating screen, the player's buttons to the game)",
            d.givenUp, ScreenName(d.givenUp));
    }
}

// --- The stuck HUD notice (GameMenu.h StuckNoticeText, NoticeTarget) ----------------------------
//
// The owner (2026-12-10): "The banner is still in the way." Every kNoticeScanMs the shown non-menu
// screens' trees are looked through for the notice's text; its widget is hidden with the game's
// Hide (a CUi: +0x75E cleared, faded out). Between looks the widget found is hidden again at once
// if the game shows it again (checked by its vtable, its parent and its screen, so a freed node
// is never called). No widget of its own: the notice's text boxes are faded (their colour's alpha
// 0) so at least the words go. Nothing while a game menu is up.
constexpr uint64_t kNoticeScanMs = 1000;
constexpr int kNoticeWalk = 3000;  // the most nodes walked under one screen

struct NoticeFound {
    int screen = -1;
    uintptr_t screenObject = 0;
    uintptr_t node = 0;  // the widget hidden (0: none, the text faded)
    uintptr_t vtable = 0;
    uintptr_t parent = 0;
};
NoticeFound g_notice;
uint64_t g_noticeScan = 0;
uint64_t g_noticeFirst = 0;  // the first look (the "looked through" line a minute later)
int g_noticeHides = 0;    // the game's Hide called for it
int g_noticeFades = 0;    // its text faded
bool g_noticeLogged = false;
bool g_noticeScanLogged = false;
std::vector<Node> g_noticeNodes;
std::vector<NoticeNode> g_noticeTree;

bool WriteColour(uintptr_t box, uint32_t colour) {
    __try {
        *reinterpret_cast<volatile uint32_t*>(box + kColour) = colour;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool NodeShown(uintptr_t node) {
    uint8_t shown = 0;
    return R(node + kShown, &shown) && shown != 0;
}

// The widget found last time, if it is still that node in that screen.
bool NoticeStillThere() {
    if (!g_notice.node) return false;
    const Screen s = ReadScreen(g_notice.screen);
    if (!s.present || s.object != g_notice.screenObject) return false;
    if (g_notice.node == g_notice.screenObject) return VtableOf(g_notice.node) == g_notice.vtable;
    return VtableOf(g_notice.node) == g_notice.vtable && P(g_notice.node + kParent) == g_notice.parent;
}

void HideNotice(uint64_t now, bool hideOk) {
    if (g_menuUp.load(std::memory_order_relaxed) > 0) return;
    // Between looks: the widget found, hidden again as soon as the game shows it.
    if (g_notice.node && NoticeStillThere() && NodeShown(g_notice.node) && hideOk &&
        CallHide(g_notice.node)) {
        ++g_noticeHides;
    }
    if (g_noticeScan && now - g_noticeScan < kNoticeScanMs) return;
    g_noticeScan = now;
    if (!g_noticeFirst) g_noticeFirst = now;
    const uintptr_t b = Base();
    int screens = 0, boxes = 0;
    for (int id = 0; id < kScreenCount; ++id) {
        const Screen s = ReadScreen(id);
        // The screen hidden last time is still looked through (hidden itself, when the notice
        // was all of it), so it is known whether the notice is still in it.
        const bool lastOne = id == g_notice.screen && s.present && !s.menu;
        if (!NoticeScreen(id, s) && !lastOne) continue;
        FindChildOffset(s.object);
        if (!g_childOffset) return;
        ++screens;
        Walk(s.object, kNoticeWalk, &g_noticeNodes);
        g_noticeTree.clear();
        std::vector<std::string> texts;
        int match = -1;
        for (size_t k = 0; k < g_noticeNodes.size(); ++k) {
            const uintptr_t node = g_noticeNodes[k].node;
            const uintptr_t vt = VtableOf(node);
            NoticeNode n;
            n.depth = g_noticeNodes[k].depth;
            n.ui = k == 0 || vt == b + kUiVtable || vt == b + kMenuVtable;
            n.box = vt == b + kTextBoxVtable;
            std::string text;
            if (n.box) {
                ++boxes;
                uint64_t textId = ~0ull;
                R(node + kTextId, &textId);
                text = BoxText(node, textId, true);
                n.text = !text.empty();
                n.notice = StuckNoticeText(text);
                if (n.notice && match < 0) match = static_cast<int>(k);
            }
            texts.push_back(text);
            g_noticeTree.push_back(n);
        }
        if (match < 0) continue;
        const int target = NoticeTarget(g_noticeTree, match);
        if (target >= 0) {
            const uintptr_t node = g_noticeNodes[target].node;
            g_notice.screen = id;
            g_notice.screenObject = s.object;
            g_notice.node = node;
            g_notice.vtable = VtableOf(node);
            g_notice.parent = P(node + kParent);
            const bool shown = NodeShown(node);
            const bool hid = shown && hideOk && CallHide(node);
            if (hid) ++g_noticeHides;
            if (!g_noticeLogged) {
                g_noticeLogged = true;
                int nodes = 0;
                std::string words;
                for (int k = target; k < static_cast<int>(g_noticeTree.size()) &&
                                     (k == target || g_noticeTree[k].depth > g_noticeTree[target].depth);
                     ++k) {
                    ++nodes;
                    if (!texts[k].empty()) words += (words.empty() ? "\"" : " | \"") + texts[k] + "\"";
                }
                Log("hud notice: the game's stuck notice (%s) found on screen %d %s: its widget %s "
                    "(vtable %s, depth %d, %d nodes) %s with the game's Hide; hidden again whenever "
                    "the game shows it (keep_notice in game_menu.txt keeps it)",
                    words.c_str(), id, ScreenName(id), Ptr(node).c_str(),
                    Rva(g_notice.vtable).c_str(), g_noticeTree[target].depth, nodes,
                    hid ? "hidden" : shown ? "NOT hidden (Hide not this build's, or failed)"
                                           : "already hidden");
            }
        } else {
            // No widget of its own: fade the notice's words (every text box with its text).
            g_notice = NoticeFound{};
            int faded = 0;
            for (size_t k = 0; k < g_noticeTree.size(); ++k) {
                if (!g_noticeTree[k].notice) continue;
                uint32_t colour = 0;
                if (R(g_noticeNodes[k].node + kColour, &colour) && (colour & 0xFF000000u) &&
                    WriteColour(g_noticeNodes[k].node, colour & 0x00FFFFFFu)) {
                    ++faded;
                }
            }
            g_noticeFades += faded;
            if (!g_noticeLogged) {
                g_noticeLogged = true;
                Log("hud notice: the game's stuck notice (\"%s\") found on screen %d %s, but no "
                    "widget of its own under %d nodes / %d texts: its words faded (%d text boxes; "
                    "the card behind stays; keep_notice in game_menu.txt keeps it)",
                    texts[match].c_str(), id, ScreenName(id), kNoticeNodes, kNoticeOtherTexts, faded);
            }
        }
        return;
    }
    // Not found anywhere: nothing is hidden between looks (a later notice on that widget shows).
    g_notice = NoticeFound{};
    if (!g_noticeScanLogged && screens > 0 && now - g_noticeFirst > 60000) {
        // Once, for the next session's reading: what was looked through.
        g_noticeScanLogged = true;
        Log("hud notice: looked through %d shown HUD screens (%d text boxes): no stuck notice%s",
            screens, boxes, g_noticeLogged ? " now (it was found before)" : " so far");
    }
}

// --- The Ghost Weapon reminder at its source (GameMenu.h reminder; docs/UI-AUDIT.md I-1b) ------
//
// The bytes checked: ENQUEUE's start (cmp edx, 52h ... cmp [rcx+30h], edx), DEQUEUE's start up
// to its entry walk (msg+0x48, the letterbox's +0x7E0 / +0x7E8, entry+8), the letterbox lookup
// +0x6EFAC0 from +0x6EFACF (both lea's of the manager, the row's +0x598, the slot's +0x3B8, the
// 0x13 checks) and the queue's insert reading entry+0x18 (+0x6E6090).
constexpr uintptr_t kEnqueue = 0x6E5EF0;
constexpr uint8_t kEnqueueBytes[] = {0x83, 0xFA, 0x52, 0x0F, 0x87, 0xFB, 0x00, 0x00, 0x00, 0x53,
                                     0x48, 0x83, 0xEC, 0x20, 0x48, 0x8B, 0xD9, 0x39, 0x51, 0x30};
constexpr uintptr_t kDequeue = 0x6E3530;
constexpr uint8_t kDequeueBytes[] = {
    0x48, 0x89, 0x74, 0x24, 0x10, 0x57, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8B, 0x79, 0x48, 0x0F, 0xB6,
    0xF2, 0x48, 0x85, 0xFF, 0x74, 0x65, 0x48, 0x8B, 0x87, 0xE0, 0x07, 0x00, 0x00, 0x4C, 0x63, 0x87,
    0xE8, 0x07, 0x00, 0x00, 0x4E, 0x8D, 0x04, 0xC0, 0x49, 0x3B, 0xC0, 0x74, 0x4E, 0x48, 0x89, 0x5C,
    0x24, 0x30, 0x48, 0x8B, 0x18, 0x48, 0x39, 0x4B, 0x08, 0x74, 0x19};
constexpr uintptr_t kFindLetterboxAt = 0x6EFACF;
constexpr uint8_t kFindLetterboxBytes[] = {
    0x83, 0xF8, 0x13, 0x77, 0x6F, 0x48, 0x8D, 0x15, 0x05, 0xFD, 0xD9, 0x02, 0xEB, 0x21, 0x48,
    0x63, 0x41, 0x30, 0x83, 0xF8, 0x52, 0x77, 0x5D, 0x48, 0x8D, 0x0C, 0x40, 0x48, 0x8D, 0x15,
    0xEF, 0xFC, 0xD9, 0x02, 0x48, 0x63, 0x84, 0xCA, 0x98, 0x05, 0x00, 0x00, 0x83, 0xF8, 0x13,
    0x77, 0x45, 0x48, 0x8D, 0x1C, 0x40, 0x48, 0x8B, 0x9C, 0xDA, 0xB8, 0x03, 0x00, 0x00};
constexpr uintptr_t kInsertKindAt = 0x6E6090;
constexpr uint8_t kInsertKindBytes[] = {0x48, 0x8B, 0x33, 0x48, 0x63, 0x46, 0x18, 0x83,
                                        0xF8, 0x52, 0x77, 0x0E, 0x48, 0x8D, 0x0C, 0x40,
                                        0x41, 0x8B, 0x84, 0xCB, 0x80, 0xFD, 0x48, 0x03};
static_assert(reminder::kManager + 0x18 == kUiMaps, "the UI manager's screens' table");
using DequeueFn = void(__fastcall*)(uintptr_t message, bool now);

constexpr uint64_t kReminderRowMs = 1000;   // the row re-checked (a world load re-registers it)
constexpr uint64_t kReminderSweepMs = 250;  // the letterboxes looked through for kind 42
constexpr uint64_t kReminderWaitMs = 120000;  // "never filled" logged after this
constexpr int kReminderMostLines = 8;         // later lines of each kind are counted, not logged

int g_reminderCode = -1;  // -1 not checked, 0 not this build's, 1 ready
uint64_t g_reminderRow = 0, g_reminderSweep = 0, g_reminderFirst = 0;
int g_reminderOriginal = reminder::kNoLetterbox;  // the letterbox the row routed kind 42 to
int g_reminderUnroutes = 0;   // times the row was set to -1
int g_reminderRemoved = 0;    // queued copies dequeued
int g_reminderLate = 0;       // copies found after the row was cleared (an override, or a race)
bool g_reminderRowLogged = false, g_reminderWaitLogged = false, g_reminderKeptLogged = false;
bool g_reminderOffLogged = false;

bool ReminderCodeReady() {
    if (g_reminderCode >= 0) return g_reminderCode == 1;
    const uintptr_t b = Base();
    const bool enqueue = Same(b + kEnqueue, kEnqueueBytes, sizeof(kEnqueueBytes));
    const bool dequeue = Same(b + kDequeue, kDequeueBytes, sizeof(kDequeueBytes));
    const bool find = Same(b + kFindLetterboxAt, kFindLetterboxBytes, sizeof(kFindLetterboxBytes));
    const bool insert = Same(b + kInsertKindAt, kInsertKindBytes, sizeof(kInsertKindBytes));
    g_reminderCode = enqueue && dequeue && find && insert ? 1 : 0;
    if (g_reminderCode == 1) {
        Log("hud notice: the HUD message queues found (ENQUEUE +0x%X, DEQUEUE +0x%X, manager +0x%X): "
            "the Ghost Weapon reminder (kind %d) is taken off at its source",
            static_cast<unsigned>(kEnqueue), static_cast<unsigned>(kDequeue),
            static_cast<unsigned>(reminder::kManager), reminder::kKind);
    } else {
        Log("hud notice: the HUD message queues are NOT this build's (ENQUEUE %s, DEQUEUE %s, "
            "letterbox lookup %s, queue insert %s): the Ghost Weapon reminder is left to the "
            "widget hide and the pixel fallback",
            enqueue ? "ok" : "differs", dequeue ? "ok" : "differs", find ? "ok" : "differs",
            insert ? "ok" : "differs");
    }
    return g_reminderCode == 1;
}

bool WriteInt(uintptr_t address, int32_t value) {
    __try {
        *reinterpret_cast<volatile int32_t*>(address) = value;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool CallDequeue(uintptr_t message) {
    __try {
        reinterpret_cast<DequeueFn>(Base() + kDequeue)(message, true);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// Every kind-42 message queued in the letterboxes (only `only` when 0..19), dequeued at once.
// Returns how many; *where the letterbox of the first.
int SweepReminders(int only, int* where) {
    const uintptr_t mgr = Base() + reminder::kManager;
    int removed = 0;
    for (int lb = 0; lb < reminder::kLetterboxes; ++lb) {
        if (reminder::IsLetterbox(only) && lb != only) continue;
        const uintptr_t box = P(mgr + reminder::SlotAt(lb));
        if (!box) continue;
        const uintptr_t list = P(box + reminder::kEntries);
        int32_t count = 0;
        if (!list || !R(box + reminder::kEntryCount, &count) || !reminder::CountOk(count) || !count) continue;
        uintptr_t pointers[reminder::kMostEntries] = {};
        if (!Rd(list, pointers, sizeof(uintptr_t) * static_cast<size_t>(count))) continue;
        std::vector<reminder::Entry> entries;
        for (int k = 0; k < count; ++k) {
            const uintptr_t entry = pointers[k] >= 0x10000 && (pointers[k] & 7) == 0 ? pointers[k] : 0;
            if (!entry) continue;
            reminder::Entry e;
            int32_t kind = -1;
            if (!R(entry + reminder::kEntryKind, &kind)) continue;
            e.kind = kind;
            if (kind != reminder::kKind) continue;  // only kind 42 is read further
            e.message = P(entry + reminder::kEntryMessage);
            int32_t messageKind = -1;
            if (e.message && R(e.message + reminder::kMessageKind, &messageKind)) e.messageKind = messageKind;
            e.inThisLetterbox = e.message && P(e.message + reminder::kMessageLetterbox) == box;
            entries.push_back(e);
        }
        for (uintptr_t message : reminder::ToRemove(entries)) {
            if (!CallDequeue(message)) {
                Log("hud notice: DEQUEUE of a Ghost Weapon reminder (%s) in letterbox %d failed",
                    Ptr(message).c_str(), lb);
                continue;
            }
            if (!removed && where) *where = lb;
            ++removed;
        }
    }
    return removed;
}

void Reminder(uint64_t now, bool keep) {
    if (!ReminderCodeReady()) return;
    if (!g_reminderFirst) g_reminderFirst = now;
    const uintptr_t row = Base() + reminder::kManager + reminder::RowAt(reminder::kKind);
    if (!g_reminderRow || now - g_reminderRow >= kReminderRowMs) {
        g_reminderRow = now;
        uint8_t bytes[reminder::kRowSize] = {};
        if (!Rd(row, bytes, sizeof(bytes))) return;
        int32_t current = 0;
        std::memcpy(&current, bytes, sizeof(current));
        const reminder::Row state = reminder::ReadRow(bytes, sizeof(bytes));
        if (state == reminder::Row::Empty) {
            if (!g_reminderWaitLogged && now - g_reminderFirst > kReminderWaitMs) {
                g_reminderWaitLogged = true;
                Log("hud notice: kind %d's row (+0x%X) still empty after %d s: the HUD's message "
                    "rows not registered yet; the Ghost Weapon reminder is left to the pixel "
                    "fallback until they are",
                    reminder::kKind, static_cast<unsigned>(row - Base()),
                    static_cast<int>(kReminderWaitMs / 1000));
            }
            return;
        }
        if (state == reminder::Row::Routed) {
            g_reminderOriginal = current;
            if (!g_reminderRowLogged) {
                g_reminderRowLogged = true;
                Log("hud notice: message kind %d GhostToolUnlockReminder is routed to letterbox %d %s "
                    "(row +0x%X)",
                    reminder::kKind, current, reminder::LetterboxName(current),
                    static_cast<unsigned>(row - Base()));
            }
        } else if (!g_reminderOffLogged && g_reminderUnroutes == 0 && !keep) {
            g_reminderOffLogged = true;
            Log("hud notice: kind %d's row (+0x%X) already reads %d (no letterbox): nothing to "
                "un-route; queued copies are still removed",
                reminder::kKind, static_cast<unsigned>(row - Base()), current);
        }
        int write = 0;
        if (reminder::NextRow(state, current, g_reminderOriginal, keep, &write)) {
            if (!WriteInt(row, write)) {
                Log("hud notice: kind %d's row (+0x%X) could not be written",
                    reminder::kKind, static_cast<unsigned>(row - Base()));
                return;
            }
            if (keep) {
                Log("hud notice: keep_notice: the Ghost Weapon reminder routed back to letterbox %d %s",
                    write, reminder::LetterboxName(write));
                return;
            }
            ++g_reminderUnroutes;
            int where = -1;
            const int removed = SweepReminders(current, &where);
            g_reminderRemoved += removed;
            g_reminderSweep = now;
            if (g_reminderUnroutes == 1) {
                Log("hud notice: the Ghost Weapon reminder (message kind %d, letterbox %d) taken off "
                    "the HUD at the source; %d queued %s removed (keep_notice in game_menu.txt keeps it)",
                    reminder::kKind, current, removed, removed == 1 ? "copy" : "copies");
            } else if (g_reminderUnroutes <= kReminderMostLines) {
                Log("hud notice: kind %d routed again to letterbox %d (the HUD registered again): "
                    "taken off again (%d times; %d queued copies removed in all)",
                    reminder::kKind, current, g_reminderUnroutes, g_reminderRemoved);
            }
        }
    }
    if (keep) {
        if (!g_reminderKeptLogged) {
            g_reminderKeptLogged = true;
            Log("hud notice: keep_notice (game_menu.txt): the Ghost Weapon reminder is left on the HUD");
        }
        return;
    }
    if (now - g_reminderSweep < kReminderSweepMs) return;
    g_reminderSweep = now;
    // Copies queued in spite of the row: the message's own letterbox override (msg+0x54), or one
    // enqueued before the row was cleared.
    int where = -1;
    const int removed = SweepReminders(-1, &where);
    if (removed > 0) {
        g_reminderRemoved += removed;
        g_reminderLate += removed;
        if (g_reminderLate <= kReminderMostLines) {
            Log("hud notice: %d Ghost Weapon %s queued in letterbox %d %s %s: removed (%d late, "
                "%d in all)",
                removed, removed == 1 ? "reminder" : "reminders", where, reminder::LetterboxName(where),
                g_reminderUnroutes > 0 ? "after its row was cleared (its own letterbox override?)"
                                       : "(its row not cleared)",
                g_reminderLate, g_reminderRemoved);
        }
    }
}

}  // namespace

bool FailScreenHeld(uint64_t now) {
    return g_failHold.Held(now);
}

void OnGameThread(uint64_t now) {
    // The menu screens, always (not only with `probe`): mainmenu::GameMenuUp's sign (bout 254).
    if (CodeReady()) {
        const bool failUp = FailScreenUp(kMissionFailScreen, ReadScreen(kMissionFailScreen));
        g_failHold.Update(failUp, now);
        if (failUp != g_failUp.exchange(failUp, std::memory_order_relaxed)) {
            Log(failUp ? "game menu: the fail screen is up: the game's time stops stay its own (no "
                         "prompt stop, no tutorial unfreeze) until %u ms after it goes"
                       : "game menu: the fail screen went: the game's time stops stay its own for %u "
                         "ms more",
                static_cast<unsigned>(kFailHoldMs));
        }
        int up = 0, first = -1;
        bool active[kScreenCount] = {};
        uint64_t mask[2] = {};
        for (int id = 0; id < kScreenCount; ++id) {
            if (!IsMenuScreen(id) && !IsCardMenuScreen(id)) continue;
            const Screen s = ReadScreen(id);
            active[id] = IsMenuScreen(id) && s.menu && s.menuActive;
            if (MenuScreenUp(id, s)) {
                ++up;
                if (first < 0) first = id;
                mask[id / 64] |= 1ull << (id % 64);
            }
        }
        g_menuMask[0].store(mask[0], std::memory_order_relaxed);
        g_menuMask[1].store(mask[1], std::memory_order_relaxed);
        g_menuUp.store(up, std::memory_order_relaxed);
        g_menuFirst.store(first, std::memory_order_relaxed);
        // The focus among the game's menus, always (the VR inventory sends the Gear tab to ours).
        static FocusOrder menuFocus;
        menuFocus.Update(active, kScreenCount);
        g_menuFocus.store(menuFocus.Focus(), std::memory_order_relaxed);
        // The modal screens (xr/FlatUi.h): the game waits for the player in play.
        int modal = -1;
        for (const int id : flatui::kModalScreens) {
            // A card the mod closes at once (a kill's reward card, Progression.h FastClose) waits
            // for nobody: the headset keeps the player's own view (the owner, 2026-12-15).
            if (g_cards.Closing(id)) continue;
            if (flatui::ModalScreenUp(id, ReadScreen(id))) {
                modal = id;
                break;
            }
        }
        g_modalFirst.store(modal, std::memory_order_relaxed);
        g_menuRead.store(true, std::memory_order_relaxed);
        WatchCards(now);
        bool keep = false;
        {
            std::lock_guard lock(g_settingsMutex);
            keep = g_settings.keepNotice;
        }
        static int hideOk = -1;
        if (hideOk < 0) hideOk = Same(Base() + kHide, kHideBytes, sizeof(kHideBytes)) ? 1 : 0;
        if (!keep) HideNotice(now, hideOk == 1);
        Reminder(now, keep);  // its source: HUD message kind 42 (docs/UI-AUDIT.md I-1b)
    }
    if (!g_on.load(std::memory_order_relaxed)) return;
    Settings settings;
    std::wstring dir;
    {
        std::lock_guard lock(g_settingsMutex);
        settings = g_settings;
        dir = g_dir;
    }
    if (!CodeReady()) return;
    const bool dump = KeyPressed();
    if (!dump && now - g_lastRead < static_cast<uint64_t>(settings.everyMs)) return;
    g_lastRead = now;

    bool active[kScreenCount] = {};
    for (int id = 0; id < kScreenCount; ++id) {
        const Screen s = ReadScreen(id);
        active[id] = s.menu && s.menuActive;
        if (!g_seen || s != g_screens[id]) {
            const bool quiet = IsHudScreen(id) && !settings.hud;
            if (g_seen && !quiet) {
                Log("game menu: screen %d %s: %s (was %s; object %s)", id, ScreenName(id),
                    Describe(s).c_str(), Describe(g_screens[id]).c_str(), Ptr(s.object).c_str());
            }
            if (!s.shown) {
                g_litKey[id].clear();
                g_tab[id].clear();
            }
            g_screens[id] = s;
        }
    }
    if (!g_seen) {
        std::string shown;
        for (int id = 0; id < kScreenCount; ++id) {
            if (g_screens[id].shown) shown += std::string(shown.empty() ? "" : ", ") + ScreenName(id);
        }
        int registered = 0;
        for (const Screen& s : g_screens) registered += s.present ? 1 : 0;
        Log("game menu: probe: %d of 88 screens registered; shown now: %s", registered,
            shown.empty() ? "none" : shown.c_str());
        g_seen = true;
    }
    const Pauses p = ReadPauses();
    if (p != g_pauses) {
        Log("game menu: %s (was %s)", Describe(p).c_str(), Describe(g_pauses).c_str());
        g_pauses = p;
    }
    if (g_focus.Update(active, kScreenCount)) {
        std::string order;
        for (int f : g_focus.Order()) order += std::string(order.empty() ? "" : ", ") + ScreenName(f);
        Log("game menu: focus %s (active menus, newest first: %s)",
            g_focus.Focus() < 0 ? "none" : ScreenName(g_focus.Focus()), order.empty() ? "none" : order.c_str());
    }
    for (int id = 0; id < kScreenCount; ++id) {
        const Screen& s = g_screens[id];
        if (s.present && s.shown && !IsHudScreen(id)) ReadLit(id, s, settings);
    }
    if (dump) {
        ++g_dumps;
        Dump(settings, now, dir);
    }
}

bool MenuScreens(int* up, int* first) {
    if (up) *up = g_menuUp.load(std::memory_order_relaxed);
    if (first) *first = g_menuFirst.load(std::memory_order_relaxed);
    return g_menuRead.load(std::memory_order_relaxed);
}

int ModalScreen() { return g_modalFirst.load(std::memory_order_relaxed); }

int FocusScreen() { return g_menuRead.load(std::memory_order_relaxed) ? g_menuFocus.load(std::memory_order_relaxed) : -1; }

bool ScreenUp(int id) {
    if (id < 0 || id >= kScreenCount || id >= 128 || !g_menuRead.load(std::memory_order_relaxed)) return false;
    return ((g_menuMask[id / 64].load(std::memory_order_relaxed) >> (id % 64)) & 1ull) != 0;
}

void ReadSettings(const std::wstring& dir) {
    {
        // progression.txt: no file is `off` (the flat game's progression cards stamped out).
        const progression::Config c = progression::Parse(switches::SwitchText(dir, L"progression.txt"));
        const int before = g_progressionMode.exchange(static_cast<int>(c.mode), std::memory_order_relaxed);
        static bool logged = false;
        if (!logged || before != static_cast<int>(c.mode)) {
            logged = true;
            Log("progression: %s (progression.txt)%s", progression::ModeName(c.mode),
                c.unknown ? "; words not understood in it" : "");
        }
        // The experience itself (ProgressionXp.h): `off` stops it, `noxp` / `xp` / `xpprobe` own.
        progressionxp::SetMode(progression::XpMode(c));
    }
    static const wchar_t* kFile = L"game_menu.txt";
    bool there = false;
    const std::string text = switches::SwitchText(dir, kFile, &there);
    const Settings s = there ? Parse(text) : Settings{};
    bool changed = false;
    {
        std::lock_guard lock(g_settingsMutex);
        changed = s.probe != g_settings.probe || s.everyMs != g_settings.everyMs ||
                  s.nodes != g_settings.nodes || s.text != g_settings.text || s.hud != g_settings.hud ||
                  s.keepNotice != g_settings.keepNotice;
        g_settings = s;
        g_dir = dir;
    }
    g_on.store(s.probe, std::memory_order_relaxed);
    static bool logged = false;
    if (!logged || changed) {
        logged = true;
        if (s.probe) {
            Log("game menu: probe ON (game_menu.txt): the game's screens, menus, pause counts, focus "
                "and lit rows logged as they change, every %d ms; Ctrl+F10 writes "
                "game_menu_dump_N.log%s",
                s.everyMs, s.unknown ? "; words not understood in it" : "");
        } else if (there) {
            Log("game menu: probe off (game_menu.txt without `probe`)%s",
                s.unknown ? "; words not understood in it" : "");
        }
    }
}

}  // namespace tsv::gamemenu
