// Offline checks for the body bridge (src/game/BodyBridge.h, docs/FEMALE-SAMURAI.md 8): the Man / Woman
// choice as one transaction. A small world (the menu, the game's autosave and load, the model pick,
// deaths, other saves) is run against it: the orders seen in the logs of 2026-12-18, then a long run
// of random orders, with what must always hold checked at every image.
//   build\bin\body_bridge_selftest.exe

#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include "game/BodyBridge.h"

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

namespace bb = tsv::bodybridge;

constexpr uint64_t kFrame = 50;

struct World {
    bb::Bridge b;
    bb::In in;
    // The world's own state.
    bool canSave = true;       // the game allows a save here
    bool pickRefuses = false;  // the model pick gives the Man whatever is wanted
    bool sameAddress = false;  // the new hero takes the old one's address
    bool loadStarts = true;    // the queued load runs
    bool keeps = true;         // the creator keeps the look beside auto.sav
    uint64_t saveAt = 0, loadAt = 0, readAt = 0;
    uintptr_t next = 0x2000;
    float saveX = 0.0f;        // where auto.sav puts the samurai
    // What was seen.
    int saves = 0, loads = 0, closes = 0, opens = 0, places = 0, held = 0;
    bool broke = false;
    const char* broken = "";
    std::vector<std::string> lines;

    World() {
        in.now = 100000;
        in.live = true;
        in.hero = 0x1000;
        in.wornKnown = true;
        in.play = true;
        in.atKnown = true;
        Run(200);
    }

    void Rule(bool ok, const char* what) {
        if (!ok && !broke) {
            broke = true;
            broken = what;
        }
    }

    // The game makes the hero again (a load or a death): its model read a moment later.
    void NewHero() {
        in.play = true;
        in.hero = sameAddress ? in.hero : next;
        next += 0x1000;
        in.wornKnown = false;
        in.down = in.mounted = in.fight = false;
        readAt = in.now + 100;
    }
    void Load(uint64_t after) {
        loadAt = in.now + after;
        saveAt = 0;
        in.play = false;
        in.vrMenu = false;
    }

    void Image() {
        in.now += kFrame;
        const bool paused = in.vrMenu;
        if (saveAt && in.now >= saveAt && !paused && canSave) {
            saveAt = 0;
            ++in.autoWrites;
            in.kept = false;
            keepAt = keeps ? in.now + 100 : 0;
        }
        if (keepAt && in.now >= keepAt) {
            keepAt = 0;
            in.kept = true;
        }
        if (loadAt && in.now >= loadAt) {
            loadAt = 0;
            NewHero();
            pendingWorn = in.wantHer && !pickRefuses;
            in.at[0] = saveX;
        }
        if (readAt && in.now >= readAt) {
            readAt = 0;
            in.wornHer = pendingWorn;
            in.wornKnown = true;
        }
        const bb::Phase before = b.phase();
        const bb::Out o = b.Tick(in);
        if (!o.line.empty()) lines.push_back(o.line);
        const bool calm = bb::WaitReason(in) == bb::Wait::None;
        switch (o.act) {
            case bb::Act::AskSave:
                ++saves;
                Rule(calm, "a save asked while something was in the way");
                Rule(in.wantHer != in.wornHer, "a save asked with the body chosen worn");
                saveAt = in.now + kFrame;
                b.Done(true, "");
                break;
            case bb::Act::QueueLoad:
                ++loads;
                Rule(calm, "a load queued while something was in the way");
                Rule(in.wantHer != in.wornHer, "a load queued with the body chosen worn");
                Rule(in.kept, "a load queued before the look was kept");
                in.otherSlot = false;
                if (loadStarts) Load(1500);
                b.Done(true, "");
                break;
            case bb::Act::PlaceBack:
                ++places;
                in.at[0] = o.placeAt[0];
                break;
            case bb::Act::CloseMenu:
                ++closes;
                Rule(in.vrMenu, "a closed menu closed");
                Rule(closes <= static_cast<int>(in.clicks), "the menu closed without a click");
                in.vrMenu = false;
                break;
            case bb::Act::OpenPage:
                ++opens;
                Rule(opens <= closes, "the page opened though the bridge had not closed it");
                in.vrMenu = true;
                break;
            default: break;
        }
        if (b.phase() == bb::Phase::Held && before != bb::Phase::Held) ++held;
        const std::string line = bb::StatusLine(in.wantHer, b.Now());
        Rule(line.size() <= 48, "a page line too long");
        const bool active = b.phase() != bb::Phase::Idle && b.phase() != bb::Phase::Off;
        Rule(active == !line.empty() || b.phase() == bb::Phase::Off, "a change under way with nothing on the page");
    }
    void Run(uint64_t ms) {
        for (uint64_t t = 0; t < ms; t += kFrame) Image();
    }
    void Click() {
        in.wantHer = !in.wantHer;
        ++in.clicks;
        in.kept = false;  // the look (its body chosen) is another now
    }
    bool Applied() const { return in.wornKnown && in.wornHer == in.wantHer && b.phase() == bb::Phase::Idle; }
    bool Said(const char* what) const {
        for (const std::string& l : lines) {
            if (l.find(what) != std::string::npos) return true;
        }
        return false;
    }

    uint64_t keepAt = 0;
    bool pendingWorn = false;
};

// One click on the page: the page closes, the body comes, the page opens again; nothing else asked.
void OneClick() {
    World w;
    w.in.vrMenu = true;
    w.Click();
    w.Image();
    Check("click: asked, the page says a moment of dark",
          bb::StatusLine(true, w.b.Now()) == "Woman: a moment of dark, then back here." && w.b.Busy());
    w.Run(bb::kCloseAfterMs - 200);
    Check("click: time to click back before the page closes", w.in.vrMenu && w.closes == 0);
    w.Run(400);
    Check("click: the page closes by itself", !w.in.vrMenu && w.closes == 1 && w.b.Busy());
    w.Run(8000);
    Check("click: one save, one load, the Woman worn", w.saves == 1 && w.loads == 1 && w.Applied() && w.in.wornHer);
    Check("click: the page open again", w.opens == 1 && w.in.vrMenu && !w.b.Busy());
    Check("click: nothing left on the page", bb::StatusLine(true, w.b.Now()).empty());
    // Back to the Man, the same way.
    w.Click();
    w.Run(9000);
    Check("back: the Man worn after one click", w.Applied() && !w.in.wornHer && w.loads == 2 && w.opens == 2);
    Check("click: the rules held", !w.broke);
}

// Bouts 403, 406, 407, 409: a start with the Woman saved, the Man worn first, and the Samurai page
// opened half a second into the save. It was REFUSED for good; now it goes on when the menu closes.
void MenuDuringTheSave() {
    World w;
    w.in.wantHer = true;
    while (w.saves == 0 && w.in.now < 200000) {
        w.Image();
        if (w.saves) break;
    }
    w.saveAt = w.in.now + 200;  // not written yet
    w.in.vrMenu = true;
    w.Run(30000);
    Check("start: a menu over the save is a wait, not a failure", w.b.phase() == bb::Phase::Waiting && w.held == 0 &&
                                                                       w.Said("INTERRUPTED") && w.loads == 0);
    Check("start: the page says when", bb::StatusLine(true, w.b.Now()) == "Woman: when this menu closes.");
    Check("start: the player's own page is not closed", w.closes == 0 && w.in.vrMenu);
    w.in.vrMenu = false;
    w.Run(8000);
    Check("start: the Woman comes when the menu closes, no click needed", w.Applied() && w.in.wornHer && w.in.clicks == 0);
    Check("start: no page opened by itself", w.opens == 0 && !w.broke);
}

void SwitchingTwice() {
    World w;
    w.in.vrMenu = true;
    w.Click();
    w.Run(400);
    w.Click();
    w.Run(10000);
    Check("twice: Woman, then Man at once: nothing happens", w.saves == 0 && w.loads == 0 && w.closes == 0 && w.Applied() &&
                                                                 w.in.vrMenu);
    // Three quick clicks end on the Woman: one change.
    w.Click();
    w.Run(100);
    w.Click();
    w.Run(100);
    w.Click();
    w.Run(10000);
    Check("three times: one change, the last choice", w.loads == 1 && w.Applied() && w.in.wornHer && w.opens == 1);
    Check("twice: the rules held", !w.broke);
    // The choice changes once the screen is dark (another save's choice read, say).
    World d;
    d.Click();
    while (d.loads == 0) d.Image();
    d.pendingWorn = true;
    d.Run(1600);
    d.in.wantHer = false;
    d.in.kept = false;
    d.Run(12000);
    Check("in the dark: the last choice in the end, never held", d.Applied() && !d.in.wornHer && d.held == 0 && !d.broke);
}

void InTheWay() {
    struct Case {
        const char* what;
        bool bb::In::*flag;
        const char* line;
    };
    const Case cases[] = {
        {"a fight", &bb::In::fight, "Woman: once the fight is over."},
        {"the saddle", &bb::In::mounted, "Woman: once you are off the horse."},
        {"down", &bb::In::down, "Woman: once you are back on your feet."},
        {"a game menu", &bb::In::gameMenu, "Woman: when this menu closes."},
        {"placing", &bb::In::placing, "Woman: in a moment."},
    };
    for (const Case& c : cases) {
        World w;
        w.in.vrMenu = true;
        w.in.*c.flag = true;
        w.Click();
        w.Run(15000);
        Check((std::string("in the way: ") + c.what + ": no save, the page stays and says why").c_str(),
              w.saves == 0 && w.closes == 0 && w.in.vrMenu && bb::StatusLine(true, w.b.Now()) == c.line);
        w.in.*c.flag = false;
        w.in.vrMenu = false;
        w.Run(9000);
        Check((std::string("in the way: ") + c.what + ": comes when it is over").c_str(), w.Applied() && w.in.wornHer);
        Check((std::string("in the way: ") + c.what + ": the page closed by the player stays closed").c_str(),
              w.opens == 0 && !w.broke);
    }
    World n;
    n.in.herReady = false;
    n.in.herWhy = "her model is not loaded in this session";
    n.Click();
    n.Run(20000);
    Check("not ready: a wait, said in plain words", n.saves == 0 && n.Said("not loaded in this session") &&
                                                        bb::StatusLine(true, n.b.Now()) ==
                                                            "Woman: the game is still loading that body.");
    n.in.herReady = true;
    n.Run(9000);
    Check("not ready: comes once it is", n.Applied() && n.in.wornHer);
    World v;
    v.in.herReady = false;
    v.in.herNever = true;
    v.Click();
    v.Run(5000);
    Check("never: held at once with the reason", v.b.phase() == bb::Phase::Held && v.saves == 0 &&
                                                     bb::StatusLine(true, v.b.Now()) == "Woman: not in this version of the game.");
    v.Click();
    v.Run(1000);
    Check("never: the Man again clears it", v.Applied() && bb::StatusLine(false, v.b.Now()).empty());
}

void Deaths() {
    World w;
    w.in.fight = true;
    w.Click();
    w.Run(3000);
    w.in.down = true;
    w.Run(1000);
    w.Load(1500);  // the game's own respawn: its model pick gives the body chosen
    w.Run(4000);
    Check("death: the respawn gives the body, no load of the bridge's", w.Applied() && w.in.wornHer && w.loads == 0 &&
                                                                              w.Said("APPLIED"));
    // Dead between the save and the load.
    World d;
    d.keeps = false;
    d.Click();
    while (d.b.phase() != bb::Phase::Keeping) d.Image();
    d.in.down = true;
    d.Run(500);
    Check("death: before the load: put back to waiting", d.b.phase() == bb::Phase::Waiting && d.loads == 0);
    d.Load(1500);
    d.Run(5000);
    Check("death: before the load: the respawn gives it", d.Applied() && d.in.wornHer && !d.broke);
}

void Failures() {
    World s;
    s.canSave = false;
    s.in.vrMenu = true;
    s.Click();
    s.Run(20000);
    Check("no save here: tried twice, then held, nothing loaded", s.b.phase() == bb::Phase::Held && s.saves == bb::kMostTries &&
                                                                      s.loads == 0 && !s.b.Busy());
    Check("no save here: the page opens again to say so", s.opens == 1 && s.in.vrMenu &&
                                                              bb::StatusLine(true, s.b.Now()) ==
                                                                  "Woman: can't save here. At the next load.");
    s.in.vrMenu = false;
    s.canSave = true;
    s.Load(1500);
    s.Run(4000);
    Check("no save here: a natural load gives it", s.Applied() && s.in.wornHer && !s.broke);

    World p;
    p.pickRefuses = true;
    p.Click();
    p.Run(30000);
    Check("refused by the pick: one dark load, then held", p.loads == 1 && p.b.phase() == bb::Phase::Held);
    p.Load(1500);
    p.Run(20000);
    Check("refused by the pick: no more dark loads by itself", p.loads == 1 && p.b.phase() == bb::Phase::Held);
    p.pickRefuses = false;
    p.in.wantHer = false;
    p.Click();  // the Woman again
    p.Run(9000);
    Check("refused by the pick: a click tries again", p.loads == 2 && p.Applied() && p.in.wornHer);

    World l;
    l.loadStarts = false;
    l.Click();
    l.Run(100000);
    Check("the load never starts: tried twice, then held", l.loads == bb::kMostTries && l.b.phase() == bb::Phase::Held &&
                                                               bb::StatusLine(true, l.b.Now()) ==
                                                                   "Woman: that did not work. Click again.");
    World k;
    k.keeps = false;
    k.Click();
    k.Run(30000);
    Check("the look not kept: never loaded", k.loads == 0 && k.b.phase() == bb::Phase::Held);
    World off;
    off.in.live = false;
    off.Click();
    off.Run(20000);
    Check("body_live off: nothing asked, the page says the next load",
          off.saves == 0 && bb::StatusLine(true, off.b.Now()) == "Woman: from the next load or death.");
}

void Places() {
    World w;
    w.saveX = 900.0f;
    w.Click();
    w.Run(8000);
    Check("place: put back where the samurai stood", w.places == 1 && w.in.at[0] == 0.0f && w.Applied());
    // Another save loaded by the player while the change was in the dark: never moved to the old spot.
    World o;
    o.saveX = 90000.0f;
    o.in.vrMenu = true;
    o.Click();
    while (o.loads == 0) o.Image();
    o.in.otherSlot = true;
    o.Run(8000);
    Check("place: another save's place is left alone, its page closed", o.places == 0 && o.opens == 0 && o.Applied());
    World a;
    a.sameAddress = true;
    a.Click();
    a.Run(8000);
    Check("a new hero at the old one's address is seen", a.Applied() && a.in.wornHer && a.held == 0);
}

// Another save loaded: its own choice of body. The swap follows the choice in force.
void OtherSaves() {
    World w;
    w.Click();
    w.Run(6000);
    Check("saves: the Woman worn", w.Applied() && w.in.wornHer);
    w.in.wantHer = false;  // the save read chose the Man
    w.in.otherSlot = true;
    w.Load(1500);
    w.Run(6000);
    Check("saves: the save's own body, no load of the bridge's", w.Applied() && !w.in.wornHer && w.loads == 1);
    // One whose body the game could not give at its load (the first of a start): the bridge does.
    w.in.wantHer = true;
    w.pickRefuses = true;
    w.Load(500);
    w.Run(900);
    w.pickRefuses = false;
    w.Run(9000);
    Check("saves: a load that gave the other body is put right", w.Applied() && w.in.wornHer && !w.broke);
}

// Every order of everything: random events from a fixed seed, the rules checked at each image, and the
// body chosen worn in the end whenever the world allows it.
void AnyOrder() {
    uint32_t seed = 20261222;
    const auto roll = [&](uint32_t n) {
        seed = seed * 1664525u + 1013904223u;
        return (seed >> 8) % n;
    };
    int bad = 0, notApplied = 0;
    for (int run = 0; run < 3000; ++run) {
        World w;
        const int events = 3 + static_cast<int>(roll(25));
        for (int e = 0; e < events; ++e) {
            switch (roll(13)) {
                case 0: case 1: case 2: if (w.in.play && w.in.vrMenu) w.Click(); break;
                case 3: case 4: if (w.in.play) w.in.vrMenu = true; break;
                case 5: w.in.vrMenu = false; break;
                case 6: w.in.fight = !w.in.fight; break;
                case 7: w.in.mounted = !w.in.mounted; break;
                case 8: if (w.in.play && !w.loadAt) { w.in.down = true; w.Run(200); w.Load(500 + roll(2000)); } break;
                case 9: w.canSave = !w.canSave; break;
                case 10: w.pickRefuses = roll(4) == 0; break;
                case 11:
                    if (!w.loadAt) {
                        w.in.wantHer = roll(2) == 0;
                        w.in.kept = false;
                        w.in.otherSlot = true;
                        w.Load(500 + roll(2000));
                    }
                    break;
                default: w.sameAddress = roll(3) == 0; break;
            }
            w.Run(kFrame * (1 + roll(80)));
        }
        // Everything calm again, the menu closed, and one look at the page if it was held.
        w.in.fight = w.in.mounted = w.in.down = w.in.vrMenu = false;
        w.canSave = true;
        w.pickRefuses = false;
        for (int i = 0; i < 40 && !w.Applied(); ++i) {
            w.Run(2000);
            w.in.vrMenu = false;
            if (w.b.phase() == bb::Phase::Held) {
                w.Click();
                w.Run(100);
                w.Click();
            }
        }
        if (!w.Applied()) ++notApplied;
        if (w.broke) {
            if (!bad) std::printf("any order: run %d: %s\n", run, w.broken);
            ++bad;
        }
    }
    Check("any order: the rules held in 3000 runs", bad == 0);
    Check("any order: the body chosen worn in the end, every run", notApplied == 0);
}

void Words() {
    bool fits = true, neutral = true;
    for (int p = 0; p <= static_cast<int>(bb::Phase::Held); ++p) {
        for (int w = 0; w <= static_cast<int>(bb::Wait::VrMenu); ++w) {
            for (int f = 0; f <= static_cast<int>(bb::Fail::OldBody); ++f) {
                for (int k = 0; k < 4; ++k) {
                    bb::Status s;
                    s.phase = static_cast<bb::Phase>(p);
                    s.wait = static_cast<bb::Wait>(w);
                    s.fail = static_cast<bb::Fail>(f);
                    s.closing = (k & 1) != 0;
                    const std::string line = bb::StatusLine((k & 2) != 0, s);
                    fits = fits && line.size() <= 48;
                    for (const char* no : {" he ", " she ", " his ", " her ", " him ", "Jin"}) {
                        neutral = neutral && line.find(no) == std::string::npos;
                    }
                }
            }
        }
    }
    Check("words: every page line fits", fits);
    Check("words: gender-neutral but for the choice", neutral);
}

}  // namespace

int main() {
    OneClick();
    MenuDuringTheSave();
    SwitchingTwice();
    InTheWay();
    Deaths();
    Failures();
    Places();
    OtherSaves();
    AnyOrder();
    Words();
    std::printf("body_bridge_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
