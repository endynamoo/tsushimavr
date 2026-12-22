// Offline checks for equipment persistence (src/game/Equipment.h, equipment.txt;
// docs/EQUIPMENT-PERSISTENCE.md): the record's text round trip and its refusals, the atomic
// write, the slot mapping by the save's bytes, the decisions on a load and the record of now.
// The owner, 2026-12-09: "I hit Continue and spawned with the sword and the tanto."

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <string>

#include "game/Equipment.h"

using namespace tsv::equipment;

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

Instance WorldThing(uint64_t id, const char* kind, float x, float y, float z, bool stuck) {
    Instance i;
    i.id = id;
    i.kind = kind;
    i.place = Place::World;
    const float m[16] = {0.0f, 0.70710677f, -0.70710677f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f,
                         0.0f, -0.70710677f, -0.70710677f, 0.0f, x, y, z, 1.0f};
    std::memcpy(i.m, m, sizeof(m));
    i.stuck = stuck;
    i.depth = stuck ? 4.25f : 0.0f;
    i.surface = 3;
    return i;
}

Record Sample() {
    Record r;
    r.key = 0x8F3A00112233CDEFull;
    r.slot = "manual_0003.sav";
    r.time = "2026-12-09 14:02:11";
    r.mode = "normal";
    r.jinKnown = true;
    r.jin[0] = 123456.5f;
    r.jin[1] = -880.25f;
    r.jin[2] = 42.0f;
    r.next = 9;
    Instance k;
    k.id = 1;
    k.kind = "katana";
    k.place = Place::Hand;
    k.side = 1;
    k.grip = 1;
    r.items.push_back(k);
    Instance s;
    s.id = 2;
    s.kind = "katana_scabbard";
    s.place = Place::Mounted;
    s.mount = kHip;
    r.items.push_back(s);
    r.items.push_back(WorldThing(3, "tanto", 123500.0f, -850.0f, 40.5f, true));
    Instance e;
    e.id = 7;
    e.kind = "enemy_sword";
    e.source = "enemy";
    e.tag = 8;
    e.place = Place::Pending;
    e.was = Place::Hand;
    e.side = 0;
    r.items.push_back(e);
    Instance w;
    w.id = 8;
    w.kind = "wrist_blade";
    w.place = Place::Mounted;
    w.mount = kWristLeft;
    w.extra = "sharpness=3 colour=red";
    r.items.push_back(w);
    r.counts.push_back({"kunai", 5});
    r.counts.push_back({"smoke_bomb", 0});
    return r;
}

bool SameItem(const Instance& a, const Instance& b) {
    return a.id == b.id && a.kind == b.kind && a.source == b.source && a.tag == b.tag &&
           a.place == b.place && a.mount == b.mount && a.side == b.side && a.grip == b.grip &&
           std::memcmp(a.m, b.m, sizeof(a.m)) == 0 && a.stuck == b.stuck && a.depth == b.depth &&
           a.surface == b.surface && a.was == b.was && a.extra == b.extra;
}

void RoundTrip() {
    const Record r = Sample();
    const std::string text = Write(r);
    Record back;
    std::string why;
    Check("round trip: read", Read(text, &back, &why));
    Check("round trip: key", back.key == r.key);
    Check("round trip: slot", back.slot == r.slot);
    Check("round trip: time with a space", back.time == r.time);
    Check("round trip: jin", back.jinKnown && back.jin[0] == r.jin[0] && back.jin[1] == r.jin[1] && back.jin[2] == r.jin[2]);
    Check("round trip: next", back.next == 9);
    Check("round trip: items", back.items.size() == r.items.size());
    bool same = back.items.size() == r.items.size();
    for (size_t i = 0; same && i < r.items.size(); ++i) same = SameItem(back.items[i], r.items[i]);
    Check("round trip: every item exactly (frames to the bit)", same);
    Check("round trip: counts", back.counts.size() == 2 && back.counts[0].name == "kunai" &&
                                    back.counts[0].value == 5 && back.counts[1].value == 0);
    Check("round trip: the same text again", Write(back) == text);

    // A newer build's line and an unknown kind survive this build.
    Record future = r;
    future.unknownLines.push_back("armour chest ghost_armor tier=2");
    Instance big;
    big.id = 9;
    big.kind = "moon_halberd";
    big.place = Place::Mounted;
    big.mount = kBack;
    future.items.push_back(big);
    future.next = 10;
    Record fb;
    Check("future: read", Read(Write(future), &fb, &why));
    Check("future: its line kept", fb.unknownLines.size() == 1 && fb.unknownLines[0] == "armour chest ghost_armor tier=2");
    Check("future: its kind kept", FindItem(fb, "moon_halberd") != nullptr);
    Check("future: written back the same", Write(fb) == Write(future));
}

void Refusals() {
    const std::string text = Write(Sample());
    Record r;
    std::string why;
    Check("empty refused", !Read("", &r, &why));
    Check("cut short refused", !Read(text.substr(0, text.size() / 2), &r, &why));
    Check("cut before the end line refused", !Read(text.substr(0, text.rfind("end ")), &r, &why));
    std::string changed = text;
    changed[changed.find("kind=tanto") + 5] = 'k';
    Check("a changed byte refused (checksum)", !Read(changed, &r, &why) && why.find("checksum") != std::string::npos);
    std::string other = text;
    other.replace(0, std::strlen(kHeader), "tsushimavr-gearsave!");
    Check("not a record refused", !Read(other, &r, &why));
    // A record whose body is fine but whose items are wrong (written by hand): refused whole.
    Record bad = Sample();
    std::string body = Write(bad);
    body = body.substr(0, body.rfind("end "));
    body += "item id=3 kind=tanto place=mounted\n";
    char end[32];
    std::snprintf(end, sizeof(end), "end %08x\n", Fnv32(body));
    Check("two items with one id refused", !Read(body + end, &r, &why) && why.find("two items") != std::string::npos);
    std::string body2 = Write(bad);
    body2 = body2.substr(0, body2.rfind("end ")) + "item id=12 kind=spear place=sideways\n";
    std::snprintf(end, sizeof(end), "end %08x\n", Fnv32(body2));
    Check("a bad place refused", !Read(body2 + end, &r, &why));
    std::string body3 = std::string(kHeader) + " 99\nkey 0000000000000001\n";
    std::snprintf(end, sizeof(end), "end %08x\n", Fnv32(body3));
    Check("a newer format refused", !Read(body3 + end, &r, &why) && why.find("format") != std::string::npos);
    // CRLF (an editor) still reads: the checksum is of the bytes as written, so it is refused.
    std::string crlf;
    for (const char c : text) crlf += c == '\n' ? std::string("\r\n") : std::string(1, c);
    Check("CRLF-converted refused (checksum)", !Read(crlf, &r, &why));
}

void AtomicWrite() {
    namespace fs = std::filesystem;
    std::error_code ec;
    const fs::path dir = fs::temp_directory_path(ec) /
                         ("tsv_equipment_selftest_" +
                          std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    fs::remove_all(dir, ec);
    const fs::path file = dir / "TsushimaVR Equipment" / RecordName(0x1234);
    std::string why;
    const std::string first = Write(Sample());
    Check("atomic: writes, the folder made", WriteAtomic(file, first, &why));
    std::string back;
    Check("atomic: reads back", ReadText(file, &back) && back == first);
    fs::path tmp = file;
    tmp += ".tmp";
    Check("atomic: no temp left", !fs::exists(tmp));
    // A temp left by a crash is written over; the record is replaced whole.
    {
        std::ofstream stale(tmp, std::ios::binary);
        stale << "half a reco";
    }
    Record second = Sample();
    second.slot = "auto.sav";
    const std::string next = Write(second);
    Check("atomic: over an old file and a stale temp", WriteAtomic(file, next, &why));
    Check("atomic: the new one whole", ReadText(file, &back) && back == next);
    Check("atomic: no temp left again", !fs::exists(tmp));
    // A write that cannot happen leaves the old file as it was.
    const fs::path blocked = dir / "blocked";
    fs::create_directories(blocked / RecordName(0x99), ec);  // a folder where the file would go
    Check("atomic: refused onto a folder", !WriteAtomic(blocked / RecordName(0x99), next, &why));
    Check("atomic: the folder still there", fs::is_directory(blocked / RecordName(0x99)));
    fs::remove_all(dir, ec);
}

void Slots() {
    Check("slot: auto.sav", IsSlot("auto.sav"));
    Check("slot: backup_00.sav", IsSlot("backup_00.sav"));
    Check("slot: manual_0001.sav", IsSlot("manual_0001.sav"));
    Check("slot: AUTO.SAV", IsSlot("AUTO.SAV"));
    Check("not a slot: user.sav (the options)", !IsSlot("user.sav"));
    Check("not a slot: a folder", !IsSlot("x\\auto.sav"));
    Check("not a slot: no .sav", !IsSlot("auto.old"));
    Check("not a slot: empty", !IsSlot(""));
    // The key is the save's bytes: the same bytes under another name are the same key.
    const char save[] = "GoT save blob \x01\x02\x03 with some bytes";
    const uint64_t written = Fnv64(save, sizeof(save));
    const uint64_t readBack = Fnv64(save, sizeof(save));
    Check("key: the write and the read agree", written == readBack);
    char other[sizeof(save)];
    std::memcpy(other, save, sizeof(save));
    other[5] ^= 1;
    Check("key: one byte apart, another key", Fnv64(other, sizeof(other)) != written);
    Check("key: FNV-1a 64 of nothing", Fnv64("", 0) == kFnv64Start);
    Check("key: FNV-1a 64 of 'a'", Fnv64("a", 1) == 0xAF63DC4C8601EC8Cull);
    uint64_t parsed = 0;
    Check("key: text round trip", ParseKey(KeyText(written), &parsed) && parsed == written);
    Check("key: bad text refused", !ParseKey("12345", &parsed) && !ParseKey("zz34567890123456", &parsed));
    Check("record name", RecordName(0xABCull) == L"0000000000000abc.equip");
    // The index: rotation (auto -> backup_00 by a move) keeps the record by key.
    SlotIndex x;
    x.Note("auto.sav", 0x11, "t1");
    x.Note("manual_0001.sav", 0x22, "t2");
    x.Note("auto.sav", 0x33, "t3");  // the next autosave: auto's row moves on, 0x11 now backup_00
    Check("index: one row per slot", x.rows.size() == 2);
    Check("index: auto's newest", x.Of("auto.sav") && x.Of("auto.sav")->key == 0x33);
    Check("index: names its keys", x.Names(0x22) && x.Names(0x33) && !x.Names(0x11));
    const SlotIndex y = SlotIndex::Parse(x.Text() + "garbage line\nauto.sav nothex\n");
    Check("index: text round trip, bad lines skipped", y.rows.size() == 2 && y.Of("manual_0001.sav")->key == 0x22);
    // Pruning: the newest kept, and every key the index names.
    std::vector<RecordFile> files;
    for (uint64_t k = 1; k <= 10; ++k) files.push_back({k, static_cast<long long>(k)});
    SlotIndex named;
    named.Note("manual_0001.sav", 2, "");
    const std::vector<uint64_t> gone = ToPrune(files, named, 5);
    bool keeps2 = true, goneOld = gone.size() == 4;
    for (const uint64_t k : gone) {
        keeps2 = keeps2 && k != 2;
        goneOld = goneOld && k <= 5;
    }
    Check("prune: the 5 newest kept, the named old one kept", keeps2 && goneOld);
}

// The game reads a save into one big buffer: its key must still be the key the write gave it.
void ReadKey() {
    std::vector<uint8_t> file(322429);
    for (size_t i = 0; i < file.size(); ++i) file[i] = static_cast<uint8_t>(i * 31 + (i >> 8));
    const uint32_t length = static_cast<uint32_t>(file.size());
    std::memcpy(file.data() + 4, &length, 4);
    const uint64_t wrote = Fnv64(file.data(), file.size());
    std::vector<uint8_t> buffer = file;
    buffer.resize(555008);
    uint32_t word = 0;
    std::memcpy(&word, buffer.data() + 4, 4);
    Check("read key: the whole buffer is another key (the bug)", Fnv64(buffer.data(), buffer.size()) != wrote);
    Check("read key: the file's bytes are the write's key",
          SaveBytes(word, buffer.size()) == file.size() && Fnv64(buffer.data(), SaveBytes(word, buffer.size())) == wrote);
    Check("read key: an exact read stays whole", SaveBytes(length, length) == length);
    Check("read key: a length past the read, none or tiny: all of it",
          SaveBytes(600000, 555008) == 555008 && SaveBytes(0, 555008) == 555008 && SaveBytes(8, 555008) == 555008);
}

void Decisions() {
    // No record: the game's own gear.
    Plan none = PlanApply(nullptr, Why::NoRecord);
    Check("no record: both on him", none.kit.katana && none.kit.tanto && none.world.empty() && none.carried.empty());
    Check("broken: both on him", PlanApply(nullptr, Why::Broken).kit == Owned{});
    Check("new game: both on him (the beta's rule)", PlanApply(nullptr, Why::NewGame).kit == Owned{});

    // The sample: the katana in the hand (put away: on him), the tanto stuck in the world.
    const Record r = Sample();
    const Plan p = PlanApply(&r, Why::Record);
    Check("record: the katana on him (it was in a hand)", p.kit.katana);
    Check("record: the tanto NOT on him (in the world)", !p.kit.tanto);
    Check("record: the tanto to put back, its place and stuck", p.world.size() == 1 && p.world[0].kind == "tanto" &&
                                                               p.world[0].stuck && p.world[0].m[12] == 123500.0f);
    Check("record: the enemy sword and the wrist blade carried", p.carried.size() == 2);
    bool pend = true;
    for (const Instance& c : p.carried) pend = pend && c.place == Place::Pending;
    Check("record: carried as pending", pend);
    Check("record: the wrist blade remembers it was mounted", p.carried.size() == 2 && p.carried[1].was == Place::Mounted);

    // No katana in the record: he has none. Never invented back.
    Record noKatana = Sample();
    noKatana.items.erase(noKatana.items.begin());
    Check("no katana in the record: not on him", !PlanApply(&noKatana, Why::Record).kit.katana);

    // A katana whose state was not known when saved: on him (never taken away on a guess).
    Record unknown = Sample();
    unknown.items[0].place = Place::Unknown;
    Check("katana not known: on him", PlanApply(&unknown, Why::Record).kit.katana);

    // A katana in the world: not on him, due when he comes near, picked up when he walks to it.
    Record dropped = Sample();
    dropped.items[0] = WorldThing(1, "katana", 1000.0f, 2000.0f, 50.0f, false);
    const Plan d = PlanApply(&dropped, Why::Record);
    Check("katana in the world: not on him", !d.kit.katana && d.world.size() == 2);
    const float farOff[3] = {1000.0f + 15000.0f, 2000.0f, 50.0f};
    const float nearBy[3] = {1000.0f + 6300.0f, 2000.0f, 50.0f};
    const float at[3] = {1000.0f + 120.0f, 2000.0f + 100.0f, 30.0f};
    Check("due: 150 m away, not yet", !Due(d.world[0], farOff, 10000.0f));
    Check("due: 63 m away, yes", Due(d.world[0], nearBy, 10000.0f));
    Check("walked to: 63 m, no", !WalkedTo(d.world[0], nearBy, 250.0f));
    Check("walked to: 1.6 m, yes", WalkedTo(d.world[0], at, 250.0f));
    const float under[3] = {1000.0f, 2000.0f, 50.0f + 900.0f};
    Check("walked to: over it on a cliff, no", !WalkedTo(d.world[0], under, 250.0f));

    // What a load puts in force: his own two always on him, nothing of his left lying; the rest kept.
    Plan kept = d;
    KeepOwnOnHim(&kept);
    Check("load: a katana left in the world is on him", kept.kit == Owned{} && kept.world.empty());
    Check("load: the carried things stay kept", kept.carried.size() == d.carried.size() && kept.next == d.next);
    Plan bare = PlanApply(&noKatana, Why::Record);
    KeepOwnOnHim(&bare);
    Check("load: a record without the katana: on him all the same", bare.kit == Owned{});

    // A pending thing from an earlier load keeps its world place through the next save.
    Record pending = Sample();
    pending.items[2] = AsPending(pending.items[2]);
    const Plan pp = PlanApply(&pending, Why::Record);
    Check("pending tanto: still in the world", !pp.kit.tanto && pp.world.size() == 1 && pp.world[0].place == Place::World);
}

void BuildNow() {
    Snapshot s;
    s.katana.known = true;
    s.katana.place = Place::Mounted;
    s.scabbard.known = true;
    s.scabbard.place = Place::Mounted;
    s.tanto.known = true;
    s.tanto.place = Place::Hand;
    s.tanto.side = 0;
    s.tanto.grip = 1;
    s.sheath.known = true;
    s.sheath.place = Place::Mounted;
    s.foreign[1] = 8;
    s.jinKnown = true;
    s.counts[0] = 4;
    Record r = Build(s, {}, 5);
    Check("build: four own and one enemy", r.items.size() == 5);
    Check("build: the tanto in the left hand, reverse", FindItem(r, "tanto")->place == Place::Hand &&
                                                           FindItem(r, "tanto")->side == 0 && FindItem(r, "tanto")->grip == 1);
    Check("build: the enemy sword, type 8, right hand", FindItem(r, "enemy_sword")->tag == 8 &&
                                                          FindItem(r, "enemy_sword")->side == 1);
    Check("build: own ids fixed", FindItem(r, "katana")->id == 1 && FindItem(r, "tanto")->id == 3);
    Check("build: the enemy sword a new id, next on", FindItem(r, "enemy_sword")->id == 5 && r.next == 6);
    Check("build: only the counts read", r.counts.size() == 1 && r.counts[0].value == 4);

    // The katana pending in the world (the belt hides it, the draw machine says stored): the
    // record keeps it in the world, not at the hip. Carried things stay.
    std::vector<Instance> pend;
    pend.push_back(WorldThing(1, "katana", 10.0f, 20.0f, 30.0f, true));
    Instance carried;
    carried.id = 7;
    carried.kind = "enemy_sword";
    carried.source = "enemy";
    carried.tag = 49;
    carried.place = Place::Pending;
    carried.was = Place::Hand;
    pend.push_back(carried);
    s.foreign[1] = 0;
    r = Build(s, pend, 5);
    Check("build: a pending katana stays in the world", FindItem(r, "katana")->place == Place::World &&
                                                       FindItem(r, "katana")->stuck);
    Check("build: the carried one kept, next past it", FindItem(r, "enemy_sword") && FindItem(r, "enemy_sword")->tag == 49 &&
                                                         r.next == 8);
    // And the next load of that record: the katana still in the world, the sword still carried.
    r.key = 1;
    Record back;
    Check("build: written and read", Read(Write(r), &back, nullptr));
    const Plan p = PlanApply(&back, Why::Record);
    Check("build -> plan: the katana still in the world", !p.kit.katana && p.world.size() == 1);
    Check("build -> plan: the sword still carried", p.carried.size() == 1 && p.carried[0].tag == 49);

    // Never invented: a snapshot never fed writes "not known", which a load reads as on him.
    const Record blank = Build(Snapshot{}, {}, 5);
    Check("build: nothing known, nothing invented", FindItem(blank, "katana")->place == Place::Unknown &&
                                                       PlanApply(&blank, Why::Record).kit == Owned{});
    Check("describe", Describe(Sample()).find("the tanto in the world (stuck)") != std::string::npos);
}

void Switch() {
    Check("no file: on", Parse(false, "").mode == Mode::On);
    Check("empty file: on", Parse(true, "").mode == Mode::On);
    Check("off", Parse(true, "off\n").mode == Mode::Off);
    Check("probe", Parse(true, "PROBE").mode == Mode::Probe);
    const Config c = Parse(true, "on\nradius 60 # metres\npickup 3\ntimer 0\n");
    Check("radius in metres", c.radius == 6000.0f);
    Check("pickup in metres", c.pickup == 300.0f);
    Check("timer off", c.timer == 0);
    Check("comment ignored", c.unknown == 0);
    Check("radius out of range: kept, counted", Parse(true, "radius 99999").radius == 10000.0f);
    Check("unknown words counted", Parse(true, "banana").unknown == 1);
}

void Kinds() {
    bool ids = true;
    for (int i = 0; i < kKindCount; ++i) {
        for (int j = i + 1; j < kKindCount; ++j) ids = ids && std::strcmp(kKinds[i].id, kKinds[j].id) != 0;
    }
    Check("kinds: ids unique", ids);
    Check("kinds: Jin's own have fixed ids 1..4", FindKind("katana")->ownId == 1 && FindKind("tanto_sheath")->ownId == 4);
    Check("kinds: a spear, a wrist blade and a great sword are rows", FindKind("spear") && FindKind("wrist_blade") &&
                                                                        FindKind("great_sword") && FindKind("wrist_ballista"));
    Check("kinds: unknown is null", FindKind("moon_halberd") == nullptr);
}

}  // namespace

int main() {
    RoundTrip();
    Refusals();
    AtomicWrite();
    Slots();
    ReadKey();
    Decisions();
    BuildNow();
    Switch();
    Kinds();
    std::printf("equipment_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
