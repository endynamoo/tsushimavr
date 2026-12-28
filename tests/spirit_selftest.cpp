// Offline checks for the vengeful spirit (src/game/Spirit.h, docs/SPIRIT-RESPAWN.md): spirit.txt,
// the smoke's names (their hashes as the game's), the gate (never in the intro), Jin's life and
// the death event, final death's cost, hard mode's memory of a death, the spawns (a load, the
// respawn after a death, fast travel, the wake) and what follows a psys try.
//   build\bin\spirit_selftest.exe

#include <cstdio>
#include <cstring>
#include <string>

#include "core/ShippedDefaults.h"
#include "game/Spirit.h"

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

using namespace tsv::spirit;

void TestParse() {
    int bad = -1;
    Settings s = Parse(false, "", &bad);
    Check("parse: no file is off", !s.on && bad == 0);
    s = Parse(true, "", &bad);
    Check("parse: an empty file is on, the defaults", s.on && s.smoke == SmokeWay::Auto && s.finalDeath && !s.hard &&
                                                         s.wake && s.delayMs == 600 && !s.anytime && s.key == 0);
    s = Parse(true, "off");
    Check("parse: off", !s.on);
    s = Parse(true, "on\nsmoke auto\nfinal_death on\nhard off\n", &bad);
    Check("parse: the shipped words", s.on && s.smoke == SmokeWay::Auto && s.finalDeath && !s.hard && bad == 0);
    s = Parse(true, "smoke psys", &bad);
    Check("parse: smoke psys", s.smoke == SmokeWay::Psys && bad == 0);
    s = Parse(true, "smoke bomb");
    Check("parse: smoke bomb", s.smoke == SmokeWay::Bomb);
    s = Parse(true, "smoke off");
    Check("parse: smoke off", s.smoke == SmokeWay::Off);
    s = Parse(true, "nosmoke");
    Check("parse: nosmoke", s.smoke == SmokeWay::Off);
    s = Parse(true, "smoke hard", &bad);
    Check("parse: bare smoke is auto, the next word read", s.smoke == SmokeWay::Auto && s.hard && bad == 0);
    s = Parse(true, "hard");
    Check("parse: bare hard is on", s.hard);
    s = Parse(true, "hard on");
    Check("parse: hard on", s.hard);
    s = Parse(true, "hard off final_death off");
    Check("parse: hard off, final_death off", !s.hard && !s.finalDeath);
    s = Parse(true, "no_final_death");
    Check("parse: no_final_death", !s.finalDeath);
    s = Parse(true, "wake off");
    Check("parse: wake off", !s.wake);
    s = Parse(true, "nowake");
    Check("parse: nowake", !s.wake);
    s = Parse(true, "delay 1500", &bad);
    Check("parse: delay", s.delayMs == 1500 && bad == 0);
    s = Parse(true, "delay 99999", &bad);
    Check("parse: delay out of range refused", s.delayMs == 600 && bad == 1);
    s = Parse(true, "delay x", &bad);
    Check("parse: delay not a number refused", s.delayMs == 600 && bad == 1);
    s = Parse(true, "anytime");
    Check("parse: anytime", s.anytime);
    s = Parse(true, "effect 0xF55643D1C0466E41");
    Check("parse: effect 0x hex", s.key == 0xF55643D1C0466E41ull && s.keyName == "0xF55643D1C0466E41");
    s = Parse(true, "effect F55643D1C0466E41");
    Check("parse: effect bare hex", s.key == 0xF55643D1C0466E41ull);
    s = Parse(true, "effect fx_legends_smoke_heal");
    Check("parse: effect by name, hashed as the game does", s.key == 0x39127BBEF3B5ACA6ull);
    s = Parse(true, "effect", &bad);
    Check("parse: effect with no key", s.key == 0 && bad == 1);
    s = Parse(true, "# hard\non # smoke off\n", &bad);
    Check("parse: comments", s.on && !s.hard && s.smoke == SmokeWay::Auto && bad == 0);
    s = Parse(true, "HARD On SMOKE Bomb", &bad);
    Check("parse: any case", s.hard && s.smoke == SmokeWay::Bomb && bad == 0);
    s = Parse(true, "fly", &bad);
    Check("parse: an unknown word counted", bad == 1 && s.on);
}

void TestNames() {
    // The hashes the research found in the game's data (docs/SPIRIT-RESPAWN.md section 1).
    Check("names: spawn_in", tsv::fxcat::NameHash("fx_legends_player_spawn_in") == 0xF55643D1C0466E41ull);
    Check("names: warp_player", tsv::fxcat::NameHash("fx_legends_warp_player") == 0xC27FF682353088D0ull);
    Check("names: vanish_appear", tsv::fxcat::NameHash("fx_legends_vanish_appear") == 0xB338A33F3676CCA7ull);
    uint64_t keys[8];
    const char* names[8];
    // The names are audio cues (section 8): no psys is looked up by them any more.
    int n = SmokeKeys(Parse(true, ""), keys, names, 8);
    Check("keys: none by default (the names are sounds)", n == 0);
    n = SmokeKeys(Parse(true, "effect 0x1234567890"), keys, names, 8);
    Check("keys: the file's effect", n == 1 && keys[0] == 0x1234567890ull &&
                                         std::strcmp(names[0], "spirit.txt's effect") == 0);
    n = SmokeKeys(Parse(true, "effect fx_legends_warp_player"), keys, names, 8);
    Check("keys: the effect by name", n == 1 && keys[0] == 0xC27FF682353088D0ull);
    n = SmokeKeys(Parse(true, "effect 0x1234567890"), keys, names, 0);
    Check("keys: room respected", n == 0);
}

void TestGate() {
    GateIn in;
    Check("gate: nothing known is closed", Gate(in) == GateWhy::Unknown);
    in.graphKnown = true;
    in.prologueActive = true;
    Check("gate: the intro is closed", Gate(in) == GateWhy::Prologue);
    in.spiritStartDone = true;
    Check("gate: the spirit start done opens it (the stamp's rows may lag)", Gate(in) == GateWhy::Open);
    in = GateIn{};
    in.graphKnown = true;
    Check("gate: past the prologue (a save after it) is open", Gate(in) == GateWhy::Open);
    in.title = true;
    Check("gate: the title is closed", Gate(in) == GateWhy::Title);
    in.spiritStartDone = true;
    Check("gate: the title closes it even after the spirit start", Gate(in) == GateWhy::Title);
    in.anytime = true;
    Check("gate: anytime opens it", Gate(in) == GateWhy::Open);
    in = GateIn{};
    in.spiritStartDone = true;
    Check("gate: the spirit start done with the graph not read is open", Gate(in) == GateWhy::Open);
}

void TestLife() {
    Check("life: not read", LifeOf(false, 0, true, 100.0f) == Life::Unknown);
    Check("life: alive", LifeOf(true, 0, true, 100.0f) == Life::Alive);
    Check("life: alive, health not read", LifeOf(true, 0, false, 0.0f) == Life::Alive);
    Check("life: state 0 with no health is not known yet", LifeOf(true, 0, true, 0.0f) == Life::Unknown);
    Check("life: downed", LifeOf(true, 2, true, 0.0f) == Life::Downed);
    Check("life: dead", LifeOf(true, 3, true, 0.0f) == Life::Dead);
    Check("life: other states", LifeOf(true, 1, true, 10.0f) == Life::Unknown);

    // Today's death (13:37:26 downed, 13:37:30 dead, the reload, a new Jin alive).
    DeathWatch w;
    Check("death: first alive is no event", w.Update(Life::Alive) == DeathEvent::None);
    Check("death: unknown is no event", w.Update(Life::Unknown) == DeathEvent::None);
    Check("death: downed", w.Update(Life::Downed) == DeathEvent::Downed);
    Check("death: downed again: none", w.Update(Life::Downed) == DeathEvent::None);
    Check("death: died", w.Update(Life::Dead) == DeathEvent::Died);
    Check("death: the load (unknown)", w.Update(Life::Unknown) == DeathEvent::None);
    Check("death: back after the reload", w.Update(Life::Alive) == DeathEvent::Back);
    Check("death: downed again", w.Update(Life::Downed) == DeathEvent::Downed);
    Check("death: a revive is GotUp", w.Update(Life::Alive) == DeathEvent::GotUp);
    Check("death: dead straight from alive", w.Update(Life::Dead) == DeathEvent::Died);
    DeathWatch fresh;
    Check("death: dead first is no event (no change seen)", fresh.Update(Life::Dead) == DeathEvent::None);
    Check("death: then alive is Back", fresh.Update(Life::Alive) == DeathEvent::Back);
}

void TestFinal() {
    Check("final: the game's cost kept when off", ReviveCost(3.0f, false) == 3.0f);
    Check("final: more than any Resolve when on", ReviveCost(3.0f, true) >= 1.0e8f);
    // The offer compares Resolve >= cost: infinite Resolve gives the most (3 + stat 167).
    Check("final: even 100 Resolve is short", !(100.0f >= ReviveCost(1.0f, true)));
}

void TestHard() {
    DeathMemory m;
    Check("hard: nothing pending at first", !m.Pending(1000));
    m.Died(10000);
    Check("hard: pending after the death", m.Pending(12000));
    Check("hard: the reload's give-back kept (hard, open)", KeepWeapons(true, true, m.Pending(14000)));
    Check("hard: not hard: given back", !KeepWeapons(false, true, m.Pending(14000)));
    Check("hard: the gate closed (the intro): given back", !KeepWeapons(true, false, m.Pending(14000)));
    m.Spawned(20000);
    Check("hard: still pending just after the spawn (alive again)", m.Pending(23000));
    Check("hard: over after the spawn's margin", !m.Pending(20000 + kAfterSpawnMs + 1));
    m.Spawned(40000);
    Check("hard: a second spawn does not reopen it", !m.Pending(40001));
    m.Died(100000);
    Check("hard: a new death", m.Pending(100001));
    Check("hard: a death screen left too long", !m.Pending(100000 + kDeathPendingMs + 1));
    m.Died(500000);
    m.Forget();
    Check("hard: the title forgets it (a load from the menu)", !m.Pending(500001));
    DeathMemory zero;
    zero.Died(0);
    Check("hard: a death at tick 0 still counts", zero.Pending(1));
}

SpawnIn Play(uint64_t now, uintptr_t jin) {
    SpawnIn in;
    in.now = now;
    in.jin = jin;
    in.play = true;
    in.alive = true;
    in.delayMs = 600;
    return in;
}

void TestSpawns() {
    SpawnWatch w;
    // The first Jin after the title: a load, played once play has settled 600 ms.
    SpawnIn in = Play(1000, 0xA000);
    Check("spawn: first Jin asks a load, not yet", w.Update(in) == Why::None && w.pending() == Why::Load);
    in.now = 1500;
    Check("spawn: not settled yet", w.Update(in) == Why::None);
    in.now = 1700;
    Check("spawn: the load's smoke after 600 ms of play", w.Update(in) == Why::Load);
    in.now = 2500;
    Check("spawn: once", w.Update(in) == Why::None && w.pending() == Why::None);

    // A death: downed, dead (the old Jin), then the reload's clock restart and a new Jin.
    in = Play(10000, 0xA000);
    in.alive = false;
    in.dead = true;
    Check("spawn: dying asks nothing", w.Update(in) == Why::None);
    in = Play(14000, 0xA000);
    in.alive = false;
    in.play = false;
    in.restart = true;
    Check("spawn: the reload's restart asks, not played in the black", w.Update(in) == Why::None &&
                                                                          w.pending() == Why::Death);
    in = Play(17000, 0xB000);
    in.scene = true;
    Check("spawn: a new Jin in a scene: waits", w.Update(in) == Why::None && w.pending() == Why::Death);
    in = Play(17100, 0xB000);
    in.black = true;
    Check("spawn: the mod's fade still black: waits", w.Update(in) == Why::None);
    in = Play(17200, 0xB000);
    Check("spawn: settling", w.Update(in) == Why::None);
    in.now = 17900;
    Check("spawn: the respawn after a death", w.Update(in) == Why::Death);

    // Fast travel: the clock restarts, the heuristic says travelled.
    in = Play(30000, 0xB000);
    in.restart = true;
    in.travelled = true;
    Check("spawn: fast travel asks", w.Update(in) == Why::None && w.pending() == Why::Travel);
    in = Play(30700, 0xB000);
    Check("spawn: the fast-travel arrival", w.Update(in) == Why::Travel);

    // A load from the menu: a restart with no death.
    in = Play(40000, 0xB000);
    in.restart = true;
    w.Update(in);
    in = Play(40700, 0xB000);
    Check("spawn: a load from the menu", w.Update(in) == Why::Load);

    // A new Jin and a restart in one load: one smoke.
    in = Play(50000, 0xC000);
    in.restart = true;
    w.Update(in);
    in = Play(50700, 0xC000);
    Check("spawn: one smoke for a load seen twice", w.Update(in) == Why::Load);
    in.now = 51500;
    Check("spawn: no second", w.Update(in) == Why::None);

    // The wake on the shore: the spirit start's summary.
    in = Play(60000, 0xC000);
    in.wake = true;
    w.Update(in);
    in = Play(60700, 0xC000);
    Check("spawn: the wake", w.Update(in) == Why::Wake);

    // A death ranks over a load in the same arrival.
    in = Play(70000, 0xC000);
    in.alive = false;
    in.dead = true;
    w.Update(in);
    in = Play(71000, 0xD000);
    in.restart = true;
    in.travelled = true;  // the heuristic fooled (START and Y on the death screen)
    w.Update(in);
    in = Play(71700, 0xD000);
    Check("spawn: a death ranks over fast travel", w.Update(in) == Why::Death);

    // A get-up without a respawn (final death off): the death is over after a while.
    in = Play(80000, 0xD000);
    in.alive = false;
    in.dead = true;
    w.Update(in);
    in = Play(81000, 0xD000);
    w.Update(in);
    in.now = 81000 + kDeathOverMs + 10;
    w.Update(in);
    in = Play(120000, 0xD000);
    in.restart = true;
    w.Update(in);
    in = Play(120700, 0xD000);
    Check("spawn: a later load is a load, not that death's", w.Update(in) == Why::Load);

    // Never settled: dropped.
    in = Play(200000, 0xD000);
    in.restart = true;
    in.play = false;
    w.Update(in);
    in.now = 200000 + kMostPendingMs + 1;
    Check("spawn: never settled is dropped", w.Update(in) == Why::None && w.pending() == Why::None &&
                                                 w.TakeDropped() && !w.TakeDropped());

    // delay 0: at once.
    SpawnWatch z;
    in = Play(5, 0xE000);
    in.delayMs = 0;
    Check("spawn: delay 0 plays at the first settled image", z.Update(in) == Why::Load);
}

void TestAfter() {
    Check("after: started", AfterPsys(SmokeWay::Auto, PsysResult::Started, 0) == After::Done);
    Check("after: scanning waits", AfterPsys(SmokeWay::Auto, PsysResult::Scanning, 100) == After::Wait);
    Check("after: scanning too long: the bomb", AfterPsys(SmokeWay::Auto, PsysResult::Scanning, kScanWaitMs) == After::Bomb);
    Check("after: not found: the bomb (auto)", AfterPsys(SmokeWay::Auto, PsysResult::NotFound, 0) == After::Bomb);
    Check("after: not found: nothing (psys)", AfterPsys(SmokeWay::Psys, PsysResult::NotFound, 0) == After::Nothing);
    Check("after: no psys code: the bomb (auto)", AfterPsys(SmokeWay::Auto, PsysResult::NotReady, 0) == After::Bomb);
    Check("after: the call failed: the bomb (auto)", AfterPsys(SmokeWay::Auto, PsysResult::Failed, 0) == After::Bomb);
}

void TestSound() {
    Settings s = Parse(true, "");
    Check("sound: legends by default", s.sound == SoundWay::Legends && s.soundEvent == 0);
    Check("sound: the Legends spawn-in's cue", SpawnSound(s) == 0xF55643D1C0466E41ull);
    int bad = -1;
    s = Parse(true, "sound bomb", &bad);
    Check("sound: bomb", s.sound == SoundWay::Bomb && bad == 0);
    s = Parse(true, "sound off");
    Check("sound: off", s.sound == SoundWay::Off);
    s = Parse(true, "sound legends");
    Check("sound: legends", s.sound == SoundWay::Legends);
    s = Parse(true, "sound loud", &bad);
    Check("sound: an unknown way counted, legends kept", s.sound == SoundWay::Legends && bad == 1);
    s = Parse(true, "sound", &bad);
    Check("sound: no way counted", bad == 1);
    s = Parse(true, "sound_event fx_legends_warp_player", &bad);
    Check("sound_event: by name", SpawnSound(s) == 0xC27FF682353088D0ull && bad == 0 &&
                                      s.soundEventName == "fx_legends_warp_player");
    s = Parse(true, "sound_event 0x1234567890AB");
    Check("sound_event: by hex", SpawnSound(s) == 0x1234567890ABull);
    s = Parse(true, "sound_event", &bad);
    Check("sound_event: none given", s.soundEvent == 0 && bad == 1);
    // The drop: only the spirit's own bomb, only within its window, never with `sound bomb`.
    Check("drop: the bomb's own sound", DropAudio(0xB0B, 0xB0B, 10, SoundWay::Legends));
    Check("drop: off drops it too", DropAudio(0xB0B, 0xB0B, 10, SoundWay::Off));
    Check("drop: bomb keeps it", !DropAudio(0xB0B, 0xB0B, 10, SoundWay::Bomb));
    Check("drop: another owner (the player's bomb, Jin) kept", !DropAudio(0xA11, 0xB0B, 10, SoundWay::Legends));
    Check("drop: after the window kept", !DropAudio(0xB0B, 0xB0B, kBombSoundWindowMs + 1, SoundWay::Legends));
    Check("drop: no spirit bomb, nothing dropped", !DropAudio(0, 0, 0, SoundWay::Legends));
    Check("play: legends plays", PlaysLegendsSound(SoundWay::Legends) && !PlaysLegendsSound(SoundWay::Off) &&
                                     !PlaysLegendsSound(SoundWay::Bomb));
}

void TestSpawnFx() {
    using namespace tsv::spirit::fx;
    int bad = -1;
    // The words.
    Settings s = Parse(true, "spawn_fx legends", &bad);
    Check("spawn_fx legends: the hero's effect, the smoke as fallback", s.smoke == SmokeWay::Auto && bad == 0);
    s = Parse(true, "spawn_fx smoke", &bad);
    Check("spawn_fx smoke: the smoke bomb only", s.smoke == SmokeWay::Bomb && bad == 0);
    s = Parse(true, "spawn_fx off", &bad);
    Check("spawn_fx off", s.smoke == SmokeWay::Off && bad == 0);
    s = Parse(true, "spawn_fx legends_only", &bad);
    Check("spawn_fx legends_only: no fallback", s.smoke == SmokeWay::Psys && bad == 0);
    s = Parse(true, "spawn_fx LEGENDS", &bad);
    Check("spawn_fx: any case", s.smoke == SmokeWay::Auto && bad == 0);
    s = Parse(true, "spawn_fx sparkles", &bad);
    Check("spawn_fx: an unknown word counted, the default kept", s.smoke == SmokeWay::Auto && bad == 1);
    s = Parse(true, "spawn_fx", &bad);
    Check("spawn_fx: none given", bad == 1);
    Check("spawn_fx: names round", SpawnFxOfSmoke(SmokeOfSpawnFx(SpawnFx::Smoke)) == SpawnFx::Smoke &&
                                       SpawnFxOfSmoke(SmokeWay::Auto) == SpawnFx::Legends &&
                                       std::strcmp(SpawnFxName(SpawnFxOfSmoke(SmokeWay::Off)), "off") == 0);
    // The hero's members (the hashes in hero.xpps's member table, docs/SPIRIT-RESPAWN.md section 8).
    Check("fx: fxp_spawn's hash", HeroFxKey(kSpawnIn) == 0x0F8227C061954A06ull);
    Check("fx: fxp_spawn_out's hash", tsv::fxcat::NameHash("fxp_spawn_out") == 0x52376DC6FD3AA59Dull);
    Check("fx: fxp_wounded's hash", tsv::fxcat::NameHash("fxp_wounded") == 0xF96204CB1CFD5537ull);
    Check("fx: fxp_chr_teleport's hash", tsv::fxcat::NameHash("fxp_chr_teleport") == 0xE6D7412D9DCB70F4ull);
    Check("fx: out of the table", HeroFxKey(-1) == 0 && HeroFxKey(kHeroFxCount) == 0);
    // A class's rows (0x18 bytes: hash, offset +8, flags +0xC), searched as +0x843B40 does.
    uint8_t rows[3 * kRowSize] = {};
    const uint64_t ids[3] = {0x1111, HeroFxKey(kSpawnIn), HeroFxKey(kSpawnIn)};
    const int32_t offs[3] = {0x10, 0x48, 0x80}, flags[3] = {0x2000, 0x2000, 0};
    for (int i = 0; i < 3; ++i) {
        std::memcpy(rows + i * kRowSize, &ids[i], 8);
        std::memcpy(rows + i * kRowSize + 8, &offs[i], 4);
        std::memcpy(rows + i * kRowSize + 0xC, &flags[i], 4);
    }
    Check("rows: the first match", FindRow(rows, 3, HeroFxKey(kSpawnIn)) == 1);
    Check("rows: its offset and flags", RowAt(rows, 1).offset == 0x48 && RowAt(rows, 1).flags == 0x2000);
    Check("rows: not there", FindRow(rows, 3, 0x2222) == -1 && FindRow(rows, 0, 0x1111) == -1 &&
                                 FindRow(nullptr, 3, 0x1111) == -1);
    Check("rows: count believed", CountBelievable(1) && CountBelievable(kMostRows) && !CountBelievable(0) &&
                                      !CountBelievable(kMostRows + 1) && !CountBelievable(-5));
    // The flags as +0x843B40 reads them.
    Check("flags: none", KindOfFlags(-1) == -1);
    Check("flags: bit 15", KindOfFlags(0x8000) == 0x19);
    Check("flags: an object", KindOfFlags(0x2000) == 0x1A && KindOfFlags(0x2123) == 0x1A);
    Check("flags: kind 0x12", KindOfFlags(0x1000) == 0x12);
    Check("flags: the small kinds", KindOfFlags(0x3000) == 7 && KindOfFlags(0x3001) == 8 && KindOfFlags(0x3002) == 9 &&
                                        KindOfFlags(0x3005) == -1);
    Check("flags: the table not decoded", KindOfFlags(0x0005) == 0);
    // A member's value.
    Check("value: empty", Classify(0, false, 0) == Value::Empty);
    Check("value: a hash", Classify(0xF55643D1C0466E41ull, false, 0) == Value::Hash);
    Check("value: odd is not a pointer", Classify(0x7FF612345671ull, true, 0x3C8) == Value::Hash);
    Check("value: unread", Classify(0x1D0000000ull, false, 0) == Value::Unread);
    Check("value: a psys", Classify(0x1D0000000ull, true, 0x3C8) == Value::Psys);
    Check("value: a node", Classify(0x1D0000000ull, true, 0x2D1) == Value::Node);
    Check("value: another kind", Classify(0x1D0000000ull, true, 0x3E9) == Value::OtherKind);
    // The resident table: looked for again on each new Jin, at most kMostTriesPerJin times on one.
    Resident r[2];
    NewJin(r, 2, 0xA);
    Check("resident: a new Jin looks", ShouldLook(r[0], 0xA) && r[0].worlds == 1 && r[0].jin == 0xA);
    r[0].tries = kMostTriesPerJin;
    r[0].state = State::Missing;
    Check("resident: missing after the tries", !ShouldLook(r[0], 0xA));
    r[1].state = State::Found;
    r[1].tries = 1;
    Check("resident: found is not looked for again", !ShouldLook(r[1], 0xA));
    NewJin(r, 2, 0xA);
    Check("resident: the same Jin keeps its rows", r[1].state == State::Found && r[0].tries == kMostTriesPerJin);
    NewJin(r, 2, 0xB);
    Check("resident: the next Jin (a respawn) looks again", ShouldLook(r[0], 0xB) && ShouldLook(r[1], 0xB) &&
                                                               r[1].state == State::Unknown && r[0].worlds == 2 &&
                                                               r[1].tries == 0);
    Check("resident: another Jin always looks", ShouldLook(r[1], 0xC));
}

// Stage 2: the memory scan's pure part (SpiritFx.h).
void TestFxScan() {
    using namespace tsv::spirit::fx;
    int bad = -1;
    Settings s = Parse(true, "spawn_fx probe", &bad);
    Check("spawn_fx probe: the smoke shown, the search logged", s.smoke == SmokeWay::Probe && bad == 0);
    Check("spawn_fx probe: names round", SpawnFxOfSmoke(SmokeOfSpawnFx(SpawnFx::Probe)) == SpawnFx::Probe &&
                                             std::strcmp(SmokeWayName(SmokeWay::Probe), "probe") == 0 &&
                                             std::strcmp(SpawnFxName(SpawnFx::Probe), "probe") == 0);
    // The 12 hashes: the named ones agree with the game's hash, all are distinct.
    Check("scan: 12 hashes", kHeroFxHashCount == 12);
    Check("scan: fxp_spawn first", kHeroFxHashes[0] == HeroFxKey(kSpawnIn) && HeroFxHashIndex(HeroFxKey(kSpawnIn)) == 0);
    Check("scan: the named ones", HeroFxHashIndex(tsv::fxcat::NameHash("fxp_spawn_out")) == 1 &&
                                      HeroFxHashIndex(tsv::fxcat::NameHash("fxp_wounded")) == 2 &&
                                      HeroFxHashIndex(tsv::fxcat::NameHash("fxp_chr_teleport")) == 7);
    bool distinct = true;
    for (int i = 0; i < kHeroFxHashCount; ++i) {
        for (int k = i + 1; k < kHeroFxHashCount; ++k) distinct = distinct && kHeroFxHashes[i] != kHeroFxHashes[k];
    }
    Check("scan: distinct", distinct && HeroFxHashIndex(0) == -1 && HeroFxHashIndex(0x1234) == -1);
    Check("scan: names", std::strcmp(HeroFxHashName(0), "fxp_spawn") == 0 &&
                             std::strcmp(HeroFxHashName(7), "fxp_chr_teleport") == 0);
    // The shapes: hero.xpps's own row (5c 00 44 01 45 01 4a 00), a runtime row, a pointer, other.
    Check("shape: the package's table", ShapeOf(0x004A01450144005Cull) == Shape::FileRow);
    Check("shape: a member row (offset 0x48, flags 0x2000)", ShapeOf(0x0000200000000048ull) == Shape::MemberRow);
    Check("shape: a member row (flags -1)", ShapeOf(0xFFFFFFFF00000010ull) == Shape::MemberRow);
    Check("shape: a member row at offset 0", ShapeOf(0) == Shape::MemberRow);
    Check("shape: a pointer", ShapeOf(0x000001D012345678ull) == Shape::NamedRow);
    Check("shape: a script op after an immediate", ShapeOf(0x00021ADC00000824ull) == Shape::Other);
    Check("shape: an odd big word", ShapeOf(0x9371'6ABB'3550'42BFull) == Shape::Other);
    // Pass 2: the rows' start before a hit.
    Check("rows back: the first row", RowIndexOf(0x1D000000000ull, 0x1D000000000ull) == 0);
    Check("rows back: row 324", RowIndexOf(0x1D000000000ull, 0x1D000000000ull + 324 * kRowSize) == 324);
    Check("rows back: not on a row", RowIndexOf(0x1D000000008ull, 0x1D000000000ull + 3 * kRowSize) == -1);
    Check("rows back: after the hit", RowIndexOf(0x1D000000100ull, 0x1D000000000ull) == -1);
    Check("rows back: too far", RowIndexOf(0x1D000000000ull, 0x1D000000000ull + kMostRowsBack * kRowSize) == -1);
    Check("rows back: not a pointer", RowIndexOf(0x10, 0x10 + kRowSize) == -1);
    Check("class count fits", ClassCountFits(336, 324) && !ClassCountFits(324, 324) && !ClassCountFits(0, 0) &&
                                  !ClassCountFits(kMostRows + 1, 3) && !ClassCountFits(10, -1));
    // The cases.
    ScanFound f;
    Check("case: nothing", CaseOf(f) == ScanCase::Nowhere);
    ScanHit h;
    h.hash = 0;
    h.shape = Shape::FileRow;
    f.Hit(h);
    Check("case: only the package's table", CaseOf(f) == ScanCase::FileOnly && f.hitsSeen == 1 &&
                                                f.spawnShapes[static_cast<int>(Shape::FileRow)] == 1);
    h.hash = 3;
    h.shape = Shape::MemberRow;
    f.Hit(h);
    Check("case: another member's hit is not fxp_spawn's", f.spawnShapes[static_cast<int>(Shape::MemberRow)] == 0 &&
                                                               f.shapes[static_cast<int>(Shape::MemberRow)] == 1);
    ScanClass c;
    c.cls = 0x1D000000000ull;
    c.row = 324;
    c.count = 336;
    f.AddClass(c);
    f.AddClass(c);
    Check("case: the class, no context", CaseOf(f) == ScanCase::ClassOnly && f.classCount == 1 && f.HasClass(c.cls));
    f.AddContext(0x1E000000000ull);
    f.AddContext(0x1E000000000ull);
    Check("case: a context", CaseOf(f) == ScanCase::Context && f.contextCount == 1);
    f.named = 0x1F000000000ull;
    Check("case: a playable row first", CaseOf(f) == ScanCase::Playable);
    ScanFound full;
    for (int i = 0; i < kMostScanHits + 5; ++i) full.Hit(h);
    for (int i = 0; i < kMostScanClasses + 2; ++i) {
        c.cls = 0x1000 * (i + 1);
        full.AddClass(c);
    }
    Check("found: bounded", full.hitCount == kMostScanHits && full.hitsSeen == kMostScanHits + 5 &&
                                full.classCount == kMostScanClasses);
    Check("case names", std::strncmp(ScanCaseName(ScanCase::ClassOnly), "B:", 2) == 0 &&
                            std::strncmp(ScanCaseName(ScanCase::Context), "A:", 2) == 0);
}

void TestShipped() {
    bool found = false;
    for (const auto& d : tsv::shipped::All()) {
        if (std::wstring(d.file) != L"spirit.txt") continue;
        found = true;
        int bad = -1;
        const Settings s = Parse(true, d.text, &bad);
        Check("shipped: spirit.txt on, smoke auto, final death on, hard off",
              s.on && s.smoke == SmokeWay::Auto && s.sound == SoundWay::Legends && s.finalDeath && !s.hard &&
                  bad == 0);
    }
    Check("shipped: spirit.txt is shipped", found);
}

}  // namespace

// spirit.txt `down_blow` (JinDown.h DownBlows, 2026-12-18): seconds cut off the down per blow.
void TestDownBlow() {
    int bad = -1;
    Settings s = Parse(true, "", &bad);
    Check("down_blow: 1.5 s by default", s.downBlow == 1.5f && bad == 0);
    Check("down: none by default (death is final, so no lying downed)", s.down == 0.0f && s.finalDeath);
    s = Parse(true, "down 1.5\ndown_blow end", &bad);
    Check("down: seconds, beside down_blow", s.down == 1.5f && s.downBlow == kMostDownBlow && bad == 0);
    s = Parse(true, "down soon", &bad);
    Check("down: not a number is told and changes nothing", s.down == 0.0f && bad == 1);
    bad = 0;
    s = Parse(true, "down_blow 2.5", &bad);
    Check("down_blow: a number", s.downBlow == 2.5f && bad == 0);
    s = Parse(true, "down_blow 0", &bad);
    Check("down_blow: 0 leaves the down alone", s.downBlow == 0.0f && bad == 0);
    s = Parse(true, "down_blow END hard", &bad);
    Check("down_blow: end, then the next word", s.downBlow == kMostDownBlow && s.hard && bad == 0);
    s = Parse(true, "down_blow 11", &bad);
    Check("down_blow: over 10 refused", s.downBlow == 1.5f && bad == 1);
    s = Parse(true, "down_blow -1", &bad);
    Check("down_blow: under 0 refused", s.downBlow == 1.5f && bad == 1);
    s = Parse(true, "down_blow x", &bad);
    Check("down_blow: not a number refused", s.downBlow == 1.5f && bad == 1);
    s = Parse(true, "down_blow", &bad);
    Check("down_blow: no value refused", s.downBlow == 1.5f && bad == 1);
}

int main() {
    TestParse();
    TestDownBlow();
    TestNames();
    TestGate();
    TestLife();
    TestFinal();
    TestHard();
    TestSpawns();
    TestAfter();
    TestSound();
    TestSpawnFx();
    TestFxScan();
    TestShipped();
    std::printf("spirit_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
