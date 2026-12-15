// Offline checks for the game's types of carried things (src/game/WeaponTypes.h,
// docs/MORE-WEAPONS.md 1.1 and P0, 2026-12-11):
// 1. The table: 80 rows, one per type, in order, each with the exe's name, a log name and a kind.
// 2. A row per enum value, by the exe's names (read from the installed exe as data).
// 3. The weapons an enemy holds, the guarding ones and the shields, as the research lists them;
//    46, 47 and 54 are known.
// 4. Everyone who asks agrees: EnemyGuard.h IsWeapon / IsShield, Recoil.h ClassOf,
//    EnemyWeaponProbe.h TypeName and ClassOfType.
// 5. What may be taken (ForeignWeapon.h kClasses): swords, poles, heavies and shields.

#include <cmath>
#include <cstdio>
#include <cstring>

#include "game/EnemyGuard.h"
#include "game/EnemyWeaponProbe.h"
#include "game/ForeignWeapon.h"
#include "game/Recoil.h"
#include "game/WeaponTypes.h"

using namespace tsv::weapontypes;

namespace {

int g_checks = 0;
int g_failures = 0;

void Check(const char* name, bool ok) {
    ++g_checks;
    if (!ok) {
        ++g_failures;
        std::printf("FAIL: %s\n", name);
    }
}

bool Same(const char* a, const char* b) { return a && b && std::strcmp(a, b) == 0; }

void TestTable() {
    bool ordered = true, named = true;
    for (int i = 0; i < kCount; ++i) {
        ordered = ordered && kTypes[i].type == i && Find(i) == &kTypes[i];
        named = named && kTypes[i].game && kTypes[i].game[0] && kTypes[i].name && kTypes[i].name[0];
    }
    Check("table: 80 rows in order", kCount == 80 && ordered);
    Check("table: every row named", named);
    Check("table: outside it", !Find(-1) && !Find(80) && !Known(-1) && Same(NameOf(-1), "?") &&
                                   Same(GameNameOf(1000), "?"));
    bool unique = true;
    for (int i = 0; i < kCount; ++i) {
        for (int j = i + 1; j < kCount; ++j) unique = unique && !Same(kTypes[i].game, kTypes[j].game);
    }
    Check("table: the exe's names are unique", unique);
    bool flags = true;
    for (int i = 60; i < kCount; ++i) flags = flags && kTypes[i].kind == Kind::Flag && !kTypes[i].enemy;
    for (int i = 0; i < 60; ++i) flags = flags && kTypes[i].kind != Kind::Flag;
    Check("table: 60 to 79 are the flags, only they", flags);
}

// One row per enum value: the exe's list at +0x17B7830 (build v1053.9.1110.1020).
void TestExeNames() {
    static const char* const kExe[kCount] = {
        "Ultimate", "BrutalStance", "QuickFire", "Carry", "Challenge", "StealthKill", "Tanto", "Katana",
        "Saber", "Saber2", "Mediumbow", "Longbow", "Throw", "Quiver", "Lantern", "Spear", "Halberd",
        "Shield", "HeavyShield", "MediumbowMongol", "LongbowMongol", "GrenadeMongol", "Interact", "Heal",
        "Focus", "GrappleRope", "Dog", "Blowdart", "Whistle", "Warhorn", "Boar", "Snake", "Bear", "Mace",
        "Wolf", "Flute", "SpiritBow", "HeroEmote", "NpcEmote", "RoleAbility", "Oni", "KatanaSaya",
        "TantoSaya", "SaberSheath", "HookSword", "HookSword2", "GrenadierDagger", "FireLance", "Pike",
        "EliteSword", "HeavyAxe", "Banner", "ThrowingDaggerMongol", "Glaive", "Torch", "LegendsInvestment",
        "Buckler", "Dodge", "NpcWeaponSwitch", "BladeStaff", "HardEnemies", "HeroDeathFail", "PlayerLink",
        "EndOnFail", "LethalEnemies", "NoWait", "Async", "Blocking", "UnlimitedContinues",
        "LimitedContinues", "NoContinues", "15WaveMax", "20WaveMax", "25WaveMax", "Hwacha", "EyesOfIyo",
        "SupportingEnemies", "RightHand", "LeftHand", "Storage"};
    for (int i = 0; i < kCount; ++i) {
        char what[96];
        std::snprintf(what, sizeof(what), "exe: type %d is %s", i, kExe[i]);
        Check(what, Same(GameNameOf(i), kExe[i]));
    }
}

void TestKinds() {
    struct Want {
        int type;
        Kind kind;
        const char* name;
    };
    const Want want[] = {
        {7, Kind::Sword, "katana"},          {8, Kind::Sword, "saber"},
        {9, Kind::Sword, "saber"},           {49, Kind::Sword, "elite sword"},
        {44, Kind::Sword, "hook sword"},     {45, Kind::Sword, "hook sword"},
        {15, Kind::Pole, "spear"},           {16, Kind::Pole, "halberd"},
        {48, Kind::Pole, "pike"},            {53, Kind::Pole, "glaive"},
        {59, Kind::Pole, "bladed staff"},    {47, Kind::Pole, "fire lance"},
        {33, Kind::Heavy, "mace"},           {50, Kind::Heavy, "heavy axe"},
        {17, Kind::Shield, "round shield"},  {18, Kind::Shield, "tall shield"},
        {56, Kind::Shield, "buckler"},       {46, Kind::Dagger, "grenadier's dagger"},
        {54, Kind::Torch, "torch"},          {19, Kind::Bow, "Mongol bow"},
        {20, Kind::Bow, "Mongol longbow"},   {21, Kind::Thrown, "Mongol grenade"},
        {27, Kind::Thrown, "blowdart"},      {52, Kind::Thrown, "Mongol throwing dagger"},
        {29, Kind::Gear, "warhorn"},         {38, Kind::Action, "NPC emote"},
        {43, Kind::Sheath, "saber sheath"},  {10, Kind::Bow, "bow"},
    };
    for (const Want& w : want) {
        char what[96];
        std::snprintf(what, sizeof(what), "kinds: type %d is a %s, \"%s\"", w.type, KindName(w.kind), w.name);
        Check(what, Is(w.type, w.kind) && Same(NameOf(w.type), w.name));
    }
    Check("kinds: 20 is no longer 'not in the table'", std::strstr(NameOf(20), "not in") == nullptr);

    // The research's bold list: what an enemy can hold.
    const int held[] = {7, 8, 9, 15, 16, 17, 18, 19, 20, 21, 27, 33, 44, 45, 46, 47, 48, 49, 50, 52, 53, 54, 56, 59};
    // What can stop the player's blade: the melee ones but shields (shields have their own rule).
    const int guards[] = {7, 8, 9, 15, 16, 33, 44, 45, 46, 47, 48, 49, 50, 53, 54, 59};
    const int shields[] = {17, 18, 56};
    for (int type = -2; type <= kCount + 1; ++type) {
        bool h = false, g = false, s = false;
        for (int t : held) h = h || t == type;
        for (int t : guards) g = g || t == type;
        for (int t : shields) s = s || t == type;
        char what[64];
        std::snprintf(what, sizeof(what), "lists: type %d", type);
        Check(what, EnemyHolds(type) == h && Guards(type) == g && IsShield(type) == s);
    }
}

void TestEveryoneAgrees() {
    using tsv::recoil::Weapon;
    bool guard = true, recoil = true, names = true, classes = true;
    for (int type = -1; type <= kCount; ++type) {
        guard = guard && tsv::enemyguard::IsWeapon(type) == Guards(type) &&
                tsv::enemyguard::IsShield(type) == IsShield(type);
        const Row* r = Find(type);
        const Weapon want = !r ? Weapon::Sword
                            : r->kind == Kind::Shield ? Weapon::Shield
                            : r->kind == Kind::Heavy  ? Weapon::Heavy
                            : r->kind == Kind::Pole   ? Weapon::Pole
                                                      : Weapon::Sword;
        recoil = recoil && tsv::recoil::ClassOf(type, 100.0f) == want;
        names = names && Same(tsv::enemyweapons::TypeName(type), NameOf(type));
        const tsv::enemyweapons::Class c = tsv::enemyweapons::ClassOfType(type, 100.0f);
        if (Guards(type)) classes = classes && c != tsv::enemyweapons::Class::Other;
        if (!Guards(type) && !IsShield(type)) classes = classes && c == tsv::enemyweapons::Class::Other;
    }
    Check("agree: the guard", guard);
    Check("agree: the recoil's class", recoil);
    Check("agree: the eweapon names", names);
    Check("agree: the probe's classes", classes);
    Check("agree: 46, 47, 54 known to the recoil",
          tsv::recoil::ClassOf(47, 100.0f) == Weapon::Pole && tsv::recoil::ClassOf(46, 200.0f) == Weapon::Sword &&
              tsv::recoil::ClassOf(54, 200.0f) == Weapon::Sword);
    Check("agree: a type not a weapon's goes by length",
          tsv::recoil::ClassOf(20, 165.0f) == Weapon::Pole && tsv::recoil::ClassOf(-1, 90.0f) == Weapon::Sword);
}

void TestTakeable() {
    using tsv::foreignweapon::Takeable;
    bool kinds = true;
    for (const auto& c : tsv::foreignweapon::kClasses)
        kinds = kinds &&
                (Is(c.type, Kind::Sword) || Is(c.type, Kind::Pole) || Is(c.type, Kind::Heavy) ||
                 Is(c.type, Kind::Shield) || Is(c.type, Kind::Dagger) || Is(c.type, Kind::Torch)) &&
                EnemyHolds(c.type);
    Check("take: every takeable class is an enemy's sword, pole, heavy weapon, shield, dagger or torch", kinds);
    int n = 0, swordsOnly = 0;
    for (int type = 0; type < kCount; ++type) {
        n += Takeable(type) ? 1 : 0;
        swordsOnly += Takeable(type, false) ? 1 : 0;
    }
    Check("take: the swords 7, 8, 9, 49, the poles 15, 16, 48, 53, 59 (P1), the heavies 33, 50 and the "
          "shields 17, 18, 56 (2026-12-12); the hook swords 44, 45, the dagger 46, the fire lance 47, the torch 54 "
          "(2026-12-15)",
          n == 19 && Takeable(44) && Takeable(45) && Takeable(46) && Takeable(47) && Takeable(54) && Takeable(7) && Takeable(8) && Takeable(9) && Takeable(49) && Takeable(15) && Takeable(16) &&
              Takeable(48) && Takeable(53) && Takeable(59) && Takeable(33) && Takeable(50) && Takeable(17) &&
              Takeable(18) && Takeable(56));
    Check("take: nopoles keeps to the six swords (the hook swords too)",
          swordsOnly == 6 && Takeable(7, false) && Takeable(44, false) && !Takeable(16, false) &&
              !Takeable(46, false) && !Takeable(54, false));
    Check("take: not a bow or thrown ammo", !Takeable(19) && !Takeable(20) && !Takeable(21) && !Takeable(52));
    Check("take: IsPole by the table", tsv::foreignweapon::IsPole(15) && tsv::foreignweapon::IsPole(59) &&
                                           !tsv::foreignweapon::IsPole(8) && tsv::foreignweapon::IsPole(47) &&
                                           !tsv::foreignweapon::IsPole(33));
    Check("take: IsHeavy and IsShield by the table",
          tsv::foreignweapon::IsHeavy(33) && tsv::foreignweapon::IsHeavy(50) && !tsv::foreignweapon::IsHeavy(16) &&
              tsv::foreignweapon::IsShield(18) && !tsv::foreignweapon::IsShield(8));
}

}  // namespace

int main() {
    TestTable();
    TestExeNames();
    TestKinds();
    TestEveryoneAgrees();
    TestTakeable();
    std::printf("weapon_types_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
