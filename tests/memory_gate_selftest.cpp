// The memory gate (src/core/GameWrite.h, docs/MEMORY-SAFETY.md): build\bin\memory_gate_selftest.exe
//
// 1. The gate's guard logic on fake objects in the test's own memory: a ref writes while its
//    vtable and the world generation hold; a changed vtable (the memory another object's), a bump
//    (a death, a load) or a live list that lost it refuses, writes nothing and is counted.
// 2. The world watch: which image sequences bump the generation.
// 3. The source scan: every raw write into game memory in src/game, src/xr, src/core and src/render
//    is in a function this file's allowlist names (with its classification), and every call of
//    those write helpers is counted per file: a new write site, or a new call of a write helper,
//    fails here until it is classified (FRESH / HOOK-OUTPUT / STATIC, or a GameObjectRef for a
//    REMEMBERED address) and added below with its reason.

#include <windows.h>

#include <cctype>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <regex>
#include <set>
#include <sstream>
#include <string>
#include <vector>

#include "core/GameWrite.h"

namespace tsv {
std::vector<std::string> g_logged;
void Log(const char* fmt, ...) {
    char line[1024];
    va_list args;
    va_start(args, fmt);
    std::vsnprintf(line, sizeof(line), fmt, args);
    va_end(args);
    g_logged.emplace_back(line);
}
}  // namespace tsv

namespace {

int g_failed = 0;
int g_checks = 0;
bool g_list = false;  // --list: every raw write found, and the calls of each writer (to classify)

void Check(const char* name, bool ok) {
    ++g_checks;
    if (!ok) {
        ++g_failed;
        std::printf("FAIL %s\n", name);
    }
}

using tsv::game::GameObjectRef;
using tsv::game::HeroLife;
using tsv::game::ListedRef;
using tsv::game::WorldChange;
using tsv::game::WorldWatch;

// A fake game object: a vtable word, then fields.
struct alignas(16) Fake {
    uintptr_t vtable = 0;
    uint32_t field = 0;
    uint32_t other = 0;
};

uintptr_t g_listed = 0;  // the fake live list: one entry
bool Listed(uintptr_t object) {
    return object && object == g_listed;
}

class FakeThingRef final : public ListedRef<&Listed> {
public:
    const char* Kind() const override { return "fake thing"; }
};

uintptr_t At(const Fake& f) {
    return reinterpret_cast<uintptr_t>(&f);
}

void TestRef() {
    Fake a;
    a.vtable = 0x140001000;
    GameObjectRef ref;
    Check("ref: empty is not valid", !ref.Valid());
    Check("ref: empty refuses a write", !ref.WriteValue<uint32_t>(8, 1u, "test: empty"));
    Check("ref: take", ref.Take(At(a)));
    Check("ref: takes the vtable", ref.Vtable() == a.vtable);
    Check("ref: taken in this generation", ref.TakenIn() == tsv::game::Generation());
    Check("ref: write", ref.WriteValue<uint32_t>(8, 594u, "test: write") && a.field == 594u);
    uint32_t back = 0;
    Check("ref: read", ref.ReadValue<uint32_t>(8, &back) && back == 594u);

    // Another object's memory now: its vtable differs.
    const uint64_t before = tsv::game::RefusalCount();
    a.vtable = 0x140002000;
    const char* why = nullptr;
    Check("ref: a changed vtable is not valid", !ref.Valid(&why) && why && std::strstr(why, "vtable"));
    Check("ref: a changed vtable refuses", !ref.WriteValue<uint32_t>(8, 7u, "test: vtable") && a.field == 594u);
    Check("ref: the refusal counted", tsv::game::RefusalCount() == before + 1);
    Check("ref: a changed vtable reads nothing", !ref.ReadValue<uint32_t>(8, &back));
    a.vtable = 0x140001000;

    // The expected vtable.
    GameObjectRef typed;
    Check("ref: take refuses another vtable", !typed.Take(At(a), 0x140009000) && typed.Empty());
    Check("ref: take with the expected vtable", typed.Take(At(a), 0x140001000));

    // A world change: the base refuses until taken again.
    tsv::game::BumpGeneration("test");
    why = nullptr;
    Check("ref: after a bump not valid", !ref.Valid(&why) && why && std::strstr(why, "world changed"));
    Check("ref: after a bump refuses", !ref.WriteValue<uint32_t>(8, 9u, "test: bump") && a.field == 594u);
    Check("ref: taken again writes", ref.Take(At(a)) && ref.WriteValue<uint32_t>(8, 9u, "test: bump") &&
                                         a.field == 9u);
    ref.Reset();
    Check("ref: reset is empty", ref.Empty() && !ref.Valid());
    Check("ref: take of 0 fails", !ref.Take(0) && ref.Empty());
    Check("ref: take of an unmapped address fails", !ref.Take(0x10) && !ref.Take(0x7FF0) && ref.Empty());

    // A plain struct: the generation alone.
    Fake plain;
    GameObjectRef p;
    Check("plain: take", p.TakePlain(At(plain)));
    plain.vtable = 0x1234;  // no vtable to check: still valid
    Check("plain: writes", p.WriteValue<uint32_t>(12, 5u, "test: plain") && plain.other == 5u);
    tsv::game::BumpGeneration("test");
    Check("plain: after a bump refuses", !p.WriteValue<uint32_t>(12, 6u, "test: plain") && plain.other == 5u);
}

void TestListed() {
    Fake t;
    t.vtable = 0x140003000;
    g_listed = At(t);
    FakeThingRef ref;
    Check("listed: take", ref.Take(At(t), 0x140003000));
    Check("listed: kind", std::strcmp(ref.Kind(), "fake thing") == 0);
    Check("listed: writes while listed", ref.WriteValue<uint32_t>(8, 1u, "test: listed") && t.field == 1u);
    // The list is the authority: a bump alone does not refuse a thing the game still lists.
    tsv::game::BumpGeneration("test");
    Check("listed: still listed after a bump writes", ref.WriteValue<uint32_t>(8, 2u, "test: listed") && t.field == 2u);
    // Gone from the list (freed, dropped): refused, nothing written.
    g_listed = 0;
    const char* why = nullptr;
    Check("listed: gone from the list is not valid", !ref.Valid(&why) && why && std::strstr(why, "live list"));
    Check("listed: gone from the list refuses", !ref.WriteValue<uint32_t>(8, 3u, "test: listed") && t.field == 2u);
    // Listed, but its vtable changed: refused.
    g_listed = At(t);
    t.vtable = 0x140004000;
    Check("listed: a changed vtable refuses", !ref.WriteValue<uint32_t>(8, 4u, "test: listed") && t.field == 2u);
    // Through the base pointer (the virtual).
    t.vtable = 0x140003000;
    const GameObjectRef& base = ref;
    Check("listed: valid through the base", base.Valid());
    g_listed = 0;
    Check("listed: refused through the base", !base.Valid());
}

void TestRefusalLog() {
    tsv::g_logged.clear();
    GameObjectRef empty;
    static const char kSite[] = "test: the rate limit";
    for (int i = 0; i < 50; ++i) empty.WriteValue<uint32_t>(0, 1u, kSite);
    int lines = 0;
    for (const std::string& l : tsv::g_logged) {
        if (l.find("REFUSED") != std::string::npos && l.find(kSite) != std::string::npos) ++lines;
    }
    Check("refusal: logged once for 50 at one site in 10 s", lines == 1);
    static const char kOther[] = "test: another site";
    empty.WriteValue<uint32_t>(0, 1u, kOther);
    bool other = false;
    for (const std::string& l : tsv::g_logged) other = other || l.find(kOther) != std::string::npos;
    Check("refusal: another site logs its own line", other);
    // 100 sites: the fixed table fills, the rest share one line's limit (no allocation, no crash).
    static char names[100][24];
    for (int i = 0; i < 100; ++i) {
        std::snprintf(names[i], sizeof(names[i]), "test: site %d", i);
        empty.WriteValue<uint32_t>(0, 1u, names[i]);
    }
    Check("refusal: 100 sites survive", true);
}

void TestRaw() {
    uint32_t x = 0;
    const uint32_t v = 42;
    Check("raw: write", tsv::game::RawWrite(reinterpret_cast<uintptr_t>(&x), &v, 4) && x == 42);
    Check("raw: write below 64 KB refused", !tsv::game::RawWrite(0x100, &v, 4));
    Check("raw: fresh path", tsv::game::WriteFresh(reinterpret_cast<uintptr_t>(&x), &v, 4));
    // A fault is caught: a reserved, uncommitted page.
    void* page = VirtualAlloc(nullptr, 0x1000, MEM_RESERVE, PAGE_NOACCESS);
    Check("raw: a faulting write returns false", page && !tsv::game::RawWrite(reinterpret_cast<uintptr_t>(page), &v, 4));
    uint32_t r = 0;
    Check("raw: a faulting read returns false", page && !tsv::game::RawRead(reinterpret_cast<uintptr_t>(page), &r, 4));
    // A ref on an object whose page was freed: refused (the vtable unreadable).
    void* obj = VirtualAlloc(nullptr, 0x1000, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    *static_cast<uintptr_t*>(obj) = 0x140005000;
    GameObjectRef ref;
    Check("raw: take a live object", ref.Take(reinterpret_cast<uintptr_t>(obj)));
    VirtualFree(obj, 0, MEM_RELEASE);
    const char* why = nullptr;
    Check("raw: a freed page is not valid", !ref.Valid(&why) && why && std::strstr(why, "unreadable"));
    Check("raw: a freed page refuses", !ref.WriteValue<uint32_t>(8, 1u, "test: freed"));
    if (page) VirtualFree(page, 0, MEM_RELEASE);
}

void TestGeneration() {
    const uint32_t g = tsv::game::Generation();
    Check("generation: never 0", g != 0);
    Check("generation: bump", tsv::game::BumpGeneration("test") == g + 1 && tsv::game::Generation() == g + 1);
}

void TestWorldWatch() {
    WorldWatch w;
    const uintptr_t jin = 0x2000000;
    Check("watch: the first image", w.Update(jin, false, HeroLife::Alive, 1000) == WorldChange::None);
    Check("watch: the same", w.Update(jin, false, HeroLife::Alive, 1016) == WorldChange::None);
    Check("watch: jin unknown is nothing", w.Update(0, false, HeroLife::Unknown, 1033) == WorldChange::None);
    Check("watch: jin back the same is nothing", w.Update(jin, false, HeroLife::Alive, 1050) == WorldChange::None);
    Check("watch: downed is nothing", w.Update(jin, false, HeroLife::Downed, 1066) == WorldChange::None);
    Check("watch: died", w.Update(jin, false, HeroLife::Dead, 1083) == WorldChange::Died);
    Check("watch: dead stays", w.Update(jin, false, HeroLife::Dead, 1100) == WorldChange::None);
    Check("watch: unknown keeps dead", w.Update(jin, false, HeroLife::Unknown, 1116) == WorldChange::None);
    Check("watch: back", w.Update(jin, false, HeroLife::Alive, 1133) == WorldChange::Back);
    Check("watch: a new hero", w.Update(jin + 0x1000, false, HeroLife::Alive, 1150) == WorldChange::HeroChanged);
    Check("watch: the new hero stays", w.Update(jin + 0x1000, false, HeroLife::Alive, 1166) == WorldChange::None);
    Check("watch: the title", w.Update(0, true, HeroLife::Unknown, 1183) == WorldChange::TitleMenu);
    Check("watch: the title stays", w.Update(0, true, HeroLife::Unknown, 1200) == WorldChange::None);
    Check("watch: leaving the title is nothing", w.Update(jin + 0x1000, false, HeroLife::Alive, 1216) == WorldChange::None);
    Check("watch: a short gap is nothing", w.Update(jin + 0x1000, false, HeroLife::Alive, 1216 + 1400) == WorldChange::None);
    Check("watch: a long gap (a load)",
          w.Update(jin + 0x1000, false, HeroLife::Alive, 1216 + 1400 + WorldWatch::kGapMs) == WorldChange::ImageGap);
    WorldWatch d;
    d.Update(jin, false, HeroLife::Unknown, 0);
    Check("watch: dead from unknown is not a death", d.Update(jin, false, HeroLife::Dead, 16) == WorldChange::None);
    Check("watch: alive from dead is the respawn", d.Update(jin, false, HeroLife::Alive, 33) == WorldChange::Back);
    Check("watch: downed then dead is a death", d.Update(jin, false, HeroLife::Downed, 50) == WorldChange::None &&
                                                     d.Update(jin, false, HeroLife::Dead, 66) == WorldChange::Died);
}

}  // namespace

// --- 3. The source scan ------------------------------------------------------------------------

#include "memory_gate_allowlist.h"

namespace {

std::string ReadAll(const std::filesystem::path& p) {
    std::ifstream in(p, std::ios::binary);
    std::stringstream s;
    s << in.rdbuf();
    return s.str();
}

std::vector<std::string> Lines(const std::string& text) {
    std::vector<std::string> out;
    std::string line;
    std::istringstream in(text);
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        out.push_back(line);
    }
    return out;
}

// The line without a trailing // comment (a crude cut: good enough for these patterns).
std::string Code(const std::string& line) {
    const size_t c = line.find("//");
    return c == std::string::npos ? line : line.substr(0, c);
}

// What a raw write into a cast address looks like (docs/MEMORY-SAFETY.md "The scan"), read by hand
// (no backtracking regex: some lines are long): a `reinterpret_cast<T*>(x)` with T not const that
//   - is dereferenced and assigned (`*cast(x) = / += / |= ...`, `++*cast(x)`),
//   - is indexed or followed by `->field` and assigned (`cast(x)[i] = `, `cast(x)->f = `),
//   - is the first argument of memcpy/memmove/memset or of an Interlocked* call,
//   - initialises a non-const pointer variable (`T* p = cast(x)`: its later writes count here),
//   - or is the first argument of any other call, followed by more (`Copy(cast<void*>(at), ...)`),
//     unless the call is a hook's install or a query (kNotWriters);
// plus `memcpy((void*)...` and every VirtualProtect (a patch of code or of a vtable).
bool IsWord(char c) {
    return std::isalnum(static_cast<unsigned char>(c)) || c == '_';
}

std::string TrimRight(std::string s) {
    while (!s.empty() && std::isspace(static_cast<unsigned char>(s.back()))) s.pop_back();
    return s;
}

std::string TrimLeft(const std::string& s) {
    size_t i = 0;
    while (i < s.size() && std::isspace(static_cast<unsigned char>(s[i]))) ++i;
    return s.substr(i);
}

// The identifier that ends `s` (empty if none).
std::string LastWord(const std::string& s) {
    size_t e = s.size();
    size_t b = e;
    while (b > 0 && (IsWord(s[b - 1]) || s[b - 1] == ':')) --b;
    return s.substr(b, e - b);
}

bool StartsAssignment(const std::string& after) {
    if (after.empty()) return false;
    if (after[0] == '=') return after.size() < 2 || after[1] != '=';
    if (after.size() >= 2 && after[1] == '=' && std::strchr("+-*/|&^", after[0])) return true;
    if (after.size() >= 3 && after[2] == '=' && (after.compare(0, 2, "<<") == 0 || after.compare(0, 2, ">>") == 0)) {
        return true;
    }
    return after.compare(0, 2, "++") == 0 || after.compare(0, 2, "--") == 0;
}

const char* const kNotWriters[] = {"create_mid", "create_inline", "VirtualQuery", "VirtualFree", "Log",
                                   "snprintf", "printf", "LogLine", "GetModuleHandleExW", "FlushInstructionCache",
                                   "IsBadReadPtr", "Unhook", "static_cast", "reinterpret_cast", "sizeof"};

bool IsPrim(const std::string& code) {
    if (code.find("VirtualProtect(") != std::string::npos) return true;
    if (code.find("memcpy((void*)") != std::string::npos || code.find("memcpy((void *)") != std::string::npos) {
        return true;
    }
    static const std::string kCast = "reinterpret_cast<";
    for (size_t at = code.find(kCast); at != std::string::npos; at = code.find(kCast, at + 1)) {
        // The type, to its matching '>'.
        size_t i = at + kCast.size();
        int depth = 1;
        const size_t typeStart = i;
        while (i < code.size() && depth > 0) {
            if (code[i] == '<') ++depth;
            if (code[i] == '>') --depth;
            ++i;
        }
        if (depth != 0) break;
        const std::string type = TrimRight(code.substr(typeStart, i - 1 - typeStart));
        if (type.empty() || type.back() != '*' || type.find("const") != std::string::npos) continue;
        // Its argument, to the matching ')'.
        while (i < code.size() && code[i] == ' ') ++i;
        if (i >= code.size() || code[i] != '(') continue;
        int paren = 0;
        size_t j = i;
        for (; j < code.size(); ++j) {
            if (code[j] == '(') ++paren;
            if (code[j] == ')' && --paren == 0) break;
        }
        if (j >= code.size()) continue;
        const std::string before = TrimRight(code.substr(0, at));
        std::string after = TrimLeft(code.substr(j + 1));
        // Dereferenced and assigned, or ++/-- in front.
        if (!before.empty() && before.back() == '*') {
            const std::string pre = TrimRight(before.substr(0, before.size() - 1));
            const bool incdec = pre.size() >= 2 && (pre.compare(pre.size() - 2, 2, "++") == 0 ||
                                                    pre.compare(pre.size() - 2, 2, "--") == 0);
            const bool isMul = !pre.empty() && (IsWord(pre.back()) || pre.back() == ')' || pre.back() == ']');
            if (!isMul && (incdec || StartsAssignment(after))) return true;
        }
        // Indexed or a member, then assigned.
        if (!after.empty() && (after[0] == '[' || after.compare(0, 2, "->") == 0)) {
            size_t k = 0;
            if (after[0] == '[') {
                k = after.find(']');
                if (k == std::string::npos) continue;
                ++k;
            } else {
                k = 2;
                while (k < after.size() && IsWord(after[k])) ++k;
            }
            if (StartsAssignment(TrimLeft(after.substr(k)))) return true;
        }
        if (!before.empty() && before.back() == '(') {
            const std::string fn = LastWord(TrimRight(before.substr(0, before.size() - 1)));
            const std::string name = fn.substr(fn.rfind(':') == std::string::npos ? 0 : fn.rfind(':') + 1);
            if (name == "memcpy" || name == "memmove" || name == "memset" || name.rfind("Interlocked", 0) == 0 ||
                name.rfind("_Interlocked", 0) == 0) {
                return true;
            }
            bool notWriter = name.empty();
            for (const char* n : kNotWriters) notWriter = notWriter || name == n;
            const bool generic = type == "void*" || type == "void *" || type == "uint8_t*" || type == "float*" ||
                                 type == "volatile void*";
            if (!notWriter && generic && !after.empty() && after[0] == ',') return true;
        }
        // A non-const pointer variable from a cast: `T* p = cast(x)` (the statement's start).
        if (!before.empty() && before.back() == '=') {
            const std::string decl = TrimLeft(TrimRight(before.substr(0, before.size() - 1)));
            const size_t star = decl.rfind('*');
            if (star != std::string::npos && decl.find("const") == std::string::npos &&
                decl.find('(') == std::string::npos && decl.find('=') == std::string::npos &&
                decl.find(',') == std::string::npos && decl.find("return") == std::string::npos) {
                bool simple = true;
                for (char c : decl) simple = simple && (IsWord(c) || c == ' ' || c == '*' || c == ':');
                if (simple && star + 1 < decl.size()) return true;
            }
        }
    }
    return false;
}

struct Function {
    std::string name;
    size_t first = 0, last = 0;
};

// A top-level function definition's first line: at column 0, not a comment, preprocessor or
// brace, not ending in ';', with `<return type> <name>(` before its first '('.
bool FunctionName(const std::string& l, std::string* name) {
    if (l.empty() || std::isspace(static_cast<unsigned char>(l[0])) || l[0] == '/' || l[0] == '#' || l[0] == '}' ||
        l[0] == '{') {
        return false;
    }
    const std::string t = TrimRight(Code(l));
    if (t.empty() || t.back() == ';') return false;
    const size_t paren = t.find('(');
    if (paren == std::string::npos) return false;
    const std::string head = TrimRight(t.substr(0, paren));
    const std::string word = LastWord(head);
    if (word.empty() || word.size() == head.size()) return false;  // no return type before it
    for (char c : head.substr(0, head.size() - word.size())) {
        if (!(IsWord(c) || std::strchr(" :<>,*&", c))) return false;
    }
    const size_t colons = word.rfind("::");
    *name = colons == std::string::npos ? word : word.substr(colons + 2);
    return !name->empty() && *name != "if" && *name != "for" && *name != "while" && *name != "switch";
}

// Top-level function definitions, with their extent by braces.
std::vector<Function> Functions(const std::vector<std::string>& lines) {
    std::vector<Function> out;
    for (size_t i = 0; i < lines.size(); ++i) {
        std::string name;
        if (!FunctionName(lines[i], &name)) continue;
        int depth = 0;
        bool started = false;
        size_t j = i;
        bool declaration = false;
        for (; j < lines.size(); ++j) {
            const std::string s = Code(lines[j]);
            if (!started && j > i && s.find(';') != std::string::npos && s.find('{') == std::string::npos) {
                declaration = true;
                break;
            }
            for (char c : s) {
                if (c == '{') {
                    ++depth;
                    started = true;
                } else if (c == '}') {
                    --depth;
                }
            }
            if (started && depth <= 0) break;
        }
        if (declaration) continue;
        out.push_back({name, i, j});
        i = j;
    }
    return out;
}

std::string FunctionAt(const std::vector<Function>& fns, size_t line) {
    for (const Function& f : fns) {
        if (line >= f.first && line <= f.last) return f.name;
    }
    return "?";
}

// Calls of `helper` in the file: the name, not inside another word or after '.', '>' or ':',
// then '('. Its own definition or a declaration (a type word right before it at the statement's
// start) does not count.
int CountCalls(const std::vector<std::string>& lines, const std::string& helper) {
    int n = 0;
    for (const std::string& l : lines) {
        const std::string s = Code(l);
        for (size_t at = s.find(helper); at != std::string::npos; at = s.find(helper, at + 1)) {
            if (at > 0 && (IsWord(s[at - 1]) || s[at - 1] == '.' || s[at - 1] == '>' || s[at - 1] == ':')) continue;
            size_t k = at + helper.size();
            while (k < s.size() && s[k] == ' ') ++k;
            if (k < s.size() && s[k] == '<') {  // a template's arguments: WriteAt<uint8_t>(
                const size_t close = s.find('>', k);
                if (close == std::string::npos) continue;
                k = close + 1;
            }
            if (k >= s.size() || s[k] != '(') continue;
            const std::string before = TrimLeft(s.substr(0, at));
            // `bool Write(` / `static bool Write(`: a definition or declaration.
            bool declares = !before.empty();
            for (char c : before) declares = declares && (IsWord(c) || c == ' ' || c == ':' || c == '<' || c == '>');
            if (declares && before.find("return") == std::string::npos) continue;
            ++n;
        }
    }
    return n;
}

void TestSources(const std::string& root) {
    const char* dirs[] = {"src/game", "src/xr", "src/core", "src/render"};
    std::map<std::string, std::vector<std::string>> files;
    for (const char* d : dirs) {
        for (const auto& e : std::filesystem::recursive_directory_iterator(std::filesystem::path(root) / d)) {
            if (!e.is_regular_file()) continue;
            const std::string ext = e.path().extension().string();
            if (ext != ".cpp" && ext != ".h") continue;
            std::string rel = std::filesystem::relative(e.path(), root).generic_string();
            files[rel] = Lines(ReadAll(e.path()));
        }
    }
    Check("scan: sources read", files.size() > 200);

    // Every primitive in an allowed (file, function); each allowed one still there.
    std::map<std::pair<std::string, std::string>, int> found;
    for (const auto& [rel, lines] : files) {
        const std::vector<Function> fns = Functions(lines);
        for (size_t i = 0; i < lines.size(); ++i) {
            const std::string code = Code(lines[i]);
            if (!IsPrim(code)) continue;
            const std::string fn = FunctionAt(fns, i);
            ++found[{rel, fn}];
            if (g_list) std::printf("PRIM\t%s:%zu\t%s\t%s\n", rel.c_str(), i + 1, fn.c_str(), TrimLeft(code).c_str());
        }
    }
    if (g_list) {
        for (const auto& [key, n] : found) {
            std::printf("CALLS\t%s\t%s\t%d\n", key.first.c_str(), key.second.c_str(),
                        CountCalls(files[key.first], key.second));
        }
    }
    std::set<std::pair<std::string, std::string>> allowed;
    for (const auto& a : kAllowedPrims) allowed.insert({a.file, a.function});
    for (const auto& [key, n] : found) {
        if (allowed.count(key)) continue;
        char name[512];
        std::snprintf(name, sizeof(name),
                      "scan: %d raw write(s) into a cast address in %s, function %s: not in the allowlist "
                      "(classify it in docs/MEMORY-SAFETY.md; a REMEMBERED address goes through a GameObjectRef)",
                      n, key.first.c_str(), key.second.c_str());
        Check(name, false);
    }
    for (const auto& a : kAllowedPrims) {
        if (found.count({a.file, a.function})) continue;
        char name[512];
        std::snprintf(name, sizeof(name), "scan: the allowlist's %s %s has no raw write any more (drop the entry)",
                      a.file, a.function);
        Check(name, false);
    }

    // Every call of a write helper counted, per file.
    for (const auto& c : kAllowedCalls) {
        const auto it = files.find(c.file);
        if (it == files.end()) {
            char name[512];
            std::snprintf(name, sizeof(name), "scan: the allowlist's file %s is gone", c.file);
            Check(name, false);
            continue;
        }
        const int n = CountCalls(it->second, c.helper);
        if (n != c.calls) {
            char name[640];
            std::snprintf(name, sizeof(name),
                          "scan: %s calls its game-memory writer %s %d time(s), the allowlist says %d: classify the "
                          "new or gone call(s) in docs/MEMORY-SAFETY.md (a REMEMBERED address goes through a "
                          "GameObjectRef) and update tests/memory_gate_allowlist.h",
                          c.file, c.helper, n, c.calls);
            Check(name, false);
        }
    }
}

}  // namespace

int main(int argc, char** argv) {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    g_list = argc > 1 && std::strcmp(argv[1], "--list") == 0;
    TestGeneration();
    TestRef();
    TestListed();
    TestRefusalLog();
    TestRaw();
    TestWorldWatch();
#ifdef TSUSHIMAVR_SOURCE_DIR
    try {
        TestSources(TSUSHIMAVR_SOURCE_DIR);
    } catch (const std::exception& e) {
        std::printf("FAIL scan: %s\n", e.what());
        ++g_failed;
    }
#endif
    if (g_failed) {
        std::printf("memory_gate_selftest: %d of %d checks FAILED\n", g_failed, g_checks);
        return 1;
    }
    std::printf("memory_gate_selftest: all %d checks passed\n", g_checks);
    return 0;
}
