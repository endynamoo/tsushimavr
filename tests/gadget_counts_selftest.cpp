// Offline checks for Jin's gadget counts (src/game/GadgetCounts.h): the path followed from the
// game's own count getter, on this build's bytes and on a moved copy of them, and when the
// counts are logged. Bout 202: the old check could never pass (the mod's own hook was in the
// bytes it compared), so every gadget was shown with none left.

#include <cstdio>
#include <cstring>
#include <map>
#include <vector>

#include "game/GadgetCounts.h"
#include "game/InfiniteArrows.h"
#include "game/TorsoGadgets.h"

using namespace tsv::gadgetcounts;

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
// +0x8E3B80, the count getter (CRAFT_ITEM_COUNT_CUR's native)
constexpr uint8_t kGetter[] = {
    0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x6C, 0x24, 0x10, 0x48, 0x89, 0x74, 0x24, 0x18, 0x57,
    0x48, 0x83, 0xEC, 0x20, 0x33, 0xDB, 0x41, 0x8B, 0xF8, 0x48, 0x8B, 0xF1, 0x41, 0xF7, 0xC0, 0xFC,
    0xFF, 0xFF, 0xFF, 0x75, 0x1B, 0x41, 0x83, 0xF8, 0x01, 0x74, 0x15, 0x48, 0x8D, 0x0D, 0x26, 0x17,
    0x41, 0x01, 0x48, 0x63, 0xEA, 0xE8, 0xB6, 0xFF, 0xC3, 0xFF, 0x8B, 0x5C, 0xA8, 0x08,
};
// +0x523B70, the bank getter
constexpr uint8_t kBankGetter[] = {
    0x40, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8B, 0xD9, 0x48, 0x8D, 0x0D, 0x50, 0xE4, 0x9A, 0x01,
    0xE8, 0xDB, 0x6D, 0x07, 0x00, 0x84, 0xC0, 0x74, 0x0D, 0x48, 0x8D, 0x83, 0x18, 0x2F, 0x00, 0x00,
    0x48, 0x83, 0xC4, 0x20, 0x5B, 0xC3, 0x48, 0x8D, 0x0D, 0x33, 0xE4, 0x9A, 0x01, 0xE8, 0xCE, 0x6D,
    0x07, 0x00, 0x84, 0xC0, 0x48, 0x8D, 0x83, 0xB8, 0x4A, 0x00, 0x00, 0x75, 0x07, 0x48, 0x8D, 0x83,
    0x28, 0x0C, 0x00, 0x00, 0x48, 0x83, 0xC4, 0x20, 0x5B, 0xC3,
};
// +0x59A960 and +0x59A970, the save-slot tests
constexpr uint8_t kTestOne[] = {0x80, 0x3D, 0x91, 0xBC, 0x7E, 0x01, 0x01, 0x0F, 0x94, 0xC0, 0xC3};
constexpr uint8_t kTestTwo[] = {0x80, 0x3D, 0x81, 0xBC, 0x7E, 0x01, 0x02, 0x0F, 0x94, 0xC0, 0xC3};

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
    void SetRel(uint32_t rva, int32_t value) {
        for (auto& [start, bytes] : pieces) {
            if (rva >= start && rva + 4 <= start + bytes.size()) {
                std::memcpy(bytes.data() + (rva - start), &value, 4);
                return;
            }
        }
    }
};

Image ThisBuild() {
    Image image;
    image.Put(0x8E3B80, kGetter, sizeof(kGetter));
    image.Put(0x523B70, kBankGetter, sizeof(kBankGetter));
    image.Put(0x59A960, kTestOne, sizeof(kTestOne));
    image.Put(0x59A970, kTestTwo, sizeof(kTestTwo));
    return image;
}

bool FollowIn(const Image& image, uint32_t at, Path& path) {
    return Follow(at, [&](uint32_t rva, size_t size) { return image.At(rva, size); }, path);
}

void TestThisBuild() {
    Check("sizes: the patterns are as long as the code", sizeof(kGetter) == kCountGetSize &&
                                                             sizeof(kBankGetter) == kBankGetSize &&
                                                             sizeof(kTestOne) == kSlotTestSize);
    const Image image = ThisBuild();
    Path path;
    Check("this build: found from the getter", FollowIn(image, kCountGet, path) && path.found);
    Check("this build: the inventory (+0x28) the getter passes",
          path.inventoryArg == tsv::infinitearrows::kInventory + 0x28);
    Check("this build: the bank getter", path.bankGet == 0x523B70);
    Check("this build: the save-slot byte", path.slotByte == tsv::infinitearrows::kBankByte);
    Check("this build: the tests' values", path.slotValue[0] == 1 && path.slotValue[1] == 2);
    Check("this build: the banks", path.bank[0] == 0x2F18 && path.bank[1] == 0x4AB8 &&
                                       path.bank[2] == 0xC28);
    Check("this build: the count at the bank + 8", path.countDisp == 8);
    // The same dword the setter (+0x52C970) writes, for every byte and kind.
    bool same = true;
    for (int slot = 0; slot < 4; ++slot) {
        for (int kind = 0; kind < tsv::infinitearrows::kKinds; ++kind) {
            same = same && CountAt(path, static_cast<uint8_t>(slot), kind) ==
                               tsv::infinitearrows::CountAt(static_cast<uint8_t>(slot), kind);
        }
    }
    Check("this build: the setter's own dword for every bank and kind", same);
    Check("this build: the kunai in the first bank",
          CountAt(path, 0, 15) == 0x1CF52B0 + 0xC50 + 8 + 15 * 4);
    Check("this build: the sticky bomb with the byte 1",
          CountAt(path, 1, 17) == 0x1CF52B0 + 0x2F40 + 8 + 17 * 4);
    Check("this build: the smoke bomb with the byte 2",
          CountAt(path, 2, 16) == 0x1CF52B0 + 0x4AE0 + 8 + 16 * 4);
    Check("this build: no kind outside the 48",
          CountAt(path, 0, -1) == 0 && CountAt(path, 0, 48) == 0);
    Check("not found: no count", CountAt(Path{}, 0, 15) == 0);
}

// Bout 202's failure: the old check compared bytes the mod's own hook had changed.
void TestOldCheck() {
    namespace ia = tsv::infinitearrows;
    Check("old check: the arrow count hook is inside the bytes it compared",
          ia::kCountHook >= ia::kCountCheck &&
              ia::kCountHook + 5 <= ia::kCountCheck + sizeof(ia::kCountBytes));
    // The new path reads none of the setter: neither its bank pick nor its hook.
    const Image image = ThisBuild();
    Check("new path: the setter is not read",
          image.At(ia::kCountCheck, 1) == nullptr && image.At(ia::kBankPick, 1) == nullptr);
}

// A later build: the same code at other places, its calls and addresses moved.
void TestMoved() {
    Image image;
    const uint32_t getter = 0x900000, bank = 0x530000, one = 0x5A0000, two = 0x5A0020;
    const uint32_t inventoryArg = 0x1D00008, byte = 0x1D90000;
    image.Put(getter, kGetter, sizeof(kGetter));
    image.Put(bank, kBankGetter, sizeof(kBankGetter));
    image.Put(one, kTestOne, sizeof(kTestOne));
    image.Put(two, kTestTwo, sizeof(kTestTwo));
    image.SetRel(getter + kCountGetLea + 3,
                 static_cast<int32_t>(inventoryArg - (getter + kCountGetLea + 7)));
    image.SetRel(getter + kCountGetCall + 1,
                 static_cast<int32_t>(bank - (getter + kCountGetCall + 5)));
    image.SetRel(bank + kBankGetTestA + 1, static_cast<int32_t>(one - (bank + kBankGetTestA + 5)));
    image.SetRel(bank + kBankGetTestB + 1, static_cast<int32_t>(two - (bank + kBankGetTestB + 5)));
    image.SetRel(one + 2, static_cast<int32_t>(byte - (one + 7)));
    image.SetRel(two + 2, static_cast<int32_t>(byte - (two + 7)));
    Path path;
    Check("moved: found", FollowIn(image, getter, path));
    Check("moved: followed", path.inventoryArg == inventoryArg && path.bankGet == bank &&
                                 path.slotByte == byte);
    Check("moved: the kunai", CountAt(path, 0, 15) == inventoryArg + 0xC28 + 8 + 60);
    Check("moved: not at the old place", !FollowIn(image, kCountGet, path) && !path.found);

    // The two tests must read one byte.
    Image split = image;
    split.SetRel(two + 2, static_cast<int32_t>(byte + 1 - (two + 7)));
    Check("moved: two bytes is not the path", !FollowIn(split, getter, path));
}

// Other bytes anywhere along the path: not found, so every count is unknown and shown.
void TestOtherBytes() {
    {
        Image image = ThisBuild();
        std::vector<uint8_t> hooked(kGetter, kGetter + sizeof(kGetter));
        hooked[0] = 0xE9;  // someone's jump at the getter
        image.Put(0x8E3B80, hooked.data(), hooked.size());
        Path path;
        Check("other bytes: a jump at the getter", !FollowIn(image, kCountGet, path));
    }
    {
        Image image = ThisBuild();
        std::vector<uint8_t> other(kGetter, kGetter + sizeof(kGetter));
        other[61] = 0x0C;  // the count somewhere else in the bank: another getter
        image.Put(0x8E3B80, other.data(), other.size());
        Path path;
        Check("other bytes: the count's place", !FollowIn(image, kCountGet, path));
    }
    {
        Image image = ThisBuild();
        std::vector<uint8_t> other(kBankGetter, kBankGetter + sizeof(kBankGetter));
        other[23] = 0x75;  // jne for je: another bank getter
        image.Put(0x523B70, other.data(), other.size());
        Path path;
        Check("other bytes: the bank getter", !FollowIn(image, kCountGet, path));
    }
    {
        Image image = ThisBuild();
        std::vector<uint8_t> other(kTestTwo, kTestTwo + sizeof(kTestTwo));
        other[6] = 0x01;  // both tests for the same value
        image.Put(0x59A970, other.data(), other.size());
        Path path;
        Check("other bytes: two tests of one value", !FollowIn(image, kCountGet, path));
    }
    {
        Image image;
        image.Put(0x8E3B80, kGetter, sizeof(kGetter));  // the bank getter not readable
        Path path;
        Check("other bytes: nothing to read", !FollowIn(image, kCountGet, path) && !path.found);
    }
}

// The fallback: the getter's signature, once in a block of code.
void TestSignature() {
    tsv::sigs::Pattern pattern;
    Check("signature: parses", tsv::sigs::Parse(kCountGetPattern, pattern) &&
                                   pattern.bytes.size() == kCountGetSize);
    std::vector<uint8_t> code(0x400, 0xCC);
    std::memcpy(code.data() + 0x123, kGetter, sizeof(kGetter));
    size_t where[2] = {};
    Check("signature: once", tsv::sigs::FindAll(code.data(), code.size(), pattern, where, 1) == 1 &&
                                 where[0] == 0x123);
    std::memcpy(code.data() + 0x300, kGetter, sizeof(kGetter));
    Check("signature: twice is not used",
          tsv::sigs::FindAll(code.data(), code.size(), pattern, where, 1) == 2);
    tsv::sigs::Pattern bank, test;
    Check("signature: the bank getter and the tests parse",
          tsv::sigs::Parse(kBankGetPattern, bank) && bank.bytes.size() == kBankGetSize &&
              tsv::sigs::Parse(kSlotTestPattern, test) && test.bytes.size() == kSlotTestSize);
}

// Unknown means shown; none left means hidden.
void TestShown() {
    Check("sane: a failed read is not known", Sane(false, 5) == -1);
    Check("sane: a count", Sane(true, 0) == 0 && Sane(true, 7) == 7);
    Check("sane: nonsense is not known", Sane(true, -1) == -1 && Sane(true, 200000) == -1);
    namespace tg = tsv::torsogadgets;
    Check("shown: not known", tg::OnHim(Sane(false, 0)));
    Check("hidden: none left", !tg::OnHim(Sane(true, 0)));
    Check("shown: some", tg::OnHim(Sane(true, 3)));
    Check("kinds: the watched gadgets are the mod's",
          kWatchedKinds[0] == tg::CraftKind(tg::Item::Kunai) &&
              kWatchedKinds[1] == tg::CraftKind(tg::Item::Sticky) &&
              kWatchedKinds[2] == tg::CraftKind(tg::Item::Smoke));
    Check("kinds: their names", std::strcmp(tsv::infinitearrows::KindName(15),
                                            "AmmoThrowingDagger") == 0 &&
                                    std::strcmp(tsv::infinitearrows::KindName(16),
                                                "AmmoSmokeBomb") == 0 &&
                                    std::strcmp(tsv::infinitearrows::KindName(17),
                                                "AmmoStickyBomb") == 0);
}

// When "gadgets: counts ..." is logged.
void TestLog() {
    CountLog log;
    Snapshot a;
    a.slot = 0;
    a.count[0] = 5;
    a.count[1] = 3;
    a.count[2] = 2;
    Check("log: the first read", log.Update(0x1000, a) == Why::First);
    Check("log: not again for the same", log.Update(0x1000, a) == Why::None);
    Snapshot thrown = a;
    thrown.count[0] = 4;
    Check("log: a throw", log.Update(0x1000, thrown) == Why::Change);
    Check("log: once", log.Update(0x1000, thrown) == Why::None);
    Snapshot bank = thrown;
    bank.slot = 1;
    Check("log: another bank", log.Update(0x1000, bank) == Why::Change);
    Check("log: Jin gone (loading) is not logged", log.Update(0, bank) == Why::None);
    Check("log: a new Jin is a load", log.Update(0x2000, bank) == Why::Load);
    Snapshot none = bank;
    none.count[2] = 0;
    Check("log: none left", log.Update(0x2000, none) == Why::Change);
    Check("log: the names", std::strcmp(WhyName(Why::Load), "on load") == 0 &&
                                std::strcmp(WhyName(Why::Change), "changed") == 0);
}

}  // namespace

int main() {
    TestThisBuild();
    TestOldCheck();
    TestMoved();
    TestOtherBytes();
    TestSignature();
    TestShown();
    TestLog();
    std::printf("gadget_counts: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
