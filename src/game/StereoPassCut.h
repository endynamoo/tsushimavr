#pragma once

// Native stereo, which pass holds the history both eyes share (docs/NATIVE-STEREO.md
// B13-cut): history_cut=right (B11) writes the game's camera cut before each right render, and
// every pass that reads the cut starts over. That ends the owner's shadow warp (2026-12-14: "some
// shadows are being temporally warped left and right ... 10 to 15 m"), but it also resets the
// right eye's FSR history every frame. This narrows our cut to chosen passes: each reader of the
// main camera's cut (the word +0x7D8 and the byte +0x7DC) is hooked, and while the cut it would
// read is only ours, a reader not chosen reads what the game had (no cut). The 10 s line also
// says which readers a right render reached with our cut. Pure parts here, tested in
// tests/stereo_pass_cut_selftest.cpp; the hooks are in StereoPassCutGame.cpp.
//
// Word (native_stereo.txt, live):
//   cut_pass=all        every reader sees our cut, as before (the default)
//   cut_pass=none       no hooked reader sees it
//   cut_pass=1-14,20    only these readers' passes see it (numbers from kPasses, ranges, or a
//                       pass's address such as 610E20); the others keep their history
//   ao_fresh=1          the game's SSAO (AmbientOcclusionQuality 1 or 2, passes 27 and 28) reads a
//                       cut in every render while pairs run: it draws without its history (no
//                       trail of the grass behind onto a near forearm, nothing kept between
//                       renders); ao_fresh=0 (the default) as the game
// Without history_cut= there is no cut of ours and cut_pass= changes nothing. The game's own cuts
// (a load, a cutscene's cut) are never hidden.
//
// The game's ambient occlusion [static]: +0x60DDC0 picks it by AmbientOcclusionQuality (+0x4D4BF0):
// 0 none, 1 and 2 the SSAO +0xAF76E0 (calculate_ssao, with a temporal history: its stamp AA
// +0x1C008 and the cut, +0xAF7D2D..+0xAF7D48; the resolve's flag AA +0x1A598 from the cut,
// +0xAF9D40; its targets AA +0x19948 and +0x19F70 are each eye's own with history_eyes=1), 3
// XeGTAO +0x60D540 (no history: its noise index is the frame stamp AA +0x1C010 & 63), 4 HBAO+
// +0x60C0E0. All of them read the render's own depth and the main camera, which in the second
// render is the right eye's. A fade of the AO by view depth near the eye is in their shaders, not
// in a value we can set: not built.

#include <cstdint>
#include <cstdlib>
#include <iterator>
#include <string>

#include "game/SyncStereo.h"

namespace tsv::syncstereo::passcut {

// --- The readers [static, build v1053.9.1110.1020] --------------------------------------------------
// Every instruction in the render code that reads +0x7D8 or +0x7DC of a camera the code took from
// the main camera +0x1EF09D0 (directly, or a view's camera: checked at run time, the hook does
// nothing for another camera). Grouped by the function they are in ("passes"). Three readers are
// left to their own words and not here: the shadow filter's fade +0x6439B1 and the object fades'
// +0x785793 (fade_keep=1), and the CPU occlusion's +0x9E5883 (occlusion_off=).
// What each pass does on a cut is our reading [static]; [guess] where marked.
struct Pass {
    uint32_t fn;
    const char* what;
};
inline constexpr Pass kPasses[] = {
    {0x4DB1A0, "a stamp the tick keeps (CPU)"},                                   // 1
    {0x609CF0, "a pass's set-up, skipped on a cut"},                              // 2
    {0x60C950, "a full-screen pass skipped on a cut [guess: motion blur]"},       // 3
    {0x60FB40, "a cut flag in a pass's constants"},                               // 4
    {0x610E20, "a pass that clears its +0x2A58 on a cut"},                         // 5
    {0x614AFA, "exposure: its luminance history cleared"},                        // 6
    {0x618E90, "TAA: its history reset (AA +0x1D40E)"},                           // 7
    {0x6190E0, "exposure: its eased values"},                                     // 8
    {0x621360, "a pass's history step (+0x61F860 on a cut)"},                     // 9
    {0x631B11, "step 29's round robin starts over"},                              // 10
    {0x63C230, "volumetric fog: its history weight"},                             // 11
    {0x63D5C0, "lighting: the exposure history's weight [guess]"},                // 12
    {0x63DA60, "lighting: a second history's weights [guess]"},                   // 13
    {0x64241A, "a cut flag passed to +0x4BE630"},                                 // 14
    {0x673020, "a view's history (cut 2: its matrix taken again)"},               // 15
    {0x673710, "a view's history (by the cut's kind)"},                           // 16
    {0x678154, "a view's history (cut 2)"},                                       // 17
    {0x741A99, "fog composite [guess]"},                                          // 18
    {0x74A548, "an eased value (+0x2510)"},                                       // 19
    {0x74F2F0, "particles' camera constants (+0x510)"},                           // 20
    {0x77351E, "a cut flag kept in ebp"},                                         // 21
    {0x784500, "the proxy walk's set-up"},                                        // 22
    {0x9BBA8F, "a per-object flag (+0xE1)"},                                      // 23
    {0xA465F0, "a flag: cut or a time step"},                                     // 24
    {0xA58269, "a flag: cut or a time step"},                                     // 25
    {0xA747F1, "the cut word kept for a loop"},                                   // 26
    {0xAF76E0, "SSAO: its history (with its stamp AA +0x1C008)"},                 // 27
    {0xAF9D40, "SSAO: its temporal resolve's reset (AA +0x1A598)"},               // 28
    {0xB00A16, "a cut flag in a job's constants"},                                // 29
};
inline constexpr int kPassCount = static_cast<int>(std::size(kPasses));
static_assert(kPassCount <= 64, "the chosen passes are a 64-bit set");

// How a reader reads: what the hook does in its place when the cut is hidden.
enum class Kind : uint8_t {
    CmpImm32,   // cmp dword [base+0x7D8], imm8: the flags of 0 - imm
    CmpImm8,    // cmp byte [base+0x7DC], imm8
    CmpReg32,   // cmp dword [base+0x7D8], reg32: the flags of 0 - reg
    MovzxByte,  // movzx reg32, byte [base+0x7DC]: reg = 0
    Mov32,      // mov reg32, dword [base+0x7D8]: reg = 0
};

// x86 register numbers (rax 0, rcx 1, rdx 2, rbx 3, rsp 4, rbp 5, rsi 6, rdi 7, r8..r15).
struct Site {
    uint32_t rva;      // the instruction (the hook)
    uint8_t len;       // its length: the hidden path goes on after it
    Kind kind;
    uint8_t base;      // the camera's register
    uint8_t other;     // CmpReg32: the compared register; MovzxByte, Mov32: the destination
    int32_t imm;       // CmpImm32, CmpImm8
    uint8_t pass;      // index into kPasses
    const char* pattern;
};
inline constexpr Site kSites[] = {
    {0x4DB1DA, 7, Kind::CmpImm32, 0, 0, 0, 0, "83 B8 D8 07 00 00 00"},
    {0x609D3D, 7, Kind::CmpImm32, 0, 0, 0, 1, "83 B8 D8 07 00 00 00"},
    {0x60CA74, 8, Kind::CmpImm8, 15, 0, 0, 2, "41 80 BF DC 07 00 00 00"},
    {0x60CA82, 8, Kind::CmpImm32, 15, 0, 0, 2, "41 83 BF D8 07 00 00 00"},
    {0x60FE67, 7, Kind::CmpReg32, 6, 13, 0, 3, "44 39 AE D8 07 00 00"},
    {0x610E30, 7, Kind::CmpImm32, 0, 0, 0, 4, "83 B8 D8 07 00 00 00"},
    {0x614B5E, 9, Kind::CmpImm32, 12, 0, 0, 5, "41 83 BC 24 D8 07 00 00 00"},
    {0x618EFA, 7, Kind::CmpImm32, 6, 0, 0, 6, "83 BE D8 07 00 00 00"},
    {0x61925A, 8, Kind::MovzxByte, 0, 13, 0, 7, "44 0F B6 A8 DC 07 00 00"},
    {0x6214FD, 7, Kind::CmpReg32, 3, 14, 0, 8, "44 39 B3 D8 07 00 00"},
    {0x631C92, 7, Kind::CmpImm32, 0, 0, 0, 9, "83 B8 D8 07 00 00 00"},
    {0x63D346, 7, Kind::CmpImm32, 7, 0, 0, 10, "83 BF D8 07 00 00 00"},
    {0x63D9BF, 7, Kind::CmpReg32, 14, 3, 0, 11, "41 39 9E D8 07 00 00"},
    {0x63E182, 7, Kind::CmpReg32, 13, 6, 0, 12, "41 39 B5 D8 07 00 00"},
    {0x642538, 7, Kind::MovzxByte, 0, 0, 0, 13, "0F B6 80 DC 07 00 00"},
    {0x67326F, 6, Kind::CmpReg32, 0, 6, 0, 14, "39 B0 D8 07 00 00"},
    {0x67327D, 7, Kind::CmpImm32, 0, 0, 2, 14, "83 B8 D8 07 00 00 02"},
    {0x67373D, 8, Kind::CmpImm32, 15, 0, 0, 15, "41 83 BF D8 07 00 00 00"},
    {0x67375A, 7, Kind::Mov32, 15, 1, 0, 15, "41 8B 8F D8 07 00 00"},
    {0x678385, 7, Kind::CmpImm32, 0, 0, 2, 16, "83 B8 D8 07 00 00 02"},
    {0x741E87, 7, Kind::CmpImm8, 3, 0, 0, 17, "80 BB DC 07 00 00 00"},
    {0x74A5BA, 7, Kind::CmpImm32, 0, 0, 0, 18, "83 B8 D8 07 00 00 00"},
    {0x74F4E6, 8, Kind::MovzxByte, 14, 1, 0, 19, "41 0F B6 8E DC 07 00 00"},
    {0x77352B, 7, Kind::MovzxByte, 0, 5, 0, 20, "0F B6 A8 DC 07 00 00"},
    {0x7845B0, 7, Kind::MovzxByte, 0, 0, 0, 21, "0F B6 80 DC 07 00 00"},
    {0x9BBE4A, 7, Kind::CmpReg32, 1, 15, 0, 22, "44 39 B9 D8 07 00 00"},
    {0xA46692, 7, Kind::CmpImm32, 0, 0, 0, 23, "83 B8 D8 07 00 00 00"},
    {0xA5832C, 7, Kind::CmpImm32, 0, 0, 0, 24, "83 B8 D8 07 00 00 00"},
    {0xA7481A, 6, Kind::Mov32, 0, 0, 0, 25, "8B 80 D8 07 00 00"},
    {0xAF7D35, 8, Kind::CmpImm32, 15, 0, 0, 26, "41 83 BF D8 07 00 00 00"},
    {0xAF9DB0, 7, Kind::CmpImm32, 3, 0, 0, 27, "83 BB D8 07 00 00 00"},
    {0xB00C11, 7, Kind::MovzxByte, 1, 0, 0, 28, "0F B6 81 DC 07 00 00"},
};
inline constexpr int kSiteCount = static_cast<int>(std::size(kSites));

// The bytes at every site as written (a reader whose bytes differ is not hooked; the rest are).
template <typename Fetch>
bool SiteFound(const Site& s, Fetch&& fetch) {
    const size_t n = PatternSize(s.pattern);
    return n == s.len && Matches(fetch(s.rva, n), s.pattern);
}

// --- The word ---------------------------------------------------------------------------------------

inline constexpr uint64_t kAllPasses =
    kPassCount >= 64 ? ~0ull : ((1ull << kPassCount) - 1ull);

struct Words {
    uint64_t passes = kAllPasses;  // the passes that see our cut (bit i: kPasses[i])
    bool aoFresh = false;          // ao_fresh=1
};

inline bool SameWords(const Words& a, const Words& b) {
    return a.passes == b.passes && a.aoFresh == b.aoFresh;
}

// ao_fresh=1's passes: the SSAO's two readers (27 and 28).
inline constexpr uint64_t kAoPasses = (1ull << 26) | (1ull << 27);

// One item of the list: a number 1..kPassCount, a range "a-b" of them, or a pass's address in hex
// ("610e20", "0x610e20", "+0x610e20"). False for anything else.
inline bool AddItem(const std::string& item, uint64_t* set) {
    if (item.empty()) return false;
    const size_t dash = item.find('-');
    const auto number = [](const std::string& s, int* out) {
        if (s.empty() || s.size() > 3) return false;
        for (const char c : s) {
            if (c < '0' || c > '9') return false;
        }
        *out = std::atoi(s.c_str());
        return *out >= 1 && *out <= kPassCount;
    };
    int a = 0, b = 0;
    if (dash != std::string::npos && dash > 0) {
        if (!number(item.substr(0, dash), &a) || !number(item.substr(dash + 1), &b) || b < a) {
            return false;
        }
        for (int i = a; i <= b; ++i) *set |= 1ull << (i - 1);
        return true;
    }
    if (number(item, &a)) {
        *set |= 1ull << (a - 1);
        return true;
    }
    std::string hex = item;
    if (!hex.empty() && hex[0] == '+') hex.erase(0, 1);
    if (hex.size() > 2 && hex[0] == '0' && hex[1] == 'x') hex.erase(0, 2);
    if (hex.size() < 5 || hex.size() > 8) return false;
    char* end = nullptr;
    const unsigned long v = std::strtoul(hex.c_str(), &end, 16);
    if (!end || *end != '\0') return false;
    for (int i = 0; i < kPassCount; ++i) {
        if (kPasses[i].fn == v) {
            *set |= 1ull << i;
            return true;
        }
    }
    return false;
}

// The value of cut_pass=: "all", "none", or a list (commas or spaces) of AddItem's items. A list
// with an item not understood leaves the word as it was (a typo does not cut everything).
inline bool ParsePasses(const std::string& value, uint64_t* out) {
    if (value == "all" || value == "*") {
        *out = kAllPasses;
        return true;
    }
    if (value == "none" || value == "0") {
        *out = 0;
        return true;
    }
    uint64_t set = 0;
    size_t at = 0;
    bool any = false;
    while (at < value.size()) {
        const size_t end = value.find_first_of(", ;", at);
        const std::string item = value.substr(at, end == std::string::npos ? std::string::npos : end - at);
        if (!item.empty()) {
            if (!AddItem(item, &set)) return false;
            any = true;
        }
        if (end == std::string::npos) break;
        at = end + 1;
    }
    if (!any) return false;
    *out = set;
    return true;
}

// The same lines native_stereo.txt's ParseSwitch reads ('#' comments, `key=value` or `key value`,
// any case); only cut_pass= is taken.
inline Words ParseWords(bool there, const std::string& text) {
    Words w;
    if (!there) return w;
    size_t at = 0;
    while (at <= text.size()) {
        size_t end = text.find_first_of("\r\n", at);
        if (end == std::string::npos) end = text.size();
        std::string line = text.substr(at, end - at);
        at = end + 1;
        const size_t hash = line.find('#');
        if (hash != std::string::npos) line.resize(hash);
        const size_t first = line.find_first_not_of(" \t");
        if (first != std::string::npos) {
            line = LowerAscii(line.substr(first));
            line.resize(line.find_last_not_of(" \t") + 1);
            const size_t split = line.find_first_of("= \t");
            if (split == std::string::npos) continue;
            const std::string key = line.substr(0, split);
            const size_t from = line.find_first_not_of("= \t", split);
            const std::string value = from == std::string::npos ? "" : line.substr(from);
            if (key == "cut_pass") {
                uint64_t set = 0;
                if (ParsePasses(value, &set)) w.passes = set;
            } else if (key == "ao_fresh") {
                if (value == "1" || value == "on" || value == "yes") w.aoFresh = true;
                else if (value == "0" || value == "off" || value == "no") w.aoFresh = false;
            }
        }
        if (end == text.size()) break;
    }
    return w;
}

// The chosen passes as text: "all", "none", or "1-4,7,20".
inline std::string PassesText(uint64_t set) {
    if ((set & kAllPasses) == kAllPasses) return "all";
    if ((set & kAllPasses) == 0) return "none";
    std::string out;
    int i = 0;
    while (i < kPassCount) {
        if (!(set & (1ull << i))) {
            ++i;
            continue;
        }
        int j = i;
        while (j + 1 < kPassCount && (set & (1ull << (j + 1)))) ++j;
        if (!out.empty()) out += ",";
        out += std::to_string(i + 1);
        if (j > i) out += "-" + std::to_string(j + 1);
        i = j + 1;
    }
    return out;
}

// --- What a hidden reader reads ---------------------------------------------------------------------

// Whether reader `pass` reads our cut hidden: the cut it reads is ours alone (`own`: we wrote it
// for this render and the game had none) and the pass is not chosen.
inline bool Hidden(uint64_t chosen, int pass, bool own) {
    return own && pass >= 0 && pass < kPassCount && !(chosen & (1ull << pass));
}

// --- Histories that are the right eye's own (fix/ns-right-fsr-missing) ------------------------------
// Our cut is there so that two eyes do not blend one shared history. A pass whose history the
// right eye already has to itself (FSR per eye's twin, history_eyes=1's TAA and SSAO targets,
// fog_history=1's fog textures) has nothing shared to cut: the cut only threw that eye's history
// away in every right render (the owner, 2026-12-14 13:2x: the right eye "a little pixelated"
// and "missing the canopy light": the fog's light shafts drew with a history weight of 0, not
// 0.95, in every right render; cut_pass=all reached pass 11 226 times in 10 s). Those readers
// never see our cut, whatever cut_pass= says. A cut of the game's is never hidden.
struct OwnHistories {
    bool fsr = false;           // pass 4, the upscaler's dispatch: FSR per eye's twin context
    bool taa = false;           // pass 7, the TAA's reset: history_eyes=1's TAA group swapped in
    bool screenEffect = false;  // passes 27, 28, the SSAO: history_eyes=1's screen effect group
    bool fog = false;           // pass 11, the volumetric fog: fog_history=1's textures swapped in
};

inline constexpr uint64_t kFsrPass = 1ull << 3;    // pass 4 (+0x60FB40)
inline constexpr uint64_t kTaaPass = 1ull << 6;    // pass 7 (+0x618E90)
inline constexpr uint64_t kFogPass = 1ull << 10;   // pass 11 (+0x63C230)

inline uint64_t OwnMask(const OwnHistories& o) {
    return (o.fsr ? kFsrPass : 0) | (o.taa ? kTaaPass : 0) | (o.screenEffect ? kAoPasses : 0) |
           (o.fog ? kFogPass : 0);
}

// Whether reader `pass` reads our cut hidden, with the passes whose history is the eye's own.
inline bool HiddenWithOwn(uint64_t chosen, uint64_t own, int pass, bool ours) {
    return ours && pass >= 0 && pass < kPassCount &&
           (!(chosen & (1ull << pass)) || (own & (1ull << pass)));
}

// The kept passes as text: "4,7,11,27-28" or "none".
inline std::string OwnText(uint64_t own) {
    return (own & kAllPasses) ? PassesText(own) : std::string("none");
}

// rflags' bits a compare sets.
inline constexpr uint64_t kCarry = 1ull << 0, kParity = 1ull << 2, kAdjust = 1ull << 4,
                          kZero = 1ull << 6, kSign = 1ull << 7, kOverflow = 1ull << 11;
inline constexpr uint64_t kCompareFlags = kCarry | kParity | kAdjust | kZero | kSign | kOverflow;

// The flags `cmp a, b` leaves (a - b at `bits` 8 or 32), the other bits of `flags` kept.
inline uint64_t CompareFlags(uint64_t flags, uint32_t a, uint32_t b, int bits) {
    const uint32_t mask = bits == 8 ? 0xFFu : 0xFFFFFFFFu;
    const uint32_t sign = bits == 8 ? 0x80u : 0x80000000u;
    a &= mask;
    b &= mask;
    const uint32_t r = (a - b) & mask;
    uint64_t f = flags & ~kCompareFlags;
    if (a < b) f |= kCarry;
    if (r == 0) f |= kZero;
    if (r & sign) f |= kSign;
    if (((a ^ b) & (a ^ r)) & sign) f |= kOverflow;
    if (((a ^ b ^ r) & 0x10u) != 0) f |= kAdjust;
    uint32_t low = r & 0xFFu, ones = 0;
    while (low) {
        ones += low & 1u;
        low >>= 1;
    }
    if ((ones & 1u) == 0) f |= kParity;
    return f;
}

// What the hidden path does at a site, given the registers by number: the flags or the register
// written as if the camera held no cut (the word and the byte 0). `regs[16]` in, out.
struct Effect {
    uint64_t flags;
    bool writeReg;
    uint8_t reg;
    uint64_t value;
};
// The same for any value the camera's field is read as (`value`: the word, or the byte's 0 or 1).
inline Effect ReadEffect(const Site& s, uint64_t flags, const uint64_t regs[16], uint32_t value) {
    Effect e{flags, false, 0, 0};
    switch (s.kind) {
        case Kind::CmpImm32:
            e.flags = CompareFlags(flags, value, static_cast<uint32_t>(s.imm), 32);
            break;
        case Kind::CmpImm8:
            e.flags = CompareFlags(flags, value & 0xFFu, static_cast<uint32_t>(s.imm), 8);
            break;
        case Kind::CmpReg32:
            e.flags = CompareFlags(flags, value, static_cast<uint32_t>(regs[s.other & 15]), 32);
            break;
        case Kind::MovzxByte:
            e.writeReg = true;  // a 32-bit write clears the register's top half
            e.reg = s.other & 15;
            e.value = value & 0xFFu;
            break;
        case Kind::Mov32:
            e.writeReg = true;
            e.reg = s.other & 15;
            e.value = value;
            break;
    }
    return e;
}

inline Effect HiddenEffect(const Site& s, uint64_t flags, const uint64_t regs[16]) {
    return ReadEffect(s, flags, regs, 0);
}

// ao_fresh=1: a reader of an SSAO pass, while pairs run, reads a cut (the word and the byte 1)
// unless the camera already holds one.
inline bool Forced(bool aoFresh, int pass, bool pairsRun) {
    return aoFresh && pairsRun && pass >= 0 && pass < kPassCount && (kAoPasses & (1ull << pass));
}

// Pairs run: a second render in this tick or the one before (`last`: the tick of the last one).
inline bool PairsRun(uint32_t counter, uint32_t last, bool any) {
    return any && counter - last <= 1u;
}

}  // namespace tsv::syncstereo::passcut
