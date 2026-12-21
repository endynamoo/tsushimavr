// Offline checks for the village table (src/game/Villages.h, docs/VILLAGES.md): villages.txt's
// village and vendor lines, names (bare, quoted, none), every field's fallback, unknown words,
// unreadable lines, duplicates (the last wins), the defaults (the economy's hash pick, no roles, the
// tuning's cap, on), the economy reading a village's plan, the shipped text, and a write that reads
// back the same.
//   build\bin\villages_selftest.exe

#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "core/ShippedDefaults.h"
#include "game/Economy.h"
#include "game/Villages.h"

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

using namespace tsv::villages;
using tsv::economy::Trade;
using tsv::kilevel::Region;
namespace eco = tsv::economy;

constexpr uint64_t kAzamo = 0x9988E08C5C2AC3FCull;
constexpr uint64_t kForge = 0x0123456789ABCDEFull;

bool Has(const Table& t, Trouble k, int line) {
    for (const Problem& p : t.problems) {
        if (p.kind == k && p.line == line) return true;
    }
    return false;
}

void TestWords() {
    uint64_t id = 0;
    Check("id: hex", IdFrom("0x9988E08C5C2AC3FC", &id) && id == kAzamo);
    Check("id: lower hex", IdFrom("0x9988e08c5c2ac3fc", &id) && id == kAzamo);
    Check("id: decimal", IdFrom("12345", &id) && id == 12345);
    Check("id: the most", IdFrom("18446744073709551615", &id) && id == UINT64_MAX);
    Check("id: too big", !IdFrom("18446744073709551616", &id));
    Check("id: too long hex", !IdFrom("0x1FFFFFFFFFFFFFFFF", &id));
    Check("id: zero is none", !IdFrom("0", &id) && !IdFrom("0x0", &id));
    Check("id: not hex", !IdFrom("0xZZ", &id) && !IdFrom("0x", &id) && !IdFrom("Azamo", &id) && !IdFrom("", &id));
    Check("id: text", IdText(kAzamo) == "0x9988E08C5C2AC3FC" && IdText(1) == "0x0000000000000001");
    Region r;
    Check("region words", RegionFrom("izuhara", &r) && r == Region::Izuhara && RegionFrom("Toyotama", &r) &&
                              r == Region::Toyotama && RegionFrom("KAMIAGATA", &r) && r == Region::Kamiagata &&
                              !RegionFrom("tsushima", &r));
    Trade t;
    for (int i = 0; i < eco::kTradeCount; ++i) {
        Check("trade words: each of the nine", TradeFrom(eco::kTrades[i].name, &t) && static_cast<int>(t) == i);
    }
    Check("trade words: not a trade", !TradeFrom("rce", &t) && !TradeFrom("", &t));
    Role ro;
    Check("role words", RoleFrom("headman", &ro) && ro == Role::Headman && RoleFrom("Trader", &ro) && ro == Role::Trader &&
                            !RoleFrom("cook", &ro));
    Check("roles text", RolesText(0) == "none" && RolesText(RoleBit(Role::Smith) | RoleBit(Role::Headman)) == "headman,smith" &&
                            RolesText(kAllRoles) == "headman,recruiter,smith,trader");
    Check("float text: short", FloatText(1234.5f) == "1234.5" && FloatText(-8765.0f) == "-8765" && FloatText(90.0f) == "90");
    const float odd = 12.345678f;
    Check("float text: reads back", std::strtof(FloatText(odd).c_str(), nullptr) == odd);
    Check("name words", NameWord("Azamo") && NameWord("\xC5\x8Cmi") && !NameWord("rice") && !NameWord("0x1") && !NameWord(""));
}

void TestVillageLine() {
    const Table t = Parse(
        "# villages.txt\n"
        "0x9988E08C5C2AC3FC    Azamo               izuhara    rice     headman,recruiter,smith 3h   on\n"
        "0x0123456789ABCDEF    Komatsu Forge       toyotama   forge    headman,smith,trader    12h  off   # comment\n");
    Check("village: two read", t.villages.size() == 2 && t.problems.empty() && t.lines == 3);
    const Village* a = Find(t, kAzamo);
    Check("village: found", a != nullptr);
    if (!a) return;
    Check("village: name", a->name == "Azamo");
    Check("village: region", a->hasRegion && a->region == Region::Izuhara);
    Check("village: trade", a->hasTrade && a->trade == Trade::Rice);
    Check("village: roles", a->hasRoles && a->roles == (RoleBit(Role::Headman) | RoleBit(Role::Recruiter) | RoleBit(Role::Smith)));
    Check("village: cap", a->hasCap && a->capHours == 3);
    Check("village: on", a->hasOn && a->on);
    Check("village: its line", a->line == 2);
    const Village* f = Find(t, kForge);
    Check("village: a two-word name, the trade word in it capitalised", f && f->name == "Komatsu Forge" && f->hasTrade &&
                                                                         f->trade == Trade::Forge);
    Check("village: off, 12h, the comment after it", f && f->hasOn && !f->on && f->capHours == 12 && f->region == Region::Toyotama);
    Check("village: not found", Find(t, 42) == nullptr);

    // Fields in any order; missing fields are not set.
    const Table o = Parse("0x9988E08C5C2AC3FC Azamo off 6h mint\n");
    const Village* b = o.villages.empty() ? nullptr : &o.villages[0];
    Check("village: any order", b && b->hasOn && !b->on && b->hasCap && b->capHours == 6 && b->hasTrade && b->trade == Trade::Mint);
    Check("village: missing fields unset", b && !b->hasRegion && !b->hasRoles && o.problems.empty());

    // Only the id: a line, every field the default.
    const Table bare = Parse("12345\n");
    Check("village: only the id", bare.villages.size() == 1 && bare.villages[0].id == 12345 && bare.villages[0].name.empty() &&
                                      !bare.villages[0].hasTrade && bare.problems.empty());

    // Names: quoted, none, non-ASCII, a lowercase word ends a bare name.
    const Table n = Parse(
        "1 \"the old mill\" rice\n"
        "2 - mint\n"
        "3 \xC5\x8Cmi Bay silk\n"
        "4 Azamo bay rice\n");
    Check("name: quoted", n.villages.size() == 4 && n.villages[0].name == "the old mill" && n.villages[0].trade == Trade::Rice);
    Check("name: none", n.villages.size() == 4 && n.villages[1].name.empty() && n.villages[1].trade == Trade::Mint);
    Check("name: non-ASCII", n.villages.size() == 4 && n.villages[2].name == "\xC5\x8Cmi Bay" && n.villages[2].trade == Trade::Silk);
    Check("name: a lowercase word ends it, and is unknown", n.villages.size() == 4 && n.villages[3].name == "Azamo" &&
                                                                n.villages[3].trade == Trade::Rice && Has(n, Trouble::UnknownWord, 4));

    // A byte order mark, CRLF, blank lines, comment-only lines, tabs.
    const Table w = Parse("\xEF\xBB\xBF# head\r\n\r\n   \r\n\t0x9988E08C5C2AC3FC\tAzamo\tbamboo\r\n");
    Check("text: BOM, CRLF, blanks and tabs", w.villages.size() == 1 && w.villages[0].trade == Trade::Bamboo &&
                                                  w.villages[0].name == "Azamo" && w.problems.empty() && w.lines == 4);
    Check("text: empty", Parse("").villages.empty() && Parse("").problems.empty());
    Check("text: comments only", Parse("# a\n#b\n").villages.empty());
    Check("text: no newline at the end", Parse("5 rice").villages.size() == 1);
}

void TestVillageFallbacks() {
    const Table t = Parse(
        "0x9988E08C5C2AC3FC Azamo rce izuhara\n"        // 1: a misspelt trade: unknown, the trade falls back
        "2 Two 0h rice\n"                                 // 2: cap out of range
        "3 Three 49h rice\n"                              // 3: cap out of range
        "4 Four smith,cook rice\n"                        // 4: a role not known: the roles fall back
        "5 Five rice mint\n"                              // 5: two trades: the last wins
        "6 Six rice future=1 \"x\"\n"                     // 6: unknown words, the quoted one too
        "Azamo rice\n"                                    // 7: no id: unreadable
        "\"0x9\" rice\n"                                  // 8: a quoted id: unreadable
        "9 Nine smith, rice\n"                            // 9: an empty role part: the roles fall back
        "10 Ten none\n"                                   // 10: no roles, said
        "11 Eleven 1h\n"                                  // 11: the least cap
        "12 Twelve 48H\n");                               // 12: the most, a capital H
    Check("fallback: all twelve lines but the two unreadable", t.villages.size() == 10);
    const Village* a = Find(t, kAzamo);
    Check("fallback: misspelt trade unset, region kept", a && !a->hasTrade && a->hasRegion && Has(t, Trouble::UnknownWord, 1));
    const Village* v2 = Find(t, 2);
    Check("fallback: 0h", v2 && !v2->hasCap && v2->hasTrade && Has(t, Trouble::BadValue, 2));
    const Village* v3 = Find(t, 3);
    Check("fallback: 49h", v3 && !v3->hasCap && Has(t, Trouble::BadValue, 3));
    const Village* v4 = Find(t, 4);
    Check("fallback: smith,cook", v4 && !v4->hasRoles && v4->roles == 0 && v4->trade == Trade::Rice && Has(t, Trouble::BadValue, 4));
    const Village* v5 = Find(t, 5);
    Check("fallback: two trades, the last wins", v5 && v5->trade == Trade::Mint && Has(t, Trouble::Repeated, 5));
    Check("fallback: unknown words", Has(t, Trouble::UnknownWord, 6) && Find(t, 6) && Find(t, 6)->trade == Trade::Rice);
    Check("fallback: no id", Has(t, Trouble::Unreadable, 7));
    Check("fallback: a quoted id", Has(t, Trouble::Unreadable, 8));
    const Village* v9 = Find(t, 9);
    Check("fallback: an empty role part", v9 && !v9->hasRoles && Has(t, Trouble::BadValue, 9));
    const Village* v10 = Find(t, 10);
    Check("roles: none", v10 && v10->hasRoles && v10->roles == 0);
    Check("cap: 1h and 48H", Find(t, 11) && Find(t, 11)->capHours == 1 && Find(t, 12) && Find(t, 12)->capHours == 48);
    Check("counts", t.Count(Trouble::Unreadable) == 2 && t.Count(Trouble::BadValue) == 4 && t.Count(Trouble::Repeated) == 1);
    Check("problem line", ProblemLine(t.problems[0]).rfind("line 1: ", 0) == 0);
    // Two of the same, then a good one: a bad cap after a good one drops it (the last wins).
    const Table late = Parse("7 3h 0h\n");
    Check("fallback: a bad cap after a good one", late.villages.size() == 1 && !late.villages[0].hasCap);
}

void TestVendorLines() {
    const Table t = Parse(
        "vendor  0x9988E08C5C2AC3FC  smith   x=1234.5 y=-8765.0 z=12.0 yaw=90  look=smith   on\n"
        "vendor  0x9988E08C5C2AC3FC  trader  x=1240.0 y=-8770.0 z=12.0 yaw=180 look=merchant off\n"
        "VENDOR 0x0123456789ABCDEF Headman yaw=-90 look=Elder_2\n");
    Check("vendor: three read", t.vendors.size() == 3 && t.problems.empty() && t.villages.empty());
    if (t.vendors.size() != 3) return;
    const Vendor& s = t.vendors[0];
    Check("vendor: village and role", s.village == kAzamo && s.role == Role::Smith);
    Check("vendor: spot", s.hasSpot && s.x == 1234.5f && s.y == -8765.0f && s.z == 12.0f);
    Check("vendor: yaw", s.hasYaw && s.yaw == 90.0f);
    Check("vendor: look", s.look == "smith");
    Check("vendor: on", s.hasOn && s.on);
    Check("vendor: off", t.vendors[1].hasOn && !t.vendors[1].on && t.vendors[1].look == "merchant" && t.vendors[1].yaw == 180.0f);
    const Vendor& h = t.vendors[2];
    Check("vendor: any case, no spot", h.village == kForge && h.role == Role::Headman && !h.hasSpot && !h.hasOn);
    Check("vendor: yaw wraps to 0..360", h.hasYaw && h.yaw == 270.0f);
    Check("vendor: look lowercased", h.look == "elder_2");
    Check("vendors of a village", VendorsOf(t, kAzamo).size() == 2 && VendorsOf(t, kForge).size() == 1 && VendorsOf(t, 9).empty());

    const Table bad = Parse(
        "vendor\n"                                         // 1: no village
        "vendor Azamo smith\n"                             // 2: no village id
        "vendor 0x9988E08C5C2AC3FC\n"                      // 3: no role
        "vendor 0x9988E08C5C2AC3FC cook x=1 y=2 z=3\n"     // 4: not a role
        "vendor 1 smith x=1 y=2\n"                         // 5: no z: no spot
        "vendor 2 smith x=1 y=nan z=3\n"                   // 6: a bad y: no spot
        "vendor 3 smith x=1 y=2 z=20000000\n"              // 7: 200 km: no spot
        "vendor 4 smith x=1 y=2 z=3 yaw=east\n"            // 8: a bad yaw: 0
        "vendor 5 smith look=a-b\n"                        // 9: a bad look: the role's own
        "vendor 6 smith x=1 y=2 z=3 hat=red blue\n"        // 10: unknown words
        "vendor 7 smith x=1e3 y=2.5 z=-3 yaw=720 look=" + std::string(32, 'a') + "\n");  // 11: too long a look
    Check("vendor fallback: four unreadable", bad.Count(Trouble::Unreadable) == 4 && Has(bad, Trouble::Unreadable, 1) &&
                                                  Has(bad, Trouble::Unreadable, 2) && Has(bad, Trouble::Unreadable, 3) &&
                                                  Has(bad, Trouble::Unreadable, 4));
    Check("vendor fallback: seven kept", bad.vendors.size() == 7);
    if (bad.vendors.size() != 7) return;
    Check("vendor fallback: half a spot", !bad.vendors[0].hasSpot && bad.vendors[0].x == 0.0f && Has(bad, Trouble::BadValue, 5));
    Check("vendor fallback: a bad y", !bad.vendors[1].hasSpot && Has(bad, Trouble::BadValue, 6));
    Check("vendor fallback: too far", !bad.vendors[2].hasSpot && Has(bad, Trouble::BadValue, 7));
    Check("vendor fallback: yaw", bad.vendors[3].hasSpot && !bad.vendors[3].hasYaw && bad.vendors[3].yaw == 0.0f &&
                                      Has(bad, Trouble::BadValue, 8));
    Check("vendor fallback: look", bad.vendors[4].look.empty() && Has(bad, Trouble::BadValue, 9));
    Check("vendor fallback: unknown words", bad.vendors[5].hasSpot && bad.Count(Trouble::UnknownWord) == 2 &&
                                                Has(bad, Trouble::UnknownWord, 10));
    Check("vendor: exponent and 720 degrees", bad.vendors[6].hasSpot && bad.vendors[6].x == 1000.0f &&
                                                  bad.vendors[6].yaw == 0.0f && bad.vendors[6].look.empty() &&
                                                  Has(bad, Trouble::BadValue, 11));
}

void TestDuplicates() {
    const Table t = Parse(
        "1 One rice\n"
        "2 Two mint\n"
        "1 Uno silk 6h\n"
        "vendor 1 smith x=1 y=2 z=3\n"                    // 4
        "vendor 1 trader x=1 y=2 z=3\n"                   // 5
        "vendor 1 smith x=9 y=9 z=9\n"                    // 6: a second smith, another spot: its own
        "vendor 1 smith x=1 y=2 z=3 yaw=45 off\n"         // 7: the same smith as line 4: replaces it
        "vendor 2 smith x=1 y=2 z=3\n"                    // 8: the same spot in another village: its own
        "vendor 1 smith x=1 y=2 z=3 look=ronin\n");       // 9: another look at that spot: its own
    Check("duplicate: the last village wins", t.villages.size() == 2 && Find(t, 1) && Find(t, 1)->name == "Uno" &&
                                                  Find(t, 1)->trade == Trade::Silk && Find(t, 1)->hasCap);
    Check("duplicate: in the first one's place", t.villages.size() == 2 && t.villages[0].id == 1 && t.villages[1].id == 2);
    Check("several: five vendors kept", t.vendors.size() == 5);
    const std::vector<Vendor> one = VendorsOf(t, 1);
    Check("several: village 1's four, in file order", one.size() == 4 && one[0].role == Role::Smith && one[0].x == 1.0f &&
                                                          one[1].role == Role::Trader && one[2].role == Role::Smith &&
                                                          one[2].x == 9.0f && one[3].look == "ronin");
    Check("duplicate: the same smith, the last wins in its place", one.size() == 4 && one[0].hasYaw && one[0].yaw == 45.0f &&
                                                                       !one[0].on && one[0].line == 7);
    Check("several: two smiths and more in one village", one.size() == 4 && one[0].role == one[2].role && one[2].role == one[3].role);
    Check("duplicate: logged", t.Count(Trouble::Duplicate) == 2 && Has(t, Trouble::Duplicate, 3) && Has(t, Trouble::Duplicate, 7));

    // Tags: a vendor's own name in its village. The same tag again is the same vendor (moved);
    // the same spot with different tags is two; the same tag in another village is another.
    const Table g = Parse(
        "vendor 1 smith x=1 y=2 z=3 tag=forge_a\n"
        "vendor 1 smith x=1 y=2 z=3 tag=forge_b\n"
        "vendor 1 trader x=5 y=5 z=5 tag=forge_a\n"       // 3: forge_a again: replaces line 1
        "vendor 2 smith x=1 y=2 z=3 tag=forge_a\n"
        "vendor 1 smith x=1 y=2 z=3\n"                    // 5: untagged: not the same as a tagged one
        "vendor 1 smith tag=Bad-Tag\n");                  // 6: a bad tag: none kept
    Check("tag: read and kept", g.vendors.size() == 5 && g.vendors[0].tag == "forge_a" && g.vendors[1].tag == "forge_b");
    Check("tag: the same tag is the same vendor", g.vendors.size() == 5 && g.vendors[0].role == Role::Trader &&
                                                      g.vendors[0].x == 5.0f && Has(g, Trouble::Duplicate, 3));
    Check("tag: per village", g.vendors.size() == 5 && g.vendors[2].village == 2 && g.vendors[2].tag == "forge_a");
    Check("tag: untagged beside tagged", g.vendors.size() == 5 && g.vendors[3].tag.empty() && g.vendors[3].line == 5);
    Check("tag: a bad tag", g.vendors.size() == 5 && g.vendors[4].tag.empty() && Has(g, Trouble::BadValue, 6));
    Check("tag: one duplicate", g.Count(Trouble::Duplicate) == 1);

    // Several vendors, tagged and not, round trip in their order.
    const Table back = Parse(Write(t) + Write(g));
    Check("several: round trip", back.vendors.size() == t.vendors.size() + g.vendors.size() - 1);
    const Table again = Parse(Write(back));
    Check("several: round trip, same design and text", SameDesign(back, again) && Write(again) == Write(back) &&
                                                           again.problems.empty());
    Check("several: the tag written", Write(g).find("tag=forge_b") != std::string::npos);
}

void TestDefaults() {
    const Table none;
    const eco::Tuning tune;
    // No line: the economy's own pick, exactly, for many ids in every region.
    for (uint64_t i = 1; i < 400; ++i) {
        const uint64_t id = eco::Mix(i);
        for (int r = 0; r < tsv::kilevel::kRegions; ++r) {
            const Region reg = static_cast<Region>(r);
            const Design d = DesignOf(none, id, reg);
            const eco::VillagePlan p = PlanOf(none, id, reg);
            const eco::VillagePlan e = eco::DefaultPlan(id, reg);
            Check("defaults: the hash", d.trade == eco::TradeOf(id, reg) && p.trade == e.trade);
            Check("defaults: the tuning's cap, on, no roles, not from the file",
                  d.capHours == tune.capHours && p.capHours == e.capHours && d.on && p.on == e.on && d.roles == 0 &&
                      !d.fromFile && d.region == reg);
        }
    }
    // A tuning with another cap.
    eco::Tuning six;
    six.capHours = 6;
    Check("defaults: a tuned cap", PlanOf(none, kAzamo, Region::Izuhara, six).capHours == 6);
    // A line with only some fields: the rest are the defaults; a region moves the default trade.
    const Table t = Parse("0x9988E08C5C2AC3FC Azamo kamiagata smith\n");
    const Design d = DesignOf(t, kAzamo, Region::Izuhara);
    Check("defaults: the region from the file", d.fromFile && d.region == Region::Kamiagata && d.name == "Azamo");
    Check("defaults: the hash in the file's region", d.trade == eco::TradeOf(kAzamo, Region::Kamiagata));
    Check("defaults: roles from the file", d.roles == RoleBit(Role::Smith));
    Check("defaults: cap and on", d.capHours == tune.capHours && d.on);
    const Table full = Parse("0x9988E08C5C2AC3FC Azamo toyotama mint 9h off\n");
    const eco::VillagePlan p = PlanOf(full, kAzamo, Region::Izuhara);
    Check("plan: from the file", p.trade == Trade::Mint && p.capHours == 9 && !p.on);
    // Summarize against the villages the mod knows.
    const Summary s = Summarize(full, {kAzamo, kForge, 77});
    Check("summary: known villages", s.fromFile == 1 && s.fromDefaults == 2 && s.notKnown == 0);
    const Summary s2 = Summarize(full, {kForge});
    Check("summary: a line for a village not known", s2.fromFile == 0 && s2.fromDefaults == 1 && s2.notKnown == 1);
    const std::string line = SummaryLine(Parse("1 rice\n2 mint\nvendor 1 smith\nAzamo\n3 0h\n"));
    Check("summary line", line.find("3 villages and 1 vendor from the file (1 line unreadable, 1 value fell back") == 0 &&
                              line.find("built-in defaults") != std::string::npos);
}

void TestEconomyReadsThePlan() {
    using tsv::territory::Phase;
    const eco::Tuning tune;
    const uint64_t h = eco::kHourMs;
    // The default plan: exactly the old calls.
    const eco::VillagePlan def = eco::DefaultPlan(kAzamo, Region::Izuhara);
    for (uint64_t ms : {0ull, 1000ull, h, 5 * h}) {
        const eco::Accrual a = eco::Accrue(0, ms, Phase::Restored, 1, def);
        const eco::Accrual b = eco::Accrue(0, ms, Phase::Restored, 1);
        Check("economy: the default plan accrues as before", a.stockMs == b.stockMs && a.full == b.full && a.addedMs == b.addedMs);
    }
    Check("economy: the default plan's time to full", eco::MsToFull(0, Phase::Freed, 0, def) == eco::MsToFull(0, Phase::Freed, 0));
    // The plan's cap.
    eco::VillagePlan six = def;
    six.capHours = 6;
    const eco::Accrual capped = eco::Accrue(0, 100 * h, Phase::Restored, 0, six);
    Check("economy: the plan's cap", capped.full && capped.stockMs == 6 * h);
    Check("economy: the plan's cap, time to full", eco::MsToFull(0, Phase::Restored, 0, six) == 6 * h);
    // The plan's trade.
    eco::VillagePlan mint = def;
    mint.trade = Trade::Mint;
    const eco::Cost w = eco::Waiting(h, mint, 0.0f);
    Check("economy: the plan's trade", w[tsv::gear::Material::Gold] == 1 && w[tsv::gear::Material::Silver] == 5);
    uint64_t stock = h;
    const eco::Payout pay = eco::Collect(&stock, Phase::Restored, mint, 0.0f, 10.0f);
    Check("economy: collect by the plan", pay.Paid() && pay.items[tsv::gear::Material::Gold] == 1 && stock == 0);
    // Off: no production, no Collect, the stock kept.
    eco::VillagePlan off = def;
    off.on = false;
    const eco::Accrual none = eco::Accrue(2 * h, 5 * h, Phase::Thriving, 2, off);
    Check("economy: off makes nothing, keeps its stock", none.stockMs == 2 * h && none.addedMs == 0 && !none.full);
    Check("economy: off, no time to full", eco::MsToFull(0, Phase::Thriving, 0, off) == 0);
    stock = 2 * h;
    const eco::Payout refused = eco::Collect(&stock, Phase::Restored, off, 0.0f, 10.0f);
    Check("economy: off refuses Collect", !refused.Paid() && stock == 2 * h &&
                                              std::strcmp(refused.refused, "this village trades nothing now") == 0);
    Check("economy: off, Collect with no stock", !eco::Collect(nullptr, Phase::Restored, off, 0.0f, 10.0f).Paid());
    stock = h;
    const eco::Payout raid = eco::RaidHeld(&stock, off, 0.0f);
    Check("economy: a raid held pays an off village", raid.Paid() && stock == 0 && !raid.items.Empty());
    Check("economy: on, the refusals as before", eco::CollectRefusal(Phase::Retaken, h, def, 10.0f) ==
                                                     eco::CollectRefusal(Phase::Retaken, h, def.trade, 10.0f));
    // Through the table.
    const Table t = Parse("0x9988E08C5C2AC3FC Azamo mint 1h\n");
    const eco::Accrual a = eco::Accrue(0, 10 * h, Phase::Restored, 0, PlanOf(t, kAzamo, Region::Izuhara, tune));
    Check("economy: the table's cap", a.full && a.stockMs == h);
}

void TestRoundTrip() {
    const std::string text =
        "# villages.txt\n"
        "0x9988E08C5C2AC3FC    Azamo               izuhara    rice     headman,recruiter,smith 3h   on\n"
        "0x0123456789ABCDEF    Komatsu Forge       toyotama   forge    trader    12h  off\n"
        "1 \"the old mill\" none\n"
        "2 -\n"
        "3 \xC5\x8Cmi Bay silk\n"
        "4 \"  spaced  \" kamiagata\n"
        "5 \"A #hash\" mint\n"
        "6 Six rce 0h\n"
        "vendor 0x9988E08C5C2AC3FC smith x=1234.5 y=-8765 z=12.345678 yaw=90 look=smith on\n"
        "vendor 0x9988E08C5C2AC3FC trader yaw=-45\n"
        "vendor 1 headman x=0.1 y=-0 z=99999.99 look=elder off\n"
        "vendor 2 recruiter\n";
    const Table a = Parse(text);
    const std::string written = Write(a, "# villages.txt (written)\n");
    const Table b = Parse(written);
    Check("round trip: same design", SameDesign(a, b));
    Check("round trip: the written text reads clean", b.problems.empty());
    Check("round trip: a second write is the same text", Write(b, "# villages.txt (written)\n") == written);
    Check("round trip: the header kept", written.rfind("# villages.txt (written)\n", 0) == 0);
    Check("round trip: written ids", written.find("0x9988E08C5C2AC3FC  Azamo") != std::string::npos);
    Check("round trip: a quoted name", written.find("\"the old mill\"") != std::string::npos &&
                                           written.find("\"A #hash\"") != std::string::npos);
    Check("round trip: a bare non-ASCII name", written.find("\xC5\x8Cmi Bay") != std::string::npos &&
                                                   written.find("\"\xC5\x8Cmi") == std::string::npos);
    Check("round trip: vendor text",
          written.find("vendor  0x9988E08C5C2AC3FC  smith     x=1234.5 y=-8765 z=12.345678 yaw=90 look=smith on") !=
              std::string::npos);
    Check("round trip: wrapped yaw", written.find("yaw=315") != std::string::npos);
    // A name with a quote in it loses the quote, and then reads back the same.
    Village q;
    q.id = 9;
    q.name = "Say \"hi\"";
    Table one;
    one.villages.push_back(q);
    const Table qb = Parse(Write(one));
    Check("round trip: a quote in a name is taken out", qb.villages.size() == 1 && qb.villages[0].name == "Say hi");
    // Every trade, region, roles set, cap and on/off.
    Table all;
    for (int i = 0; i < eco::kTradeCount; ++i) {
        Village v;
        v.id = 100 + i;
        v.name = "Place";
        v.hasRegion = true;
        v.region = static_cast<Region>(i % tsv::kilevel::kRegions);
        v.hasTrade = true;
        v.trade = static_cast<Trade>(i);
        v.hasRoles = true;
        v.roles = static_cast<uint8_t>(i & kAllRoles);
        v.hasCap = true;
        v.capHours = 1 + i * 5;
        v.hasOn = true;
        v.on = (i & 1) != 0;
        all.villages.push_back(v);
    }
    for (int i = 0; i < kRoleCount; ++i) {
        Vendor v;
        v.village = 100;
        v.role = static_cast<Role>(i);
        v.hasSpot = true;
        v.x = -1000.25f * static_cast<float>(i);
        v.y = 3.3f;
        v.z = 1e6f;
        v.hasYaw = true;
        v.yaw = 359.5f;
        v.look = "look_" + std::to_string(i);
        v.hasOn = true;
        v.on = i != 2;
        all.vendors.push_back(v);
    }
    const Table allBack = Parse(Write(all));
    Check("round trip: every field", SameDesign(all, allBack) && allBack.problems.empty());
}

void TestShipped() {
    const char* text = nullptr;
    for (const tsv::shipped::Default& d : tsv::shipped::All()) {
        if (std::wcscmp(d.file, L"villages.txt") == 0) text = d.text;
    }
    Check("shipped: villages.txt is written once by the mod", text != nullptr);
    if (!text) return;
    const Table t = Parse(text);
    Check("shipped: no village picked yet (the owner picks in the editor)", t.villages.empty() && t.vendors.empty());
    Check("shipped: reads clean", t.problems.empty());
    // Its example lines, without their `# `, are lines the reader takes.
    std::string examples;
    for (const char* l : {"0x0123456789ABCDEF  Example  izuhara  rice  headman,recruiter,smith  3h  on",
                          "vendor  0x0123456789ABCDEF  smith  x=0 y=0 z=0 yaw=90 look=smith tag=smith_1  on"}) {
        Check("shipped: its examples are in it", std::strstr(text, l) != nullptr);
        examples += std::string(l) + "\n";
    }
    const Table e = Parse(examples);
    Check("shipped: its examples read", e.villages.size() == 1 && e.vendors.size() == 1 && e.problems.empty() &&
                                            e.villages[0].name == "Example" && e.vendors[0].hasSpot);
}

}  // namespace

int main() {
    TestWords();
    TestVillageLine();
    TestVillageFallbacks();
    TestVendorLines();
    TestDuplicates();
    TestDefaults();
    TestEconomyReadsThePlan();
    TestRoundTrip();
    TestShipped();
    std::printf("villages_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
