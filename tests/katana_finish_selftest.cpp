// Offline checks for the two-hand finishers (src/game/KatanaFinish.h): the catalogue's keys are its
// names' hashes, the varied choice, where and how the strike met him, the two-hand rule, the right
// trigger's keeping and finishers.txt's words.
//
//   build\bin\katana_finish_selftest.exe

#include <cmath>
#include <cstdio>
#include <set>

#include "game/Backstab.h"
#include "game/DirectAsk.h"
#include "game/KatanaFinish.h"

using namespace tsv::katanafinish;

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

// The samurai at the origin looking along +x, the enemy 150 cm ahead facing him; the player's right is -y.
Met Standing() {
    Met m;
    const float zero[3] = {0, 0, 0}, feet[3] = {150, 0, 0}, neck[3] = {150, 0, 150}, front[3] = {-1, 0, 0};
    for (int i = 0; i < 3; ++i) {
        m.jin[i] = zero[i];
        m.feet[i] = feet[i];
        m.neck[i] = neck[i];
        m.forward[i] = front[i];
    }
    m.neckKnown = true;
    return m;
}
Strike At(Met m, float x, float y, float z, float mx, float my, float mz, bool thrust = false) {
    m.at[0] = x, m.at[1] = y, m.at[2] = z;
    m.move[0] = mx, m.move[1] = my, m.move[2] = mz;
    m.thrust = thrust;
    return Read(Settings{}, m);
}

Input Good() {
    Input i;
    i.twoHands = true;
    i.trigger = true;
    return i;
}
Act ActOf(const Input& i, Why* why = nullptr, const Settings& s = {}) {
    Why w = Why::Yes;
    const Act a = Judge(s, i, &w);
    if (why) *why = w;
    return a;
}

void Catalogue() {
    std::set<uint64_t> keys;
    int katana = 0, tanto = 0;
    for (const Kill& k : kKills) {
        Check(k.name, KeyOf(k.name) == k.key);
        Check("one entry a key", keys.insert(k.key).second);
        Check("a thing the mod can ask", k.thing == kKatana || k.thing == kHiddenTanto);
        Check("a blade", k.with != 0 && k.evidence && *k.evidence);
        if (k.thing == kKatana) Check("the katana's moves show the katana", k.with == kWithKatana);
        if (k.needs != Needs::None) continue;
        if (k.with & kWithKatana) ++katana;
        if (k.with & kWithTanto) ++tanto;
    }
    Check("many kills for the katana", katana >= 25);
    Check("several for the tanto", tanto >= 5);
    Check("the beheading", Find(kBehead) && Find(kBehead)->head && Find(kBehead)->needs == Needs::None);
    Check("its long form's parts are known", Find(kBeheadIntro) && Find(kBeheadFinish));
    Check("fear_turn", KeyOf("fear_turn") == kBeheadTurn);
    Check("the keys the mod already asks",
          KeyOf("dfg_light") == 0x0F2E52D49C0F3A98ull && KeyOf("dfa_light") == 0x0F2E4D09AEDED8E2ull &&
              Find(tsv::directask::SpecOf(tsv::directask::XMove::Finisher).keys[0]) &&
              Find(tsv::directask::SpecOf(tsv::directask::XMove::DodgeDash).keys[0]));
}

void Variety() {
    Picker p(12345);
    Context c;
    uint64_t last = 0, before = 0;
    std::set<uint64_t> first;
    bool repeated = false, over = false, headOffered = false, sureLast = true, twice = false;
    for (int i = 0; i < 400; ++i) {
        const Order o = p.Next(c, Blade::Katana);
        over = over || o.count != kMostAsk;
        std::set<uint64_t> seen;
        for (int k = 0; k < o.count; ++k) {
            headOffered = headOffered || o.kill[k]->head;
            twice = twice || !seen.insert(o.kill[k]->key).second;
        }
        sureLast = sureLast && o.kill[o.count - 1]->reserve;
        const uint64_t key = o.kill[0]->key;
        repeated = repeated || key == last || key == before;
        first.insert(key);
        before = last;
        last = key;
        p.Answered(key, true);
        p.Ended(key, true);
    }
    Check("the last two are never the next", !repeated);
    Check("a list is full", !over);
    Check("no kill twice in a list", !twice);
    Check("no beheading on the body", !headOffered);
    Check("the sure one closes the list", sureLast);
    Check("nearly every kill comes round", first.size() >= 25);

    c.head = true;
    bool always = true;
    for (int i = 0; i < 20; ++i) {
        const Order o = p.Next(c, Blade::Katana);
        always = always && o.kill[0]->key == kBehead;
        p.Answered(kBehead, true);
        p.Ended(kBehead, true);
    }
    Check("on the head always the beheading", always);

    // The perfect counters: anything, the beheading among them, both blades.
    Context counter;
    counter.mayBehead = true;
    std::set<uint64_t> tanto, katana;
    for (int i = 0; i < 300; ++i) {
        const Order t = p.Next(counter, Blade::Tanto), k = p.Next(counter, Blade::Katana);
        p.Answered(t.kill[0]->key, true);
        tanto.insert(t.kill[0]->key);
        katana.insert(k.kill[0]->key);
        for (int j = 0; j < t.count; ++j) {
            Check("the tanto is never shown a katana", t.kill[j]->thing == kHiddenTanto && (t.kill[j]->with & kWithTanto));
        }
    }
    Check("the counters behead at times", tanto.count(kBehead) && katana.count(kBehead));
    Check("the stomach stab is the tanto's", tanto.count(0x0F2E52D49C0F3A98ull) == 1);
    Check("the tanto's counters vary", tanto.size() >= 4);
}

void Suits() {
    Picker p(99);
    Context c;
    c.stroke = kThrust;
    bool fits = true;
    for (int i = 0; i < 60; ++i) {
        const Order o = p.Next(c, Blade::Katana);
        fits = fits && (o.kill[0]->fits & kThrust);
        p.Answered(o.kill[0]->key, true);
    }
    Check("a thrust gets a thrust first", fits);
    c.stroke = kFromLeft;
    Check("a cut from the left gets one that suits it", (p.Next(c, Blade::Katana).kill[0]->fits & kFromLeft) != 0);

    c = Context{};
    c.behind = true;
    bool front = false;
    const Order o = p.Next(c, Blade::Katana);
    for (int i = 0; i < o.count; ++i) front = front || o.kill[i]->side == Side::Front;
    Check("from behind, none made for the front", o.count > 0 && !front);

    c = Context{};
    Check("no brute's kill on others", !Eligible(*Find(0x0F2E52D4830016D5ull), c, Blade::Tanto));
    c.brute = true;
    Check("a brute's own first", p.Next(c, Blade::Tanto).kill[0]->needs == Needs::Brute);
    Check("a downed man's is never asked", !Eligible(*Find(0x7C81438F87D68CB5ull), c, Blade::Tanto));

    // What the game keeps refusing goes behind the rest; so does what never lands.
    Picker q(7);
    Context h;
    h.head = true;
    for (int i = 0; i < 3; ++i) q.Answered(kBehead, false);
    Check("three refusals and no yes: not first any more", q.Next(h, Blade::Katana).kill[0]->key != kBehead);
    Picker r(7);
    r.Answered(kBehead, true);
    r.Ended(kBehead, false);
    Check("one miss: still first", r.Next(h, Blade::Katana).kill[0]->key == kBehead);
    r.Ended(kBehead, false);
    Check("two misses and never landed: not first", r.Next(h, Blade::Katana).kill[0]->key != kBehead);
    r.Ended(kBehead, true);
    Check("it landed after all: first again", r.Next(h, Blade::Katana).kill[0]->key == kBehead);
    char tally[96];
    r.Tell(kBehead, tally, sizeof(tally));
    Check("the tally", std::string(tally) == "yes 1 no 0, landed 1 missed 2");
}

void Places() {
    const Met m = Standing();
    Check("the neck", At(m, 140, 5, 145, 0, 500, 0).head);
    Check("the head above it", At(m, 150, 0, 175, 0, 500, 0).head);
    Check("the chest is not", !At(m, 140, 0, 112, 0, 500, 0).head);
    Check("the hand over the head, far on the flat, is not", !At(m, 150, 60, 170, 0, 500, 0).head);
    Met noNeck = m;
    noNeck.neckKnown = false;
    Check("by height with no joint", At(noNeck, 140, 0, 160, 0, 500, 0).head && !At(noNeck, 140, 0, 130, 0, 500, 0).head);
    // The player's right is -y here: a blade moving to +y travels left, so it came from the right.
    Check("from the right", At(m, 140, 0, 110, 0, 500, 0).stroke == kFromRight);
    Check("from the left", At(m, 140, 0, 110, 0, -500, 0).stroke == kFromLeft);
    Check("down", At(m, 140, 0, 110, 100, 50, -500).stroke == kDown);
    Check("up", At(m, 140, 0, 110, 100, 50, 500).stroke == kUp);
    Check("a thrust is a thrust", At(m, 140, 0, 110, 500, 0, 0, true).stroke == kThrust);
    Check("the side met", At(m, 140, -20, 110, 0, 500, 0).side > 19.0f);
    Check("he faces the samurai", !At(m, 140, 0, 110, 0, 500, 0).behind);
    Met away = m;
    away.forward[0] = 1;
    Check("he looks away: behind him", At(away, 140, 0, 110, 0, 500, 0).behind);
    Settings s;
    s.head = false;
    Check("two_hand_head off", !ContextOf(s, At(m, 140, 5, 145, 0, 500, 0), false).head);
}

void Rule() {
    Why w = Why::Yes;
    Check("both hands and the trigger", ActOf(Good(), &w) == Act::AskGame && w == Why::Yes);
    Input i = Good();
    i.trigger = false;
    Check("no trigger: a plain cut, unsaid", ActOf(i, &w) == Act::None && w == Why::NoTrigger && !Asked(w));
    i = Good();
    i.twoHands = false;
    Check("one hand", ActOf(i, &w) == Act::None && w == Why::OneHand && !Asked(w));
    i = Good();
    i.tanto = true;
    Check("the tanto has its own", ActOf(i) == Act::None);
    i = Good();
    i.second = true;
    Check("the second hand's blade", ActOf(i) == Act::None);
    i = Good();
    i.pinched = true;
    Check("the pinch's trigger", ActOf(i) == Act::None);
    bool Input::*const refusals[] = {&Input::down, &Input::boss, &Input::riding, &Input::air, &Input::airDash,
                                     &Input::mushin, &Input::slowBeat, &Input::moving, &Input::guardUp};
    for (const auto r : refusals) {
        i = Good();
        i.*r = true;
        Check("refused and said", ActOf(i, &w) == Act::None && Asked(w));
    }
    i = Good();
    i.guardUp = i.guardBroken = true;
    Check("a broken guard is open", ActOf(i) == Act::AskGame);
    i.guardBroken = false;
    i.unaware = true;
    Check("an unaware one too", ActOf(i) == Act::AskGame);
    i = Good();
    i.tough = true;
    Check("an elite or a brute: no easy kill", ActOf(i, &w) == Act::None && w == Why::Tough && Asked(w));
    i.kills = true;
    Check("unless the strike kills by itself", ActOf(i) == Act::AskGame);
    i = Good();
    i.foreign = true;
    Check("a pole is not katana class", ActOf(i, &w) == Act::None && w == Why::NotKatanaClass);
    i.foreignSword = true;
    Check("a taken sword: the mod's own kill, never the game's move", ActOf(i) == Act::OwnKill);
    i.katanaOwned = false;
    Check("with no katana owned as well", ActOf(i) == Act::OwnKill);
    i = Good();
    i.katanaOwned = false;
    Check("no katana", ActOf(i, &w) == Act::None && w == Why::NoKatana);
    Settings off;
    off.on = false;
    Check("two_hand off", ActOf(Good(), &w, off) == Act::None && !Asked(w));

    Check("the trigger is kept before the strike", KeepsTrigger(Settings{}, Good()));
    i = Good();
    i.riding = true;
    Check("not in the saddle", !KeepsTrigger(Settings{}, i));
    i = Good();
    i.twoHands = false;
    Check("not with one hand", !KeepsTrigger(Settings{}, i));
    Check("not when off", !KeepsTrigger(off, Good()));
}

void Words() {
    Check("no words: the defaults", Parse("") == Settings{} && Settings{}.on && Settings{}.head && !Settings{}.full);
    const Settings s = Parse("two_hand off\r\ntwo_hand_head off # two_hand on\ntwo_hand_reach 45\nTWO_HAND_BEHEAD full\n");
    Check("every word", !s.on && !s.head && s.reach == 45.0f && s.full);
    Check("the last one stands", Parse("two_hand off two_hand on").on);
    Check("a reach out of range is left", Parse("two_hand_reach 500").reach == Settings{}.reach);
    Check("a lone on is no word of ours", Parse("on") == Settings{});
}

}  // namespace

// The air dash: the kills from above alone, the plunge one of them, and never the same twice running.
// The standoff strike the game takes and never lands (bouts 350 to 409: 0 of 4) is never asked, on any
// stroke; its name stays known for the log.
void TestNeverLands() {
    Picker p(4242);
    bool asked = false, other = false;
    for (int i = 0; i < 400; ++i) {
        Context c;
        c.stroke = static_cast<uint8_t>(i % 32);
        const Order o = p.Next(c, Blade::Katana);
        for (int k = 0; k < o.count; ++k) {
            asked = asked || o.kill[k]->key == kNeverLands;
            other = other || o.kill[k]->key == kNeverLands + 1;
        }
        if (o.count > 0) p.Answered(o.kill[0]->key, true);
    }
    Check("never lands: standoff_attack_1 is never asked", !asked);
    Check("never lands: the other standoff strikes still are", other);
    Check("never lands: its name is still known", std::strcmp(NameOf(kNeverLands), "standoff_attack_1") == 0);
}

void TestAir() {
    Context c;
    c.air = true;
    for (const Blade blade : {Blade::Katana, Blade::Tanto}) {
        Picker p(77);
        uint64_t was = 0;
        int plunges = 0;
        bool only = true, varied = true, some = true;
        for (int i = 0; i < 60; ++i) {
            const Order o = p.Next(c, blade);
            some = some && o.count >= 2;
            for (int k = 0; k < o.count; ++k) {
                only = only && (o.kill[k]->needs == Needs::Air || o.kill[k]->key == kPlunge) && !o.kill[k]->head &&
                       o.kill[k]->key != kPlungeHeavy;
            }
            varied = varied && o.kill[0]->key != was;
            was = o.kill[0]->key;
            plunges += was == kPlunge;
            p.Answered(was, true);
            p.Ended(was, true);
        }
        Check("air: at least two kills", some);
        Check("air: from above only, never a beheading, the brutes' not for others", only);
        Check("air: never the same twice running", varied);
        Check("air: the plunge is one of them, not the last resort", plunges >= 10 && plunges <= 30);
    }
    Check("air: a brute's own too", Eligible(*Find(kPlungeHeavy), [] { Context b; b.air = b.brute = true; return b; }(), Blade::Katana));
    Check("air: none of them on the ground", !Eligible(*Find(0xD1B0DD3115D22DD2ull), Context{}, Blade::Katana));
}

int main() {
    TestNeverLands();
    TestAir();
    Catalogue();
    Variety();
    Suits();
    Places();
    Rule();
    Words();
    std::printf("katana_finish_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
