// Offline checks for animals and the real sword (src/game/AnimalKind.h).

#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>

#include "game/AnimalKind.h"

using namespace tsv::animal;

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

bool Near(float a, float b) { return std::fabs(a - b) < 1.0e-3f; }

int32_t Find(const char* name) {
    for (int32_t i = 0; i < kArchetypes; ++i) {
        if (std::strcmp(kTable[i].name, name) == 0) {
            return i;
        }
    }
    return -1;
}

Seen At(Class cls, const char* kind, uintptr_t target = 0x1000) {
    Seen seen;
    seen.target = target;
    seen.cls = cls;
    seen.archetype = Find(kind);
    return seen;
}

void Archetypes() {
    // The game's numbers, as the code compares them (+0x69DDBE Shaman, +0xA4B03F Horse,
    // +0x87FDED Dog).
    Check("Dog is 4", Find("Dog") == 4);
    Check("Deer is 5", Find("Deer") == 5);
    Check("Bear is 6", Find("Bear") == 6);
    Check("Boar is 9", Find("Boar") == kBoar);
    Check("Horse is 11", Find("Horse") == kHorse);
    Check("Wolf is 24", Find("Wolf") == 24);
    Check("Shaman is 0x4A", Find("Shaman") == 0x4A);
    Check("the last is PirateArcher", Find("PirateArcher") == kArchetypes - 1);

    const char* animals[] = {"Dog",    "Deer",       "Bear",   "Snake",  "Boar",
                             "Horse",  "Fox",        "LeopardCat", "Monkey", "Ox",
                             "Pheasant", "Salamander", "Serow",  "Tanuki", "Wolf",
                             "OniDog"};
    int count = 0;
    for (int32_t i = 0; i < kArchetypes; ++i) {
        count += IsAnimal(i) ? 1 : 0;
    }
    Check("16 kinds of animal", count == 16);
    for (const char* name : animals) {
        char label[64];
        std::snprintf(label, sizeof(label), "%s is an animal", name);
        Check(label, IsAnimal(Find(name)));
    }
    const char* people[] = {"Skirmisher", "Shieldman", "Archer", "Khan", "Brute", "Hero",
                            "Samurai", "PedMale", "PedFemale", "Ronin", "Una", "Shaman",
                            "OniBrute", "PirateArcher"};
    for (const char* name : people) {
        char label[64];
        std::snprintf(label, sizeof(label), "%s is not an animal", name);
        Check(label, !IsAnimal(Find(name)));
    }
    Check("unknown archetypes are not animals",
          !IsAnimal(-1) && !IsAnimal(kArchetypes) && !IsAnimal(1000));
    Check("unknown name", std::strcmp(Name(-1), "unknown") == 0 &&
                              std::strcmp(Name(kArchetypes), "unknown") == 0);

    const char* hostile[] = {"Dog", "Wolf", "OniDog", "Bear", "Boar"};
    for (const char* name : hostile) {
        char label[64];
        std::snprintf(label, sizeof(label), "%s is hostile", name);
        Check(label, IsHostile(Find(name)) && std::strcmp(Temper(Find(name)), "hostile") == 0);
    }
    const char* passive[] = {"Deer", "Fox", "Monkey", "Serow", "Pheasant", "Horse", "Ox"};
    for (const char* name : passive) {
        char label[64];
        std::snprintf(label, sizeof(label), "%s is passive", name);
        Check(label, !IsHostile(Find(name)) && std::strcmp(Temper(Find(name)), "passive") == 0);
    }
    Check("a person is never hostile here", !IsHostile(Find("Brute")));

    uint32_t flags[kArchetypes];
    for (int i = 0; i < kArchetypes; ++i) {
        flags[i] = kTable[i].flags;
    }
    Check("the same flags", SameFlags(flags, kArchetypes));
    Check("not with another count", !SameFlags(flags, kArchetypes - 1) && !SameFlags(nullptr, kArchetypes));
    flags[5] ^= kAnimalFlag;
    Check("one changed flag is not the same", !SameFlags(flags, kArchetypes));
}

void Classes() {
    Check("CStep", ClassOf(0x113FB70) == Class::Step);
    Check("CStepSwap", ClassOf(0x11849C0) == Class::StepSwap);
    Check("CHorse", ClassOf(0x1270860) == Class::Horse);
    Check("CHero", ClassOf(0x1214EF0) == Class::Hero);
    Check("a weapon is not a character", ClassOf(0x1208CB0) == Class::Other);
    Check("CBird is not a character", ClassOf(0x129C5E8) == Class::Other);
    Check("Jin is never a target", !IsCharacter(Class::Hero));
    Check("characters", IsCharacter(Class::Step) && IsCharacter(Class::StepSwap) &&
                            IsCharacter(Class::Horse) && !IsCharacter(Class::Other));
}

void Judging() {
    Check("a person, animals on", Judge(At(Class::Step, "Spearman"), true) == Target::Person);
    Check("a person, animals off", Judge(At(Class::Step, "Spearman"), false) == Target::Person);
    Check("a wolf, on", Judge(At(Class::Step, "Wolf"), true) == Target::Animal);
    Check("a wolf, off", Judge(At(Class::Step, "Wolf"), false) == Target::Off);
    Check("a deer in a CStepSwap", Judge(At(Class::StepSwap, "Deer"), true) == Target::Animal);
    Check("a person in a CStepSwap: not, as before",
          Judge(At(Class::StepSwap, "Samurai"), true) == Target::None);
    Check("an animal with no archetype read", Judge(At(Class::Step, "none"), true) == Target::Person);
    Check("a bird or a wall", Judge(At(Class::Other, "Pheasant"), true) == Target::None);
    Check("Jin", Judge(At(Class::Hero, "Hero"), true) == Target::None);
    Check("nothing", Judge(At(Class::Step, "Wolf", 0), true) == Target::None);

    Seen horse = At(Class::Horse, "Horse", 0x5000);
    Check("another's horse", Judge(horse, true) == Target::Animal);
    Check("another's horse, off", Judge(horse, false) == Target::Off);
    Seen unread = At(Class::Horse, "none", 0x5000);
    Check("a horse with no archetype read is still a horse",
          Judge(unread, true) == Target::Animal && std::strcmp(KindOf(unread), "Horse") == 0);
    Seen hero = horse;
    hero.heroHorse = true;
    Check("the hero's horse", Judge(hero, true) == Target::OwnHorse);
    Seen ridden = horse;
    ridden.mount = 0x5000;
    Check("the horse he rides", Judge(ridden, true) == Target::OwnHorse);
    Seen last = horse;
    last.lastMount = 0x5000;
    Check("the last horse he rode", Judge(last, true) == Target::OwnHorse);
    Check("his own horse, off too", Judge(last, false) == Target::OwnHorse);
    Seen other = horse;
    other.mount = 0x6000;
    other.lastMount = 0x6000;
    Check("a horse beside his", Judge(other, true) == Target::Animal);
    Seen notHorse = At(Class::Step, "Deer");
    notHorse.heroHorse = true;  // only a CHorse has that byte
    Check("the byte is a horse's only", Judge(notHorse, true) == Target::Animal);
    Check("kinds", std::strcmp(KindOf(At(Class::Step, "Bear")), "Bear") == 0 &&
                       std::strcmp(KindOf(horse), "Horse") == 0);
}

void Horses() {
    Mounts mounts;
    Check("on foot at first", !mounts.riding() && mounts.last() == 0);
    mounts.Update(0x100, 0x5000);
    Check("rides", mounts.riding() && mounts.mount() == 0x5000 && mounts.last() == 0x5000);
    mounts.Update(0x100, 0);
    Check("gets off: his horse is kept", !mounts.riding() && mounts.last() == 0x5000);
    mounts.Update(0x100, 0x7000);
    Check("another horse", mounts.last() == 0x7000);
    mounts.Update(0x200, 0);
    Check("a new Jin forgets it", mounts.last() == 0 && !mounts.riding());
}

void Riding() {
    Check("on foot: the faster", Near(MeetSpeed(false, 400.0f, 1200.0f), 1200.0f));
    Check("on foot: own if faster", Near(MeetSpeed(false, 1500.0f, 1200.0f), 1500.0f));
    Check("riding: only the swing", Near(MeetSpeed(true, 400.0f, 1200.0f), 400.0f));
    Check("a bad world speed", Near(MeetSpeed(false, 400.0f, std::numeric_limits<float>::quiet_NaN()), 400.0f));
    Check("riding: no run", Near(RunCredit(true, 900.0f), 0.0f));
    Check("on foot: his run", Near(RunCredit(false, 900.0f), 900.0f));
}

void Damage() {
    // As a person's body (Damage.h): 0.6 at 10 m/s, 1 at 25, 1.5 at 50.
    Check("light", Near(Amount(25.0f, 1000.0f), 15.0f));
    Check("firm", Near(Amount(25.0f, 2500.0f), 25.0f));
    Check("hard", Near(Amount(25.0f, 5000.0f), 37.5f));
    Check("harder is no more", Near(Amount(25.0f, 9000.0f), 37.5f));
    Check("at least 1", Near(Amount(0.0f, 2500.0f), 1.0f));
    Check("a bad speed is light", Near(Amount(25.0f, std::numeric_limits<float>::quiet_NaN()), 15.0f));
}

}  // namespace

// Bout 231: a bear is a CHorse, but not a horse to the blood and the gashes.
void HorseOrNot() {
    Check("a horse (CHorse, Horse) is a horse", IsHorse(At(Class::Horse, "Horse")));
    Check("a CHorse of no known archetype is a horse", IsHorse(At(Class::Horse, "nothing")));
    Check("a bear (CHorse, Bear) is not a horse", !IsHorse(At(Class::Horse, "Bear")));
    Check("a boar is not a horse", !IsHorse(At(Class::Horse, "Boar")) &&
                                       !IsHorse(At(Class::Step, "Boar")));
    Check("a dog (CStep) is not a horse", !IsHorse(At(Class::Step, "Dog")));
}

int main() {
    Archetypes();
    HorseOrNot();
    Classes();
    Judging();
    Horses();
    Riding();
    Damage();
    std::printf("animal_selftest: %d checks, %d failed\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
