// Offline checks for the PSVR2 Sense work (game/SenseControls.h, game/ControlsCard.h): which
// controllers, the draw's hand, the katana's grip grace, the touch gate and the first-run card.
// Run:
//   build\bin\psvr2_selftest.exe
#include <cstdio>

#include "game/ControlsCard.h"
#include "game/SenseControls.h"

namespace {
int g_failed = 0;
void Check(const char* name, bool ok) {
    std::printf("%s %s\n", ok ? "ok  " : "FAIL", name);
    g_failed += ok ? 0 : 1;
}

using namespace tsv;

void TestPick() {
    Check("controller: no file is Auto", sense::ParsePick(false, "sense\n") == sense::Pick::Auto);
    Check("controller: sense", sense::ParsePick(true, "sense\n") == sense::Pick::Sense);
    Check("controller: PSVR2", sense::ParsePick(true, "  PSVR2\r\n") == sense::Pick::Sense);
    Check("controller: another word is Auto", sense::ParsePick(true, "touch\n") == sense::Pick::Auto);
    Check("controller: a comment is Auto", sense::ParsePick(true, "# sense\n") == sense::Pick::Auto);
}

void TestDetect() {
    const char* why = nullptr;
    Check("detect: a Quest over Link says nothing",
          !sense::DetectSense("Oculus Quest3", "Oculus", "/user/hand/left/input/thumbrest/touch (Touch Controller Thumbrest); ", "", &why));
    Check("detect: Index under SteamVR says nothing",
          !sense::DetectSense("SteamVR/OpenXR : lighthouse", "SteamVR/OpenXR", "/user/hand/left/input/thumbstick/touch (Index Controller Thumbstick); ", ""));
    Check("detect: a PlayStation system name",
          sense::DetectSense("SteamVR/OpenXR : playstation_vr2", "SteamVR/OpenXR", "", "", &why));
    Check("detect: a Sense controller source",
          sense::DetectSense("SteamVR/OpenXR", "SteamVR/OpenXR", "/user/hand/left/input/thumbstick/touch (PS VR2 Sense Controller Left Stick); ", ""));
    Check("detect: the launcher's PSVR2 headset pick",
          sense::DetectSense("SteamVR/OpenXR", "SteamVR/OpenXR", "", "eye 2000 2040\n# launcher-pick psvr2 110\n"));
    Check("detect: another pick is nothing",
          !sense::DetectSense("SteamVR/OpenXR", "SteamVR/OpenXR", "", "# launcher-pick quest3 100\n"));
}

void TestHand() {
    using sense::Hand;
    Check("hand: no file is Auto", sense::ParseHand(false, "left") == Hand::Auto);
    Check("hand: right", sense::ParseHand(true, "Right\n") == Hand::Right);
    Check("hand: left", sense::ParseHand(true, "left\n") == Hand::Left);
    Check("hand: Auto off Sense is either hand (as before)", sense::Effective(Hand::Auto, false) == Hand::Either);
    Check("hand: Auto on Sense is Right", sense::Effective(Hand::Auto, true) == Hand::Right);
    Check("hand: Left stays Left on Sense", sense::Effective(Hand::Left, true) == Hand::Left);
    Check("hand: Right stays Right off Sense", sense::Effective(Hand::Right, false) == Hand::Right);
    Check("hand: either hand may draw", sense::LeftMayDraw(Hand::Either) && sense::RightMayDraw(Hand::Either));
    Check("hand: Right: the left may not", !sense::LeftMayDraw(Hand::Right) && sense::RightMayDraw(Hand::Right));
    Check("hand: Left: the right may not", sense::LeftMayDraw(Hand::Left) && !sense::RightMayDraw(Hand::Left));
}

void TestGrace() {
    // Not the katana (or not Sense): exactly the grip as read.
    {
        sense::KatanaGripGrace g;
        bool same = true;
        const bool seq[] = {true, false, true, false, false};
        uint64_t t = 1000;
        for (bool p : seq) same = same && g.Update(p, p ? 0.9f : 0.1f, false, t += 11) == p;
        Check("grace: off the katana the grip is as read", same);
    }
    // A dip under half that stays over the floor: kept as long as it lasts.
    {
        sense::KatanaGripGrace g;
        uint64_t t = 1000;
        sense::KatanaGripGrace::Event e;
        g.Update(true, 0.9f, true, t);
        bool kept = true;
        for (int i = 0; i < 50; ++i) kept = kept && g.Update(false, 0.35f, true, t += 11, &e);
        Check("grace: a squeeze at 0.35 keeps the katana", kept && g.keeping());
        g.Update(true, 0.8f, true, t += 11, &e);
        Check("grace: back over half says so", e.back && e.low < 0.36f && !g.keeping());
    }
    // A bounce to 0 shorter than the grace: kept.
    {
        sense::KatanaGripGrace g;
        uint64_t t = 1000;
        sense::KatanaGripGrace::Event e;
        g.Update(true, 1.0f, true, t);
        const bool a = g.Update(false, 0.0f, true, t += 11, &e);
        const bool first = e.kept;
        const bool b = g.Update(false, 0.0f, true, t += 60);
        const bool c = g.Update(true, 1.0f, true, t += 11, &e);
        Check("grace: a 70 ms bounce to 0 keeps the katana", a && b && c && first && e.back);
    }
    // An open hand: dropped kGraceMs after it went under the floor.
    {
        sense::KatanaGripGrace g;
        uint64_t t = 1000;
        sense::KatanaGripGrace::Event e;
        g.Update(true, 1.0f, true, t);
        const uint64_t start = t + 11;
        bool held = g.Update(false, 0.05f, true, t = start, &e);
        uint64_t droppedAt = 0;
        for (int i = 0; i < 30 && held; ++i) {
            held = g.Update(false, 0.0f, true, t += 11, &e);
            if (!held) droppedAt = t;
        }
        Check("grace: an open hand drops it", !held && e.letGo);
        Check("grace: after the grace, not much later",
              droppedAt - start >= sense::kGraceMs && droppedAt - start < sense::kGraceMs + 12);
        Check("grace: and stays dropped", !g.Update(false, 0.0f, true, t += 11));
    }
    // A slow loosening: kept over the floor, then the grace under it.
    {
        sense::KatanaGripGrace g;
        uint64_t t = 1000;
        g.Update(true, 1.0f, true, t);
        g.Update(false, 0.3f, true, t += 11);
        g.Update(false, 0.25f, true, t += 300);
        const bool still = g.Update(false, 0.15f, true, t += 11);
        const bool gone = !g.Update(false, 0.15f, true, t += sense::kGraceMs);
        Check("grace: loosening past the floor drops after the grace", still && gone);
    }
    // Not known (a lost controller): the grace only.
    {
        sense::KatanaGripGrace g;
        uint64_t t = 1000;
        g.Update(true, 1.0f, true, t);
        const bool a = g.Update(false, -1.0f, true, t += 11);
        const bool b = !g.Update(false, -1.0f, true, t += sense::kGraceMs);
        Check("grace: a squeeze not known keeps it for the grace only", a && b);
    }
    // A grip never held on the katana is not made held.
    {
        sense::KatanaGripGrace g;
        Check("grace: no grip, nothing held", !g.Update(false, 0.4f, true, 1000));
    }
    // The katana gone from the hand ends the grace at once.
    {
        sense::KatanaGripGrace g;
        uint64_t t = 1000;
        g.Update(true, 1.0f, true, t);
        g.Update(false, 0.3f, true, t += 11);
        Check("grace: the katana gone, the grip as read", !g.Update(false, 0.3f, false, t += 11) && !g.keeping());
    }
}

void TestTouch() {
    Check("touch: off Sense always", sense::TouchBuzzAllowed(false, 0.0f, 0.0f));
    Check("touch: Sense, nothing squeezed: none", !sense::TouchBuzzAllowed(true, 0.1f, 0.2f));
    Check("touch: Sense, the grip squeezed", sense::TouchBuzzAllowed(true, 0.5f, 0.0f));
    Check("touch: Sense, the trigger squeezed", sense::TouchBuzzAllowed(true, 0.0f, 0.3f));
    Check("touch: Sense, not known: none", !sense::TouchBuzzAllowed(true, -1.0f, -1.0f));
}

void TestCard() {
    for (int s = 0; s < 2; ++s) {
        const auto lines = controlscard::Lines(s == 1);
        bool fit = lines.size() <= 10;
        bool ascii = true;
        bool neutral = true;
        for (const auto& l : lines) {
            fit = fit && l.size() <= controlscard::kMaxLetters;
            for (const char c : l) ascii = ascii && static_cast<unsigned char>(c) < 0x80;
            neutral = neutral && l.find(" he ") == std::string::npos && l.find(" his ") == std::string::npos &&
                      l.find("Jin") == std::string::npos;
        }
        Check(s ? "card (Sense): 10 lines at most, each fits" : "card: 10 lines at most, each fits", fit);
        Check("card: plain letters (the panel's font)", ascii);
        Check("card: gender-neutral", neutral);
    }
    bool yard = false, recenter = false, guide = false, stick = false;
    for (const auto& l : controlscard::Lines(true)) {
        yard = yard || l.find("Menu > Training:") != std::string::npos;
        recenter = recenter || l.find("Recenter") != std::string::npos;
        guide = guide || l.find("Settings > Controls.") != std::string::npos;
        stick = stick || l.find("thumb on the stick") != std::string::npos;
    }
    Check("card: the yard, the guide, recenter and the thumb on the stick", yard && recenter && guide && stick);

    Check("card: seen", controlscard::SeenFromText("played_s=40\r\ncontrols_card_seen=1\r\n"));
    Check("card: not seen", !controlscard::SeenFromText("guide_seen=1\ncontrols_card_seen=0\n"));
    {
        controlscard::FirstCard f;
        bool opened = false;
        int frames = 0;
        for (int i = 0; i < 300 && !opened; ++i, ++frames) opened = f.Update(false, true, true, 0.1f);
        Check("first card: opens after 20 s of play", opened && frames >= 200 && frames <= 202);
        Check("first card: once", !f.Update(false, true, true, 0.1f));
    }
    {
        controlscard::FirstCard f;
        for (int i = 0; i < 150; ++i) f.Update(false, true, true, 0.1f);
        f.Update(false, false, true, 0.1f);  // a cutscene: the count starts again
        bool opened = false;
        for (int i = 0; i < 150 && !opened; ++i) opened = f.Update(false, true, true, 0.1f);
        Check("first card: continuous play only", !opened);
        for (int i = 0; i < 100; ++i) opened = opened || f.Update(false, true, false, 0.1f);
        Check("first card: waits for free hands", !opened);
        Check("first card: then opens", f.Update(false, true, true, 0.1f));
    }
    {
        controlscard::FirstCard f;
        bool opened = false;
        for (int i = 0; i < 400; ++i) opened = opened || f.Update(true, true, true, 0.1f);
        Check("first card: seen never opens", !opened);
    }
}
}  // namespace

int main() {
    TestPick();
    TestDetect();
    TestHand();
    TestGrace();
    TestTouch();
    TestCard();
    std::printf("%s\n", g_failed ? "FAILED" : "all passed");
    return g_failed ? 1 : 0;
}
