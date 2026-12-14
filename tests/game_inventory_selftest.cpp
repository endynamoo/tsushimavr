// Offline checks for the VR inventory's view of the game's inventory (src/game/GameInventory.h):
// inventory.txt, the gear bank followed from the setters' code (a made-up image built from the
// signatures), the snapshot read from a bank's bytes, its text for the page and the log, and the
// game's Gear tab sent to our page.
//   build\bin\game_inventory_selftest.exe

#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <vector>

#include "core/SigScan.h"
#include "game/GameInventory.h"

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

namespace gi = tsv::gameinv;

void TestMode() {
    Check("mode: no file is on", gi::ParseMode("") == gi::Mode::On);
    Check("mode: on", gi::ParseMode("on\n") == gi::Mode::On);
    Check("mode: game", gi::ParseMode("game") == gi::Mode::Game);
    Check("mode: probe", gi::ParseMode("  PROBE  # logs\r\n") == gi::Mode::Probe);
    Check("mode: off", gi::ParseMode("off\n") == gi::Mode::Off);
    Check("mode: the last wins", gi::ParseMode("off\non\n") == gi::Mode::On);
    Check("mode: a comment is nothing", gi::ParseMode("# off\n") == gi::Mode::On);
    bool unknown = false;
    gi::ParseMode("onn\n", &unknown);
    Check("mode: a word not understood is said", unknown);
    Check("acts: on and game", gi::Acts(gi::Mode::On) && gi::Acts(gi::Mode::Game) && !gi::Acts(gi::Mode::Probe) &&
                                   !gi::Acts(gi::Mode::Off));
    Check("gear tab: on only", gi::SendsGearTab(gi::Mode::On) && !gi::SendsGearTab(gi::Mode::Game) &&
                                   !gi::SendsGearTab(gi::Mode::Probe));
    Check("reads: all but off", gi::Reads(gi::Mode::Probe) && !gi::Reads(gi::Mode::Off));
}

bool HasJin(const char* s) { return s && std::strstr(s, "Jin") != nullptr; }

void TestNames() {
    Check("names: supplies", std::string(gi::CraftName(gi::kSupplies)) == "Supplies");
    Check("names: kunai is 15", std::string(gi::CraftName(15)) == "Kunai");
    Check("names: out of range", std::string(gi::CraftName(48)) == "?" && std::string(gi::CraftName(-1)) == "?");
    Check("names: the katana's slot", std::string(gi::SlotName(gi::kSlotKatana)) == "Katana");
    Check("names: the bow's slot", std::string(gi::SlotName(gi::kSlotBow)) == "Bow");
    Check("names: 25 slots", std::string(gi::SlotName(24)) == "Mission ability" && std::string(gi::SlotName(25)) == "?");
    Check("names: the katana is yours", std::string(gi::GearKindText(294)) == "your own katana");
    Check("names: armour has the exe's name", gi::GearKindText(270) == nullptr);
    bool jin = false;
    for (int k = 0; k < gi::kCraftKinds; ++k) jin = jin || HasJin(gi::CraftName(k));
    for (int s = 0; s < gi::kGearSlots; ++s) jin = jin || HasJin(gi::SlotName(s));
    for (int k = 0; k < gi::kGearKinds; ++k) jin = jin || HasJin(gi::GearKindText(k));
    Check("names: gender-neutral (no Jin)", !jin);
    Check("groups", gi::GroupOf(0) == gi::CraftGroup::Ammo && gi::GroupOf(18) == gi::CraftGroup::Ammo &&
                        gi::GroupOf(19) == gi::CraftGroup::Material && gi::GroupOf(42) == gi::CraftGroup::Money &&
                        gi::GroupOf(45) == gi::CraftGroup::Other);
}

// --- A made-up image built from the signatures ---------------------------------------------

struct Image {
    std::map<uint32_t, std::vector<uint8_t>> blocks;
    const uint8_t* Fetch(uint32_t rva, size_t size) const {
        for (const auto& [at, bytes] : blocks) {
            if (rva >= at && rva + size <= at + bytes.size()) return bytes.data() + (rva - at);
        }
        return nullptr;
    }
};

void Put32(std::vector<uint8_t>& b, size_t at, int32_t v) { std::memcpy(b.data() + at, &v, 4); }

std::vector<uint8_t> FromPattern(const char* pattern) {
    tsv::sigs::Pattern p;
    tsv::sigs::Parse(pattern, p);
    return p.bytes;  // the wildcards are 0
}

// A setter at `rva` calling the test at `test`, banks yes/no, field `field`.
std::vector<uint8_t> Setter(uint32_t rva, uint32_t test, int32_t yes, int32_t no, int32_t field) {
    std::vector<uint8_t> b = FromPattern(gi::kSetterPattern);
    Put32(b, 43, static_cast<int32_t>(test - (rva + 47)));
    Put32(b, 54, yes);
    Put32(b, 64, no);
    Put32(b, 73, no);
    Put32(b, 83, yes);
    Put32(b, 91, field);
    return b;
}

// cmp byte [rip+X], value; sete al; ret
std::vector<uint8_t> Test(uint32_t rva, uint32_t byte, uint8_t value) {
    std::vector<uint8_t> b = {0x80, 0x3D, 0, 0, 0, 0, value, 0x0F, 0x94, 0xC0, 0xC3};
    Put32(b, 2, static_cast<int32_t>(byte - (rva + 7)));
    return b;
}

std::vector<uint8_t> EquipWrite(uint32_t rva, uint32_t inventory, uint32_t setter) {
    std::vector<uint8_t> b = FromPattern(gi::kEquipWritePattern);
    Put32(b, 6, static_cast<int32_t>(inventory - (rva + 10)));
    Put32(b, 14, static_cast<int32_t>(setter - (rva + 18)));
    return b;
}

constexpr uint32_t kTest = 0x59A960, kByte = 0x1D865F8, kInv = 0x1CF52B0;

Image MakeImage() {
    Image img;
    img.blocks[gi::kSlotSetter] = Setter(gi::kSlotSetter, kTest, 0x3160, 0xE70, 0);
    img.blocks[gi::kTierSetter] = Setter(gi::kTierSetter, kTest, 0x3160, 0xE70, 0x1190);
    img.blocks[kTest] = Test(kTest, kByte, 1);
    img.blocks[gi::kEquipWrite] = EquipWrite(gi::kEquipWrite, kInv, gi::kSlotSetter);
    img.blocks[gi::kAcquiredCompare] = {0x45, 0x3A, 0x7C, 0x04, 0x64};
    return img;
}

void TestLayout() {
    {
        const Image img = MakeImage();
        const auto fetch = [&](uint32_t rva, size_t size) { return img.Fetch(rva, size); };
        gi::Setter s;
        Check("setter: followed", gi::FollowSetter(gi::kSlotSetter, fetch, s) && s.test == kTest && s.bankYes == 0x3160 &&
                                      s.bankNo == 0xE70 && s.field == 0);
        gi::Layout l;
        const bool ok = gi::FollowLayout(gi::kSlotSetter, gi::kTierSetter, gi::kEquipWrite, gi::kAcquiredCompare, fetch, l);
        Check("layout: found", ok && l.found);
        Check("layout: the inventory", l.inventory == kInv);
        Check("layout: the save-slot byte", l.slotByte == kByte && l.yesValue == 1);
        Check("layout: the banks", l.bankYes == 0x3160 && l.bankNo == 0xE70);
        Check("layout: the fields", l.slotField == 0 && l.tierField == 0x1190 && l.acquiredField == 0x64);
        Check("layout: the bank by the byte", gi::BankFor(l, 1) == 0x3160 && gi::BankFor(l, 0) == 0xE70 &&
                                                  gi::BankFor(l, 2) == 0xE70);
        gi::Layout noTier;
        Check("layout: without the tier setter", gi::FollowLayout(gi::kSlotSetter, 0, gi::kEquipWrite, 0, fetch, noTier) &&
                                                     noTier.tierField == -1 && noTier.acquiredField == 0x64);
    }
    {
        Image img = MakeImage();
        img.blocks[gi::kEquipWrite] = EquipWrite(gi::kEquipWrite, kInv, gi::kTierSetter);
        const auto fetch = [&](uint32_t rva, size_t size) { return img.Fetch(rva, size); };
        gi::Layout l;
        Check("layout: an Equip write to another setter is refused",
              !gi::FollowLayout(gi::kSlotSetter, gi::kTierSetter, gi::kEquipWrite, 0, fetch, l) && !l.found &&
                  !l.why.empty());
    }
    {
        Image img = MakeImage();
        img.blocks[gi::kSlotSetter][64] ^= 0x10;  // the second lea pair no longer the same banks
        const auto fetch = [&](uint32_t rva, size_t size) { return img.Fetch(rva, size); };
        gi::Setter s;
        Check("setter: banks that disagree are refused", !gi::FollowSetter(gi::kSlotSetter, fetch, s));
    }
    {
        Image img = MakeImage();
        img.blocks[kTest][0] = 0x90;
        const auto fetch = [&](uint32_t rva, size_t size) { return img.Fetch(rva, size); };
        gi::Layout l;
        Check("layout: another test is refused", !gi::FollowLayout(gi::kSlotSetter, 0, gi::kEquipWrite, 0, fetch, l));
    }
    {
        const Image img = MakeImage();
        const auto fetch = [&](uint32_t rva, size_t size) { return img.Fetch(rva, size); };
        gi::Layout l;
        Check("layout: the slot setter must have field 0",
              !gi::FollowLayout(gi::kTierSetter, 0, gi::kEquipWrite, 0, fetch, l));
    }
    {
        // The pattern matches both setters in the made-up image.
        const Image img = MakeImage();
        tsv::sigs::Pattern p;
        Check("pattern: parses", tsv::sigs::Parse(gi::kSetterPattern, p) && p.bytes.size() == gi::kSetterSize);
        Check("pattern: the equip write", tsv::sigs::Parse(gi::kEquipWritePattern, p) &&
                                              p.bytes.size() == gi::kEquipWriteSize);
    }
}

void TestSnapshot() {
    gi::Layout l;
    l.found = true;
    l.slotField = 0;
    l.tierField = 0x1190;
    l.acquiredField = 0x64;
    std::vector<uint8_t> bank(gi::kBankBytes, 0);
    for (int s = 0; s < gi::kGearSlots; ++s) Put32(bank, static_cast<size_t>(s * 4), -1);
    Put32(bank, gi::kSlotKatana * 4, 294);
    Put32(bank, gi::kSlotBow * 4, 307);
    Put32(bank, 3 * 4, 276);           // ChestSakai
    Put32(bank, 5 * 4, 9999);          // nonsense: empty
    Put32(bank, 0x1190 + 294 * 4, 2);  // the katana's tier
    bank[0x64 + 294] = 1;
    bank[0x64 + 307] = 1;
    bank[0x64 + 276] = 1;
    gi::Snapshot s;
    gi::FromBank(bank.data(), l, &s);
    Check("snapshot: read", s.read);
    Check("snapshot: the katana", s.slot[gi::kSlotKatana] == 294 && s.tier[gi::kSlotKatana] == 2);
    Check("snapshot: the bow, no tier", s.slot[gi::kSlotBow] == 307 && s.tier[gi::kSlotBow] == 0);
    Check("snapshot: nonsense is empty", s.slot[5] == -1);
    Check("snapshot: slots filled", gi::SlotsFilled(s) == 3);
    Check("snapshot: acquired", gi::Acquired(s, 292, 312) == 2 && gi::Acquired(s, 0, 291) == 1);
    Check("worn text: ours, with the tier", gi::WornText(s, gi::kSlotKatana) == "your own katana (tier 2)");
    std::snprintf(s.name[3], sizeof(s.name[3]), "%s", "ChestSakai");
    Check("worn text: the exe's name", gi::WornText(s, 3) == "ChestSakai");
    Check("worn text: empty", gi::WornText(s, 0) == "nothing");
    s.count[gi::kSupplies] = 140;
    s.count[0] = 25;
    s.most[0] = 30;
    s.count[19] = 4;
    s.countsRead = true;
    Check("count text: ammo with its most", gi::CountText(s, 0) == "Arrows 25 of 30");
    Check("count text: money", gi::CountText(s, gi::kSupplies) == "Supplies 140");
    Check("kinds counted", gi::KindsCounted(s) == 3);
    const std::string summary = gi::Summary(s);
    Check("summary: counts, supplies, slots",
          summary.find("3 kinds counted") != std::string::npos && summary.find("supplies 140") != std::string::npos &&
              summary.find("slots 3 of 25") != std::string::npos && summary.find("Katana=294") != std::string::npos);
    gi::Snapshot t = s;
    Check("changes: none", gi::Changes(s, t).empty() && s == t);
    t.count[gi::kSupplies] = 150;
    t.slot[gi::kSlotBow] = 309;
    t.acquired[309] = 1;
    const std::string changes = gi::Changes(s, t);
    Check("changes: said", s != t && changes.find("Supplies 140 -> 150") != std::string::npos &&
                               changes.find("Bow 307 -> 309") != std::string::npos &&
                               changes.find("acquired +1 -0") != std::string::npos);
    gi::Snapshot many = s;
    for (int k = 0; k < gi::kCraftKinds; ++k) many.count[k] = s.count[k] + 1;
    Check("changes: capped", gi::Changes(s, many, 5).find("more") != std::string::npos);
    Check("sane", gi::SaneCount(true, 5) == 5 && gi::SaneCount(false, 5) == -1 && gi::SaneCount(true, -2) == -1 &&
                      gi::SaneKind(335) == 335 && gi::SaneKind(336) == -1);
}

void TestGearTab() {
    gi::GearTab t;
    gi::TabOut o = t.Update(31, 0, true);
    Check("tab: the tab bar is nothing", !o.pressB && !o.entered);
    o = t.Update(gi::kItemsPage, 100, true);
    Check("tab: Gear: B and our page", o.entered && o.pressB && o.openPage && o.press == 1);
    o = t.Update(gi::kItemsPage, 200, true);
    Check("tab: not again at once", !o.pressB && !o.openPage);
    o = t.Update(gi::kItemsPage, 100 + gi::kTabPressMs, true);
    Check("tab: still Gear: B again, no second page", o.pressB && !o.openPage && o.press == 2);
    o = t.Update(gi::kItemsPage, 100 + 2 * gi::kTabPressMs, true);
    Check("tab: the third", o.pressB && o.press == 3);
    o = t.Update(gi::kItemsPage, 100 + 3 * gi::kTabPressMs, true);
    Check("tab: gives up once", !o.pressB && o.gaveUp);
    o = t.Update(gi::kItemsPage, 100 + 9 * gi::kTabPressMs, true);
    Check("tab: then quiet", !o.pressB && !o.gaveUp);
    o = t.Update(-1, 5000, true);
    Check("tab: left", !t.in());
    o = t.Update(gi::kItemsPage, 6000, true);
    Check("tab: a new visit sends it again", o.pressB && o.openPage);
    gi::GearTab p;
    o = p.Update(gi::kItemsPage, 0, false);
    Check("tab: probe/game: said, nothing pressed", o.entered && !o.pressB && !o.openPage);
    o = p.Update(gi::kItemsPage, 1000, false);
    Check("tab: probe/game: never pressed", !o.pressB && !o.gaveUp);
}

}  // namespace

int main() {
    TestMode();
    TestNames();
    TestLayout();
    TestSnapshot();
    TestGearTab();
    std::printf("game_inventory_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
