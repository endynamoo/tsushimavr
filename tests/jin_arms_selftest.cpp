// Offline checks for Jin's arms (src/game/JinArms.h, docs/NO-KATANA.md): the state (what each
// hand holds, what he owns), its events (Equipped, Unequipped, Owned, Lost: in order, once, on a
// bus with subscriptions and an overflow), the no_katana mode's words and kit, and each decision
// the audit decoupled (the defense weapon, the hit's lender, the draw from the hip, the belt, the
// game's moves, LB to the game, the pull, Mushin's and Iai's "a blade in hand", blood).
//
//   build\bin\jin_arms_selftest.exe

#include <cstdio>
#include <cstring>

#include "game/JinArms.h"

using namespace tsv;
namespace ar = tsv::arms;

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

ar::Hand H(ar::Item i, int32_t tag = 0) { return ar::Hand{i, tag}; }

ar::State S(ar::Item right, ar::Item left, bool katana = true, bool tanto = true) {
    ar::State s;
    s.hands[ar::kRight] = H(right);
    s.hands[ar::kLeft] = H(left);
    s.kit.katana = katana;
    s.kit.tanto = tanto;
    return s;
}

void TestState() {
    Check("blades", ar::IsBlade(ar::Item::Katana) && ar::IsBlade(ar::Item::Tanto) &&
                        ar::IsBlade(ar::Item::Foreign) && !ar::IsBlade(ar::Item::Nothing) &&
                        !ar::IsBlade(ar::Item::Gear));
    Check("empty hands: no blade", !ar::BladeInHand(S(ar::Item::Nothing, ar::Item::Nothing)));
    Check("a gadget is no blade", !ar::BladeInHand(S(ar::Item::Gear, ar::Item::Nothing)));
    Check("an enemy's sword in the left is a blade",
          ar::BladeInHand(S(ar::Item::Nothing, ar::Item::Foreign)));
    Check("main blade: the katana first, either hand",
          ar::MainBlade(S(ar::Item::Tanto, ar::Item::Katana)) == ar::Item::Katana);
    Check("main blade: the right hand's next",
          ar::MainBlade(S(ar::Item::Foreign, ar::Item::Tanto)) == ar::Item::Foreign);
    Check("main blade: the left's when the right has none",
          ar::MainBlade(S(ar::Item::Gear, ar::Item::Tanto)) == ar::Item::Tanto);
    Check("main blade: none", ar::MainBlade(S(ar::Item::Gear, ar::Item::Nothing)) == ar::Item::Nothing);
    Check("holds", ar::Holds(S(ar::Item::Nothing, ar::Item::Tanto), ar::Item::Tanto) &&
                       !ar::Holds(S(ar::Item::Nothing, ar::Item::Tanto), ar::Item::Katana));
    ar::Kit k;
    Check("a kit owns both by default", ar::Owns(k, ar::Item::Katana) && ar::Owns(k, ar::Item::Tanto));
    Check("an enemy's weapon is never owned", !ar::Owns(k, ar::Item::Foreign) &&
                                                  !ar::Owns(k, ar::Item::Gear) &&
                                                  !ar::Owns(k, ar::Item::Nothing));
}

void TestDiff() {
    ar::Event e[8];
    Check("no change: no events",
          ar::Diff(S(ar::Item::Katana, ar::Item::Nothing), S(ar::Item::Katana, ar::Item::Nothing), 5, e, 8) == 0);
    int n = ar::Diff(S(ar::Item::Nothing, ar::Item::Nothing), S(ar::Item::Katana, ar::Item::Nothing), 5, e, 8);
    Check("a draw: one Equipped", n == 1 && e[0].kind == ar::Kind::Equipped &&
                                      e[0].item == ar::Item::Katana && e[0].hand == ar::kRight &&
                                      e[0].time == 5);
    n = ar::Diff(S(ar::Item::Katana, ar::Item::Nothing), S(ar::Item::Nothing, ar::Item::Nothing), 6, e, 8);
    Check("a sheathe: one Unequipped", n == 1 && e[0].kind == ar::Kind::Unequipped &&
                                           e[0].item == ar::Item::Katana && e[0].hand == ar::kRight);
    // The right hand swaps the tanto for an enemy's sword, the left takes a kunai: what left
    // first, then what came, right before left.
    ar::State a = S(ar::Item::Tanto, ar::Item::Nothing);
    ar::State b = S(ar::Item::Foreign, ar::Item::Gear);
    b.hands[ar::kRight].tag = 8;
    b.hands[ar::kLeft].tag = 3;
    n = ar::Diff(a, b, 7, e, 8);
    Check("a swap: three events", n == 3);
    Check("a swap: the tanto left first", e[0].kind == ar::Kind::Unequipped && e[0].item == ar::Item::Tanto);
    Check("a swap: then the sword, with its type",
          e[1].kind == ar::Kind::Equipped && e[1].item == ar::Item::Foreign && e[1].hand == ar::kRight &&
              e[1].tag == 8);
    Check("a swap: then the left's gadget",
          e[2].kind == ar::Kind::Equipped && e[2].item == ar::Item::Gear && e[2].hand == ar::kLeft &&
              e[2].tag == 3);
    // One enemy sword for another (another type): out and in.
    ar::State c = b;
    c.hands[ar::kRight].tag = 9;
    n = ar::Diff(b, c, 8, e, 8);
    Check("another enemy sword: out and in", n == 2 && e[0].kind == ar::Kind::Unequipped &&
                                                 e[0].tag == 8 && e[1].kind == ar::Kind::Equipped &&
                                                 e[1].tag == 9);
    // Ownership.
    n = ar::Diff(S(ar::Item::Nothing, ar::Item::Nothing), S(ar::Item::Nothing, ar::Item::Nothing, false, false), 9, e, 8);
    Check("lost both: katana then tanto", n == 2 && e[0].kind == ar::Kind::Lost &&
                                              e[0].item == ar::Item::Katana && e[0].hand == -1 &&
                                              e[1].kind == ar::Kind::Lost && e[1].item == ar::Item::Tanto);
    n = ar::Diff(S(ar::Item::Nothing, ar::Item::Nothing, false, false),
                 S(ar::Item::Katana, ar::Item::Nothing, true, false), 10, e, 8);
    Check("found the katana and drew it: Equipped, then Owned",
          n == 2 && e[0].kind == ar::Kind::Equipped && e[1].kind == ar::Kind::Owned &&
              e[1].item == ar::Item::Katana);
    // A full change keeps within the cap.
    n = ar::Diff(S(ar::Item::Katana, ar::Item::Tanto), S(ar::Item::Foreign, ar::Item::Gear, false, false), 11, e, 3);
    Check("capped at most", n == 3);
}

void TestBus() {
    ar::Bus bus;
    ar::Cursor all = bus.Subscribe(ar::kAllKinds);
    ar::Cursor owns = bus.Subscribe(ar::Bit(ar::Kind::Owned) | ar::Bit(ar::Kind::Lost));
    bus.Publish(ar::Event{ar::Kind::Equipped, ar::Item::Katana, 0, 0, 1, 0});
    bus.Publish(ar::Event{ar::Kind::Lost, ar::Item::Katana, -1, 0, 2, 0});
    ar::Event e;
    Check("all: first", bus.Next(all, &e) && e.kind == ar::Kind::Equipped && e.id == 1);
    Check("all: second", bus.Next(all, &e) && e.kind == ar::Kind::Lost && e.id == 2);
    Check("all: done", !bus.Next(all, &e));
    Check("owns: only the loss", bus.Next(owns, &e) && e.kind == ar::Kind::Lost && !bus.Next(owns, &e));
    ar::Cursor late = bus.Subscribe(ar::kAllKinds);
    Check("a late cursor sees only what follows", !bus.Next(late, &e));
    ar::Cursor slow = bus.Subscribe(ar::kAllKinds);
    for (int i = 0; i < 70; ++i) bus.Publish(ar::Event{ar::Kind::Equipped, ar::Item::Tanto, 1, 0, 3, 0});
    int read = 0;
    while (bus.Next(slow, &e)) ++read;
    Check("overflow: the ring's newest only, the rest counted missed",
          read == static_cast<int>(ar::Bus::kSize) && slow.missed == 70 - ar::Bus::kSize);
    Check("counts", bus.count(ar::Kind::Equipped) == 71 && bus.count(ar::Kind::Lost) == 1);
}

void TestArms() {
    ar::Arms arms;
    Check("not fed before the first hands", !arms.Fed());
    ar::Cursor c = arms.Subscribe(ar::kAllKinds);
    Check("the first hands: nothing held, no event",
          arms.SetHands(H(ar::Item::Nothing), H(ar::Item::Nothing), 1) == 0 && arms.Fed());
    Check("a draw", arms.SetHands(H(ar::Item::Katana), H(ar::Item::Nothing), 2) == 1);
    Check("the same again: none", arms.SetHands(H(ar::Item::Katana), H(ar::Item::Nothing), 3) == 0);
    ar::Kit none;
    none.katana = false;
    none.tanto = false;
    Check("the kit: two losses", arms.SetKit(none, 4) == 2);
    Check("the hands are kept when the kit changes", arms.Get().hands[ar::kRight].item == ar::Item::Katana);
    Check("the kit is kept when the hands change",
          arms.SetHands(H(ar::Item::Foreign, 7), H(ar::Item::Nothing), 5) == 2 && !arms.Get().kit.katana);
    ar::Event e;
    int n = 0;
    ar::Kind kinds[8];
    while (arms.Next(c, &e) && n < 8) kinds[n++] = e.kind;
    Check("the events in order", n == 5 && kinds[0] == ar::Kind::Equipped && kinds[1] == ar::Kind::Lost &&
                                     kinds[2] == ar::Kind::Lost && kinds[3] == ar::Kind::Unequipped &&
                                     kinds[4] == ar::Kind::Equipped);
    Check("counts by kind", arms.Count(ar::Kind::Equipped) == 2 && arms.Count(ar::Kind::Lost) == 2);
    char line[160];
    ar::Event d{ar::Kind::Equipped, ar::Item::Foreign, ar::kLeft, 8, 0, 4};
    ar::Describe(d, line, sizeof(line));
    Check("describe a hand", std::strstr(line, "equipped an enemy's weapon (left hand, tag 8)") != nullptr);
    ar::Event o{ar::Kind::Owned, ar::Item::Katana, -1, 0, 0, 5};
    ar::Describe(o, line, sizeof(line));
    Check("describe a kit", std::strcmp(line, "#5 owned the katana") == 0);
}

void TestMode() {
    ar::Mode m = ar::ParseMode(false, "tanto");
    Check("no file: off", !m.noKatana && !m.keepTanto);
    Check("no file: owns both", ar::KitFor(m).katana && ar::KitFor(m).tanto);
    m = ar::ParseMode(true, "");
    Check("an empty file: no katana, no tanto", m.noKatana && !ar::KitFor(m).katana && !ar::KitFor(m).tanto);
    m = ar::ParseMode(true, "  Tanto\r\n");
    Check("`tanto`: keeps the tanto", m.noKatana && m.keepTanto && !ar::KitFor(m).katana && ar::KitFor(m).tanto);
    m = ar::ParseMode(true, "off");
    Check("`off`: as without the file", !m.noKatana && ar::KitFor(m).katana);
    m = ar::ParseMode(true, "tantos, whatever");
    Check("unknown words: ignored", m.noKatana && !m.keepTanto);
}

void TestDecisions() {
    // The defense events' weapon: the hand's thing, never "the katana" by default.
    Check("defense: katana", ar::DefenseWeaponOf(ar::Item::Katana) == defense::Weapon::Katana);
    Check("defense: tanto", ar::DefenseWeaponOf(ar::Item::Tanto) == defense::Weapon::Tanto);
    Check("defense: enemy's", ar::DefenseWeaponOf(ar::Item::Foreign) == defense::Weapon::Foreign);
    Check("defense: empty hand is the hands", ar::DefenseWeaponOf(ar::Item::Nothing) == defense::Weapon::Hands);
    Check("defense: a gadget is the hands", ar::DefenseWeaponOf(ar::Item::Gear) == defense::Weapon::Hands);
    // The hit's lender.
    Check("lender: the katana's object first", ar::ChooseLender(0x10, 0x20, 0x30) == ar::Lender::Katana);
    Check("lender: the tanto's with no katana object", ar::ChooseLender(0, 0x20, 0x30) == ar::Lender::Tanto);
    Check("lender: the last seen", ar::ChooseLender(0, 0, 0x30) == ar::Lender::Seen);
    Check("lender: none", ar::ChooseLender(0, 0, 0) == ar::Lender::None);
    Check("lender object", ar::LenderObject(ar::Lender::Tanto, 0, 0x20, 0x30) == 0x20 &&
                               ar::LenderObject(ar::Lender::None, 1, 2, 3) == 0);
    ar::Kit own;
    ar::Kit none;
    none.katana = false;
    none.tanto = false;
    ar::Kit tantoOnly;
    tantoOnly.katana = false;
    // The draw and the belt.
    Check("draw: owned katana", ar::MayDrawFromHip(own, ar::Item::Katana));
    Check("draw: no katana owned, none from the hip", !ar::MayDrawFromHip(none, ar::Item::Katana));
    Check("draw: the tanto when kept", ar::MayDrawFromHip(tantoOnly, ar::Item::Tanto) &&
                                           !ar::MayDrawFromHip(tantoOnly, ar::Item::Katana));
    Check("belt: shown when owned", ar::ShowOnBelt(own, ar::Item::Katana) && !ar::ShowOnBelt(none, ar::Item::Katana));
    // The game's moves.
    Check("game moves: the owned katana in hand", ar::MayStartGameMove(ar::Item::Katana, own));
    Check("game moves: never the tanto", !ar::MayStartGameMove(ar::Item::Tanto, own));
    Check("game moves: never an enemy's sword", !ar::MayStartGameMove(ar::Item::Foreign, own));
    Check("game moves: never the bare hands", !ar::MayStartGameMove(ar::Item::Nothing, own));
    Check("game moves: never with no katana owned", !ar::MayStartGameMove(ar::Item::Katana, none));
    Check("LB to the game: only with a katana", ar::MayPassBlockToGame(own) && !ar::MayPassBlockToGame(none));
    Check("pull: an unowned katana is not pulled", !ar::MayPull(none, ar::Item::Katana) &&
                                                       ar::MayPull(none, ar::Item::Foreign) &&
                                                       ar::MayPull(own, ar::Item::Katana));
    // Mushin, Iai: a blade in the hand.
    Check("strike: an enemy's sword is ready", ar::StrikeReady(S(ar::Item::Foreign, ar::Item::Nothing, false, false)));
    Check("strike: the tanto is ready", ar::StrikeReady(S(ar::Item::Nothing, ar::Item::Tanto)));
    Check("strike: empty hands are not", !ar::StrikeReady(S(ar::Item::Nothing, ar::Item::Nothing)));
    Check("strike: a gadget is not", !ar::StrikeReady(S(ar::Item::Gear, ar::Item::Gear)));
    Check("blood: blades only", ar::Bleeds(ar::Item::Foreign) && ar::Bleeds(ar::Item::Tanto) &&
                                    !ar::Bleeds(ar::Item::Nothing) && !ar::Bleeds(ar::Item::Gear));
}

void TestGlobal() {
    Check("one global", &ar::Global() == &ar::Global());
}

}  // namespace

int main() {
    TestState();
    TestDiff();
    TestBus();
    TestArms();
    TestMode();
    TestDecisions();
    TestGlobal();
    std::printf("jin_arms_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
