// Offline checks for the signatures (src/core/Signatures.h, src/core/SigScan.h).
//
// 1. The scanner on made-up code: wildcards, "once" against "more than once", and
//    reading a RIP-relative address back.
// 2. With the source folder: each offset in tools/signature_targets.txt is still written
//    in the file it names, so a changed offset is not left with an old signature.
// 3. With the game's exe (argument 1, TSUSHIMAVR_GAME_EXE, or Steam's default folder):
//    every signature matches exactly once and gives back its offset. On another build of
//    the game it only reports what it finds. Without the exe, this part is skipped.

#define _CRT_SECURE_NO_WARNINGS  // std::getenv

#include "core/ModSwitches.h"
#include "core/SigScan.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <set>
#include <sstream>
#include <string>
#include <vector>

using namespace tsv::sigs;

namespace {
int g_checks = 0;
int g_failures = 0;

void Check(const std::string& name, bool ok) {
    ++g_checks;
    if (!ok) {
        ++g_failures;
        std::printf("FAIL %s\n", name.c_str());
    }
}

std::vector<uint8_t> ReadAll(const std::string& path) {
    std::ifstream f(path, std::ios::binary);
    if (!f) {
        return {};
    }
    return std::vector<uint8_t>((std::istreambuf_iterator<char>(f)), {});
}

void TestScanner() {
    Pattern p;
    Check("parse", Parse("48 8B ?? 05", p) && p.bytes.size() == 4 && p.keep[2] == 0 &&
                       p.bytes[3] == 0x05);
    Check("lower case", Parse("e8 ?? ?? ?? ?? c3", p) && p.bytes[5] == 0xC3);
    Check("no fixed byte is refused", !Parse("?? ??", p));
    Check("a lone digit is refused", !Parse("48 8", p));
    Check("three digits are refused", !Parse("488 B", p));
    Check("not hex is refused", !Parse("4G", p));
    Check("empty is refused", !Parse("", p));

    const uint8_t code[] = {0x90, 0x48, 0x8B, 0x11, 0x05, 0x48, 0x8B, 0x22, 0x06,
                            0x48, 0x8B, 0x33, 0x05, 0xCC};
    size_t where[4] = {};
    Parse("48 8B ?? 05", p);
    Check("two matches", FindAll(code, sizeof(code), p, where, 4) == 2 && where[0] == 1 &&
                             where[1] == 9);
    Check("stops past max", FindAll(code, sizeof(code), p, where, 1) == 2);
    Parse("48 8B ?? 06", p);
    Check("one match", FindAll(code, sizeof(code), p, where, 4) == 1 && where[0] == 5);
    Parse("?? 8B 33 05 CC", p);
    Check("a leading wildcard", FindAll(code, sizeof(code), p, where, 4) == 1 && where[0] == 9);
    Parse("05 CC ??", p);
    Check("not past the end", FindAll(code, sizeof(code), p, where, 4) == 0);
    Parse("90 48", p);
    Check("at the very start", FindAll(code, sizeof(code), p, where, 4) == 1 && where[0] == 0);

    // mov rsi, [rip + disp] at 0x10 into a block that starts at 0x1000: 48 8B 35 disp32
    std::vector<uint8_t> block(0x40, 0xCC);
    const uint8_t mov[] = {0x48, 0x8B, 0x35};
    std::memcpy(block.data() + 0x10, mov, 3);
    const int32_t back = -0x800;
    std::memcpy(block.data() + 0x13, &back, 4);
    const Signature rip{"t", 0, "48 8B 35 ?? ?? ?? ??", 0, Resolve::RipRelative, 3, 7};
    uint32_t rva = 0;
    Check("rip-relative", Resolve(block.data(), block.size(), 0x1000, 0x10, rip, rva) &&
                              rva == 0x1000 + 0x10 + 7 - 0x800);
    Check("rip-relative past the end",
          !Resolve(block.data(), block.size(), 0x1000, 0x3C, rip, rva));
    const Signature direct{"t", 0, "CC", 5, Resolve::Direct, 0, 0};
    Check("direct", Resolve(block.data(), block.size(), 0x1000, 0x10, direct, rva) &&
                        rva == 0x1015);
    const Signature before{"t", 0, "CC", -0x20, Resolve::Direct, 0, 0};
    Check("before the block", !Resolve(block.data(), block.size(), 0x1000, 0x10, before, rva));
    const Signature bad{"t", 0, "CC", 0, Resolve::RipRelative, 5, 7};
    Check("a displacement outside its instruction",
          !Resolve(block.data(), block.size(), 0x1000, 0x10, bad, rva));
}

void TestTable() {
    std::set<std::string> names;
    std::set<uint32_t> rvas;
    for (const Signature& s : kSignatures) {
        Pattern p;
        Check(std::string("parses: ") + s.name, Parse(s.pattern, p));
        Check(std::string("at is inside the pattern: ") + s.name,
              s.at >= 0 && static_cast<size_t>(s.at) < p.bytes.size());
        Check(std::string("name once: ") + s.name, names.insert(s.name).second);
        Check(std::string("offset once: ") + s.name, rvas.insert(s.rva).second);
        if (s.resolve == Resolve::RipRelative) {
            Check(std::string("instruction inside the pattern: ") + s.name,
                  static_cast<size_t>(s.at) + s.insnSize <= p.bytes.size());
            bool wild = true;
            for (int k = 0; k < 4; ++k) {
                wild = wild && p.keep[s.at + s.dispOffset + k] == 0;
            }
            Check(std::string("the address is a wildcard: ") + s.name, wild);
        }
    }
    Check("enough signatures", names.size() >= 80);
}

void TestSource(const std::string& root) {
    std::ifstream f(root + "/tools/signature_targets.txt");
    if (!f) {
        Check("tools/signature_targets.txt is readable", false);
        return;
    }
    std::string line;
    int lines = 0;
    while (std::getline(f, line)) {
        if (line.empty() || line[0] == '#') {
            continue;
        }
        std::istringstream in(line);
        std::string name, offset, kind, source;
        in >> name >> offset >> kind >> source;
        ++lines;
        const std::vector<uint8_t> text = ReadAll(root + "/" + source);
        std::string body(text.begin(), text.end());
        std::string upper = body;
        for (char& c : upper) {
            c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
        }
        std::string want = offset;
        for (char& c : want) {
            c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
        }
        // "0x806E50", or "+0x806E50" in the docs.
        Check(name + " is still at " + offset + " in " + source,
              upper.find(want) != std::string::npos);
    }
    Check("targets read", lines >= 80);
}

struct Text {
    const uint8_t* data = nullptr;
    size_t size = 0;
    uint32_t rva = 0;
};

bool FindText(const std::vector<uint8_t>& exe, Text& t) {
    auto u16 = [&](size_t o) { uint16_t v; std::memcpy(&v, &exe[o], 2); return v; };
    auto u32 = [&](size_t o) { uint32_t v; std::memcpy(&v, &exe[o], 4); return v; };
    if (exe.size() < 0x400 || exe[0] != 'M' || exe[1] != 'Z') {
        return false;
    }
    const size_t pe = u32(0x3C);
    if (pe + 24 > exe.size() || u32(pe) != 0x00004550) {
        return false;
    }
    const uint16_t count = u16(pe + 6);
    const size_t first = pe + 24 + u16(pe + 20);
    for (uint16_t i = 0; i < count; ++i) {
        const size_t s = first + i * 40;
        if (s + 40 > exe.size()) {
            return false;
        }
        if (std::memcmp(&exe[s], ".text\0\0\0", 8) == 0) {
            const uint32_t virt = u32(s + 8), rva = u32(s + 12), raw = u32(s + 16),
                           at = u32(s + 20);
            const size_t n = virt < raw ? virt : raw;
            if (static_cast<size_t>(at) + n > exe.size()) {
                return false;
            }
            t = {exe.data() + at, n, rva};
            return true;
        }
    }
    return false;
}

void TestGame(const std::string& path) {
    const std::vector<uint8_t> exe = ReadAll(path);
    if (exe.empty()) {
        std::printf("skipped: no game exe at %s\n", path.c_str());
        return;
    }
    Text text;
    Check("the exe has a .text section", FindText(exe, text));
    if (!text.data) {
        return;
    }
    const bool pinned = exe.size() == tsv::modswitch::kPinnedSize;
    int found = 0, same = 0;
    for (const Signature& s : kSignatures) {
        Pattern p;
        Parse(s.pattern, p);
        size_t where[2] = {};
        const size_t n = FindAll(text.data, text.size, p, where, 1);
        uint32_t rva = 0;
        const bool once = n == 1 && Resolve(text.data, text.size, text.rva, where[0], s, rva);
        found += once;
        same += once && rva == s.rva;
        if (pinned) {
            Check(std::string("found once on the pinned build: ") + s.name, n == 1);
            Check(std::string("gives back its offset: ") + s.name, once && rva == s.rva);
        } else if (!once) {
            std::printf("lost on this build: %s (%zu matches)\n", s.name, n);
        } else if (rva != s.rva) {
            std::printf("moved: %s +0x%X -> +0x%X\n", s.name, s.rva, rva);
        }
    }
    std::printf("game exe (%s build): %d of %zu found once, %d at the same offset\n",
                pinned ? "the pinned" : "another", found, std::size(kSignatures), same);
}
}  // namespace

int main(int argc, char** argv) {
    TestScanner();
    TestTable();
#ifdef TSUSHIMAVR_SOURCE_DIR
    TestSource(TSUSHIMAVR_SOURCE_DIR);
#endif
    std::string exe = argc > 1 ? argv[1] : "";
    if (exe.empty()) {
        const char* env = std::getenv("TSUSHIMAVR_GAME_EXE");
        exe = env ? env
                  : "C:\\Program Files (x86)\\Steam\\steamapps\\common\\"
                    "Ghost of Tsushima DIRECTOR'S CUT\\GhostOfTsushima.exe";
    }
    TestGame(exe);
    std::printf("%d checks, %d failures\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
