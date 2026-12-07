// Offline checks for the game's quick-fire ammo made at a point (src/game/SmokeAtPoint.h),
// Kage-Kubi's smoke bomb with no throw (2026-12-06):
// 1. The spawn and the fuse followed on this build's bytes, on a moved copy, and refused on
//    other bytes.
// 2. The matrix, the place, the kinds, the fuse's time as the game makes it.
// 3. kage_kubi.txt's smoke words (`smoke at`, `smoke way`, `smoke fuse`) beside KageKubi.h's.
// 4. The log's verdicts on what the made bomb did.
// 5. With the game's exe (argument 1, TSUSHIMAVR_GAME_EXE, or Steam's default folder): each
//    pattern matches once on the pinned build, at the offsets above. Skipped without the exe.

#define _CRT_SECURE_NO_WARNINGS  // std::getenv

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <map>
#include <string>
#include <vector>

#include "core/ModSwitches.h"
#include "game/KageKubi.h"
#include "game/SmokeAtPoint.h"

using namespace tsv::smokeatpoint;

namespace {

int g_checks = 0;
int g_failures = 0;

void Check(const char* name, bool ok) {
    ++g_checks;
    if (!ok) {
        ++g_failures;
        std::printf("FAIL %s\n", name);
    }
}

// Build v1053.9.1110.1020, copied from GhostOfTsushima.exe.
// +0xBABA70, the ammo spawn (to its class check)
constexpr uint8_t kSpawnBytes[] = {
    0x48, 0x89, 0x5C, 0x24, 0x10, 0x57, 0x48, 0x81, 0xEC, 0x80, 0x00, 0x00, 0x00, 0x48, 0x8B, 0x05,
    0x9C, 0x18, 0xDF, 0x00, 0x48, 0x33, 0xC4, 0x48, 0x89, 0x44, 0x24, 0x70, 0x48, 0x8B, 0xFA, 0x83,
    0xF9, 0x1E, 0x0F, 0x87, 0xD6, 0x00, 0x00, 0x00, 0x48, 0x63, 0xC1, 0x48, 0x8D, 0x0D, 0x5E, 0x91,
    0x6C, 0x00, 0x8B, 0x14, 0x81, 0x48, 0x8D, 0x0D, 0x34, 0xCE, 0x81, 0x02, 0xE8, 0x5F, 0xD5, 0xAA,
    0xFF, 0x48, 0x8B, 0xD8, 0x48, 0x85, 0xC0, 0x0F, 0x84, 0xB1, 0x00, 0x00, 0x00, 0x0F, 0x28, 0x0D,
    0xAC, 0x8A, 0x6C, 0x00, 0x48, 0x8D, 0x54, 0x24, 0x20, 0x0F, 0x10, 0x5F, 0x30, 0x0F, 0x28, 0xD1,
    0x0F, 0x28, 0x05, 0xF9, 0x15, 0x56, 0x00, 0x48, 0x8B, 0xC8, 0x0F, 0x54, 0x57, 0x20, 0x0F, 0xC6,
    0xC3, 0xA0, 0x0F, 0xC6, 0xD8, 0x24, 0x0F, 0x28, 0xC1, 0x0F, 0x54, 0x47, 0x10, 0x0F, 0x54, 0x0F,
    0x0F, 0x29, 0x44, 0x24, 0x30, 0x0F, 0x29, 0x4C, 0x24, 0x20, 0x0F, 0x29, 0x54, 0x24, 0x40, 0x0F,
    0x29, 0x5C, 0x24, 0x50, 0xE8, 0x87, 0xFE, 0xD8, 0xFF, 0x33, 0xD2, 0x48, 0x8B, 0xCB, 0xE8, 0x9D,
    0x7F, 0x9F, 0xFF, 0x48, 0x8B, 0xF8, 0x48, 0x85, 0xC0, 0x74, 0x53, 0x48, 0x8B, 0xC8, 0xE8, 0x7D,
    0x91, 0xE2, 0xFF, 0x48, 0x8B, 0xD8, 0x48, 0x85, 0xC0, 0x74, 0x3B, 0x48, 0x8B, 0x10, 0x48, 0x8B,
    0xC8, 0xFF, 0x52, 0x20, 0x83, 0xC0, 0xE3, 0x83, 0xF8, 0x04,
};
// +0xCE6880, PRIME's native
constexpr uint8_t kNativeBytes[] = {
    0x48, 0x8B, 0xC2, 0x45, 0x33, 0xC0, 0x48, 0x8D, 0x91, 0xB0, 0x07, 0x00, 0x00, 0xF3, 0x0F, 0x10,
    0x18, 0xE9, 0xCA, 0x9B, 0xEC, 0xFF,
};
// +0xBB0460, the fuse (its first 45 bytes)
constexpr uint8_t kFuseBytes[] = {
    0x48, 0x89, 0x5C, 0x24, 0x10, 0x56, 0x48, 0x83, 0xEC, 0x30, 0x0F, 0x29, 0x74, 0x24, 0x20, 0x49,
    0x8B, 0xF0, 0x0F, 0x28, 0xF3, 0x48, 0x8B, 0xDA, 0xE8, 0x63, 0x68, 0xC9, 0xFF, 0x84, 0xC0, 0x0F,
    0x84, 0xAB, 0x00, 0x00, 0x00, 0x66, 0x0F, 0x6E, 0x0D, 0x67, 0xE9, 0x8E, 0x00,
};
// +0x791920, CGrenade's class id (its vtable +0x1275250, +0x20)
constexpr uint8_t kGrenadeId[] = {0xB8, 0x20, 0x00, 0x00, 0x00, 0xC3};

// A sparse image: pieces of code at their offsets.
struct Image {
    std::map<uint32_t, std::vector<uint8_t>> pieces;

    void Put(uint32_t rva, const uint8_t* bytes, size_t size) {
        pieces[rva] = std::vector<uint8_t>(bytes, bytes + size);
    }
    const uint8_t* At(uint32_t rva, size_t size) const {
        for (const auto& [start, bytes] : pieces) {
            if (rva >= start && rva + size <= start + bytes.size()) {
                return bytes.data() + (rva - start);
            }
        }
        return nullptr;
    }
    void SetInt(uint32_t rva, int32_t value) {
        for (auto& [start, bytes] : pieces) {
            if (rva >= start && rva + 4 <= start + bytes.size()) {
                std::memcpy(bytes.data() + (rva - start), &value, 4);
                return;
            }
        }
    }
    void SetByte(uint32_t rva, uint8_t value) {
        for (auto& [start, bytes] : pieces) {
            if (rva >= start && rva < start + bytes.size()) {
                bytes[rva - start] = value;
                return;
            }
        }
    }
};

Image ThisBuild() {
    Image image;
    image.Put(kSpawn, kSpawnBytes, sizeof(kSpawnBytes));
    image.Put(kPrimeNative, kNativeBytes, sizeof(kNativeBytes));
    image.Put(0xBB0460, kFuseBytes, sizeof(kFuseBytes));
    return image;
}

Found FollowIn(const Image& image, uint32_t spawn, uint32_t native) {
    return Follow(spawn, native, [&](uint32_t rva, size_t size) { return image.At(rva, size); });
}

void TestThisBuild() {
    Check("sizes: the patterns are as long as the code", sizeof(kSpawnBytes) == kSpawnSize &&
                                                             sizeof(kNativeBytes) == kPrimeNativeSize &&
                                                             sizeof(kFuseBytes) == kPrimeSize);
    const Found f = FollowIn(ThisBuild(), kSpawn, kPrimeNative);
    Check("this build: the spawn", f.spawn && f.spawnAt == 0xBABA70);
    Check("this build: the spawn takes kinds 0 to 30", f.mostKind == 30);
    Check("this build: the smoke bomb is a kind it takes", KindTaken(kAmmoSmoke, f.mostKind) &&
                                                               KindTaken(kAmmoKunai, f.mostKind) &&
                                                               KindTaken(kAmmoSticky, f.mostKind));
    Check("this build: the fuse through PRIME's native", f.prime && f.nativeAt == 0xCE6880 &&
                                                             f.primeAt == 0xBB0460);
    Check("this build: the trigger at the bomb +0x7B0", f.triggerAt == 0x7B0);
    Check("this build: the clock +0x149EDF4 (SlowMotion.h's)", f.clockAt == 0x149EDF4);
}

// A later build: the same code elsewhere, its jump and the clock's address moved.
void TestMoved() {
    Image image;
    const uint32_t spawn = 0xC00000, native = 0xD10000, fuse = 0xC10000, clock = 0x1500000;
    image.Put(spawn, kSpawnBytes, sizeof(kSpawnBytes));
    image.Put(native, kNativeBytes, sizeof(kNativeBytes));
    image.Put(fuse, kFuseBytes, sizeof(kFuseBytes));
    image.SetInt(native + kPrimeNativeJump + 1,
                 static_cast<int32_t>(fuse) - static_cast<int32_t>(native + kPrimeNativeJump + 5));
    image.SetInt(fuse + kPrimeClock + 4,
                 static_cast<int32_t>(clock) - static_cast<int32_t>(fuse + kPrimeClock + 8));
    image.SetInt(native + kPrimeNativeTrigger, 0x7C0);  // the bomb grew by 0x10
    const Found f = FollowIn(image, spawn, native);
    Check("moved: the spawn", f.spawn && f.spawnAt == spawn);
    Check("moved: the fuse followed through the native's jump", f.prime && f.primeAt == fuse);
    Check("moved: the trigger read from the native", f.triggerAt == 0x7C0);
    Check("moved: the clock read from the fuse", f.clockAt == clock);
}

void TestOtherBytes() {
    {
        Image image = ThisBuild();
        image.SetByte(kSpawn + 0xC4, 0x84);  // the class check, changed
        const Found f = FollowIn(image, kSpawn, kPrimeNative);
        Check("other bytes: no spawn", !f.spawn && f.spawnAt == 0);
        Check("other bytes: the fuse found on its own", f.prime);
    }
    {
        Image image = ThisBuild();
        image.SetInt(kPrimeNative + kPrimeNativeTrigger, 0x100);  // not inside a bomb's own fields
        Check("other bytes: a trigger outside the bomb is no fuse",
              !FollowIn(image, kSpawn, kPrimeNative).prime);
    }
    {
        Image image = ThisBuild();
        image.SetByte(0xBB0460 + 5, 0x55);  // push rbp: another function
        const Found f = FollowIn(image, kSpawn, kPrimeNative);
        Check("other bytes: the jump to other code is no fuse", f.spawn && !f.prime);
    }
    Check("nothing there: nothing found", !FollowIn(Image{}, kSpawn, kPrimeNative).spawn);
    // Found by its signature in a block of code: once, at its place.
    std::vector<uint8_t> text(0x4000, 0xCC);
    std::memcpy(text.data() + 0x1230, kSpawnBytes, sizeof(kSpawnBytes));
    tsv::sigs::Pattern p;
    size_t where[2] = {};
    const size_t n = tsv::sigs::Parse(kSpawnPattern, p)
                         ? tsv::sigs::FindAll(text.data(), text.size(), p, where, 1)
                         : 0;
    Check("signature: the spawn found once, at its place", n == 1 && where[0] == 0x1230);
}

void TestClasses() {
    Check("CGrenade's getter: 0x20", ClassFromGetter(kGrenadeId) == kClassGrenade);
    const uint8_t other[6] = {0xB8, 0x05, 0x00, 0x00, 0x00, 0xC3};
    const uint8_t notGetter[6] = {0x48, 0x8B, 0xC1, 0x00, 0x00, 0xC3};
    Check("not an ammo class: -1", ClassFromGetter(other) == -1 && ClassFromGetter(notGetter) == -1 &&
                                       ClassFromGetter(nullptr) == -1);
    Check("bombs fuse", Fuses(kClassBomb) && Fuses(kClassMissile) && Fuses(kClassGrenade));
    Check("arrows and the kunai do not", !Fuses(kClassAmmo) && !Fuses(kClassBullet) && !Fuses(-1));
    Check("names", std::strcmp(ClassName(kClassGrenade), "CGrenade") == 0 &&
                       std::strcmp(ClassName(7), "not an ammo class") == 0);
}

void TestMaking() {
    const float place[3] = {-123456.0f, 7890.5f, 2500.0f};
    float m[16];
    Matrix(place, 10.0f, m);
    Check("matrix: upright", m[0] == 1.0f && m[5] == 1.0f && m[10] == 1.0f && m[1] == 0.0f &&
                                 m[2] == 0.0f && m[4] == 0.0f && m[6] == 0.0f && m[8] == 0.0f &&
                                 m[9] == 0.0f);
    Check("matrix: w", m[3] == 0.0f && m[7] == 0.0f && m[11] == 0.0f && m[15] == 1.0f);
    Check("matrix: at the place, lifted", m[12] == place[0] && m[13] == place[1] &&
                                              m[14] == place[2] + 10.0f);
    const float nan[3] = {0.0f, std::nanf(""), 0.0f};
    const float zero[3] = {0.0f, 0.0f, 0.0f};
    const float far[3] = {9.0e6f, 0.0f, 0.0f};
    Check("place: sane", PlaceSane(place));
    Check("place: not finite, unset or out of the world",
          !PlaceSane(nan) && !PlaceSane(zero) && !PlaceSane(far));
    Check("kinds: 0 to most only", KindTaken(0, 30) && KindTaken(30, 30) && !KindTaken(31, 30) &&
                                       !KindTaken(-1, 30) && !KindTaken(19, -1));
    // The game's fuse: now + the delay in 1/1440 s, never later than the trigger it had.
    Check("fuse: at once", FuseAt(14400, 0.0f, kNoTrigger) == 14400);
    Check("fuse: half a second", FuseAt(14400, 0.5f, kNoTrigger) == 15120);
    Check("fuse: never later", FuseAt(14400, 0.5f, 14500) == 14500);
    Check("fuse: no overflow", FuseAt(2147480000, 10.0f, kNoTrigger) == kNoTrigger);
}

void TestPlan() {
    const Plan d = ParsePlan("");
    Check("plan: the default is the target, made there, at once",
          d.at == At::Target && d.way == Way::Spawn && d.fuse == 0.0f && d.lift == kLiftDefault);
    Check("plan: at start", ParsePlan("smoke at start").at == At::Start);
    Check("plan: at both, any case", ParsePlan("Smoke At BOTH").at == At::Both);
    Check("plan: thrown the old way", ParsePlan("smoke way throw").way == Way::Throw);
    Check("plan: a fuse", ParsePlan("smoke fuse 0.25").fuse == 0.25f);
    Check("plan: a fuse out of range is the default", ParsePlan("smoke fuse 5").fuse == 0.0f);
    Check("plan: an unknown place is the default", ParsePlan("smoke at moon").at == At::Target);
    Check("plan: where", AtStart(ParsePlan("smoke at both")) && AtTarget(ParsePlan("smoke at both")) &&
                             AtStart(ParsePlan("smoke at start")) &&
                             !AtTarget(ParsePlan("smoke at start")) && !AtStart(d) && AtTarget(d));
    // Beside KageKubi.h's own words, in the same file: each reads only its own.
    const std::string text = "range 10\nsmoke cost 1\nsmoke at both\nsmoke fuse 0.5\nsmoke 1\nchain 2";
    const Plan p = ParsePlan(text);
    const tsv::kagekubi::Settings s = tsv::kagekubi::Parse(true, text);
    Check("both files' words: the plan", p.at == At::Both && p.fuse == 0.5f);
    Check("both files' words: Kage-Kubi's own", s.on && s.range == 1000.0f && s.smokeCost &&
                                                     s.smoke && s.chainMs == 2000);
    Check("smoke 0 is still Kage-Kubi's", !tsv::kagekubi::Parse(true, "smoke at start smoke 0").smoke &&
                                              ParsePlan("smoke at start smoke 0").at == At::Start);
    Check("names", std::strstr(AtName(At::Start), "start") != nullptr);
}

void TestVerdicts() {
    Reading r;
    r.read = true;
    r.sameClass = true;
    r.flags = 0;
    r.slot = -1;
    r.trigger = 14400;
    r.clock = 14400;
    Check("not started yet: waiting", Judge(r, 300) == Verdict::Waiting);
    Check("never started: said", Judge(r, kStartMostMs) == Verdict::NotStarted);
    r.flags = kStartedBit;
    r.slot = 12;
    Check("started, the trigger not long passed: waiting", Judge(r, 300) == Verdict::Waiting);
    r.clock = 14400 + kStuckTicks;
    Check("started, the trigger long passed, still there: stuck", Judge(r, 600) == Verdict::Stuck);
    r.slot = -1;
    Check("left the update list: gone", Judge(r, 600) == Verdict::Gone);
    r.slot = 12;
    r.sameClass = false;
    Check("another object there now: gone", Judge(r, 600) == Verdict::Gone);
    r.read = false;
    Check("not readable: gone", Judge(r, 600) == Verdict::Gone);
    Reading none;
    none.read = true;
    none.sameClass = true;
    none.flags = kStartedBit;
    none.slot = 3;
    none.clock = 99999;
    Check("no trigger (not a bomb): waiting until the end", Judge(none, 1900) == Verdict::Waiting);
    Check("verdict names", std::strstr(VerdictName(Verdict::Stuck), "STUCK") != nullptr);
}

// --- The game's exe -----------------------------------------------------------------------------

struct Text {
    const uint8_t* data = nullptr;
    size_t size = 0;
    uint32_t rva = 0;
};

bool FindText(const std::vector<uint8_t>& exe, Text& t) {
    auto u16 = [&](size_t o) { uint16_t v; std::memcpy(&v, &exe[o], 2); return v; };
    auto u32 = [&](size_t o) { uint32_t v; std::memcpy(&v, &exe[o], 4); return v; };
    if (exe.size() < 0x400 || exe[0] != 'M' || exe[1] != 'Z') return false;
    const size_t pe = u32(0x3C);
    if (pe + 24 > exe.size() || u32(pe) != 0x00004550) return false;
    const uint16_t count = u16(pe + 6);
    const size_t first = pe + 24 + u16(pe + 20);
    for (uint16_t i = 0; i < count; ++i) {
        const size_t s = first + i * 40;
        if (s + 40 > exe.size()) return false;
        if (std::memcmp(&exe[s], ".text\0\0\0", 8) == 0) {
            const uint32_t virt = u32(s + 8), rva = u32(s + 12), raw = u32(s + 16), at = u32(s + 20);
            const size_t n = virt < raw ? virt : raw;
            if (static_cast<size_t>(at) + n > exe.size()) return false;
            t = {exe.data() + at, n, rva};
            return true;
        }
    }
    return false;
}

void TestGame(const std::string& path) {
    std::ifstream file(path, std::ios::binary);
    const std::vector<uint8_t> exe((std::istreambuf_iterator<char>(file)),
                                   std::istreambuf_iterator<char>());
    if (exe.empty()) {
        std::printf("skipped: no game exe at %s\n", path.c_str());
        return;
    }
    Text text;
    Check("the exe has a .text section", FindText(exe, text));
    if (!text.data) return;
    const bool pinned = exe.size() == tsv::modswitch::kPinnedSize;
    const auto once = [&](const char* pattern, uint32_t* rva) {
        tsv::sigs::Pattern p;
        size_t where[2] = {};
        const size_t n = tsv::sigs::Parse(pattern, p)
                             ? tsv::sigs::FindAll(text.data, text.size, p, where, 1)
                             : 0;
        *rva = n == 1 ? text.rva + static_cast<uint32_t>(where[0]) : 0;
        return n;
    };
    uint32_t spawn = 0, native = 0, fuse = 0;
    const size_t a = once(kSpawnPattern, &spawn);
    const size_t b = once(kPrimeNativePattern, &native);
    const size_t c = once(kPrimePattern, &fuse);
    const Found f = Follow(spawn, native, [&](uint32_t rva, size_t size) -> const uint8_t* {
        if (rva < text.rva || rva + size > text.rva + text.size) return nullptr;
        return text.data + (rva - text.rva);
    });
    if (pinned) {
        Check("pinned exe: the spawn's signature once, at +0xBABA70", a == 1 && spawn == kSpawn);
        Check("pinned exe: PRIME's native once, at +0xCE6880", b == 1 && native == kPrimeNative);
        Check("pinned exe: the fuse once, at +0xBB0460", c == 1 && fuse == 0xBB0460);
        Check("pinned exe: followed", f.spawn && f.prime && f.primeAt == fuse &&
                                          f.triggerAt == 0x7B0 && f.clockAt == 0x149EDF4);
    }
    std::printf("game exe (%s build): spawn %zu match(es) +0x%X, PRIME's native %zu +0x%X, the "
                "fuse %zu +0x%X; followed: spawn %s, fuse %s (trigger +0x%X, clock +0x%X)\n",
                pinned ? "the pinned" : "another", a, spawn, b, native, c, fuse,
                f.spawn ? "yes" : "no", f.prime ? "yes" : "no", f.triggerAt, f.clockAt);
}

}  // namespace

int main(int argc, char** argv) {
    TestThisBuild();
    TestMoved();
    TestOtherBytes();
    TestClasses();
    TestMaking();
    TestPlan();
    TestVerdicts();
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
