// Offline checks for Ghost Host (src/game/GhostHost.h): its switch file's words, the ghost's
// anchor in front of each enemy, the echo hit's amount, when a swing echoes (once, at its end),
// the cast's Resolve check, the drain, and its end.

#include <cmath>
#include <cstdio>
#include <string>

#include "game/GhostHost.h"

namespace gh = tsv::ghosthost;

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

bool Near(float a, float b, float tolerance = 0.01f) { return std::fabs(a - b) <= tolerance; }

void TestParse() {
    const gh::Config none = gh::Parse(false, "");
    Check("parse: on with no file", none.on && !none.dry && !none.resolveProbe);
    Check("parse: defaults", Near(none.echo, 0.6f) && Near(none.time, 0.0f) && Near(none.range, 15.0f) &&
                                 none.most == 6 && Near(none.cost, 1.0f) && Near(none.perHit, 0.10f) &&
                                 Near(none.perTaken, 0.25f) && Near(none.anchor, 130.0f) &&
                                 Near(none.strike, 4.0f) && Near(none.smoke, 4.0f));
    const gh::Config ss = gh::Parse(true, "strike 2.5\nsmoke 0\n");
    Check("parse: strike and smoke", Near(ss.strike, 2.5f) && Near(ss.smoke, 0.0f) && ss.badLines == 0);
    Check("parse: strike 0 (only Jin's swings)", Near(gh::Parse(true, "strike 0\n").strike, 0.0f));
    Check("parse: strike out of range refused", gh::Parse(true, "strike 99\nsmoke -1\n").badLines == 2);
    Check("parse: off", !gh::Parse(true, "off\n").on);
    const gh::Config c = gh::Parse(true,
                                   "dry   # P2\r\n"
                                   "resolve probe\n"
                                   "echo 0.8\n"
                                   "time 30\n"
                                   "range 10\n"
                                   "most 4\n"
                                   "cost 0.5\n"
                                   "per hit 0.2\n"
                                   "per taken 0.3\n"
                                   "speed 900\n"
                                   "anchor 150\n");
    Check("parse: words", c.on && c.dry && c.resolveProbe && Near(c.echo, 0.8f) && Near(c.time, 30.0f) &&
                              Near(c.range, 10.0f) && c.most == 4 && Near(c.cost, 0.5f) &&
                              Near(c.perHit, 0.2f) && Near(c.perTaken, 0.3f) && Near(c.speed, 900.0f) &&
                              Near(c.anchor, 150.0f) && c.badLines == 0);
    const gh::Config bad = gh::Parse(true, "most 2.5\nmost 99\necho -1\nwobble\nper nothing 1\n");
    Check("parse: bad lines counted, defaults kept", bad.badLines == 5 && bad.most == 6 && Near(bad.echo, 0.6f));
}

void TestAnchor() {
    const float jin[2] = {0.0f, 0.0f};
    const float foe[2] = {500.0f, 0.0f};
    float a[2];
    Check("anchor: 1.3 m in front of him, toward Jin", gh::Anchor(jin, foe, 130.0f, a) &&
                                                          Near(a[0], 370.0f) && Near(a[1], 0.0f));
    const float near[2] = {120.0f, 0.0f};
    Check("anchor: Jin nearer: half way", gh::Anchor(jin, near, 130.0f, a) && Near(a[0], 60.0f));
    const float close[2] = {50.0f, 0.0f};
    Check("anchor: very near: 40 cm at least, never past Jin",
          gh::Anchor(jin, close, 130.0f, a) && a[0] >= 0.0f && a[0] <= 50.0f);
    Check("anchor: at one place, none", !gh::Anchor(jin, jin, 130.0f, a));
}

void TestAmount() {
    Check("amount: 0.6 of a katana's 25", Near(gh::EchoAmount(25.0f, 0.6f), 15.0f));
    Check("amount: the weapon's not read: a katana's", Near(gh::EchoAmount(NAN, 0.6f), 15.0f));
    Check("amount: echo 0", gh::EchoAmount(30.0f, 0.0f) == 0.0f);
}

void TestEcho() {
    gh::EchoTimer t;
    uint64_t now = 1000;
    Check("echo: no swing", t.Update(0, false, false, now) == 0);
    // Swing 1: active, too slow, then qualified, then it stops: echoed once at the stop.
    Check("echo: slow is nothing", t.Update(1, true, false, now += 10) == 0);
    Check("echo: qualified, not yet", t.Update(1, true, true, now += 10) == 0);
    Check("echo: still swinging", t.Update(1, true, true, now += 100) == 0);
    Check("echo: it stops: swing 1", t.Update(1, false, false, now += 10) == 1);
    Check("echo: once", t.Update(1, false, false, now += 10) == 0 && t.Update(1, true, true, now += 10) == 0);
    // Swing 2: qualified, and swing 3 starts before 2 stops: 2 echoes then.
    t.Update(2, true, true, now += 10);
    Check("echo: the next swing starts: the last echoes", t.Update(3, true, false, now += 10) == 2);
    // Swing 3: qualified and held on: echoed after the wait.
    t.Update(3, true, true, now += 10);
    Check("echo: held on, not before the wait", t.Update(3, true, true, now += 300) == 0);
    Check("echo: after it", t.Update(3, true, true, now += 60) == 3);
    Check("echo: and not again at its end", t.Update(3, false, false, now += 10) == 0);
    // Swing 4: never qualified: nothing.
    t.Update(4, true, false, now += 10);
    Check("echo: a flick is nothing", t.Update(4, false, false, now += 10) == 0 && t.Update(5, true, false, now += 10) == 0);
    // Skip: the spell began in swing 6.
    t.Skip(6);
    Check("echo: a skipped swing is nothing", t.Update(6, true, true, now += 10) == 0 &&
                                                 t.Update(6, false, false, now += 500) == 0);
    t.Update(7, true, true, now += 10);
    Check("echo: the next is", t.Update(7, false, false, now += 10) == 7);
}

void TestRules() {
    gh::Config c;
    Check("cast: enough Resolve", gh::MayCast(c, true, 1.0f, false));
    Check("cast: not enough", !gh::MayCast(c, true, 0.9f, false));
    Check("cast: not known: allowed", gh::MayCast(c, false, 0.0f, false));
    Check("cast: free", gh::MayCast(c, true, 0.0f, true));
    gh::Config dry = c;
    dry.dry = true;
    Check("cast: dry never needs it", gh::MayCast(dry, true, 0.0f, false));
    gh::Config off = c;
    off.on = false;
    Check("cast: off, never", !gh::MayCast(off, true, 3.0f, false));
    Check("drain: 4 hits and 1 taken", Near(gh::Drain(c, 4, 1), 0.65f));
    gh::World w;
    w.resolveKnown = true;
    w.resolve = 2.0f;
    w.foes = 3;
    Check("end: none", gh::EndNow(c, w, 1000) == gh::End::None);
    Check("end: no time limit by default (a toggle)",
          gh::EndNow(c, w, 30000) == gh::End::None && gh::EndNow(c, w, 3600000) == gh::End::None);
    gh::Config timed = c;
    timed.time = 30.0f;
    Check("end: a time the player set", gh::EndNow(timed, w, 29999) == gh::End::None &&
                                            gh::EndNow(timed, w, 30000) == gh::End::Time);
    Check("parse: time 0 is forever, time 45 a limit",
          Near(gh::Parse(true, "time 0\n").time, 0.0f) && Near(gh::Parse(true, "time 45\n").time, 45.0f) &&
              gh::Parse(true, "time -1\n").badLines == 1);
    Check("end: the toggle's name", std::string(gh::EndName(gh::End::Toggled)) == "turned off by its sign");
    gh::World menu = w;
    menu.menu = true;
    gh::World scene = w;
    scene.cutscene = true;
    Check("end: a menu, a cutscene", gh::EndNow(c, menu, 10) == gh::End::Menu &&
                                         gh::EndNow(c, scene, 10) == gh::End::Cutscene);
    gh::World spent = w;
    spent.resolve = 0.0f;
    Check("end: Resolve spent", gh::EndNow(c, spent, 1000) == gh::End::Resolve);
    spent.free = true;
    Check("end: free Resolve never ends it", gh::EndNow(c, spent, 1000) == gh::End::None);
    gh::World down = w;
    down.down = true;
    Check("end: down", gh::EndNow(c, down, 10) == gh::End::Down);
    gh::World riding = w;
    riding.riding = true;
    Check("end: riding", gh::EndNow(c, riding, 10) == gh::End::Riding);
    gh::World none = w;
    none.foes = 0;
    Check("end: no foes is no end (it waits for the next)", gh::EndNow(c, none, 500) == gh::End::None &&
                                                               gh::EndNow(c, none, 60000) == gh::End::None);
    Check("end: off", gh::EndNow(off, w, 10) == gh::End::Off);
}

void TestDonors() {
    gh::Donor mongol;
    mongol.fighter = mongol.maySpawn = mongol.alive = true;
    mongol.sameAsFoe = true;
    mongol.meters = 5.0f;
    gh::Donor samurai = mongol;
    samurai.sameAsFoe = false;
    samurai.japanese = samurai.ally = true;
    samurai.meters = 60.0f;
    gh::Donor ronin = samurai;
    ronin.ally = false;
    ronin.meters = 2.0f;
    gh::Donor villager = samurai;
    villager.fighter = false;
    gh::Donor refused = samurai;
    refused.maySpawn = false;
    Check("donor: no fighter, none", gh::DonorScore(villager) < 0.0f);
    Check("donor: not spawnable, none", gh::DonorScore(refused) < 0.0f);
    Check("donor: an ally first, though farther", gh::DonorScore(samurai) > gh::DonorScore(ronin));
    Check("donor: Japanese before the enemy's own roster", gh::DonorScore(ronin) > gh::DonorScore(mongol));
    Check("donor: the enemy's own roster is still one", gh::DonorScore(mongol) >= 0.0f);
    const gh::Donor all[] = {villager, mongol, ronin, samurai, refused};
    Check("donor: best", gh::BestDonor(all, 5) == 3);
    const gh::Donor none[] = {villager, refused};
    Check("donor: none", gh::BestDonor(none, 2) == -1 && gh::BestDonor(all, 0) == -1);
    gh::Donor nearer = samurai;
    nearer.meters = 10.0f;
    const gh::Donor two[] = {samurai, nearer};
    Check("donor: the nearer of two allies", gh::BestDonor(two, 2) == 1);
}

void TestAttackKeys() {
    gh::AttackKeys k;
    Check("keys: none", k.Pick(3, 0) == 0 && k.Total() == 0);
    k.Note(3, 0xA, 100);
    k.Note(3, 0xB, 200);
    k.Note(3, 0xB, 300);
    k.Note(5, 0xC, 300);
    Check("keys: by archetype", k.Count(3) == 2 && k.Count(5) == 1 && k.Total() == 3);
    Check("keys: most seen first", k.Pick(3, 0) == 0xB && k.Pick(3, 1) == 0xA && k.Pick(3, 2) == 0xB);
    Check("keys: other archetype", k.Pick(5, 7) == 0xC && k.Pick(9, 0) == 0);
    k.Note(-1, 0xD, 400);
    k.Note(3, 0, 400);
    Check("keys: nonsense not kept", k.Total() == 3);
    for (uint64_t key = 0x10; key < 0x18; ++key) k.Note(3, key, 500 + key);
    Check("keys: at most four an archetype", k.Count(3) == gh::AttackKeys::kPerArchetype && k.Count(5) == 1);
    for (int a = 10; a < 50; ++a) k.Note(a, 0x100 + a, 1000 + a);
    Check("keys: the table stays full, not over", k.Total() == gh::AttackKeys::kSize);
}

void TestClones() {
    using gh::Clone;
    using gh::CloneDo;
    Check("clone: waits to appear", gh::CloneNext(Clone::Asked, 100, false, false, NAN) == CloneDo::Nothing);
    Check("clone: appeared: turned", gh::CloneNext(Clone::Asked, 100, true, true, 500.0f) == CloneDo::Turn);
    Check("clone: never appeared: given up", gh::CloneNext(Clone::Asked, gh::kAppearMs, false, false, NAN) == CloneDo::GiveUp);
    // The owner's log (2026-12-11): members appeared 3.5 to 8.5 s after they were made; the
    // clones were given up at 6 s. Still waited for at 9 s and at 12 s.
    Check("clone: waited for at 9 s", gh::CloneNext(Clone::Asked, 9000, false, false, NAN) == CloneDo::Nothing);
    Check("clone: waited for at 12 s", gh::CloneNext(Clone::Asked, 12000, false, false, NAN) == CloneDo::Nothing);
    Check("clone: appears at 8.5 s: turned", gh::CloneNext(Clone::Asked, 8500, true, true, NAN) == CloneDo::Turn);
    Check("clone: far from its anchor: led", gh::CloneNext(Clone::Turned, 9000, true, true, 300.0f) == CloneDo::Lead);
    Check("clone: at its anchor: left be", gh::CloneNext(Clone::Turned, 9000, true, true, 20.0f) == CloneDo::Nothing);
    Check("clone: died: the echo", gh::CloneNext(Clone::Turned, 9000, true, false, 20.0f) == CloneDo::Echo);
    Check("clone: failed: the echo", gh::CloneNext(Clone::Failed, 0, false, false, NAN) == CloneDo::Echo &&
                                         gh::CloneNext(Clone::None, 0, false, false, NAN) == CloneDo::Echo);
    Check("clone: names", std::string(gh::CloneName(Clone::Turned)).size() > 0);
    const float at[2] = {0.0f, 0.0f};
    float step[2];
    const float near[2] = {20.0f, 0.0f};
    gh::LeadStep(at, near, 0.016f, step);
    Check("lead: within the leash, nothing", step[0] == 0.0f && step[1] == 0.0f);
    const float walk[2] = {0.0f, 1000.0f};
    gh::LeadStep(at, walk, 0.02f, step);
    Check("lead: a walk's step", Near(step[0], 0.0f) && Near(step[1], gh::kWalkCmS * 0.02f));
    gh::LeadStep(at, walk, 1.0f, step);
    Check("lead: a hitch is not a leap", Near(step[1], gh::kWalkCmS * 0.1f));
    const float far[2] = {3000.0f, -4000.0f};
    gh::LeadStep(at, far, 0.016f, step);
    Check("lead: from far, at once", Near(step[0], 3000.0f) && Near(step[1], -4000.0f));
    const float almost[2] = {40.0f, 0.0f};
    gh::LeadStep(at, almost, 1.0f, step);
    Check("lead: stops short, inside the leash", step[0] > 0.0f && step[0] <= 40.0f - gh::kLeashCm * 0.5f + 0.01f);
    gh::LeadStep(at, walk, 0.0f, step);
    Check("lead: no time, no step", step[0] == 0.0f && step[1] == 0.0f);
}

}  // namespace

void TestTeams() {
    Check("teams: same", gh::TeamsOf(1, 1) == gh::Teams::Same && gh::TeamsOf(2, 2) == gh::Teams::Same);
    Check("teams: apart", gh::TeamsOf(1, 2) == gh::Teams::Apart && gh::TeamsOf(2, 1) == gh::Teams::Apart);
    Check("teams: a hero", gh::TeamsOf(3, 1) == gh::Teams::Hero && gh::TeamsOf(4, 0) == gh::Teams::Hero);
    Check("teams: no team", gh::TeamsOf(0, 1) == gh::Teams::Unknown && gh::TeamsOf(1, 0) == gh::Teams::Unknown &&
                                gh::TeamsOf(1, 3) == gh::Teams::Unknown && gh::TeamsOf(-1, -1) == gh::Teams::Unknown);
    Check("teams: named", std::string(gh::TeamsName(gh::Teams::Apart)).find("both ways") != std::string::npos);
}

// The ghosts' own strike (the owner's "it didn't do anything": no swing, no echo) and the
// spirit smoke's pacing.
void TestStrikeAndSmoke() {
    gh::Config c;
    Check("strike: not before its time", !gh::StrikeDue(c, 1000, 4999, 3));
    Check("strike: due after `strike` s", gh::StrikeDue(c, 1000, 5000, 3));
    Check("strike: no ghost, none", !gh::StrikeDue(c, 1000, 9000, 0));
    gh::Config off = c;
    off.strike = 0.0f;
    Check("strike: 0 is never", !gh::StrikeDue(off, 0, 1000000, 3));
    gh::Config dry = c;
    dry.dry = true;
    Check("strike: never dry", !gh::StrikeDue(dry, 0, 1000000, 3));
    Check("strike: a clock gone back is no strike", !gh::StrikeDue(c, 9000, 1000, 3));

    gh::SmokeGate g;
    Check("smoke: the first ghost at once", g.Allow(0, 10000, 4.0f));
    Check("smoke: a second ghost not in the same moment", !g.Allow(1, 10000, 4.0f));
    Check("smoke: the second ghost a moment later", g.Allow(1, 10000 + gh::kSmokeGapMs, 4.0f));
    Check("smoke: one ghost not again within `smoke` s", !g.Allow(0, 13000, 4.0f));
    Check("smoke: one ghost again after `smoke` s", g.Allow(0, 14000, 4.0f));
    Check("smoke: 0 is none", !g.Allow(2, 20000, 0.0f));
    Check("smoke: a slot out of range is none", !g.Allow(-1, 30000, 4.0f) && !g.Allow(gh::kMostGhosts, 30000, 4.0f));
    g.Forget(0);
    Check("smoke: a forgotten ghost may smoke again", g.Allow(0, 14500, 4.0f));
    g.Reset();
    Check("smoke: reset", g.Allow(1, 14500, 4.0f));
}

int main() {
    TestParse();
    TestStrikeAndSmoke();
    TestAnchor();
    TestAmount();
    TestEcho();
    TestRules();
    TestDonors();
    TestAttackKeys();
    TestClones();
    TestTeams();
    std::printf("ghost_host_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
