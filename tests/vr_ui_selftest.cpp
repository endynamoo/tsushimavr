// Offline checks for the VR UI rework (src/xr/VrUi.h, src/xr/BodyFollow.h, docs/VR-UI-REWORK.md):
// vr_ui.txt's words, the HUD's base settings, the body-locked follow (HUD anchor and banners),
// the comfort box every HUD quad stays in, the banners' angles at their new distance, the letter
// sizes of the panels the player reads, and the shared panel look.
//
//   build\bin\vr_ui_selftest.exe

#include <cmath>
#include <cstdio>
#include <string>

#include "debug/DebugPanel.h"
#include "game/VrMainMenuPanel.h"
#include "game/VrMenu.h"
#include "xr/BodyFollow.h"
#include "xr/HudLayout.h"
#include "xr/VrUi.h"

using namespace tsv;
namespace dp = tsv::debugpanel;
namespace vm = tsv::vrmainmenu;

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

bool Near(float a, float b, float e = 1.0e-3f) { return std::fabs(a - b) <= e; }

constexpr float kDeg = vrui::kDeg;

void Words() {
    vrui::Settings s = vrui::Parse(false, "");
    Check("words: no file, not active", !vrui::Active(s));
    s = vrui::Parse(true, "");
    Check("words: an empty file is on, body-locked, shared look", vrui::Active(s) && s.body && s.sharedStyle && s.understood);
    Check("words: the ink look by default", s.inkStyle);
    {
        const vrui::Settings ink = vrui::Parse(true, "style ink"), shared = vrui::Parse(true, "style shared"),
                             old = vrui::Parse(true, "style old"), bad = vrui::Parse(true, "style paper");
        Check("words: style ink|shared|old", ink.inkStyle && ink.sharedStyle && ink.understood && !shared.inkStyle &&
                                                 shared.sharedStyle && shared.understood && !old.inkStyle &&
                                                 !old.sharedStyle && old.understood && !bad.understood && bad.inkStyle);
    }
    Check("words: the defaults", Near(s.hudTurn, 20.0f) && Near(s.hudSettle, 1.5f) && Near(s.hudFightTurn, 70.0f) &&
                                     Near(s.hudSize, 52.0f) && Near(s.hudUp, 6.0f) && Near(s.bannerDistance, 1.6f) &&
                                     Near(s.bannerScale, 1.0f) && Near(s.bannerTurn, 25.0f));
    s = vrui::Parse(true, vrui::kShippedText);
    Check("words: the shipped text is on", vrui::Active(s) && s.understood);
    s = vrui::Parse(true, "off\n");
    Check("words: off", s.there && !vrui::Active(s) && s.understood);
    s = vrui::Parse(true, "ON\r\nfollow HEAD  # as before\nstyle old\nhud_turn = 30, hud_size: 60\n");
    Check("words: any case, '=' and ':', a comment", vrui::Active(s) && !s.body && !s.sharedStyle &&
                                                       Near(s.hudTurn, 30.0f) && Near(s.hudSize, 60.0f) && s.understood);
    s = vrui::Parse(true, "hud_size 200 banner_distance 0.1 banner_scale 9 hud_up -50");
    Check("words: numbers clamped", Near(s.hudSize, 80.0f) && Near(s.bannerDistance, 0.5f) && Near(s.bannerScale, 2.0f) &&
                                        Near(s.hudUp, -10.0f));
    s = vrui::Parse(true, "follow sideways");
    Check("words: an unknown follow is not understood, body kept", !s.understood && s.body && vrui::Active(s));
    s = vrui::Parse(true, "hud_turn off");
    Check("words: a missing number is not understood, the next word still read", !s.understood && !vrui::Active(s));
    s = vrui::Parse(true, "wobble");
    Check("words: an unknown word", !s.understood && vrui::Active(s));
}

void HudBase() {
    const hud::Settings plain = vrui::HudBase(vrui::Parse(false, ""));
    const hud::Settings d;
    Check("hud: no vr_ui.txt, the old defaults", plain.followPitch == d.followPitch && Near(plain.size, d.size) &&
                                                     Near(plain.threshold, d.threshold) && Near(plain.fightTurn, 0.0f) &&
                                                     Near(plain.upMax, 90.0f));
    const hud::Settings base = vrui::HudBase(vrui::Parse(true, ""));
    Check("hud: body-locked: yaw only, 45 deg, 6 s, 70 in a fight, 52 deg, 6 up",
          !base.followPitch && Near(base.threshold, 20.0f) && Near(base.reanchor, 1.5f) && Near(base.fightTurn, 70.0f) &&
              Near(base.size, 52.0f) && Near(base.upMax, 6.0f));
    const hud::Settings head = vrui::HudBase(vrui::Parse(true, "follow head"));
    Check("hud: follow head keeps the old follow, still the size", head.followPitch && Near(head.threshold, d.threshold) &&
                                                                       Near(head.fightTurn, 0.0f) && Near(head.size, 52.0f));
    hud::Settings h = hud::Parse("", base);
    Check("hud: an empty hud.txt keeps the base", !h.followPitch && Near(h.size, 52.0f) && Near(h.fightTurn, 70.0f));
    h = hud::Parse("size = 40\nfollow_pitch = 1\nfight_turn = 0\nup_max = 20\n", base);
    Check("hud: hud.txt has the last word", h.followPitch && Near(h.size, 40.0f) && Near(h.fightTurn, 0.0f) &&
                                                Near(h.upMax, 20.0f));
    h = hud::Parse("", hud::Settings{});
    Check("hud: hud::Parse with no base, the defaults", h.followPitch && Near(h.size, 46.0f));
}

void Anchor() {
    const hud::Settings s = hud::Parse("", vrui::HudBase(vrui::Parse(true, "")));
    hud::Anchor a;
    a.Update(s, 0.0f, 0.0f, 0.01f);
    Check("anchor: placed at the horizon", a.placed && Near(a.pitch, 0.0f));
    // Looking down at the hands or up at the sky: never a glide (yaw only).
    bool glided = false;
    for (int i = 0; i < 1000; ++i) glided |= a.Update(s, 0.0f, (i % 2 ? -60.0f : 40.0f) * kDeg, 0.011f);
    Check("anchor: pitch alone never moves it", !glided && Near(a.pitch, 0.0f) && Near(a.yaw, 0.0f));
    // A look 15 deg aside for 1 s: stays (inside the 20 deg dead zone, under the 1.5 s settle; the
    // owner, 2026-12-16: "follow a little faster": they were 45 deg and 6 s).
    glided = false;
    for (int i = 0; i < 90; ++i) glided |= a.Update(s, 15.0f * kDeg, 0.0f, 0.011f);
    Check("anchor: 15 deg for 1 s, still", !glided && Near(a.yaw, 0.0f));
    // ... but 1.5 s brings it round.
    for (int i = 0; i < 300; ++i) glided |= a.Update(s, 15.0f * kDeg, 0.0f, 0.011f);
    Check("anchor: 15 deg for 3 s, it comes round", glided && std::fabs(a.yaw - 15.0f * kDeg) < 2.0f * kDeg);
    // A turn past 20: at once.
    hud::Anchor b;
    b.Update(s, 0.0f, 0.0f, 0.01f);
    Check("anchor: a 50 deg turn, a glide", b.Update(s, 50.0f * kDeg, 0.0f, 0.011f));
    // In a fight: 50 deg and 20 s looked away do nothing; 75 deg does.
    hud::Anchor f;
    f.Update(s, 0.0f, 0.0f, 0.01f, true);
    glided = false;
    for (int i = 0; i < 2000; ++i) glided |= f.Update(s, 50.0f * kDeg, -30.0f * kDeg, 0.011f, true);
    Check("anchor: in a fight, 50 deg for 20 s, still", !glided && Near(f.yaw, 0.0f));
    Check("anchor: in a fight, 75 deg, it comes round", f.Update(s, 75.0f * kDeg, 0.0f, 0.011f, true));
    // The old settings ignore the fight (fight_turn 0).
    const hud::Settings old;
    hud::Anchor o;
    o.Update(old, 0.0f, 0.0f, 0.01f, true);
    Check("anchor: the old settings glide past 30 in a fight", o.Update(old, 35.0f * kDeg, 0.0f, 0.011f, true));
}

// Angles (degrees) of a quad's middle from the head: yaw left positive, pitch up.
void Angles(const hud::Quad& q, const float head[3], float* yaw, float* pitch) {
    const float d[3] = {q.position[0] - head[0], q.position[1] - head[1], q.position[2] - head[2]};
    *yaw = std::atan2(-d[0], -d[2]) / kDeg;
    *pitch = std::atan2(d[1], std::sqrt(d[0] * d[0] + d[2] * d[2])) / kDeg;
}

void Comfort() {
    const hud::Settings s = hud::Parse("", vrui::HudBase(vrui::Parse(true, "")));
    hud::Anchor a;
    a.Update(s, 0.0f, 0.0f, 0.01f);
    const float head[3] = {0.0f, 1.6f, 0.0f};
    const float tan = std::tan(54.0f * kDeg);  // an eye about 108 deg wide, as the log reads
    for (float aspect : {0.5625f, 1.0f, 1.1f}) {
        const float tanV = tan * aspect;
        for (int i = 0; i < hud::kParts; ++i) {
            const hud::Part& p = hud::Parts()[i];
            const hud::Quad q = hud::PlacePart(s, a, head, tan, tanV, p);
            float yaw = 0.0f, pitch = 0.0f;
            Angles(q, head, &yaw, &pitch);
            const float halfW = std::atan(0.5f * q.width / s.distance) / kDeg;
            char name[96];
            std::snprintf(name, sizeof(name), "comfort: %s within 35 deg across (aspect %.2f)", p.name, aspect);
            Check(name, std::fabs(yaw) + halfW <= 35.0f);
            std::snprintf(name, sizeof(name), "comfort: %s's middle from -40 to +6 deg (aspect %.2f)", p.name, aspect);
            Check(name, pitch >= -40.0f && pitch <= s.upMax + 0.01f);
        }
        const float popupDeg = hud::PopupDegrees(s.popupScale, tan, s.popupMin);
        const hud::Quad pop = hud::PlacePopup(s, a, head, tan, tanV, hud::PopupPart(), popupDeg, -1.0f);
        float yaw = 0.0f, pitch = 0.0f;
        Angles(pop, head, &yaw, &pitch);
        Check("comfort: the pop-ups no higher than hud_up", pitch <= s.upMax + 0.01f);
        const hud::Quad banner = hud::PlacePopup(s, a, head, tan, tanV, hud::BannerPart(),
                                                 hud::PopupDegrees(s.bannerScale, tan, s.popupMin), s.bannerYaw);
        Angles(banner, head, &yaw, &pitch);
        Check("comfort: the HUD's banner to the right, low", yaw < 0.0f && yaw > -35.0f && pitch <= s.upMax);
    }
    // The old settings leave the pop-ups where they were (no cap).
    const hud::Settings old;
    const float tan2 = std::tan(54.0f * kDeg);
    const float deg = hud::PopupDegrees(old.popupScale, tan2, old.popupMin);
    float y0 = 0.0f, p0 = 0.0f;
    hud::PopupAngles(hud::PopupPart(), deg, 1.1f, -1.0f, &y0, &p0);
    hud::Anchor oa;
    oa.Update(old, 0.0f, 0.0f, 0.01f);
    float yaw = 0.0f, pitch = 0.0f;
    Angles(hud::PlacePopup(old, oa, head, tan2, tan2 * 1.1f, hud::PopupPart(), deg, -1.0f), head, &yaw, &pitch);
    Check("comfort: the old pop-ups uncapped (about 12 deg up)", pitch > 10.0f && Near(pitch, p0, 0.05f));
}

void Follower() {
    bodyfollow::Follower f;
    f.Update(0.0f, 25.0f * kDeg, 0.0f, 0.35f, 0.011f);
    bool glided = false;
    for (int i = 0; i < 500; ++i) glided |= f.Update(((i % 20) - 10) * kDeg, 25.0f * kDeg, 0.0f, 0.35f, 0.011f);
    Check("follow: head jitter within the dead zone moves nothing", !glided && Near(f.yaw, 0.0f));
    glided = f.Update(40.0f * kDeg, 25.0f * kDeg, 0.0f, 0.35f, 0.011f);
    Check("follow: past the dead zone, a glide", glided && f.gliding);
    for (int i = 0; i < 500; ++i) f.Update(40.0f * kDeg, 25.0f * kDeg, 0.0f, 0.35f, 0.011f);
    Check("follow: it settles where the head looks", !f.gliding && std::fabs(f.yaw - 40.0f * kDeg) < 1.0f * kDeg);
    // Across the +-180 seam.
    bodyfollow::Follower w;
    w.Update(175.0f * kDeg, 25.0f * kDeg, 0.0f, 0.35f, 0.011f);
    Check("follow: 10 deg across the seam is within the dead zone",
          !w.Update(-175.0f * kDeg, 25.0f * kDeg, 0.0f, 0.35f, 0.011f));
    Check("follow: a bad dt is no step", !w.Update(-175.0f * kDeg, 25.0f * kDeg, 0.0f, 0.35f, NAN) &&
                                             Near(w.yaw, 175.0f * kDeg, 1.0e-3f));
}

void Banners() {
    const float head[3] = {0.0f, 1.6f, 0.0f};
    // The old banner: as it was (0.9 m, 26 cm, following the head's pitch).
    const dp::Settings old = dp::BannerSettings(20.0f, -30.0f);
    const dp::Pose p0 = dp::PlaceBanner(head, 0.0f, 0.0f, old, dp::kItemBanner);
    Check("banner: the old size and distance", Near(p0.width, dp::kBannerWidthM) && Near(old.distance, 0.9f) && !old.body);
    dp::Follow f0;
    f0.Update(0.0f, -40.0f * kDeg, old, 0.011f);
    Check("banner: the old one follows the head's pitch", Near(f0.pitch, -70.0f * kDeg, 1.0e-3f));
    // The rework: 1.6 m (2026-12-18: further away; 1.1 before), the same angle, body-locked.
    const vrui::Settings v = vrui::Parse(true, "");
    dp::BannerPlace place;
    place.body = v.body;
    place.distance = v.bannerDistance;
    place.scale = v.bannerScale;
    place.turnDeg = v.bannerTurn;
    place.sharedStyle = v.sharedStyle;
    const dp::Settings s = dp::BannerSettings(20.0f, -26.0f, place);
    for (const dp::BannerStyle* style : {&dp::kItemBanner, &dp::kTwoRowBanner}) {
        const dp::Pose a = dp::PlaceBanner(head, 0.0f, 0.0f, old, *style);
        const dp::Pose b = dp::PlaceBanner(head, 0.0f, 0.0f, s, *style);
        Check("banner: 1.6 m at the same angle as at 0.9 m",
              Near(vrui::AngleDeg(a.width, 0.9f), vrui::AngleDeg(b.width, 1.6f), 0.05f) &&
                  Near(vrui::AngleDeg(a.height, 0.9f), vrui::AngleDeg(b.height, 1.6f), 0.05f));
        const float letter = vrui::LetterDeg(static_cast<float>(7 * style->textScale), static_cast<float>(style->widthPx),
                                             b.width, 1.6f);
        Check("banner: its capital letters at least 0.6 deg", letter >= vrui::kComfortLetterDeg);
    }
    const float dist = std::sqrt(std::pow(dp::PlaceBanner(head, 0.0f, 0.0f, s).position[0] - head[0], 2.0f) +
                                 std::pow(dp::PlaceBanner(head, 0.0f, 0.0f, s).position[1] - head[1], 2.0f) +
                                 std::pow(dp::PlaceBanner(head, 0.0f, 0.0f, s).position[2] - head[2], 2.0f));
    Check("banner: 1.6 m from the eyes", Near(dist, 1.6f, 1.0e-3f));
    dp::Follow f;
    f.Update(0.0f, 0.0f, s, 0.011f);
    Check("banner: placed 20 deg left, 26 deg under the horizon", Near(f.yaw, 20.0f * kDeg, 1.0e-3f) &&
                                                                       Near(f.pitch, -26.0f * kDeg, 1.0e-3f));
    for (int i = 0; i < 300; ++i) f.Update(((i % 10) - 5) * kDeg, -45.0f * kDeg, s, 0.011f);
    Check("banner: a glance down and small turns: still in the world", Near(f.yaw, 20.0f * kDeg, 1.0e-3f) &&
                                                                         Near(f.pitch, -26.0f * kDeg, 1.0e-3f));
    for (int i = 0; i < 400; ++i) f.Update(90.0f * kDeg, 0.0f, s, 0.011f);
    Check("banner: a big turn brings it round", std::fabs(f.yaw - 110.0f * kDeg) < 1.0f * kDeg);
}

void Letters() {
    // The in-game VR menu and the main menu: 960 px for 0.96 m at 1.2 m; the smallest text is
    // the note scale.
    const float note = vrui::LetterDeg(static_cast<float>(7 * dp::style::kNoteScale), static_cast<float>(vm::kWidth),
                                       vm::kWidthM, vm::kDistance);
    Check("letters: the menus' notes at least 0.6 deg", note >= vrui::kComfortLetterDeg);
    const float row = vrui::LetterDeg(static_cast<float>(7 * dp::style::kRowScale), static_cast<float>(vm::kWidth),
                                      vm::kWidthM, vm::kDistance);
    Check("letters: the menus' rows at least 0.9 deg", row >= 0.9f);
    Check("letters: the menus 1 to 1.5 m away", vm::kDistance >= 1.0f && vm::kDistance <= 1.5f);
    Check("angle: 1 m tall at 1 m is 53 deg", Near(vrui::AngleDeg(1.0f, 1.0f), 53.13f, 0.01f));
    Check("angle: the same angle size", Near(vrui::SameAngleSize(0.26f, 0.9f, 1.1f), 0.26f * 1.1f / 0.9f));
}

void Style() {
    Check("style: the menus take the shared colours",
          vm::kBack.r == dp::style::kBack.r && vm::kEdge.g == dp::style::kEdge.g && vm::kPaper.b == dp::style::kPaper.b &&
              vm::kNote.a == dp::style::kNote.a);
    dp::Canvas c(dp::kBannerMaxW, dp::kBannerMaxH, false);
    dp::DrawBanner(&c, "Got: new item", dp::kItemBanner, true);
    const int w = dp::kItemBanner.widthPx, h = dp::kItemBanner.heightPx;
    Check("style: the shared banner has the menus' edge", c.pixels[static_cast<size_t>(w - 1)] == c.Pack(dp::style::kEdge) &&
                                                             c.pixels[static_cast<size_t>((h - 1) * c.width + w / 2)] ==
                                                                 c.Pack(dp::style::kEdge));
    Check("style: its bar the note colour", c.pixels[static_cast<size_t>((h / 2) * c.width + 2)] == c.Pack(dp::style::kNote));
    dp::Canvas o(dp::kBannerMaxW, dp::kBannerMaxH, false);
    dp::DrawBanner(&o, "Got: new item", dp::kItemBanner);
    Check("style: the old banner as before (gold bar)",
          o.pixels[static_cast<size_t>((h / 2) * o.width + 2)] == o.Pack({235, 190, 90, 255}));
}

// R6 to R11's words: their defaults, and off restoring the old UI. R7 (the wrist) was dropped:
// its words are read and ignored, never "not understood".
void WordsPart2() {
    vrui::Settings s = vrui::Parse(true, "");
    Check("words 2: the defaults", s.sharpHud && Near(s.guideDistance, 1.1f) && Near(s.menuGlide, 0.25f) &&
                                       s.subtitlesOwn && Near(s.subtitlePitch, -15.0f) &&
                                       Near(s.subtitleTurn, 20.0f) && !s.vrPrompts && s.understood && !s.droppedWrist);
    // R11's prompts: the game's own by default since the owner, 2026-12-16 ("drive everything back
    // through the new VR UI"); `prompts vr` brings the mod's words back.
    Check("words 2: prompts vr", vrui::VrPrompts(vrui::Parse(true, "prompts vr")) &&
                                     vrui::Parse(true, "prompts vr").understood);
    Check("words 2: all on with the file", vrui::SharpHud(s) && vrui::SubtitlesOwn(s) && !vrui::VrPrompts(s) &&
                                               Near(vrui::GuideDistance(s), 1.1f) && Near(vrui::MenuGlide(s), 0.25f));
    for (const char* text : {"off", "off\nsubtitles own"}) {
        const vrui::Settings o = vrui::Parse(true, text);
        Check("words 2: off brings back the old UI", !vrui::SharpHud(o) && !vrui::SubtitlesOwn(o) &&
                                                         !vrui::VrPrompts(o) && Near(vrui::GuideDistance(o), 0.8f) &&
                                                         Near(vrui::MenuGlide(o), 0.0f));
    }
    const vrui::Settings none = vrui::Parse(false, "");
    Check("words 2: no file, the old UI", Near(vrui::GuideDistance(none), 0.8f) && !vrui::SharpHud(none) &&
                                              !vrui::VrPrompts(none));
    s = vrui::Parse(true, "hud_texture old subtitles row prompts game menu_glide 0 "
                          "guide_distance 1.3 subtitle_pitch -20 subtitle_turn 30");
    Check("words 2: each word read", s.understood && !s.sharpHud && !s.subtitlesOwn && !s.vrPrompts &&
                                         Near(s.menuGlide, 0.0f) && Near(s.guideDistance, 1.3f) &&
                                         Near(s.subtitlePitch, -20.0f) && Near(s.subtitleTurn, 30.0f));
    s = vrui::Parse(true, "guide_distance 9 subtitle_pitch 10 menu_glide -1");
    Check("words 2: numbers clamped", Near(s.guideDistance, 2.0f) && Near(s.subtitlePitch, 0.0f) &&
                                          Near(s.menuGlide, 0.0f));
    s = vrui::Parse(true, "subtitles maybe");
    Check("words 2: an unknown choice is not understood", !s.understood && s.subtitlesOwn);
    // R7 dropped: an old file's wrist words are skipped quietly (one log line, VrUiFile.cpp), the
    // words around them still read.
    s = vrui::Parse(true, "wrist yes wrist_hud hide wrist_glance 50 wrist_cut 0.9 guide_distance 1.3 "
                          "wrist no subtitles row wrist_hud keep");
    Check("words 2: the dropped wrist words ignored, the rest read",
          s.understood && s.droppedWrist && Near(s.guideDistance, 1.3f) && !s.subtitlesOwn);
    s = vrui::Parse(true, "wrist subtitles row");
    Check("words 2: a bare wrist word does not eat the next word",
          s.understood && s.droppedWrist && !s.subtitlesOwn);
    s = vrui::Parse(true, "wrist_cut menu_glide 1");
    Check("words 2: a wrist number missing does not eat the next word",
          s.understood && s.droppedWrist && Near(s.menuGlide, 1.0f));
}

// R6: the HUD's image.
void HudImage() {
    const vrui::HudImage old = vrui::OldHudImage(2016, 2160);
    Check("image: the old one (the eye's shape, 1600 wide, one level)", old.width == 1600 && old.height == 1714 &&
                                                                             old.mips == 1);
    const vrui::HudImage sharp = vrui::SharpHudImage(2560, 1440);
    Check("image: sharp is the game's own 2560 x 1440", sharp.width == 2560 && sharp.height == 1440);
    Check("image: sharp has a mip chain, its last level at least 16 pixels",
          sharp.mips >= 4 && sharp.mips <= vrui::kSharpMostMips && (1440u >> (sharp.mips - 1)) >= vrui::kSharpLeastMip);
    const vrui::HudImage big = vrui::SharpHudImage(5120, 2880);
    Check("image: at most 3840 wide, the shape kept", big.width == 3840 && big.height == 2160);
    Check("image: 16:9 kept (the old one was 62 % across, 119 % down)",
          Near(static_cast<float>(sharp.height) / sharp.width, 1440.0f / 2560.0f, 1.0e-3f));
    Check("image: no size, nothing", vrui::SharpHudImage(0, 0).width == 0 && vrui::SharpHudImage(32, 32).width == 0);
    // A pixel of the game's for a pixel of the HUD's: the old one gave a 2560-wide image's 16 px
    // text 10 px across.
    Check("image: the sharp one keeps the game's text pixels", sharp.width >= 2560u && old.width * 100u / 2560u < 63u);
    // The runtime gets one level, never the chain (Virtual Desktop, 2026-12-15: the HUD "split in
    // half and flipped" with a 2688 x 2880 chain of 6 levels handed to it).
    Check("image: the old one draws straight into the runtime's image",
          old.swapWidth == old.width && old.swapHeight == old.height && old.lod == 0.0f);
    const vrui::HudImage flat = vrui::SharpHudImage(2560, 1440, 2016, 2160);
    Check("image: 16:9 sharp: the runtime's image the game's shape, the old width",
          flat.swapWidth == 1600 && flat.swapHeight == 900);
    Check("image: 16:9 sharp: sampled between levels 0 and 1 (2560 / 1600)",
          Near(flat.lod, std::log2(2560.0f / 1600.0f), 1.0e-3f));
    // Native stereo: the game's UI target is the eye's own portrait image (log 2026-12-15).
    const vrui::HudImage portrait = vrui::SharpHudImage(2688, 2880, 2688, 2880);
    const vrui::HudImage portraitOld = vrui::OldHudImage(2688, 2880);
    Check("image: portrait 2688 x 2880: drawn at its own size and shape",
          portrait.width == 2688 && portrait.height == 2880 && portrait.mips == vrui::kSharpMostMips);
    Check("image: portrait: the runtime's image as the old one (1600 x 1714), the same shape",
          portrait.swapWidth == portraitOld.width && portrait.swapHeight == portraitOld.height &&
              portrait.swapWidth == 1600 && portrait.swapHeight == 1714);
    Check("image: portrait: sampled at level log2(2688 / 1600)",
          Near(portrait.lod, std::log2(2880.0f / 1714.0f), 2.0e-3f) && portrait.lod > 0.7f && portrait.lod < 0.8f);
    // Each runtime pixel reads the same place of the drawn image (no half, no flip): its corners
    // and middle, and the banner's rectangle (u 0.65-1.00, v 0.36-0.72) in both images.
    float u = 0.0f, v = 0.0f;
    vrui::SharpSampleUv(portrait, 0, 0, &u, &v);
    Check("image: portrait: the top left reads the top left", u < 0.001f && v < 0.001f);
    vrui::SharpSampleUv(portrait, portrait.swapWidth - 1, portrait.swapHeight - 1, &u, &v);
    Check("image: portrait: the bottom right reads the bottom right", u > 0.999f && v > 0.999f);
    bool monotonic = true;
    float lastU = -1.0f, lastV = -1.0f;
    for (uint32_t x = 0; x < portrait.swapWidth; x += 7) {
        vrui::SharpSampleUv(portrait, x, x * portrait.swapHeight / portrait.swapWidth, &u, &v);
        monotonic &= u > lastU && v > lastV && (x < portrait.swapWidth / 2) == (u < 0.5f);
        lastU = u;
        lastV = v;
    }
    Check("image: portrait: across and down in step, the left half from the left half", monotonic);
    const uint32_t bannerX0 = static_cast<uint32_t>(0.65f * portrait.swapWidth + 0.5f);
    const uint32_t bannerY1 = static_cast<uint32_t>(0.72f * portrait.swapHeight + 0.5f);
    vrui::SharpSampleUv(portrait, bannerX0, bannerY1, &u, &v);
    Check("image: portrait: the banner's rectangle reads the banner's part", Near(u, 0.65f, 1.0e-3f) &&
                                                                                Near(v, 0.72f, 1.0e-3f));
    Check("image: lod never past the last level", vrui::SharpHudImage(3840, 64, 100, 100).lod <=
                                                     static_cast<float>(vrui::SharpHudImage(3840, 64, 100, 100).mips - 1));
}

// R8: the controls guide.
void Guide() {
    const float head[3] = {0.0f, 1.7f, 0.0f};
    const float q[4] = {0.0f, 0.0f, 0.0f, 1.0f};
    const prompt::Panel old = vrmenu::Menu::Place(head, q);
    const prompt::Panel now = vrmenu::Menu::Place(head, q, vrui::GuideDistance(vrui::Parse(true, "")));
    Check("guide: 1.1 m ahead (was 0.8)", Near(-now.centre[2], 1.1f) && Near(-old.centre[2], 0.8f));
    const float a0 = vrui::AngleDeg(2.0f * old.right[0], 0.8f), a1 = vrui::AngleDeg(2.0f * now.right[0], 1.1f);
    Check("guide: the same angle across", Near(a0, a1, 0.01f));
    const float d0 = std::atan2(old.centre[1] - head[1], 0.8f), d1 = std::atan2(now.centre[1] - head[1], 1.1f);
    Check("guide: the same angle under the eyes", Near(d0, d1, 1.0e-4f));
    Check("guide: as tall for its width", Near(now.up[1] / now.right[0], old.up[1] / old.right[0], 1.0e-4f));
    // A ray through a quarter of the way across hits the same uv at either distance.
    for (const prompt::Panel* p : {&old, &now}) {
        vrmenu::Ray ray{};
        ray.valid = true;
        ray.origin[0] = 0.0f;
        ray.origin[1] = head[1];
        ray.origin[2] = 0.0f;
        const float tx = 0.5f * p->right[0], ty = p->centre[1] - head[1];
        ray.dir[0] = tx, ray.dir[1] = ty, ray.dir[2] = p->centre[2];
        const float n = std::sqrt(tx * tx + ty * ty + p->centre[2] * p->centre[2]);
        for (float& d : ray.dir) d /= n;
        float u = 0.0f, v = 0.0f, dist = 0.0f;
        Check("guide: a laser a quarter across hits u 0.75", vrmenu::HitPanel(*p, ray, &u, &v, &dist) && Near(u, 0.75f, 1e-3f) &&
                                                                 Near(v, 0.5f, 1e-3f));
    }
    vrmenu::Menu menu;
    Check("guide: a menu opens at 0.8 m until told", Near(menu.distance(), 0.8f));
    menu.SetDistance(1.1f);
    Check("guide: told 1.1 m", Near(menu.distance(), 1.1f));
    const prompt::Panel bad = vrmenu::Menu::Place(head, q, NAN);
    Check("guide: a bad distance is the old one", Near(-bad.centre[2], 0.8f));
}

// R9: the in-game menu's glide.
void MenuGlideTests() {
    vm::HeadingGlide g;
    float fx = 0.0f, fz = -1.0f;
    Check("glide: none until started", !g.Update(0.011f, 0.25f, &fx, &fz));
    // From ahead (-Z) to the right (+X): 90 degrees.
    g.Start(0.0f, -1.0f, 1.0f, 0.0f);
    g.Update(0.011f, 0.25f, &fx, &fz);
    const float first = std::atan2(fx, -fz) / kDeg;
    Check("glide: the first frame moves a little, not all the way", first > 1.0f && first < 10.0f);
    float t = 0.011f;
    while (g.active() && t < 5.0f) {
        g.Update(0.011f, 0.25f, &fx, &fz);
        t += 0.011f;
    }
    Check("glide: there within about 2 s", !g.active() && t < 2.5f && Near(fx, 1.0f, 1e-3f) && Near(fz, 0.0f, 1e-3f));
    // Across the back: the short way.
    vm::HeadingGlide b;
    b.Start(std::sin(170.0f * kDeg), std::cos(170.0f * kDeg), std::sin(-170.0f * kDeg), std::cos(-170.0f * kDeg));
    b.Update(0.05f, 0.25f, &fx, &fz);
    const float yaw = std::atan2(fx, fz) / kDeg;
    Check("glide: across the back, the short way", std::fabs(yaw) > 170.0f);
    vm::HeadingGlide z;
    z.Start(0.0f, -1.0f, 1.0f, 0.0f);
    z.Update(0.011f, 0.0f, &fx, &fz);
    Check("glide: a time of 0 is the old jump", !z.active() && Near(fx, 1.0f, 1e-3f));
}

// R10: the subtitles' quad.
void Subtitles() {
    const hud::Settings s = hud::Parse("", vrui::HudBase(vrui::Parse(true, "")));
    const float head[3] = {0.0f, 1.6f, 0.0f};
    const float tan = std::tan(54.0f * kDeg);
    const hud::Part& sub = hud::Parts()[4];
    hud::Anchor a;
    a.Update(s, 0.0f, 0.0f, 0.01f);
    const hud::Quad row = hud::PlacePart(s, a, head, tan, tan, sub);
    const hud::Quad own = vrui::PlaceSubtitles(s, 0.0f, a.pitch, -15.0f, head, tan, tan, sub);
    float yaw = 0.0f, pitch = 0.0f, rowYaw = 0.0f, rowPitch = 0.0f;
    Angles(own, head, &yaw, &pitch);
    Angles(row, head, &rowYaw, &rowPitch);
    Check("subtitles: 15 deg under the horizon, in the middle", Near(pitch, -15.0f, 0.01f) && Near(yaw, 0.0f, 0.01f));
    Check("subtitles: higher than in the row (12 to 15 deg is the guidance)", rowPitch < -20.0f && pitch > rowPitch);
    Check("subtitles: the same size", Near(own.width, row.width) && Near(own.height, row.height));
    // Following gently: a small look aside keeps them; a big turn brings them round slowly.
    bodyfollow::Follower f;
    f.Update(0.0f, 20.0f * kDeg, vrui::kSubtitleSettleS, vrui::kSubtitleSmoothS, 0.011f);
    bool glided = false;
    for (int i = 0; i < 100; ++i) glided |= f.Update(15.0f * kDeg, 20.0f * kDeg, vrui::kSubtitleSettleS, vrui::kSubtitleSmoothS, 0.011f);
    Check("subtitles: a 15 deg look for 1 s keeps them", !glided && Near(f.yaw, 0.0f));
    glided = f.Update(40.0f * kDeg, 20.0f * kDeg, vrui::kSubtitleSettleS, vrui::kSubtitleSmoothS, 0.011f);
    f.Update(40.0f * kDeg, 20.0f * kDeg, vrui::kSubtitleSettleS, vrui::kSubtitleSmoothS, 0.1f);
    Check("subtitles: a 40 deg turn, a gentle glide (not there in 0.1 s)", glided && f.yaw > 0.0f && f.yaw < 20.0f * kDeg);
    const float letter = vrui::LetterDeg(16.0f, 2560.0f, 2.0f * s.distance * std::tan(0.5f * s.size * kDeg), s.distance);
    Check("subtitles: the game's 16 px text at least 0.3 deg", letter >= 0.3f);
}

// R11: the prompt line's words.
void Prompts() {
    for (bool downed : {false, true}) {
        const std::string t = vrui::PromptText(downed);
        const size_t cut = t.find('\n');
        Check("prompts: two rows", cut != std::string::npos && t.find('\n', cut + 1) == std::string::npos);
        Check("prompts: each row fits the two-row strip",
              static_cast<int>(cut) <= dp::BannerColumns(dp::kTwoRowBanner) &&
                  static_cast<int>(t.size() - cut - 1) <= dp::BannerColumns(dp::kTwoRowBanner));
        Check("prompts: no pad glyph or button name", t.find("(+)") == std::string::npos &&
                                                         t.find("PRESS") == std::string::npos &&
                                                         t.find("D-pad") == std::string::npos);
        Check("prompts: gender-neutral", t.find(" he ") == std::string::npos && t.find("Jin") == std::string::npos &&
                                             t.find(" his ") == std::string::npos);
        Check("prompts: the VR heal (the gourd, the trigger)", t.find("Gourd") != std::string::npos &&
                                                                  t.find("trigger") != std::string::npos);
    }
}

}  // namespace

int main() {
    Words();
    HudBase();
    Anchor();
    Comfort();
    Follower();
    Banners();
    Letters();
    Style();
    WordsPart2();
    HudImage();
    Guide();
    MenuGlideTests();
    Subtitles();
    Prompts();
    std::printf("vr_ui_selftest: %d checks, %d failed\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
