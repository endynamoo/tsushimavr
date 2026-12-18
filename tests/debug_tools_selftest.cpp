// Offline checks for the debug probes' pure part (src/debug/DebugFormat.h): the miss marker's
// ring of blade images, its summary and verdict and the lines it picks, the enemy census's
// rows and counts, Jin's states, and the sync marks' folder watch.

#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "debug/DebugFormat.h"

using namespace tsv::debugtools;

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

bool Has(const std::string& text, const char* part) { return text.find(part) != std::string::npos; }

SwingSample Image(uint64_t ms, float tipSpeed, bool active, uint32_t swing, float tipX = 0.0f) {
    SwingSample s;
    s.ms = ms;
    s.tip[0] = tipX;
    s.tipSpeed = tipSpeed;
    s.active = active;
    s.swing = swing;
    return s;
}

void TestRing() {
    static SwingRing ring;
    ring.Clear();
    Check("ring: empty", ring.Count() == 0 && ring.Last() == nullptr);
    for (int i = 0; i < SwingRing::kSize + 10; ++i) {
        ring.Push(Image(1000 + static_cast<uint64_t>(i) * 10, static_cast<float>(i), false, 0));
    }
    Check("ring: full", ring.Count() == SwingRing::kSize);
    Check("ring: the newest last", ring.Last() && ring.Last()->ms == 1000 + (SwingRing::kSize + 9) * 10);
    static SwingSample out[SwingRing::kSize];
    const uint64_t newest = 1000 + (SwingRing::kSize + 9) * 10;
    const int n = ring.Window(newest - 100, newest, out, SwingRing::kSize);
    Check("ring: a window, both ends kept", n == 11);
    Check("ring: oldest first", n == 11 && out[0].ms == newest - 100 && out[10].ms == newest);
    Check("ring: the oldest went", ring.Window(0, 1000 + 9 * 10, out, SwingRing::kSize) == 0);
    Check("ring: at most `most`", ring.Window(0, newest, out, 5) == 5);
    ring.Last()->why = "no health";
    Check("ring: the last image can be added to", ring.Last()->why != nullptr);
}

void TestVerdicts() {
    // Nothing fed.
    MissSummary none = Summarize(nullptr, 0);
    Check("verdict: no images", Has(Verdict(none, 5000), "no swing images"));

    // A slow wave of the blade: no swing.
    std::vector<SwingSample> slow;
    for (int i = 0; i < 20; ++i) slow.push_back(Image(4000 + i * 11, 120.0f + i, false, 3));
    MissSummary m = Summarize(slow.data(), static_cast<int>(slow.size()));
    Check("summary: no swing", m.swings == 0 && m.images == 20 && m.fastest > 130.0f);
    Check("verdict: no swing started", Has(Verdict(m, 4300), "no swing started"));

    // A swing, rays, no enemy known.
    std::vector<SwingSample> fast;
    for (int i = 0; i < 20; ++i) {
        SwingSample s = Image(4000 + i * 11, 900.0f, i >= 5 && i < 15, 4);
        if (s.active) s.rays = 6;
        fast.push_back(s);
    }
    m = Summarize(fast.data(), static_cast<int>(fast.size()));
    Check("summary: one swing", m.swings == 1 && m.firstSwing == 4 && m.lastSwing == 4 && m.rayImages == 10);
    Check("verdict: no enemy known", Has(Verdict(m, 4300), "no enemy was known"));

    // An enemy 3 m away all along.
    for (SwingSample& s : fast) {
        s.nearestCm = 300.0f;
        s.nearest = 0xABC;
    }
    m = Summarize(fast.data(), static_cast<int>(fast.size()));
    Check("summary: the nearest", m.nearestCm == 300.0f && m.nearest == 0xABC);
    Check("verdict: never near", Has(Verdict(m, 4300), "never came near an enemy"));
    // Bouts 95 and 108: the nearest image came 50 ms after L3 (the window runs past it).
    {
        MissSummary after = m;
        after.nearestMs = 4350;
        const std::string v = Verdict(after, 4300);
        Check("verdict: an image after L3 is -0.05 s, not 18446744073709552",
              Has(v, "-0.05 s before L3") && !Has(v, "18446"));
        Check("verdict: seconds before, signed",
              SecondsBefore(4300, 3300) == 1.0 && SecondsBefore(4300, 4350) == -0.05);
    }

    // Near, fast, and the rays met nothing.
    fast[10].nearestCm = 40.0f;
    m = Summarize(fast.data(), static_cast<int>(fast.size()));
    Check("verdict: a ray miss", Has(Verdict(m, 4300), "rays met nothing") && m.nearestMs == fast[10].ms);

    // Near but slow.
    std::vector<SwingSample> weak = fast;
    for (SwingSample& s : weak) s.tipSpeed = 400.0f;
    m = Summarize(weak.data(), static_cast<int>(weak.size()));
    Check("verdict: too slow for a cut", Has(Verdict(m, 4300), "a cut needs"));

    // Refusals: the commonest is named.
    fast[8].why = "Jin guarded just now";
    fast[9].why = "only a flick";
    fast[11].why = "only a flick";
    m = Summarize(fast.data(), static_cast<int>(fast.size()));
    Check("summary: refusals counted", m.whyKinds == 2 && m.whyCounts[1] == 2);
    Check("verdict: refused, the commonest", Has(Verdict(m, 4300), "REFUSED: only a flick (2"));

    // A hit made.
    fast[12].hit = true;
    m = Summarize(fast.data(), static_cast<int>(fast.size()));
    Check("verdict: a hit was made", m.hits == 1 && Has(Verdict(m, 4300), "hit WAS made"));

    // Two swings counted apart.
    std::vector<SwingSample> two;
    for (int i = 0; i < 10; ++i) two.push_back(Image(100 + i * 10, 800.0f, true, i < 5 ? 7 : 8));
    m = Summarize(two.data(), static_cast<int>(two.size()));
    Check("summary: two swings", m.swings == 2 && m.firstSwing == 7 && m.lastSwing == 8);
}

void TestLines() {
    std::vector<SwingSample> images;
    for (int i = 0; i < 135; ++i) {  // 1.5 s at 90 a second
        SwingSample s = Image(1000 + static_cast<uint64_t>(i) * 11, 300.0f + i, i > 60 && i < 90, 5);
        s.nearestCm = 500.0f - i;
        images.push_back(s);
    }
    images[70].why = "no health";
    images[75].hit = true;
    const MissSummary m = Summarize(images.data(), static_cast<int>(images.size()));
    int picked[kMostMissLines];
    const int n = PickLines(images.data(), static_cast<int>(images.size()), m, picked, kMostMissLines);
    Check("lines: at most the most", n > 5 && n <= kMostMissLines);
    bool why = false, hit = false, start = false, fastest = false, ordered = true;
    for (int k = 0; k < n; ++k) {
        why = why || picked[k] == 70;
        hit = hit || picked[k] == 75;
        start = start || picked[k] == 61;
        fastest = fastest || images[picked[k]].ms == m.fastestMs;
        if (k) ordered = ordered && picked[k] > picked[k - 1];
    }
    Check("lines: the refusal", why);
    Check("lines: the hit", hit);
    Check("lines: the swing's start", start);
    Check("lines: the fastest", fastest);
    Check("lines: in order", ordered);
    int few[3];
    Check("lines: a small limit", PickLines(images.data(), static_cast<int>(images.size()), m, few, 3) == 3);
}

void TestCensus() {
    Person a;
    a.who = 0x4E12A3456;
    a.className = "Spearman";
    a.archetype = 2;  // Spearman (AnimalKind.h)
    a.health = 120.0f;
    a.maxHealth = 120.0f;
    a.block = 50.0f;
    a.life = 0;
    a.move = 5;
    a.pair = -1;
    a.role = 0;
    a.order = 4;
    a.meters = 2.24f;
    a.incoming = true;
    Person b = a;
    b.who = 0x4E12B0000;
    b.className = "Archer";
    b.archetype = 3;  // Archer
    b.role = 3;
    b.order = 0;
    b.meters = 12.0f;
    b.incoming = false;
    Person c = a;
    c.who = 0x4E12C0000;
    c.life = 2;
    c.health = 0.0f;
    c.order = 1;
    c.pair = 2;
    c.pairWithJin = true;
    c.meters = 1.0f;
    Person dead = a;
    dead.who = 0x4E12D0000;
    dead.life = 3;
    const Person people[] = {a, b, c, dead};
    const CensusCount n = Count(people, 4);
    Check("census: the dead are not counted", n.people == 3);
    Check("census: attacking", n.attacking == 1);
    Check("census: archers", n.archers == 1);
    Check("census: archers by kind (EnemyAI.h)", n.bows == 1);
    Check("census: near", n.near4 == 2 && n.nearest == 1.0f);
    Check("census: pairs with Jin", n.pairs == 1);
    Check("census: downed", n.downed == 1);
    Check("census: incoming", n.incoming == 2);
    const std::string text = CountText(n);
    Check("census: the count line", Has(text, "3 enemies") && Has(text, "attacking 1") &&
                                        Has(text, "archers 1 shooting of 1"));
    const std::string row = Row(a);
    Check("census: a row", Has(row, "Spearman") && Has(row, "order 4") && Has(row, "ATTACKING") &&
                               Has(row, "INCOMING") && Has(row, "2.0 m"));
    Check("census: the short address", Has(row, "2A3456 "));
    Person moved = a;
    moved.meters = 2.1f;
    Check("census: a small step is the same row", Row(moved) == row);
    moved.meters = 2.9f;
    Check("census: a bigger one is not", Row(moved) != row);
    Check("census: a pair with Jin shows", Has(Row(c), "WITH JIN"));
    Check("census: the row names the kind", Has(Row(b), "Archer [archer]") && Has(row, "[melee]"));
}

void TestJin() {
    JinState a;
    a.move = -1;
    a.pair = -1;
    a.life = 0;
    a.health = 200.0f;
    a.maxHealth = 200.0f;
    JinState b = a;
    b.health = 150.0f;
    b.action = 99;
    b.speed = 300.0f;
    b.target = 0x1234;
    Check("jin: health, action, speed and target are not a new state", SameState(a, b));
    b.heldBy = 0x4E12A3456;
    b.heldPair = 2;
    Check("jin: held by a pair is", !SameState(a, b));
    const std::string text = JinText(b, "Shieldman");
    Check("jin: the line says who holds him", Has(text, "HELD") && Has(text, "Shieldman"));
    JinState riding = a;
    riding.mount = 0x777;
    Check("jin: on the horse is a new state", !SameState(a, riding) && Has(JinText(riding, nullptr), "ON THE HORSE"));
    riding.mount = 0x778;
    JinState other = a;
    other.mount = 0x777;
    Check("jin: another horse is not", SameState(riding, other));
}

void TestMarks() {
    const std::vector<std::wstring> was = {L"hit_log.txt", L"real_hits.txt", L"sparks.txt"};
    const std::vector<std::wstring> now = {L"hit_log.txt", L"miss_mark.txt", L"sparks.txt", L"wave_trace.txt"};
    std::vector<std::wstring> came, went;
    Diff(was, now, &came, &went);
    Check("marks: came", came.size() == 2 && came[0] == L"miss_mark.txt" && came[1] == L"wave_trace.txt");
    Check("marks: went", went.size() == 1 && went[0] == L"real_hits.txt");
    came.clear();
    went.clear();
    Diff({}, {}, &came, &went);
    Check("marks: nothing", came.empty() && went.empty());
    Diff({L"a.txt"}, {}, &came, &went);
    Check("marks: all gone", came.empty() && went.size() == 1);
    Check("marks: a switch", WatchedName(L"hit_log.txt") && WatchedName(L"hw.trigger") &&
                                 WatchedName(L"real_hits.txt.off") && WatchedName(L"hw.stop"));
    Check("marks: not the mod's own files", !WatchedName(L"tsushimavr_progress.txt") &&
                                                !WatchedName(L"tsushimavr.log") &&
                                                !WatchedName(L"enemy_scan_1234.txt") &&
                                                !WatchedName(L"GhostOfTsushima.exe") && !WatchedName(L".txt"));
}

}  // namespace

int main() {
    TestRing();
    TestVerdicts();
    TestLines();
    TestCensus();
    TestJin();
    TestMarks();
    std::printf("debug tools: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
