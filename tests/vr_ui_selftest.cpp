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
#include "xr/Wrist.h"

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
    Check("words: the defaults", Near(s.hudTurn, 45.0f) && Near(s.hudSettle, 6.0f) && Near(s.hudFightTurn, 70.0f) &&
                                     Near(s.hudSize, 52.0f) && Near(s.hudUp, 6.0f) && Near(s.bannerDistance, 1.1f) &&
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
          !base.followPitch && Near(base.threshold, 45.0f) && Near(base.reanchor, 6.0f) && Near(base.fightTurn, 70.0f) &&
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
    // A look 30 deg aside for 3 s: stays (the old one glided past 30 deg or after 3 s).
    glided = false;
    for (int i = 0; i < 270; ++i) glided |= a.Update(s, 30.0f * kDeg, 0.0f, 0.011f);
    Check("anchor: 30 deg for 3 s, still", !glided && Near(a.yaw, 0.0f));
    // ... but 6 s brings it round.
    for (int i = 0; i < 700; ++i) glided |= a.Update(s, 30.0f * kDeg, 0.0f, 0.011f);
    Check("anchor: 30 deg for 6 s, it comes round", glided && std::fabs(a.yaw - 30.0f * kDeg) < 2.0f * kDeg);
    // A turn past 45: at once.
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
    // The rework: 1.1 m, the same angle, body-locked.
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
        Check("banner: 1.1 m at the same angle as at 0.9 m",
              Near(vrui::AngleDeg(a.width, 0.9f), vrui::AngleDeg(b.width, 1.1f), 0.05f) &&
                  Near(vrui::AngleDeg(a.height, 0.9f), vrui::AngleDeg(b.height, 1.1f), 0.05f));
        const float letter = vrui::LetterDeg(static_cast<float>(7 * style->textScale), static_cast<float>(style->widthPx),
                                             b.width, 1.1f);
        Check("banner: its capital letters at least 0.6 deg", letter >= vrui::kComfortLetterDeg);
    }
    const float dist = std::sqrt(std::pow(dp::PlaceBanner(head, 0.0f, 0.0f, s).position[0] - head[0], 2.0f) +
                                 std::pow(dp::PlaceBanner(head, 0.0f, 0.0f, s).position[1] - head[1], 2.0f) +
                                 std::pow(dp::PlaceBanner(head, 0.0f, 0.0f, s).position[2] - head[2], 2.0f));
    Check("banner: 1.1 m from the eyes", Near(dist, 1.1f, 1.0e-3f));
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

// R6 to R11's words: their defaults, and off restoring the old UI.
void WordsPart2() {
    vrui::Settings s = vrui::Parse(true, "");
    Check("words 2: the defaults", s.sharpHud && s.wrist && s.wristHidesHud && Near(s.wristGlance, 45.0f) &&
                                       Near(s.wristCut, 0.92f) && Near(s.guideDistance, 1.1f) &&
                                       Near(s.menuGlide, 0.25f) && s.subtitlesOwn && Near(s.subtitlePitch, -15.0f) &&
                                       Near(s.subtitleTurn, 20.0f) && s.vrPrompts && s.understood);
    Check("words 2: all on with the file", vrui::SharpHud(s) && vrui::Wrist(s) && vrui::WristHidesHud(s) &&
                                               vrui::SubtitlesOwn(s) && vrui::VrPrompts(s) &&
                                               Near(vrui::GuideDistance(s), 1.1f) && Near(vrui::MenuGlide(s), 0.25f));
    for (const char* text : {"off", "off\nwrist yes\nsubtitles own"}) {
        const vrui::Settings o = vrui::Parse(true, text);
        Check("words 2: off brings back the old UI", !vrui::SharpHud(o) && !vrui::Wrist(o) && !vrui::WristHidesHud(o) &&
                                                         !vrui::SubtitlesOwn(o) && !vrui::VrPrompts(o) &&
                                                         Near(vrui::GuideDistance(o), 0.8f) && Near(vrui::MenuGlide(o), 0.0f));
    }
    const vrui::Settings none = vrui::Parse(false, "");
    Check("words 2: no file, the old UI", !vrui::Wrist(none) && Near(vrui::GuideDistance(none), 0.8f) &&
                                              !vrui::SharpHud(none) && !vrui::VrPrompts(none));
    s = vrui::Parse(true, "hud_texture old wrist no wrist_hud keep subtitles row prompts game menu_glide 0 "
                          "guide_distance 1.3 wrist_glance 50 wrist_cut 0.9 subtitle_pitch -20 subtitle_turn 30");
    Check("words 2: each word read", s.understood && !s.sharpHud && !s.wrist && !s.wristHidesHud && !s.subtitlesOwn &&
                                         !s.vrPrompts && Near(s.menuGlide, 0.0f) && Near(s.guideDistance, 1.3f) &&
                                         Near(s.wristGlance, 50.0f) && Near(s.wristCut, 0.9f) &&
                                         Near(s.subtitlePitch, -20.0f) && Near(s.subtitleTurn, 30.0f));
    Check("words 2: wrist_hud hide needs the wrist", !vrui::WristHidesHud(vrui::Parse(true, "wrist no")));
    s = vrui::Parse(true, "guide_distance 9 subtitle_pitch 10 wrist_cut 0.1 menu_glide -1");
    Check("words 2: numbers clamped", Near(s.guideDistance, 2.0f) && Near(s.subtitlePitch, 0.0f) &&
                                          Near(s.wristCut, 0.66f) && Near(s.menuGlide, 0.0f));
    s = vrui::Parse(true, "wrist maybe");
    Check("words 2: an unknown choice is not understood, kept", !s.understood && s.wrist);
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
}

// R7: the wrist's place, the glance, the picture, the cut.
void WristTests() {
    // Held as to read a watch: the left forearm across, the fingers to the right (+X), the back of
    // the hand up (+Y). The grip's -Z is +X, its -X is +Y, so its +Y is +Z (toward the player).
    // That turn: X -> -Y... its columns (grip X, Y, Z in the world) are (0,-1,0), (0,0,1), (-1,0,0).
    // As a quaternion: from the matrix.
    const float m[3][3] = {{0.0f, 0.0f, -1.0f}, {-1.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f}};  // rows
    float q[4];
    {
        const float trace = m[0][0] + m[1][1] + m[2][2];
        const float w = std::sqrt(std::fmax(0.0f, 1.0f + trace)) * 0.5f;
        q[3] = w;
        q[0] = (m[2][1] - m[1][2]) / (4.0f * w);
        q[1] = (m[0][2] - m[2][0]) / (4.0f * w);
        q[2] = (m[1][0] - m[0][1]) / (4.0f * w);
    }
    const float gripX[3] = {1.0f, 0.0f, 0.0f}, gripZ[3] = {0.0f, 0.0f, 1.0f};
    float x[3], z[3];
    vrui::Rotate(q, gripX, x);
    vrui::Rotate(q, gripZ, z);
    Check("wrist: the test's watch pose (palm down, fingers right)", Near(x[1], -1.0f, 1e-4f) && Near(z[0], -1.0f, 1e-4f));
    const float grip[3] = {0.0f, 1.2f, -0.35f};
    const vrui::WristPose p = vrui::PlaceWrist(grip, q);
    Check("wrist: its face up, toward the eyes", Near(p.normal[1], 1.0f, 1e-4f));
    Check("wrist: on the back of the hand, toward the elbow",
          Near(p.position[1], 1.2f + vrui::kWristOutM, 1e-4f) && Near(p.position[0], -vrui::kWristBackM, 1e-4f));
    float right[3];
    const float quadX[3] = {1.0f, 0.0f, 0.0f};
    vrui::Rotate(p.orientation, quadX, right);
    Check("wrist: its text runs along the forearm, left to right", Near(right[0], 1.0f, 1e-4f));
    float up[3];
    const float quadY[3] = {0.0f, 1.0f, 0.0f};
    vrui::Rotate(p.orientation, quadY, up);
    Check("wrist: its top away from the player", Near(up[2], -1.0f, 1e-4f));
    // The eyes above and behind it, looking down at it.
    const float head[3] = {0.0f, 1.65f, 0.0f};
    float look[3] = {p.position[0] - head[0], p.position[1] - head[1], p.position[2] - head[2]};
    vrui::Normalize(look);
    Check("wrist: glanced at (face to the eyes, the eyes on it)", vrui::Glanced(p, head, look, 45.0f, false));
    const float ahead[3] = {0.0f, 0.0f, -1.0f};
    Check("wrist: not while the eyes look ahead", !vrui::Glanced(p, head, ahead, 35.0f, false));
    // The hand turned palm up: the face points down, away from the eyes.
    const float flip[4] = {0.0f, 0.0f, 1.0f, 0.0f};  // 180 deg about the forearm's axis
    float q2[4];
    vrui::Multiply(q, flip, q2);
    const vrui::WristPose down = vrui::PlaceWrist(grip, q2);
    float look2[3] = {down.position[0] - head[0], down.position[1] - head[1], down.position[2] - head[2]};
    vrui::Normalize(look2);
    Check("wrist: not with the palm up", !vrui::Glanced(down, head, look2, 35.0f, false));
    // The hysteresis: a turn of 40 deg is out of 35 from hidden, in from shown.
    const float tilt = 40.0f * kDeg;
    const float roll[4] = {std::sin(0.5f * tilt), 0.0f, 0.0f, std::cos(0.5f * tilt)};  // about the world's X
    float q3[4];
    vrui::Multiply(roll, q, q3);
    const vrui::WristPose tilted = vrui::PlaceWrist(grip, q3);
    float toEyes[3] = {head[0] - tilted.position[0], head[1] - tilted.position[1], head[2] - tilted.position[2]};
    vrui::Normalize(toEyes);
    const float facing = std::acos(vrui::Dot(tilted.normal, toEyes)) / kDeg;
    float look3[3] = {-toEyes[0], -toEyes[1], -toEyes[2]};
    const bool fromHidden = vrui::Glanced(tilted, head, look3, facing - 3.0f, false);
    const bool fromShown = vrui::Glanced(tilted, head, look3, facing - 3.0f, true);
    Check("wrist: a few degrees more to stay shown (no flicker)", !fromHidden && fromShown);
    // The picture.
    vrui::Vitals v;
    v.healthRead = true;
    v.health = 50.0f;
    v.most = 200.0f;
    v.resolveRead = true;
    v.resolve = 2.5f;
    v.resolveMost = 4.0f;
    Check("wrist: health's share of the most seen", Near(vrui::HealthShare(v), 0.25f));
    Check("wrist: Resolve's pips (the most seen, at least 3)", vrui::ResolvePips(v) == 4);
    dp::Canvas c(wrist::kWidth, wrist::kHeight, false);
    wrist::Draw(&c, v);
    const int barY = wrist::kRowY[0] + 20;
    Check("wrist: the health bar filled a quarter",
          c.At(wrist::kBarX + wrist::kBarW / 8, barY) == c.Pack(wrist::kHealthLow) &&
              c.At(wrist::kBarX + wrist::kBarW * 3 / 4, barY) == c.Pack(wrist::kEmpty));
    const int pipY = wrist::kRowY[1] + 20;
    const int pipW = (wrist::kBarW - 3 * 4) / 4;
    Check("wrist: two pips and a half of Resolve",
          c.At(wrist::kBarX + 2, pipY) == c.Pack(dp::style::kNote) &&
              c.At(wrist::kBarX + 2 * (pipW + 4) + pipW / 4, pipY) == c.Pack(dp::style::kNote) &&
              c.At(wrist::kBarX + 2 * (pipW + 4) + pipW * 3 / 4, pipY) == c.Pack(wrist::kEmpty) &&
              c.At(wrist::kBarX + 3 * (pipW + 4) + 2, pipY) == c.Pack(wrist::kEmpty));
    Check("wrist: the shared panel's edge", c.At(0, 0) == c.Pack(dp::style::kEdge));
    vrui::Vitals same = v;
    same.health = 50.4f;
    Check("wrist: drawn again only when it changes", vrui::VitalsKey(same) == vrui::VitalsKey(v));
    same.resolve = 2.6f;
    Check("wrist: a tenth of Resolve changes it", vrui::VitalsKey(same) != vrui::VitalsKey(v));
    // Its letters at a reading distance of 40 cm.
    const float letter = vrui::LetterDeg(static_cast<float>(7 * wrist::kLabelScale), static_cast<float>(wrist::kWidth),
                                         vrui::kWristWidthM, 0.40f);
    Check("wrist: its letters at least 0.6 deg at 40 cm", letter >= vrui::kComfortLetterDeg);
    // The bottom left's quad cut above health and Resolve (v 0.95 and 0.97).
    const hud::Part& bl = hud::Parts()[0];
    const hud::Part cut = vrui::CutVitals(bl, 0.92f);
    Check("wrist: the bottom left ends above the Resolve pips", Near(cut.v1, 0.92f) && cut.v1 < 0.95f &&
                                                                    Near(cut.v0, bl.v0) && Near(cut.u1, bl.u1));
    Check("wrist: a cut outside the part changes nothing", Near(vrui::CutVitals(bl, 0.5f).v1, bl.v1));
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
    WristTests();
    Guide();
    MenuGlideTests();
    Subtitles();
    Prompts();
    std::printf("vr_ui_selftest: %d checks, %d failed\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
