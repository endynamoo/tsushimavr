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
    std::printf("vr_ui_selftest: %d checks, %d failed\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
