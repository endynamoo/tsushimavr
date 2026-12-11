// Offline checks for the game's UI in the eyes out of a fight (src/xr/WorldUi.h) and its
// hud.txt settings (src/xr/HudLayout.h), and that shaders/hud.hlsl has the eyes' modes.
//
//   build\bin\world_ui_selftest.exe

#include <cmath>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <string>

#include "xr/HudLayout.h"
#include "xr/WorldUi.h"

using namespace tsv;

namespace {

int g_checks = 0;
int g_failures = 0;

void Check(const char* name, bool ok, float value = 0.0f) {
    ++g_checks;
    if (!ok) {
        ++g_failures;
        std::printf("FAIL %s value=%.5f\n", name, value);
    }
}

void TestFight() {
    worldui::Signs none;
    Check("fight: nothing is no fight", !worldui::FightNow(none, 15.0f));
    worldui::Signs flag;
    flag.gameFlag = true;
    Check("fight: the game's flag", worldui::FightNow(flag, 15.0f));
    worldui::Signs near;
    near.nearest = 9.0f;
    Check("fight: a census enemy within the radius", worldui::FightNow(near, 15.0f));
    Check("fight: not beyond it", !worldui::FightNow(near, 8.0f));
    worldui::Signs attacking;
    attacking.nearest = 40.0f;
    attacking.attacking = 1;
    Check("fight: an enemy attacking, however far", worldui::FightNow(attacking, 15.0f));
    worldui::Signs nan;
    nan.nearest = NAN;
    Check("fight: NAN is no enemy", !worldui::FightNow(nan, 15.0f));

    worldui::FightHold hold;
    Check("hold: a sign is a fight", hold.Update(true, 0.016f));
    bool still = true;
    for (int i = 0; i < 150; ++i) still = still && hold.Update(false, 0.016f);  // 2.4 s
    Check("hold: still a fight 2.4 s after", still);
    for (int i = 0; i < 60; ++i) hold.Update(false, 0.016f);  // 3.4 s
    Check("hold: over after kFightHold", !hold.fight());
    Check("hold: NAN time keeps it", !hold.Update(false, NAN));
}

void TestWanted() {
    Check("wanted: prompts, no fight", worldui::Wanted(true, true, false));
    Check("wanted: not in a fight (glints stay out)", !worldui::Wanted(true, true, true));
    Check("wanted: in a fight with fight_clean = 0", worldui::Wanted(true, false, true));
    Check("wanted: never with prompts = 0", !worldui::Wanted(false, false, false) &&
                                                !worldui::Wanted(false, true, false));
}

void TestEase() {
    worldui::Ease ease;
    Check("ease: starts clean", ease.value() == 0.0f);
    float v = 0.0f;
    float last = 0.0f;
    bool rising = true;
    for (int i = 0; i < 9; ++i) {  // 0.144 s of 0.3
        v = ease.Update(true, 0.016f, 0.3f);
        rising = rising && v >= last;
        last = v;
    }
    Check("ease: half way is in between", v > 0.2f && v < 0.8f, v);
    Check("ease: it only rises", rising);
    for (int i = 0; i < 20; ++i) v = ease.Update(true, 0.016f, 0.3f);
    Check("ease: full after 0.3 s", v == 1.0f, v);
    // Smoothed: the first step is smaller than a linear one (no pop).
    worldui::Ease soft;
    const float first = soft.Update(true, 0.016f, 0.3f);
    Check("ease: no pop at the start", first < 0.016f / 0.3f, first);
    for (int i = 0; i < 30; ++i) v = ease.Update(false, 0.016f, 0.3f);
    Check("ease: back to clean", v == 0.0f, v);
    Check("ease: 0 s is at once", ease.Update(true, 0.016f, 0.0f) == 1.0f);
    Check("ease: a stall of NAN goes to the goal", ease.Update(false, NAN, 0.3f) == 0.0f);
}

void TestWhere() {
    // The quads' own parts (1) are left to the quads, the middle (0) is the eyes'.
    Check("where: the quads' mode is theirs", worldui::Where(1.0f, 0.0f) == 1.0f &&
                                                  worldui::Where(0.0f, 0.0f) == 0.0f);
    Check("where: the eyes skip the quads' parts", worldui::Where(1.0f, 1.0f) == 0.0f);
    Check("where: the eyes take the middle", worldui::Where(0.0f, 1.0f) == 1.0f);
    Check("where: the rim is shared, never doubled",
          std::fabs(worldui::Where(0.3f, 1.0f) + worldui::Where(0.3f, 0.0f) - 1.0f) < 1e-6f);
    Check("where: without quads the eyes take everything",
          worldui::Where(1.0f, 2.0f) == 1.0f && worldui::Where(0.0f, 2.0f) == 1.0f &&
              worldui::Where(0.4f, 2.0f) == 1.0f);
    Check("where: the modes", worldui::EyesMode(true) == 1.0f && worldui::EyesMode(false) == 2.0f);
}

void TestSettings() {
    const hud::Settings d = hud::Parse("");
    Check("settings: prompts on by default", d.prompts);
    Check("settings: fight_clean on by default", d.fightClean);
    Check("settings: radius 15 m, ease 0.3 s", d.fightRadius == 15.0f && d.promptsEase == 0.3f);
    const hud::Settings off = hud::Parse("prompts = 0\nfight_clean 0\nfight_radius 30\nprompts_ease 1");
    Check("settings: read", !off.prompts && !off.fightClean && off.fightRadius == 30.0f &&
                                off.promptsEase == 1.0f);
    const hud::Settings wild = hud::Parse("fight_radius 900\nprompts_ease -4");
    Check("settings: clamped", wild.fightRadius == 100.0f && wild.promptsEase == 0.0f);
}

// shaders/hud.hlsl draws the eyes' UI with the same code as the quads: its modes must be there,
// and it must stay straight code (hud_layout_selftest checks the rest).
void TestShader() {
    std::ifstream file(std::string(TSUSHIMAVR_SOURCE_DIR) + "/shaders/hud.hlsl", std::ios::binary);
    const std::string text((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
    Check("shader: hud.hlsl is there", !text.empty());
    Check("shader: the eyes skip the quads' parts",
          text.find("where = lerp(where, 1.0 - where, saturate(mask.w));") != std::string::npos);
    Check("shader: or take everything",
          text.find("where = lerp(where, 1.0, saturate(mask.w - 1.0));") != std::string::npos);
    Check("shader: no branches", text.find("if (") == std::string::npos);
}

// The prompt line in a fight (bout 202): Jin's health went 200, 120, 40, 1, 0 (downed for 10 s),
// then up with 1. The game's "LOW HEALTH" showed at 40 and 1.
void TestPromptLine() {
    worldui::PromptLine line;
    Check("prompt line: full health, not wanted", !line.Update(true, 200.0f, true, 0));
    Check("prompt line: 120 of 200, not wanted", !line.Update(true, 120.0f, true, 0));
    Check("prompt line: 40 of 200 is low", line.Update(true, 40.0f, true, 0));
    Check("prompt line: 1 is low", line.Update(true, 1.0f, true, 0));
    Check("prompt line: downed (life 2) at no health", line.Update(true, 0.0f, true, 2));
    Check("prompt line: downed even if the health is not read", line.Update(false, 0.0f, true, 2));
    Check("prompt line: never when dead (the game's death screen)",
          !line.Update(true, 0.0f, true, worldui::kLifeDead));
    Check("prompt line: still dead on a frame whose life state is not read",
          !line.Update(true, 0.0f, false, 0));
    {
        worldui::PromptLine never;
        Check("prompt line: no health with no life state ever read", never.Update(true, 0.0f, false, 0));
    }
    // The UI audit (13:17 session): downed, then frames where nothing is read: the line stays
    // (it flapped 78 times while Jin lay downed).
    line.Update(true, 0.0f, true, worldui::kLifeDowned);
    bool stays = true;
    for (int i = 0; i < 20; ++i) {
        stays = stays && line.Update(false, 1.0f, false, 0);
        stays = stays && line.Update(true, 0.0f, true, worldui::kLifeDowned);
    }
    Check("prompt line: a frame not read keeps it (no flapping while downed)", stays);
    Check("prompt line: got up and healed (read) lets it go",
          !line.Update(true, 200.0f, true, 0));
    Check("prompt line: still let go on a frame not read", !line.Update(false, 0.0f, false, 2));
    worldui::PromptLine fresh;
    Check("prompt line: nothing ever read, nothing wanted", !fresh.Update(false, 0.0f, false, 0));
    Check("prompt line: NAN health is not low", !fresh.Update(true, NAN, false, 0));
    // The most seen grows with upgrades; a save loaded hurt is not taken for full.
    worldui::PromptLine hurt;
    Check("prompt line: loaded at 50, low against the start's 200", hurt.Update(true, 50.0f, true, 0));
    worldui::PromptLine strong;
    strong.Update(true, 400.0f, true, 0);
    Check("prompt line: the most seen counts", strong.most() == 400.0f, strong.most());
    Check("prompt line: 100 of 400 is low", strong.Update(true, 100.0f, true, 0));
    Check("prompt line: 150 of 400 is not", !strong.Update(true, 150.0f, true, 0));

    // Its share: only where the eyes do not show the game's UI.
    Check("prompt share: out of a fight the eyes have it", worldui::PromptShare(1.0f, 1.0f) == 0.0f);
    Check("prompt share: in a fight, the quad", worldui::PromptShare(0.0f, 1.0f) == 1.0f);
    Check("prompt share: in a fight, not wanted", worldui::PromptShare(0.0f, 0.0f) == 0.0f);
    const float half = worldui::PromptShare(0.5f, 1.0f);
    Check("prompt share: in between while the eyes fade", half > 0.4f && half < 0.6f, half);
    Check("prompt share: clamped", worldui::PromptShare(-3.0f, 7.0f) == 1.0f);

    // The part itself: under the middle, above the subtitles, clear of the other parts, and in
    // the shader.
    const hud::Part& p = hud::PromptPart();
    Check("prompt part: holds the bout 202 line (v 0.59 to 0.63, u 0.37 to 0.63)",
          p.u0 <= 0.37f && p.u1 >= 0.63f && p.v0 <= 0.59f && p.v1 >= 0.63f);
    Check("prompt part: below the middle of the view", p.v0 > 0.5f && p.below);
    const hud::Part* parts = hud::Parts();
    bool clear = true;
    for (int i = 0; i < hud::kParts; ++i) {
        const hud::Part& q = parts[i];
        clear = clear && !(p.u0 < q.u1 && q.u0 < p.u1 && p.v0 < q.v1 && q.v0 < p.v1);
    }
    Check("prompt part: overlaps no other part", clear);
    const float pitch = hud::PartPitch(hud::Valid(hud::Settings{}), p);
    const float subtitles = hud::PartPitch(hud::Valid(hud::Settings{}), parts[4]);
    Check("prompt part: below the eyes, above the subtitles", pitch < -15.0f && pitch > subtitles,
          pitch);
    Check("prompt part: straight ahead", std::fabs(hud::PartYaw(hud::Valid(hud::Settings{}), p)) < 1.0e-4f);
    std::ifstream file(std::string(TSUSHIMAVR_SOURCE_DIR) + "/shaders/hud.hlsl", std::ios::binary);
    const std::string text((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
    char rect[96];
    std::snprintf(rect, sizeof(rect), "PartAlpha(uv, float4(%.2f, %.2f, %.2f, %.2f)) * prompt", p.u0,
                  p.v0, p.u1, p.v1);
    Check("shader: the prompt line's rectangle, times its share", text.find(rect) != std::string::npos);
}

}  // namespace

int main() {
    TestFight();
    TestWanted();
    TestEase();
    TestPromptLine();
    TestWhere();
    TestSettings();
    TestShader();
    std::printf("worldui: self-test %s checks=%d failures=%d\n", g_failures ? "FAILED" : "PASSED",
                g_checks, g_failures);
    return g_failures ? 1 : 0;
}
