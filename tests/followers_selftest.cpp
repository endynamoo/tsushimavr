// Offline checks for the followers (docs/FOLLOWERS.md): the party, its limits, its file, deaths and wounds,
// where each one walks, what one does under each order, hiring's reasons, the remembered side, the friendly
// groups asked for (src/game/Followers.h), and the four hand commands against every other gesture
// (src/game/FollowerCommands.h, src/game/GestureGuard.h).
//   build\bin\followers_selftest.exe

#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "game/ChallengeOverhaul.h"
#include "game/FollowerCommands.h"
#include "game/FollowerProbe.h"
#include "game/Followers.h"
#include "game/GestureGuard.h"
#include "game/GhostHost.h"
#include "game/HorseCall.h"
#include "game/Liberation.h"
#include "game/Morale.h"
#include "game/Reinforce.h"
#include "game/SpawnSystem.h"
#include "game/SpawnView.h"

namespace {

using namespace tsv::followers;
namespace gg = tsv::gestureguard;

int g_checks = 0;
int g_failures = 0;

void Check(const std::string& name, bool ok) {
    ++g_checks;
    if (ok) return;
    ++g_failures;
    std::printf("FAIL %s\n", name.c_str());
}
bool Near(float a, float b, float by = 0.5f) { return std::fabs(a - b) <= by; }

void Switch() {
    const Config none = Parse(false, "");
    Check("switch: no file is off", !none.on);
    const Config shipped = Parse(true, "on\n");
    Check("switch: as shipped", shipped.on && shipped.gestures && !shipped.villagers && !shipped.hire && !shipped.dismiss);
    Check("switch: an empty file is on", Parse(true, "").on);
    Check("switch: off", !Parse(true, "off\nhire").on);
    const Config all = Parse(true, "on # hire\nno_gestures villagers\ndismiss");
    Check("switch: the words, comments left out", all.on && !all.gestures && all.villagers && !all.hire && all.dismiss);
    Check("switch: hire", Parse(true, "on hire").hire);
    Check("switch: enemies may be turned unless it says not", !shipped.friendsOnly && Parse(true, "friends_only").friendsOnly);
}

void PartyRules() {
    Party p;
    Check("party: empty", p.Total() == 0 && p.Fit() == 0 && p.Room(Kind::Straw) == 4 && p.Room(Kind::Legend) == 2);
    uint32_t ids[4];
    for (int i = 0; i < 4; ++i) ids[i] = p.Join(Kind::Straw, 100 + static_cast<uint64_t>(i % 2));
    Check("party: four straw men, numbered apart", ids[0] && ids[1] != ids[0] && ids[2] != ids[1] && ids[3] != ids[2] && p.Count(Kind::Straw) == 4);
    Check("party: no fifth", p.Join(Kind::Straw, 1) == 0 && p.Room(Kind::Straw) == 0 && p.Total() == 4);
    const uint32_t a = p.Join(Kind::Legend, 0), b = p.Join(Kind::Legend, 0);
    Check("party: two legends", a && b && p.Join(Kind::Legend, 0) == 0);
    Check("party: one more for each Command, two at most", p.Room(Kind::Legend, 1) == 1 && p.Room(Kind::Legend, 9) == 2 && MostOf(Kind::Legend, -3) == 2);
    Check("party: Command brings no straw man", p.Room(Kind::Straw, 2) == 0);
    p.Join(Kind::Legend, 0, 2);
    p.Join(Kind::Legend, 0, 2);
    Check("party: eight is the end of it", p.Total() == kMostParty && p.Join(Kind::Legend, 0, 2) == 0);
    Check("party: by village", p.OfVillage(100) == 2 && p.OfVillage(101) == 2 && p.OfVillage(7) == 0);

    Check("death: a straw man is gone", p.Fell(ids[1]) == Fate::Lost && !p.Find(ids[1]) && p.fallen() == 1 && p.Count(Kind::Straw) == 3);
    Check("death: once", p.Fell(ids[1]) == Fate::None && p.fallen() == 1);
    Check("death: a legend is wounded", p.Fell(a) == Fate::Wounded && p.Find(a) && !p.Find(a)->Fit() && p.fallen() == 1 && p.Fit() == 6);
    Check("wounds: a wounded one keeps the place", p.Room(Kind::Legend, 2) == 0);
    Check("wounds: ten minutes of play", p.Heal(kWoundMs - 1) == 0 && !p.Find(a)->Fit() && p.Heal(1) == 1 && p.Find(a)->Fit());
    Check("wounds: healed once", p.Heal(5000) == 0);
    p.Fell(a);
    p.Warband();
    Check("warband: the fit are seasoned, the wounded not", p.Find(b)->veteran == 1 && p.Find(a)->veteran == 0 && p.Find(ids[0])->veteran == 1);
    Check("leave", p.Leave(b) && !p.Leave(b) && !p.Leave(0) && !p.Find(b));
    Check("a new one never has an old number", p.Join(Kind::Straw, 1) > b);

    // What a missing person means: only somebody still there and down has fallen.
    Check("loss: down before your eyes", JudgeLoss(true, true, true) == Loss::Fell);
    Check("loss: unloaded, a load, a menu", JudgeLoss(false, false, true) == Loss::Away && JudgeLoss(false, true, true) == Loss::Away &&
                                                JudgeLoss(true, true, false) == Loss::Away && JudgeLoss(true, false, true) == Loss::Away);
}

void File() {
    Party p;
    p.Join(Kind::Straw, 0x9988E08C5C2AC3FCull);
    const uint32_t gone = p.Join(Kind::Straw, 5);
    p.Join(Kind::Straw, 0);
    const uint32_t hurt = p.Join(Kind::Legend, 9);
    p.Warband();
    p.Fell(gone);
    p.Fell(hurt);
    p.Heal(1234);
    const std::string text = p.Save();
    Party q;
    int dropped = -1;
    Check("file: read", Party::Load(text, &q, &dropped) && dropped == 0);
    bool same = q.Total() == p.Total() && q.fallen() == p.fallen();
    for (const Member& m : p) same = same && (!m.id || (q.Find(m.id) && *q.Find(m.id) == m));
    Check("file: the round trip loses nothing", same && q.Save() == text);
    Check("file: numbers go on after a load", q.Join(Kind::Straw, 1) > hurt);
    Party none;
    Check("file: an empty party is written, so an old file never brings anyone back", none.Save() == "followers 1\nfallen 0\n" &&
                                                                                          Party::Load(none.Save(), &q) && q.Total() == 0);
    Check("file: not ours", !Party::Load("folk 1\nfood 3\n", &q) && !Party::Load("", &q) && !Party::Load("followers x\n", &q) && q.Total() == 0);
    Check("file: a newer version's words and kinds passed over",
          Party::Load("followers 2 more\nmood 3\nmember 4 ronin 1 0 0\nmember 5 straw 1 2 0 77 x\nfallen 2\n", &q) && q.Total() == 1 &&
              q.Find(5) && q.Find(5)->veteran == 2 && q.fallen() == 2);
    Check("file: broken lines", Party::Load("followers 1\nmember\nmember 0 straw 1 0 0\nmember -1 straw\nmember 3 straw 1 -5 9\nfallen -4\n", &q) &&
                                    q.Total() == 1 && q.Find(3)->veteran == 0 && q.Find(3)->woundMs == 0 && q.fallen() == 0);
    std::string many = "followers 1\n";
    for (int i = 1; i <= 7; ++i) many += "member " + std::to_string(i) + " straw 1 0 0\n";
    many += "member 1 legend 1 0 99999999999\nmember 8 legend 1 0 99999999999\n";
    Check("file: over the limits, and a number twice", Party::Load(many, &q, &dropped) && q.Count(Kind::Straw) == 4 && q.Count(Kind::Legend) == 1 &&
                                                          dropped == 4 && q.Find(8)->woundMs == kWoundMs);
    Check("file: Windows line ends", Party::Load("followers 1\r\nfallen 3\r\nmember 2 straw 8 1 0\r\n", &q) && q.Total() == 1 && q.fallen() == 3);
}

void Remembered() {
    Proof p;
    Check("side: nothing seen", p.Best() == Side::Unknown);
    p.Of(Source::Turned) = Side::Hostile;
    Check("side: a turned one hostile, no friendly one seen", p.Best() == Side::Hostile);
    p.Of(Source::Friendly) = Side::Allied;
    Check("side: one kind allied is enough", p.Best() == Side::Allied);
    const std::string t = ProofText(p, 0x1234ABCD, "the follower probe");
    Check("side: remembered, each kind", ParseProof(t, 0x1234ABCD) == p);
    Check("side: another build's answer is none", ParseProof(t, 0x1234ABCE) == Proof{});
    Check("side: no file, another file, no build", ParseProof("", 1) == Proof{} && ParseProof("followers 1\nturned allied\n", 1) == Proof{} &&
                                                       ParseProof("followers_proof 1\nturned allied\n", 1) == Proof{});
    Check("side: a word not known is no answer", ParseProof("followers_proof 1\nbuild 00000001\nturned maybe\n", 1) == Proof{});
    Check("side: the game's relationship", SideOf(1) == Side::Allied && SideOf(2) == Side::Hostile && SideOf(0) == Side::Unknown && SideOf(-1) == Side::Unknown);
    Check("side: not proven until the headset says so", !kProven);
}

void Hiring() {
    HireFacts f;
    f.on = f.ready = true;
    f.room = 4;
    f.donors = 2;
    Check("hire: shut until somebody was seen allied", HireRefusal(f) != nullptr);
    f.proof = Side::Hostile;
    Check("hire: shut after a hostile one", !std::strcmp(HireRefusal(f), "they would not stand with you"));
    f.proof = Side::Allied;
    Check("hire: open", HireRefusal(f) == nullptr);
    const auto with = [&](auto change) {
        HireFacts g = f;
        change(g);
        return HireRefusal(g);
    };
    Check("hire: off", with([](HireFacts& g) { g.on = false; }) != nullptr);
    Check("hire: not this version", with([](HireFacts& g) { g.ready = false; }) != nullptr);
    Check("hire: one at a time", with([](HireFacts& g) { g.busy = true; }) != nullptr);
    Check("hire: full", !std::strcmp(with([](HireFacts& g) { g.room = 0; }), "no one more will follow"));
    Check("hire: not looked yet", !std::strcmp(with([](HireFacts& g) { g.donors = -1; }), "asking around"));
    Check("hire: nobody near, and word is out", with([](HireFacts& g) { g.donors = 0; }) != nullptr &&
                                                    std::strstr(with([](HireFacts& g) { g.donors = 0, g.sent = true; }), "word is out"));
    Check("hire: proven for good, a hostile donor shuts nothing", with([](HireFacts& g) { g.proven = true, g.proof = Side::Hostile; }) == nullptr &&
                                                                      with([](HireFacts& g) { g.proven = true, g.proof = Side::Unknown; }) == nullptr);

    Check("lot: all of them", HireLot(3, 4, 4, 100, 8) == 3);
    Check("lot: the party's room", HireLot(3, 1, 4, 100, 8) == 1);
    Check("lot: the willing", HireLot(3, 4, 2, 100, 8) == 2);
    Check("lot: the Food", HireLot(3, 4, 4, 23, 8) == 2 && HireLot(3, 4, 4, 7, 8) == 0 && HireLot(3, 4, 4, -1, 8) == 0);
    Check("lot: never below none", HireLot(-2, 4, 4, 50, 8) == 0 && HireLot(2, 4, 4, 0, 0) == 2);
    // The price and the willing are Morale.h's, at each of its levels.
    for (const tsv::morale::Band& b : tsv::morale::Tuning{}.bands) {
        const int n = HireLot(4, kMostStraw, b.hires, 4 * b.foodEach, b.foodEach);
        Check(std::string("lot: ") + tsv::morale::MoodName(b.mood), n == b.hires);
    }

    Hired h;
    h.ask = 1;
    h.asked = 3;
    h.price = 8;
    h.came = 1;
    Check("hired: on the way", !AllAnswered(h) && h.food() == 8);
    h.hostile = 1;
    h.failed = 1;
    Check("hired: over, Food for the one who came", AllAnswered(h) && h.food() == 8 && HiredText(h) == "One fighter is with you, of 3");
    h.came = 0, h.failed = 2;
    Check("hired: nobody", HiredText(h) == "Nobody you could trust came" && h.food() == 0);
    h.hostile = 0;
    Check("hired: nobody at all", HiredText(h) == "Nobody came");
    h.asked = h.came = 2;
    Check("hired: all", HiredText(h) == "2 fighters are with you");
}

float DegOff(const Flat& player, float yaw, const Flat& p) {
    return std::fabs(tsv::followerprobe::Wrap(std::atan2(p.y - player.y, p.x - player.x) - yaw)) * 57.29578f;
}

void Places() {
    const Flat player{-120000.0f, 5000.0f};
    bool range = true, behind = true, apart = true, arriveBehind = true, arriveApart = true, arriveRange = true;
    for (int k = 0; k < 16; ++k) {
        const float yaw = static_cast<float>(k) * 0.3927f - 3.1f;
        for (int i = 0; i < kMostParty; ++i) {
            const Flat a = FollowSpot(i, player, yaw), v = ArriveSpot(i, player, yaw);
            const float d = Apart(a, player), e = Apart(v, player);
            range = range && d >= 200.0f && d <= 400.0f;
            behind = behind && DegOff(player, yaw, a) >= 110.0f;
            arriveRange = arriveRange && e >= 200.0f && e <= 450.0f;
            arriveBehind = arriveBehind && DegOff(player, yaw, v) > tsv::spawnview::kDefaultHalfDeg;
            for (int j = 0; j < i; ++j) {
                apart = apart && Apart(a, FollowSpot(j, player, yaw)) >= 130.0f;
                arriveApart = arriveApart && Apart(v, ArriveSpot(j, player, yaw)) >= 100.0f;
            }
        }
    }
    Check("places: 2 to 4 m from the player", range);
    Check("places: behind the shoulders", behind);
    Check("places: no two on one spot", apart);
    Check("arriving: near", arriveRange);
    Check("arriving: out of the headset's view", arriveBehind);
    Check("arriving: no two on one spot", arriveApart);
    const Flat left = FollowSpot(1, {0, 0}, 0.0f);
    Check("places: left is left (facing +X, left is +Y)", left.x < 0.0f && left.y > 0.0f);

    Heading h;
    Check("heading: the gaze at first", Near(h.Update({0, 0}, 1.0f), 1.0f, 0.001f));
    Check("heading: looking round changes nothing", Near(h.Update({10, 0}, 3.0f), 1.0f, 0.001f));
    Check("heading: the way walked", Near(h.Update({0, 150}, 0.0f), 1.5708f, 0.01f));
    Check("heading: small steps add up", (h.Update({0, 90}, 0.0f), Near(h.Update({0, 40}, 0.0f), -1.5708f, 0.01f)));
    Check("heading: a warp is no way walked", Near(h.Update({9000, 40}, 0.7f), 0.7f, 0.001f));

    // Round the player, never through them.
    const Flat me{0, 0};
    const Flat bend = WayRound(me, 0.0f, {600, 20}, {-300, 0});
    Check("round: bends out beside the player", Near(Apart(bend, me), kRoundCm, 1.0f) && std::fabs(bend.y) > 250.0f && bend.y > 0.0f);
    const Flat other = WayRound(me, 0.0f, {600, -60}, {-300, -20});
    Check("round: on the side it already runs", other.y < -250.0f);
    const Flat through = WayRound(me, 1.5708f, {600, 0}, {-600, 0});
    Check("round: straight through goes the side away from the gaze", through.y < -250.0f);
    Check("round: a clear way is left alone", Near(WayRound(me, 0.0f, {600, 400}, {-300, 400}).x, -300.0f));
    Check("round: from beside the player straight on", Near(WayRound(me, 0.0f, {100, 0}, {-300, 0}).x, -300.0f));
    Check("round: the player is not between", Near(WayRound(me, 0.0f, {-900, 0}, {-300, 0}).x, -300.0f));

    const Flat part = Toward({0, 0}, {0, 9000});
    Check("lead: never as far as a jump", Near(part.y, kLeadMostCm) && kLeadMostCm < tsv::ghosthost::kJumpCm);
    Check("lead: a near spot as it is", Near(Toward({0, 0}, {300, 400}).x, 300.0f));

    bool hidden = true, hideApart = true;
    const Flat foes{1500.0f, 0.0f};
    for (int i = 0; i < kMostParty; ++i) {
        const Flat s = HideSpot(i, me, foes);
        hidden = hidden && s.x < -250.0f && Apart(s, foes) > Apart(me, foes) + 250.0f && std::fabs(s.y) < 200.0f;
        for (int j = 0; j < i; ++j) hideApart = hideApart && Apart(s, HideSpot(j, me, foes)) >= 100.0f;
    }
    Check("hide: behind the player as the enemies see it", hidden);
    Check("hide: no two on one spot", hideApart);
    Check("hide: enemies on top of the player", std::isfinite(HideSpot(0, me, me).x));
}

void Doing() {
    const Tuning t;
    Look l;
    l.offCm = 200.0f;
    l.playerCm = 300.0f;
    Check("follow: near enough, stands", Decide(l) == Act::Stay);
    l.offCm = 260.0f;
    Check("follow: sets out", Decide(l) == Act::Lead);
    l.leading = true;
    l.offCm = 90.0f;
    Check("follow: walks on to the spot", Decide(l) == Act::Lead);
    l.offCm = 50.0f;
    Check("follow: arrived", Decide(l) == Act::Stay);
    l.offCm = l.playerCm = 4100.0f;
    Check("follow: far behind (a fast travel), put near", Decide(l) == Act::Place);
    l.offCm = l.playerCm = 1000.0f;
    l.noNearerMs = t.stuckMs;
    Check("follow: stuck, put near", Decide(l) == Act::Place);
    l.playerCm = 500.0f;
    Check("follow: stuck beside the player is no reason", Decide(l) == Act::Lead);
    l = Look{};
    l.offCm = 900.0f, l.playerCm = 900.0f, l.foeCm = 800.0f;
    Check("fight: left to it", Decide(l) == Act::Stay);
    l.playerCm = 2600.0f, l.offCm = 2600.0f;
    Check("fight: not farther than the leash", Decide(l) == Act::Lead);
    l.playerCm = 900.0f, l.foeCm = 250.0f;
    Check("fight: an idle one strikes who is on them", Decide(l) == Act::Strike);
    l.sinceOwnMs = 1000;
    Check("fight: one who fights on their own is left to it", Decide(l) == Act::Stay);
    l.sinceOwnMs = ~0ull, l.sinceAskMs = 1000;
    Check("fight: not asked every moment", Decide(l) == Act::Stay);

    l = Look{};
    l.order = Order::Attack;
    l.playerCm = 1000.0f, l.offCm = 800.0f, l.foeCm = 1000.0f, l.targetCm = 1000.0f;
    Check("attack: goes there", Decide(l) == Act::Lead);
    l.targetCm = 300.0f, l.offCm = 100.0f;
    Check("attack: strikes", Decide(l) == Act::Strike);
    l.sinceAskMs = t.strikeEveryMs - 1;
    Check("attack: a breath between", Decide(l) == Act::Stay);
    l.targetCm = -1.0f;
    Check("attack: the enemy is gone", Decide(l) == Act::Stay);
    l = Look{};
    l.order = Order::Attack, l.targetCm = 5000.0f, l.offCm = 4800.0f, l.playerCm = 4500.0f;
    Check("attack: sent far, not pulled back", Decide(l) == Act::Lead);

    for (const Order o : {Order::Hold, Order::Go, Order::Hide}) {
        l = Look{};
        l.order = o;
        l.playerCm = 6000.0f, l.offCm = 100.0f;
        Check(std::string(OrderName(o)) + ": stays, however far the player goes", Decide(l) == Act::Stay);
        l.offCm = 200.0f;
        Check(std::string(OrderName(o)) + ": back to the spot", Decide(l) == Act::Lead);
        l.offCm = 20.0f, l.foeCm = 200.0f;
        Check(std::string(OrderName(o)) + ": an enemy on them", Decide(l) == (o == Order::Hide ? Act::Stay : Act::Strike));
    }

    Check("holds: 70% falls back at half", Near(FallBackAt(70), 0.5f, 0.001f));
    Check("holds: 100% at 35%", Near(FallBackAt(100), 0.35f, 0.001f));
    Check("holds: the loyal last longest", FallBackAt(120) < FallBackAt(100) && FallBackAt(100) < FallBackAt(85) && FallBackAt(85) < FallBackAt(70));
    Check("holds: nonsense is bounded", FallBackAt(0) <= 0.9f && FallBackAt(-5) <= 0.9f);
    l = Look{};
    l.order = Order::Attack;
    l.targetCm = 200.0f, l.foeCm = 200.0f, l.offCm = 900.0f, l.playerCm = 900.0f, l.health = 0.3f;
    Check("holds: a spent one comes back, whatever the order", Decide(l) == Act::Lead);
    l.offCm = 40.0f;
    Check("holds: and strikes no more", Decide(l) == Act::Stay);
    l.offCm = l.playerCm = 4500.0f;
    Check("holds: left behind, put near", Decide(l) == Act::Place);
}

void Pointing() {
    const float from[3] = {0, 0, 140};
    AimFoe foes[3];
    foes[0] = {11, {1000, 0, 130}};
    foes[1] = {12, {1000, 90, 130}};
    foes[2] = {13, {7000, 0, 130}};
    const float dir[3] = {1, 0, 0};
    Check("aim: the one on the line", PickAim(from, dir, foes, 3, 0).who == 11);
    const float to12[3] = {0.996f, 0.0896f, 0.0f};
    Check("aim: the nearer to the line of two", PickAim(from, to12, foes, 3, 0).who == 12);
    const float wide[3] = {0.94f, -0.342f, 0.0f};
    const Aimed level = PickAim(from, wide, foes, 3, 0);
    Check("aim: nobody within the cone: a place, 40 m at most", !level.who && level.place && Near(std::hypot(level.at[0], level.at[1]), kGoMostCm, 5.0f));
    Check("aim: too far to be meant", !PickAim(from, dir, foes + 2, 1, 0).who);
    const float down[3] = {0.7071f, 0.0f, -0.7071f};
    const Aimed near_ = PickAim(from, down, nullptr, 0, 0);
    Check("aim: where the line meets the ground", near_.place && Near(near_.at[0], 140.0f, 1.0f) && Near(near_.at[2], 0.0f));
    const float up[3] = {0, 0, 1};
    const Aimed sky = PickAim(from, up, nullptr, 0, 0);
    Check("aim: straight up is nothing", !sky.who && !sky.place);
    const float rise[3] = {0.8f, 0.0f, 0.6f};
    Check("aim: over the horizon is far off", PickAim(from, rise, nullptr, 0, 0).place);
}

void Noise() {
    Seen s[4];
    s[0].here = s[1].here = s[2].here = true;
    s[1].kind = Kind::Legend;
    s[2].hiding = true;
    tsv::heat::Party p = HeatOf(s, 4);
    Check("heat: the hidden and the absent add nothing", p.straw == 1 && p.legends == 1);
    s[2].sinceFoughtMs = 3000;
    p = HeatOf(s, 4);
    Check("heat: a hidden one who fights counts", p.straw == 2 && tsv::heat::PartyWeight(p) == 4);
    // 3.1: +1 a second for a straw man, +2 for a Legend while Alarmed, +5 each as it goes up.
    tsv::heat::Inputs in;
    in.dtS = 1.0f;
    in.alarmFrom = 1, in.alarmTo = in.alarm = 2;
    const float alone = tsv::heat::Step(0.0f, in, {}).after;
    in.party = p;
    Check("heat: the party at the alarm", Near(tsv::heat::Step(0.0f, in, {}).after - alone, 3 * 5.0f + 2 * 1.0f + 1 * 2.0f, 0.01f));
    // 3.2: a wave is bigger by half the party's weight.
    const tsv::reinforce::Settings rs;
    Check("waves: bigger for a party", tsv::reinforce::WaveSize(0, tsv::heat::PartyWeight(p), 0.0f, rs, 0) ==
                                           tsv::reinforce::WaveSize(0, 0, 0.0f, rs, 0) + 2);
    tsv::liberation::Attempt a;
    tsv::liberation::BeginStint(a, 1000);
    a.party = 2;
    Check("warband: nobody lost", tsv::liberation::Judge(a, 5000, 60.0f).warband);
    a.followersLost = 1;
    Check("warband: one lost", !tsv::liberation::Judge(a, 5000, 60.0f).warband);
}

void Seeking() {
    using Do = Seeker::Do;
    Seeker s;
    Seeker::In in;
    in.now = 1000;
    Check("seek: nobody wanted", s.Step(in) == Do::None);
    in.wanted = true;
    Check("seek: not at once", s.Step(in) == Do::None);
    in.now += Seeker::kFirstMs;
    Check("seek: then the first kind", s.Step(in) == Do::Ask && s.kind() == 0 && s.asking());
    in.now += 1000;
    Check("seek: waits for the draw", s.Step(in) == Do::None);
    in.stuck = true;
    Check("seek: none of that kind free: the next", s.Step(in) == Do::Ask && s.kind() == 1);
    in.stuck = false;
    in.now += Seeker::kDrawMs;
    Check("seek: never drawn: the next", s.Step(in) == Do::Ask && s.kind() == 2);
    in.placed = true;
    in.groupM = 120.0f;
    in.now += 60000;
    Check("seek: placed, the player walks", s.Step(in) == Do::None);
    in.groupM = 30.0f;
    s.Step(in);
    in.now += Seeker::kMeetMs;
    Check("seek: met, nobody friendly, the last kind: a rest", s.Step(in) == Do::Drop && !s.asking());
    in.placed = false;
    in.now += Seeker::kFirstMs + 1000;
    Check("seek: rests", s.Step(in) == Do::None && !s.asking());
    in.now += Seeker::kRestMs;
    s.Step(in);
    in.now += Seeker::kFirstMs;
    Check("seek: begins again", s.Step(in) == Do::Ask && s.kind() == 0);
    in.donor = true;
    Check("seek: somebody near: the ask is dropped", s.Step(in) == Do::Drop && !s.asking());
    Check("seek: and quiet", s.Step(in) == Do::None);
    Check("seek: the probe's own kinds", Seeker::kKinds == tsv::followerprobe::kSeeds);

    Check("again: slower each time", RetryMs(1, false) == kAgainMs && RetryMs(3, false) == 3 * kAgainMs && RetryMs(99, false) == 6 * kAgainMs);
    Check("again: a hostile one much later", RetryMs(1, true) == kHostileAgainMs);

    namespace ss = tsv::spawnsys;
    Check("spawns: the party has its own caller", std::strcmp(ss::CallerName(ss::Caller::Party), "party") == 0);
    Check("spawns: it waits for no cap, guard or budget", !ss::PolicyOf(ss::Caller::Party).cap && !ss::PolicyOf(ss::Caller::Party).fps &&
                                                              !ss::PolicyOf(ss::Caller::Party).budget);
    Check("spawns: out of view, so never beside the player", ss::MustHide(ss::Caller::Party, ss::Faction::Ally));
    Check("spawns: the probe's person as before", !ss::MustHide(ss::Caller::Followers, ss::Faction::Ally));
    Check("spawns: waited for longer than the spawn system does", kComeMostMs > ss::kAppearMs + tsv::spawnview::kMostWaitMs);
}

// --- The hand commands -------------------------------------------------------------------------------------------

struct Vec {
    float x, y, z;
};
Vec Cross(const Vec& a, const Vec& b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }

// A grip pose from the way the palm faces and the way the fingers point (at right angles).
void Turn(int side, const Vec& palm, const Vec& fingers, float q[4]) {
    const Vec x = side == 0 ? palm : Vec{-palm.x, -palm.y, -palm.z};
    const Vec y{-fingers.x, -fingers.y, -fingers.z};
    const Vec z = Cross(x, y);
    const float m[3][3] = {{x.x, y.x, z.x}, {x.y, y.y, z.y}, {x.z, y.z, z.z}};
    const float t = m[0][0] + m[1][1] + m[2][2];
    if (t > 0.0f) {
        const float s = std::sqrt(t + 1.0f) * 2.0f;
        q[3] = s / 4.0f, q[0] = (m[2][1] - m[1][2]) / s, q[1] = (m[0][2] - m[2][0]) / s, q[2] = (m[1][0] - m[0][1]) / s;
    } else if (m[0][0] > m[1][1] && m[0][0] > m[2][2]) {
        const float s = std::sqrt(1.0f + m[0][0] - m[1][1] - m[2][2]) * 2.0f;
        q[3] = (m[2][1] - m[1][2]) / s, q[0] = s / 4.0f, q[1] = (m[0][1] + m[1][0]) / s, q[2] = (m[0][2] + m[2][0]) / s;
    } else if (m[1][1] > m[2][2]) {
        const float s = std::sqrt(1.0f + m[1][1] - m[0][0] - m[2][2]) * 2.0f;
        q[3] = (m[0][2] - m[2][0]) / s, q[0] = (m[0][1] + m[1][0]) / s, q[1] = s / 4.0f, q[2] = (m[1][2] + m[2][1]) / s;
    } else {
        const float s = std::sqrt(1.0f + m[2][2] - m[0][0] - m[1][1]) * 2.0f;
        q[3] = (m[1][0] - m[0][1]) / s, q[0] = (m[0][2] + m[2][0]) / s, q[1] = (m[1][2] + m[2][1]) / s, q[2] = s / 4.0f;
    }
}

// The player, looking along -Z, eyes 1.6 m up; the hands at rest by the thighs, holding nothing.
struct World {
    In in;
    Reader reader;
    std::vector<Command> given;
    int began = 0;
    Not lastWhy = Not::None;
    bool took[2] = {};

    World() {
        in.now = 100000;
        in.on = in.headKnown = true;
        in.head[1] = 1.6f;
        for (int k = 0; k < 2; ++k) {
            in.hand[k].known = in.hand[k].free = true;
            in.hand[k].aim[0] = 0.0f, in.hand[k].aim[1] = -1.0f, in.hand[k].aim[2] = 0.0f;  // along the fingers
            Put(k, k == 0 ? -0.25f : 0.25f, 0.85f, -0.05f);
            Turn(k, {k == 0 ? 1.0f : -1.0f, 0, 0}, {0, -1, 0}, in.hand[k].q);
        }
    }
    void Put(int k, float x, float y, float z) { in.hand[k].at[0] = x, in.hand[k].at[1] = y, in.hand[k].at[2] = z; }
    void Shape_(int k, Shape s) {
        const float inward = k == 0 ? 1.0f : -1.0f;
        if (s == Shape::Point) Turn(k, {inward, 0, 0}, {0, 0, -1}, in.hand[k].q);
        if (s == Shape::PalmOut) Turn(k, {0, 0, -1}, {0, 1, 0}, in.hand[k].q);
        if (s == Shape::PalmDown) Turn(k, {0, -1, 0}, {0, 0, -1}, in.hand[k].q);
        if (s == Shape::Beckon) Turn(k, {0, 1, 0}, {0, 0, -1}, in.hand[k].q);
    }
    Out Frame() {
        in.now += 11;
        const Out o = reader.Update(in);
        if (o.event == Event::Given) given.push_back(o.command);
        if (o.event == Event::Began) ++began;
        if (o.event == Event::Ended || o.event == Event::Refused) lastWhy = o.why;
        took[0] = took[0] || o.takes[0];
        took[1] = took[1] || o.takes[1];
        return o;
    }
    void For(int ms) {
        for (int t = 0; t < ms; t += 11) Frame();
    }
    // The hand moved by (dx, dy, dz) over `ms`.
    void Move(int k, float dx, float dy, float dz, int ms) {
        const int n = ms / 11 > 0 ? ms / 11 : 1;
        for (int i = 0; i < n; ++i) {
            in.hand[k].at[0] += dx / static_cast<float>(n);
            in.hand[k].at[1] += dy / static_cast<float>(n);
            in.hand[k].at[2] += dz / static_cast<float>(n);
            Frame();
        }
    }
    // The hand out in front in that shape.
    void Out_(int k, Shape s) {
        Put(k, k == 0 ? -0.2f : 0.2f, s == Shape::PalmDown ? 1.2f : 1.4f, -0.5f);
        Shape_(k, s);
        For(100);
    }
    bool Nothing() const { return given.empty() && began == 0 && !took[0] && !took[1]; }
};

void Make(World& w, int k, Shape s) {
    w.Out_(k, s);
    w.in.hand[k].grip = true;
    if (s == Shape::Beckon) {
        w.For(60);
        w.Move(k, 0, -0.05f, 0.22f, 400);
    } else if (s == Shape::PalmDown) {
        w.For(60);
        w.Move(k, 0, -0.16f, 0, 400);
    } else {
        w.For(400);
    }
}

void Commands() {
    const struct {
        Shape shape;
        Command command;
    } kAll[] = {{Shape::Beckon, Command::Follow}, {Shape::PalmOut, Command::Hold}, {Shape::Point, Command::Attack}, {Shape::PalmDown, Command::Hide}};
    for (int k = 0; k < 2; ++k) {
        for (const auto& c : kAll) {
            const std::string name = std::string(k ? "right " : "left ") + ShapeName(c.shape);
            World w;
            w.Out_(k, c.shape);
            Check(name + ": the shape alone is nothing", w.Nothing() && ShapeOf(PoseOf(w.in, k)) == c.shape);
            World g;
            Make(g, k, c.shape);
            Check(name + ": given once", g.given.size() == 1 && g.given[0] == c.command);
            Check(name + ": the grip is its own", g.took[k] && !g.took[1 - k]);
            g.For(2000);
            Check(name + ": held on, nothing more, and no late grab", g.given.size() == 1 && g.Frame().takes[k]);
            g.in.hand[k].grip = false;
            Check(name + ": opened, the grip is free", !g.Frame().takes[k]);
            // Too short.
            World s;
            s.Out_(k, c.shape);
            s.in.hand[k].grip = true;
            s.For(200);
            s.in.hand[k].grip = false;
            s.For(50);
            Check(name + ": 0.2 s is no command", s.given.empty() && s.lastWhy == Not::Opened);
            // The head turned a quarter to the other side: the same hand is no longer out in front.
            World t;
            t.Out_(k, c.shape);
            const float half = 0.70710678f;
            t.in.headQ[1] = k == 0 ? -half : half, t.in.headQ[3] = half;  // looking away from that hand's side
            Check(name + ": the head turned away: not the same gesture", ShapeOf(PoseOf(t.in, k)) != c.shape || PoseOf(t.in, k).ahead < kOutCm);
        }
    }
    // Looking down at the hand, or up, changes nothing: the frame is level.
    for (const float pitch : {-1.2f, 1.2f}) {
        World w;
        w.in.headQ[0] = std::sin(pitch / 2.0f), w.in.headQ[3] = std::cos(pitch / 2.0f);
        Make(w, 0, Shape::PalmOut);
        Check("the head tipped: still a command", w.given.size() == 1 && w.given[0] == Command::Hold);
    }
    // Two in a row.
    World w;
    Make(w, 0, Shape::PalmOut);
    w.in.hand[0].grip = false;
    w.For(30);
    w.in.hand[0].grip = true;
    w.For(400);
    Check("two in a row: the second waits half a second", w.given.size() == 1);
    w.in.hand[0].grip = false;
    w.For(200);
    Make(w, 0, Shape::Beckon);
    Check("two in a row: then the next", w.given.size() == 2 && w.given[1] == Command::Follow);
    // A pointing hand that sweeps first, and the line it shows.
    World p;
    p.Out_(1, Shape::Point);
    p.in.hand[1].grip = true;
    p.Move(1, 0.35f, 0, 0, 600);
    Check("point: a sweeping hand is not still", p.given.empty() && p.Frame().pointing == 1);
    p.For(400);
    Check("point: then it is", p.given.size() == 1 && p.given[0] == Command::Attack);
    Check("point: no line after", p.Frame().pointing == -1);
    // A palm held out that shoves.
    World v;
    v.Out_(0, Shape::PalmOut);
    v.in.hand[0].grip = true;
    v.Move(0, 0, 0, -0.25f, 250);
    v.For(500);
    Check("palm out: a shove is no command", v.given.empty() && v.lastWhy == Not::Moved);
    // Never finished.
    World n;
    n.Out_(0, Shape::Beckon);
    n.in.hand[0].grip = true;
    n.For(1700);
    Check("beckon: never drawn in", n.given.empty() && n.lastWhy == Not::TooLong && n.Frame().takes[0]);
    n.Move(0, 0, -0.05f, 0.3f, 300);
    Check("beckon: too late", n.given.empty());
    World u;
    u.Out_(0, Shape::PalmDown);
    u.in.hand[0].grip = true;
    u.Move(0, 0, 0.2f, 0, 500);
    Check("palm down: raised is no command", u.given.empty());
}

// Each thing a hand does already, made as the player makes it: never a command, and its grip never taken.
void Apart_() {
    {
        World w;  // nobody follows: every grip is what it always was
        w.in.on = false;
        for (int k = 0; k < 2; ++k) {
            for (const Shape s : {Shape::Beckon, Shape::PalmOut, Shape::Point, Shape::PalmDown}) {
                Make(w, k, s);
                w.in.hand[k].grip = false;
                w.For(30);
            }
        }
        Check("nobody to command: no grip is ever taken", w.Nothing());
    }
    {
        World w;  // the jutsu clap: palms together at the chest, both grips and triggers
        for (int k = 0; k < 2; ++k) {
            w.Put(k, k == 0 ? -0.03f : 0.03f, 1.25f, -0.35f);
            Turn(k, {k == 0 ? 1.0f : -1.0f, 0, 0}, {0, 1, 0}, w.in.hand[k].q);
            w.in.hand[k].grip = true;
        }
        w.For(40);  // the grips a moment before the triggers
        for (int k = 0; k < 2; ++k) w.in.hand[k].trigger = 1.0f;
        w.For(400);
        // Tipped forward: the palms still together, the fingers ahead.
        for (int k = 0; k < 2; ++k) Turn(k, {k == 0 ? 1.0f : -1.0f, 0, 0}, {0, 0, -1}, w.in.hand[k].q);
        w.For(600);
        Check("the jutsu clap, held and tipped", w.Nothing());
    }
    {
        World w;  // a one-hand seal: a fist at the chest's middle, then tipped
        w.Put(1, 0.02f, 1.25f, -0.28f);
        w.Shape_(1, Shape::Point);
        w.in.hand[1].grip = true;
        w.in.hand[1].trigger = 1.0f;
        w.For(500);
        w.Shape_(1, Shape::PalmDown);
        w.For(500);
        Check("a one-hand seal", w.Nothing());
    }
    {
        World w;  // the same, the grip well before the trigger and the arm out: ends at the trigger
        w.Out_(1, Shape::Point);
        w.in.hand[1].grip = true;
        w.For(120);
        w.in.hand[1].trigger = 0.9f;
        w.For(800);
        Check("a fist closing grip first: ended by the trigger", w.given.empty() && w.lastWhy == Not::Trigger);
    }
    {
        World w;  // a punch: a fist thrown forward
        w.Out_(1, Shape::PalmDown);
        w.in.hand[1].trigger = 1.0f;
        w.in.hand[1].grip = true;
        w.Move(1, 0, 0, -0.3f, 150);
        w.Move(1, 0, 0, 0.3f, 200);
        Check("a punch", w.Nothing());
    }
    {
        World w;  // Ibuki and Raiken: both fists at the ribs
        for (int k = 0; k < 2; ++k) {
            w.Put(k, k == 0 ? -0.2f : 0.2f, 1.2f, -0.05f);
            w.Shape_(k, Shape::Point);
            w.in.hand[k].grip = true;
        }
        w.For(60);
        for (int k = 0; k < 2; ++k) w.in.hand[k].trigger = 1.0f;
        w.For(1000);
        Check("Ibuki's and Raiken's chamber", w.Nothing());
    }
    {
        World w;  // the horse call: the thumb on its rest at the mouth, no grip
        w.Put(0, 0.0f, 1.52f, -0.08f);
        w.Shape_(0, Shape::Beckon);
        w.For(1000);
        Check("the horse call", w.Nothing());
        w.in.hand[0].grip = true;
        w.For(600);
        Check("a grip at the mouth", w.Nothing());
    }
    {
        World w;  // the war horn: a free hand at the lips for a second
        const float hand[3] = {0.05f, 1.49f, -0.12f};
        Check("the war horn's place is the horn's", tsv::challenge::AtLips(hand, w.in.head, w.in.headQ));
        w.Put(1, hand[0], hand[1], hand[2]);
        for (const Shape s : {Shape::Beckon, Shape::PalmOut, Shape::Point, Shape::PalmDown}) {
            w.Shape_(1, s);
            w.in.hand[1].grip = false;
            w.For(300);
            w.in.hand[1].grip = true;
            w.For(500);
        }
        Check("the war horn, with or without a grip", w.Nothing());
        // And no command hand is ever a horn: all four begin farther out than the lips.
        bool never = true;
        for (const Shape s : {Shape::Beckon, Shape::PalmOut, Shape::Point, Shape::PalmDown}) {
            World c;
            c.Out_(1, s);
            never = never && !tsv::challenge::AtLips(c.in.hand[1].at, c.in.head, c.in.headQ);
        }
        Check("a command hand is never at the lips", never);
    }
    {
        World w;  // the focus grip, the hips, the belt, the shoulders
        const float spots[][3] = {{0.12f, 1.58f, 0.0f}, {0.2f, 0.95f, 0.0f}, {0.0f, 1.0f, -0.18f}, {-0.2f, 1.45f, 0.12f}, {0.2f, 1.45f, 0.15f}, {0.18f, 1.05f, -0.15f}};
        for (const auto& at : spots) {
            for (const Shape s : {Shape::Beckon, Shape::PalmOut, Shape::Point, Shape::PalmDown}) {
                w.Put(1, at[0], at[1], at[2]);
                w.Shape_(1, s);
                w.in.hand[1].grip = false;
                w.For(30);
                w.in.hand[1].grip = true;
                w.For(400);
            }
        }
        Check("the ear, the hips, the belt and behind the shoulders", w.Nothing());
    }
    {
        World w;  // something of the hand's own in reach: a gadget, a hilt, a loose weapon's pull, the reins
        for (int k = 0; k < 2; ++k) w.in.hand[k].inReach = true;
        Make(w, 0, Shape::Point);
        Make(w, 1, Shape::PalmDown);
        Check("the force pull, a hilt, a gadget, the reins", w.Nothing() && w.lastWhy == Not::InReach);
        World q;
        q.in.prompt = true;
        Make(q, 0, Shape::Point);
        Check("a prompt of the game's", q.Nothing() && q.lastWhy == Not::InReach);
        // Began first: a loose weapon that comes into the pull's reach meanwhile does not end it.
        World b;
        b.Out_(0, Shape::Point);
        b.in.hand[0].grip = true;
        b.For(100);
        b.in.hand[0].inReach = true;
        b.For(400);
        Check("whoever began first keeps the hand", b.given.size() == 1);
    }
    {
        World w;  // the guard: the blade held across, the free hand near it or at a side
        w.in.hand[1].free = false;
        w.in.hand[1].grip = true;
        w.Put(1, 0.1f, 1.35f, -0.4f);
        w.Shape_(1, Shape::PalmOut);
        w.For(1500);
        Check("the guard: a hand with a weapon never commands", w.Nothing());
        // The second hand going to the handle.
        w.Put(0, 0.02f, 1.3f, -0.42f);
        w.Shape_(0, Shape::Point);
        w.in.hand[0].grip = true;
        w.For(600);
        Check("the second hand on a handle", w.Nothing());
        // The free hand well away from the blade may.
        World f;
        f.in.hand[1].free = false;
        f.in.hand[1].grip = true;
        f.Put(1, 0.3f, 1.2f, -0.35f);
        Make(f, 0, Shape::Point);
        Check("the free hand beside a drawn blade may command", f.given.size() == 1);
    }
    {
        World w;  // a fight at arm's length: the free hand grabs, blocks and strikes
        w.in.foeCm = 150.0f;
        Make(w, 0, Shape::PalmOut);
        Check("an enemy at arm's length", w.Nothing() && w.lastWhy == Not::FoeNear);
        World f;
        f.in.foeCm = 900.0f;
        Make(f, 0, Shape::Point);
        Check("an enemy farther off", f.given.size() == 1);
    }
    {
        World w;  // both free hands grip (a climb, a two-handed take)
        w.Out_(0, Shape::PalmOut);
        w.Out_(1, Shape::PalmOut);
        w.Put(0, -0.3f, 1.4f, -0.5f);
        w.Put(1, 0.3f, 1.4f, -0.5f);
        w.in.hand[0].grip = w.in.hand[1].grip = true;
        w.For(800);
        Check("both free hands grip: no command", w.given.empty());
    }
    {
        World w;  // a grip that began as something else is carried into a shape
        w.in.hand[0].grip = true;
        w.For(100);
        w.Put(0, -0.2f, 1.4f, -0.5f);
        w.Shape_(0, Shape::PalmOut);
        w.For(1000);
        Check("a grip already closed never becomes a command", w.Nothing());
    }
    {
        World w;
        w.in.hand[0].heldOff = true;
        Make(w, 0, Shape::Beckon);
        Check("the gesture guard holds it off", w.Nothing() && w.lastWhy == Not::HeldOff);
        World b;
        b.Out_(0, Shape::Point);
        b.in.hand[0].grip = true;
        b.For(100);
        b.in.on = false;  // a menu opens
        b.For(600);
        Check("a menu in the middle", b.given.empty());
        World t;
        t.Out_(0, Shape::Point);
        t.in.hand[0].grip = true;
        t.For(100);
        t.in.hand[0].known = false;
        t.For(600);
        Check("tracking lost in the middle", t.given.empty());
    }
}

void Guard() {
    using gg::Gesture;
    using gg::Owner;
    const uint64_t t = 50000;
    for (const Owner o : {Owner::Clap, Owner::Seal, Owner::Fists, Owner::Blade}) {
        gg::Guard g;
        g.Note(o, gg::kBoth, t);
        const std::string name = std::string("guard: ") + gg::OwnerName(o);
        Check(name + " holds a command off", g.HeldOff(Gesture::Command, 0, t) == o);
        g.Note(o, 0, t + 10);
        Check(name + " and just after", g.HeldOff(Gesture::Command, 1, t + 400) == o && g.HeldOff(Gesture::Command, 1, t + 600) == Owner::Count);
    }
    for (const Owner o : {Owner::Whistle, Owner::Horn}) {
        gg::Guard g;
        g.Note(o, gg::kLeft, t);
        Check("guard: a hand at the mouth", g.HeldOff(Gesture::Command, 0, t) == o && g.HeldOff(Gesture::Command, 1, t) == Owner::Count);
        g.Note(o, 0, t + 10);
        Check("guard: not after it", g.HeldOff(Gesture::Command, 0, t + 20) == Owner::Count);
    }
    gg::Guard g;
    g.Note(Owner::Command, gg::kRight, t);
    for (int k = 0; k < gg::kGestures; ++k) {
        const Gesture x = static_cast<Gesture>(k);
        const bool self = x == Gesture::Command;
        Check(std::string("guard: during a command, ") + gg::GestureName(x),
              (g.HeldOff(x, 1, t) == Owner::Command) == !self && g.HeldOff(x, 0, t) == Owner::Count);
    }
    g.Note(Owner::Command, 0, t + 5);
    Check("guard: nothing waits after a command", g.HeldOff(Gesture::Gadget, 1, t + 6) == Owner::Count);
    gg::Settings off;
    off.on = false;
    g.Note(Owner::Clap, gg::kBoth, t + 7);
    g.Set(off);
    Check("guard: off", g.HeldOff(Gesture::Command, 0, t + 8) == Owner::Count);
}

}  // namespace

int main() {
    const struct {
        const char* name;
        void (*run)();
    } kParts[] = {
        {"switch", Switch},     {"party", PartyRules}, {"file", File},         {"side", Remembered}, {"hiring", Hiring},
        {"places", Places},     {"doing", Doing},      {"pointing", Pointing}, {"noise", Noise},     {"seeking", Seeking},
        {"commands", Commands}, {"apart", Apart_},     {"guard", Guard},
    };
    for (const auto& p : kParts) {
        const int before = g_checks;
        p.run();
        std::printf("%-9s %d\n", p.name, g_checks - before);
    }
    std::printf("followers_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
