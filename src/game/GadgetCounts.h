#pragma once

// Jin's gadget counts (torso_gadgets.txt hides a gadget he has none of), found through the
// game's own count getter. No game or Windows code here, so it is tested on its own
// (tests/gadget_counts_selftest.cpp); CameraProbe.cpp reads the image with it.
//
// Bout 202 (2026-12-06): "Jin's gadget counts NOT found (other bytes)". The old check
// compared the bytes of the count setter at +0x52C9C9, but the mod's own arrow count hook
// (+0x52C9D1, infinite_arrows.txt) had already put its jump there, so the check could never
// pass and every gadget stayed shown. The address itself was right.
//
// The path now (docs/RE-NOTES.md "Jin's gadget counts: the game's own getter"), none of it
// hooked by the mod:
//   CRAFT_ITEM_COUNT_CUR's native, the getter +0x8E3B80 (hero, kind, mode): mode 0 is Jin's
//     own count. The HUD's gadget counter (+0x8AEE70, on the count-changed event 0x7B) and
//     the quick-fire wheel read the counts through it.
//       lea rcx, [rip+X]       X = the inventory + 0x28 (+0x1CF52D8)
//       call +0x523B70         the bank getter: rax = the bank
//       mov ebx, [rax+rbp*4+8] Jin's count of kind rbp
//   The bank getter +0x523B70: `call` the first save-slot test (+0x59A960, byte == 1): bank
//     +0x2F18; else the second (+0x59A970, byte == 2): +0x4AB8; else +0xC28. From the
//     inventory, +0x28 more: +0x2F40, +0x4AE0, +0xC50, the setter's own banks.
//   Each save-slot test: cmp byte [rip+X], N; sete al; ret. X = +0x1D865F8 on this build.
// So Jin's count of `kind` is [inventory + 0x28 + bank(byte) + 8 + kind*4], the very dword the
// setter (+0x52C970) writes and the HUD shows. A spend goes through the setter too: the
// game's scripts (ADJUST_CRAFT_ITEM_COUNT, +0xCF852D) call the adjust +0x8E26C0, as do
// pickups (+0xAA7D7B), purchases and rewards; a load copies the whole bank from the save.
//
// The getter is found at its place on build v1053.9.1110.1020, else by its signature in
// .text; everything after it is followed through its own code (the call, the displacements),
// so a moved build still reads the right dword. Not found: the counts are unknown, and an
// unknown count is shown (TorsoGadgets.h OnHim).

#include <cstddef>
#include <cstdint>
#include <cstring>

#include "core/SigScan.h"

namespace tsv::gadgetcounts {

// The count getter, at its place on build v1053.9.1110.1020, and its signature. The lea's
// displacement is at +46, the call's at +54, the count's displacement (8) at +61.
inline constexpr uint32_t kCountGet = 0x8E3B80;
inline constexpr char kCountGetPattern[] =
    "48 89 5C 24 08 48 89 6C 24 10 48 89 74 24 18 57 48 83 EC 20 33 DB 41 8B F8 48 8B F1 "
    "41 F7 C0 FC FF FF FF 75 ?? 41 83 F8 01 74 ?? 48 8D 0D ?? ?? ?? ?? 48 63 EA E8 ?? ?? ?? "
    "?? 8B 5C A8 08";
inline constexpr size_t kCountGetSize = 62;
inline constexpr size_t kCountGetLea = 43;   // lea rcx, [rip+X] (7 bytes)
inline constexpr size_t kCountGetCall = 53;  // call the bank getter (5 bytes)
inline constexpr size_t kCountGetRead = 58;  // mov ebx, [rax+rbp*4+disp8] (4 bytes)

// The bank getter (+0x523B70 on this build): two save-slot tests and three banks.
inline constexpr char kBankGetPattern[] =
    "40 53 48 83 EC 20 48 8B D9 48 8D 0D ?? ?? ?? ?? E8 ?? ?? ?? ?? 84 C0 74 0D 48 8D 83 ?? "
    "?? ?? ?? 48 83 C4 20 5B C3 48 8D 0D ?? ?? ?? ?? E8 ?? ?? ?? ?? 84 C0 48 8D 83 ?? ?? ?? "
    "?? 75 07 48 8D 83 ?? ?? ?? ?? 48 83 C4 20 5B C3";
inline constexpr size_t kBankGetSize = 74;
inline constexpr size_t kBankGetTestA = 16;  // call the first test (5 bytes)
inline constexpr size_t kBankGetBankA = 25;  // lea rax, [rbx+disp32] (7 bytes): its bank
inline constexpr size_t kBankGetTestB = 45;  // call the second test
inline constexpr size_t kBankGetBankB = 52;  // its bank
inline constexpr size_t kBankGetElse = 61;   // neither

// A save-slot test: cmp byte [rip+X], N; sete al; ret.
inline constexpr char kSlotTestPattern[] = "80 3D ?? ?? ?? ?? ?? 0F 94 C0 C3";
inline constexpr size_t kSlotTestSize = 11;

// Jin's most of each kind (the hero +0x40D8 + kind*4, the getter of the most +0x8E3C20):
// for gadget_probe.txt, to tell "none left" from "not his yet".
inline constexpr uint32_t kHeroMost = 0x40D8;

// The quick-fire gadgets the mod draws on Jin, by craft item (InfiniteArrows.h KindName).
inline constexpr int kWatched = 3;
inline constexpr int kWatchedKinds[kWatched] = {15, 17, 16};  // kunai, sticky, smoke
inline constexpr const char* kWatchedNames[kWatched] = {"kunai", "sticky bomb", "smoke bomb"};

// Where Jin's counts are, as followed from the getter. All offsets from the image's base.
struct Path {
    bool found = false;
    uint32_t countGet = 0;     // the getter
    uint32_t inventoryArg = 0; // what it passes the bank getter (the inventory + 0x28)
    uint32_t bankGet = 0;      // the bank getter
    uint32_t slotByte = 0;     // the byte both tests read
    uint8_t slotValue[2] = {}; // the first test's value (1), the second's (2)
    int32_t bank[3] = {};      // the first test's bank, the second's, neither's
    int32_t countDisp = 0;     // Jin's count of kind k at bank + countDisp + k*4
};

inline int32_t Int32At(const uint8_t* p) {
    int32_t v = 0;
    std::memcpy(&v, p, 4);
    return v;
}

// The target of the rel32 at `insn + dispAt` of an instruction `size` long at `rva`.
inline uint32_t Target(uint32_t rva, const uint8_t* insn, size_t dispAt, size_t size) {
    return static_cast<uint32_t>(static_cast<int64_t>(rva) + static_cast<int64_t>(size) +
                                 Int32At(insn + dispAt));
}

inline bool Matches(const uint8_t* bytes, const char* pattern, size_t size) {
    sigs::Pattern p;
    if (!bytes || !sigs::Parse(pattern, p) || p.bytes.size() != size) {
        return false;
    }
    for (size_t i = 0; i < size; ++i) {
        if (p.keep[i] && bytes[i] != p.bytes[i]) {
            return false;
        }
    }
    return true;
}

// A bank's offset is sane: inside the inventory, which is about 0x91400 bytes long.
inline bool SaneBank(int32_t bank) { return bank > 0 && bank < 0x91400; }

// Follows the path from the getter at `countGet`. `fetch(rva, size)` returns the image's bytes
// at rva (size of them), or nullptr when they cannot be read. False, with `out.found` false,
// when any step's bytes are not what this build has.
template <typename Fetch>
bool Follow(uint32_t countGet, Fetch&& fetch, Path& out) {
    out = Path{};
    const uint8_t* get = fetch(countGet, kCountGetSize);
    if (!Matches(get, kCountGetPattern, kCountGetSize)) {
        return false;
    }
    Path path;
    path.countGet = countGet;
    path.inventoryArg = Target(countGet + kCountGetLea, get + kCountGetLea, 3, 7);
    path.bankGet = Target(countGet + kCountGetCall, get + kCountGetCall, 1, 5);
    path.countDisp = static_cast<int8_t>(get[kCountGetRead + 3]);
    const uint8_t* bank = fetch(path.bankGet, kBankGetSize);
    if (!Matches(bank, kBankGetPattern, kBankGetSize)) {
        return false;
    }
    const uint32_t tests[2] = {
        Target(path.bankGet + kBankGetTestA, bank + kBankGetTestA, 1, 5),
        Target(path.bankGet + kBankGetTestB, bank + kBankGetTestB, 1, 5)};
    path.bank[0] = Int32At(bank + kBankGetBankA + 3);
    path.bank[1] = Int32At(bank + kBankGetBankB + 3);
    path.bank[2] = Int32At(bank + kBankGetElse + 3);
    for (int i = 0; i < 2; ++i) {
        const uint8_t* test = fetch(tests[i], kSlotTestSize);
        if (!Matches(test, kSlotTestPattern, kSlotTestSize)) {
            return false;
        }
        const uint32_t byte = Target(tests[i], test, 2, 7);
        if (i == 1 && byte != path.slotByte) {
            return false;  // the two tests must read the same byte
        }
        path.slotByte = byte;
        path.slotValue[i] = test[6];
    }
    if (path.inventoryArg == 0 || path.slotByte == 0 || path.slotValue[0] == path.slotValue[1] ||
        !SaneBank(path.bank[0]) || !SaneBank(path.bank[1]) || !SaneBank(path.bank[2]) ||
        path.countDisp < 0 || path.countDisp > 0x40) {
        return false;
    }
    path.found = true;
    out = path;
    return true;
}

// The bank the game uses for the save-slot byte's value (the bank getter's choice).
inline int32_t BankFor(const Path& path, uint8_t slot) {
    return slot == path.slotValue[0]   ? path.bank[0]
           : slot == path.slotValue[1] ? path.bank[1]
                                       : path.bank[2];
}

// Jin's count of `kind`, from the image's base: 0 when the path is not found or the kind is
// not a craft item kind (0 to 47).
inline uint32_t CountAt(const Path& path, uint8_t slot, int kind) {
    if (!path.found || kind < 0 || kind >= 48) {
        return 0;
    }
    return static_cast<uint32_t>(static_cast<int64_t>(path.inventoryArg) + BankFor(path, slot) +
                                 path.countDisp + kind * 4);
}

// A count read from the game, as the mod uses it: -1 (not known, so shown) for a read that
// failed or a number no inventory holds.
inline int Sane(bool read, int32_t value) {
    return read && value >= 0 && value <= 100000 ? value : -1;
}

// The watched gadgets' counts, for "gadgets: counts ..." on a load and on each change.
struct Snapshot {
    int count[kWatched] = {-1, -1, -1};
    int slot = -1;  // the save-slot byte, -1 not read
    bool operator==(const Snapshot& o) const {
        return slot == o.slot && std::memcmp(count, o.count, sizeof(count)) == 0;
    }
    bool operator!=(const Snapshot& o) const { return !(*this == o); }
};

enum class Why { None, First, Load, Change };

// When to log the counts: the first reading, a new Jin (a load: his pawn changed) and any
// change of a count or of the bank. Not again for the same numbers.
class CountLog {
public:
    Why Update(uintptr_t jin, const Snapshot& now) {
        if (!seen_) {
            seen_ = true;
            jin_ = jin;
            last_ = now;
            return Why::First;
        }
        if (jin != jin_) {
            jin_ = jin;
            last_ = now;
            return jin ? Why::Load : Why::None;
        }
        if (now != last_) {
            last_ = now;
            return Why::Change;
        }
        return Why::None;
    }

private:
    bool seen_ = false;
    uintptr_t jin_ = 0;
    Snapshot last_;
};

inline const char* WhyName(Why why) {
    switch (why) {
        case Why::First: return "first read";
        case Why::Load: return "on load";
        case Why::Change: return "changed";
        default: return "";
    }
}

}  // namespace tsv::gadgetcounts
