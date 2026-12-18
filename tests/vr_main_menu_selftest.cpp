// Offline checks for the VR main menu (docs/VR-MAIN-MENU.md): the realm's constants and its CPU
// colour (render/MenuRealm.h); the panel's buttons, its place and the lasers' hits, and the
// menu's state machine (game/VrMainMenu.h, VrMainMenuPanel.h); main_menu.txt's `vr`, Auto
// load in tsushimavr_state.txt, the boot's decision, holding B, and the seamless boot's stages
// with the menu up (game/SeamlessBoot.h); the 3D lobby's words, meshes, budget, camera and laser
// lights (render/MenuLobby.h).
//
//   build/bin/vr_main_menu_selftest.exe

#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "game/MainMenu.h"
#include "game/SeamlessBoot.h"
#include "game/VrMainMenu.h"
#include "game/VrMainMenuPanel.h"
#include "render/MenuLobby.h"
#include "render/MenuRealm.h"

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

bool Near(float a, float b, float eps = 1.0e-4f) { return std::fabs(a - b) <= eps; }

// --- The realm ----------------------------------------------------------------------------

namespace mr = tsv::menurealm;

mr::Constants Eye(const float q[4], float floorY = -1.6f) {
    const float at[3] = {0.0f, 0.0f, 0.0f};
    mr::Anchor anchor;  // at the origin, facing -Z
    return mr::Pack(at, q, -1.0f, 1.0f, 1.0f, -1.0f, floorY, anchor, 3.0f, 1.0f);
}

float Light(const mr::cpu::Rgb& c) { return c.r + c.g + c.b; }

void TestRealmPack() {
    const float identity[4] = {0.0f, 0.0f, 0.0f, 1.0f};
    const mr::Constants c = Eye(identity);
    Check("realm: identity: right is +X", Near(c.right[0], 1.0f) && Near(c.right[1], 0.0f) && Near(c.right[2], 0.0f));
    Check("realm: identity: up is +Y", Near(c.up[1], 1.0f));
    Check("realm: identity: back is +Z", Near(c.back[2], 1.0f));
    Check("realm: the pillar 25 m ahead (-Z)", Near(c.pillarX, 0.0f) && Near(c.pillarZ, -mr::kPillarAhead));
    // A quarter turn left (about +Y): forward becomes -X, back +X.
    const float s = std::sqrt(0.5f);
    const float left[4] = {0.0f, s, 0.0f, s};
    const mr::Constants l = Eye(left);
    Check("realm: turned left: back is +X", Near(l.back[0], 1.0f, 1e-3f) && Near(l.back[2], 0.0f, 1e-3f));
    Check("realm: turned left: right is -Z", Near(l.right[2], -1.0f, 1e-3f));
    // A quaternion not of unit length is normalised.
    const float big[4] = {0.0f, 0.0f, 0.0f, 3.0f};
    Check("realm: the orientation is normalised", Near(Eye(big).back[2], 1.0f));
    const float zero[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    Check("realm: no orientation: straight ahead", Near(Eye(zero).back[2], 1.0f));
    Check("realm: the constants are the shader's 24 floats", sizeof(mr::Constants) == 24 * sizeof(float));
}

void TestRealmDirection() {
    const float identity[4] = {0.0f, 0.0f, 0.0f, 1.0f};
    const mr::Constants c = Eye(identity);
    float d[3];
    mr::cpu::Direction(c, 0.5f, 0.5f, d);
    Check("realm: the middle pixel looks ahead (-Z)", Near(d[2], -1.0f) && Near(d[0], 0.0f) && Near(d[1], 0.0f));
    mr::cpu::Direction(c, 0.5f, 0.0f, d);
    Check("realm: the top row looks up", d[1] > 0.6f);
    mr::cpu::Direction(c, 0.0f, 0.5f, d);
    Check("realm: the left column looks left", d[0] < -0.6f);
}

void TestRealmColours() {
    const float identity[4] = {0.0f, 0.0f, 0.0f, 1.0f};
    // Looking up (pitch +80 degrees about X): the sky overhead is near black.
    const float a = 80.0f * 3.14159265f / 180.0f;
    const float upQ[4] = {std::sin(a / 2.0f), 0.0f, 0.0f, std::cos(a / 2.0f)};
    const mr::cpu::Rgb sky = mr::cpu::Shade(Eye(upQ), 0.5f, 0.5f);
    Check("realm: overhead is dark", Light(sky) < 0.05f);
    // Straight ahead at the horizon: the pillar is there, bright red.
    const mr::cpu::Rgb ahead = mr::cpu::Shade(Eye(identity), 0.5f, 0.5f);
    Check("realm: the pillar ahead is bright", ahead.r > 0.5f);
    Check("realm: the pillar is red", ahead.r > 3.0f * ahead.g && ahead.r > 3.0f * ahead.b);
    // Behind (turned round): the horizon haze, no pillar.
    const float backQ[4] = {0.0f, 1.0f, 0.0f, 0.0f};
    const mr::cpu::Rgb behind = mr::cpu::Shade(Eye(backQ), 0.5f, 0.5f);
    Check("realm: behind is dimmer than the pillar", Light(behind) < Light(ahead));
    // Looking down (pitch -60): the ground, dark red.
    const float b = -60.0f * 3.14159265f / 180.0f;
    const float downQ[4] = {std::sin(b / 2.0f), 0.0f, 0.0f, std::cos(b / 2.0f)};
    const mr::cpu::Rgb ground = mr::cpu::Shade(Eye(downQ), 0.5f, 0.5f);
    Check("realm: the ground is reddish", ground.r >= ground.g && ground.r >= ground.b);
    Check("realm: the ground is not bright", Light(ground) < 1.0f);
    // Every pixel of a coarse grid, from a few headings: finite, never negative.
    bool finite = true;
    int flakes = 0;
    const float turns[3][4] = {{0, 0, 0, 1}, {0, 1, 0, 0}, {std::sin(a / 2.0f), 0, 0, std::cos(a / 2.0f)}};
    for (const auto& q : turns) {
        const mr::Constants c = Eye(q);
        for (int y = 0; y <= 40; ++y) {
            for (int x = 0; x <= 40; ++x) {
                const mr::cpu::Rgb p = mr::cpu::Shade(c, x / 40.0f, y / 40.0f);
                finite = finite && std::isfinite(p.r) && std::isfinite(p.g) && std::isfinite(p.b) && p.r >= 0.0f &&
                         p.g >= 0.0f && p.b >= 0.0f;
                if (p.r > 0.3f && p.r < 0.9f && p.g > 0.05f) ++flakes;
            }
        }
    }
    Check("realm: every pixel finite and not negative", finite);
    Check("realm: some paper flakes are seen", flakes > 0);
    // The eye under the floor (a bad floor): no ground, no fault.
    const mr::cpu::Rgb under = mr::cpu::Shade(Eye(downQ, 0.5f), 0.5f, 0.5f);
    Check("realm: an eye under the floor is still finite", std::isfinite(Light(under)));
}


// --- The 3D lobby (render/MenuLobby.h) -------------------------------------------------------

namespace ml = tsv::menulobby;

void TestLobbyWords() {
    const ml::Settings none = ml::FromText("");
    Check("lobby: no words: 3D, density 1, MSAA 4", none.on && Near(none.density, 1.0f) && none.msaa == 4);
    Check("lobby: `lobby flat` is flat", !ml::FromText("vr on\nlobby flat\n").on);
    Check("lobby: the last word wins", ml::FromText("lobby flat\nlobby 3d\n").on);
    Check("lobby: a comment is not read", ml::FromText("# lobby flat\n").on);
    Check("lobby: `LOBBY 2D` (any case) is flat", !ml::FromText("LOBBY 2D\r\n").on);
    Check("lobby: `lobbyx flat` is not the word", ml::FromText("lobbyx flat\n").on);
    Check("lobby: density read", Near(ml::FromText("lobby_density 0.5\n").density, 0.5f));
    Check("lobby: density held to 0..3", Near(ml::FromText("lobby_density 9\n").density, 3.0f) &&
                                             Near(ml::FromText("lobby_density -2\n").density, 0.0f));
    Check("lobby: a bad density keeps 1", Near(ml::FromText("lobby_density lots\n").density, 1.0f));
    Check("lobby: MSAA read", ml::FromText("lobby_msaa 8\n").msaa == 8 && ml::FromText("lobby_msaa 1\n").msaa == 1);
    Check("lobby: a bad MSAA keeps 4", ml::FromText("lobby_msaa 3\n").msaa == 4);
    Check("lobby: `vr off` does not touch it", ml::FromText("vr off\n").on);
    Check("lobby: density 0: no scraps, no embers", ml::Flakes(0.0f) == 0 && ml::Embers(0.0f) == 0);
    Check("lobby: density 1", ml::Flakes(1.0f) == ml::kFlakesAtOne && ml::Embers(1.0f) == ml::kEmbersAtOne);
    Check("lobby: density 3 held to the most", ml::Flakes(3.0f) <= ml::kMostFlakes && ml::Embers(3.0f) <= ml::kMostEmbers);
}

void TestLobbyMesh() {
    const ml::Mesh m = ml::Build();
    bool parts = true;
    uint32_t total = 0;
    for (int p = 0; p < ml::kParts; ++p) {
        parts = parts && m.part[p].count > 0 && m.part[p].count % 3 == 0 && m.part[p].first == total;
        total += m.part[p].count;
    }
    Check("lobby mesh: every part has whole triangles, in order", parts && total == m.v.size());
    const uint32_t most = m.TrianglesAnEye(ml::kMostFlakes, ml::kMostEmbers);
    std::printf("  lobby mesh: %s\n", ml::Describe(m, ml::Flakes(1.0f), ml::Embers(1.0f), 4, 1600, 1700).c_str());
    std::printf("  lobby mesh: %u triangles an eye at the most density (budget %u)\n", most, ml::kTriangleBudget);
    Check("lobby mesh: within the triangle budget at the most density", most <= ml::kTriangleBudget);
    Check("lobby mesh: the mask has detail", m.Triangles(ml::kMask) > 3000);
    bool finite = true, unit = true;
    for (const ml::Vertex& v : m.v) {
        for (int i = 0; i < 3; ++i) finite = finite && std::isfinite(v.p[i]) && std::isfinite(v.n[i]) && std::isfinite(v.c[i]);
        for (int i = 0; i < 4; ++i) finite = finite && std::isfinite(v.extra[i]);
        const float n = std::sqrt(v.n[0] * v.n[0] + v.n[1] * v.n[1] + v.n[2] * v.n[2]);
        unit = unit && std::fabs(n - 1.0f) < 0.02f;
    }
    Check("lobby mesh: every vertex finite", finite);
    Check("lobby mesh: every normal of unit length", unit);
    // The ground: nothing under the ground, the dais' top at the floor, nothing tall but the stones.
    bool ground = true;
    float top = -1.0f;
    for (uint32_t i = m.part[ml::kGround].first; i < m.part[ml::kGround].first + m.part[ml::kGround].count; ++i) {
        const ml::Vertex& v = m.v[i];
        ground = ground && v.p[1] >= -ml::kDrop - 0.03f && v.p[1] < 3.5f;
        if (std::fabs(v.p[0]) < 0.5f && std::fabs(v.p[2]) < 0.5f) top = std::fmax(top, v.p[1]);
    }
    Check("lobby mesh: the ground's pieces sit on the ground", ground);
    Check("lobby mesh: the dais' top at the real floor (the ensō 3 mm on it)", top >= 0.0f && top < 0.01f);
    // The mask: high in the sky, ahead, facing the player (its normals mostly toward +z).
    float lowest = 1.0e9f, facing = 0.0f, glow = 0.0f, lowestAngle = 90.0f;
    for (uint32_t i = m.part[ml::kMask].first; i < m.part[ml::kMask].first + m.part[ml::kMask].count; ++i) {
        const ml::Vertex& v = m.v[i];
        lowest = std::fmin(lowest, v.p[1]);
        // Seen from eyes 1.65 m over the menu's spot.
        lowestAngle = std::fmin(lowestAngle, std::atan2(v.p[1] - 1.65f, -v.p[2]) * 57.29578f);
        facing += v.n[2];
        glow = std::fmax(glow, v.extra[2]);
    }
    Check("lobby mesh: the mask is above the panel's sight (its chin over 20 m up)", lowest > 20.0f);
    Check("lobby mesh: the mask faces the player", facing > 0.0f);
    // The torii's lintel, 1.2 m ahead, tops out about 26 degrees up at its middle (the panel's
    // middle 10 cm under the eyes): the mask's chin is over it.
    std::printf("  lobby mesh: the mask's lowest point %.1f degrees over the eyes\n", lowestAngle);
    Check("lobby mesh: the mask's chin clears the torii from the eyes (over 25 degrees up)", lowestAngle > 25.0f);
    Check("lobby mesh: the mask's eyes glow", glow > 0.3f);
    // The frame: its posts reach the floor; nothing of it inside the panel's rectangle in front of it.
    int feet = 0;
    bool clear = true;
    for (uint32_t i = m.part[ml::kFrame].first; i < m.part[ml::kFrame].first + m.part[ml::kFrame].count; ++i) {
        const ml::Vertex& v = m.v[i];
        if (v.extra[1] < -5.0f) ++feet;
        // A vertex on the panel's edge (anchor +-1) is outside it (its offset points out) or behind it.
        if (std::fabs(v.extra[0]) == 1.0f && v.extra[0] * v.p[0] < 0.0f && v.p[2] > 0.0f &&
            std::fabs(v.extra[1]) < 1.0f) {
            clear = false;
        }
    }
    Check("lobby mesh: the torii's posts stand on the floor", feet >= 8);
    Check("lobby mesh: the torii keeps out of the panel's face", clear);
}

void TestLobbyCamera() {
    const float at[3] = {0.0f, 1.6f, 0.0f};
    const float identity[4] = {0.0f, 0.0f, 0.0f, 1.0f};
    float m[16];
    ml::ViewProjection(at, identity, -1.0f, 1.0f, 1.0f, -1.0f, m);
    float clip[4];
    const float ahead[3] = {0.0f, 1.6f, -10.0f};
    ml::Transform(m, ahead, clip);
    Check("lobby camera: ahead is in the middle", Near(clip[0] / clip[3], 0.0f) && Near(clip[1] / clip[3], 0.0f));
    Check("lobby camera: ahead's depth between 0 and 1", clip[2] / clip[3] > 0.0f && clip[2] / clip[3] < 1.0f);
    const float left[3] = {-10.0f, 1.6f, -10.0f};  // 45 degrees left: the edge of a 90 degree fov
    ml::Transform(m, left, clip);
    Check("lobby camera: the left edge at x -1", Near(clip[0] / clip[3], -1.0f, 1e-3f));
    const float up[3] = {0.0f, 11.6f, -10.0f};
    ml::Transform(m, up, clip);
    Check("lobby camera: the top edge at y +1", Near(clip[1] / clip[3], 1.0f, 1e-3f));
    const float nearP[3] = {0.0f, 1.6f, -ml::kNear};
    ml::Transform(m, nearP, clip);
    Check("lobby camera: the near plane at depth 0", Near(clip[2] / clip[3], 0.0f, 1e-4f));
    const float behind[3] = {0.0f, 1.6f, 5.0f};
    ml::Transform(m, behind, clip);
    Check("lobby camera: behind the eye is clipped (w < 0)", clip[3] < 0.0f);
    // Turned a quarter left (about +Y): -X is ahead, in the middle.
    const float s = std::sqrt(0.5f);
    const float turned[4] = {0.0f, s, 0.0f, s};
    ml::ViewProjection(at, turned, -1.0f, 1.0f, 1.0f, -1.0f, m);
    const float west[3] = {-10.0f, 1.6f, 0.0f};
    ml::Transform(m, west, clip);
    Check("lobby camera: turned left, -X in the middle", Near(clip[0] / clip[3], 0.0f, 1e-3f) && clip[3] > 0.0f);
    // The same eye as the realm's rays: the realm's pixel (u, v) looks where the lobby projects to it.
    const float tilt[4] = {0.1f, 0.3f, 0.05f, 0.95f};
    const mr::Constants rc = mr::Pack(at, tilt, -0.9f, 1.1f, 0.8f, -1.2f, 0.0f, mr::Anchor{}, 0.0f, 1.0f);
    float d[3];
    mr::cpu::Direction(rc, 0.3f, 0.7f, d);
    ml::ViewProjection(at, tilt, -0.9f, 1.1f, 0.8f, -1.2f, m);
    const float p[3] = {at[0] + d[0] * 5.0f, at[1] + d[1] * 5.0f, at[2] + d[2] * 5.0f};
    ml::Transform(m, p, clip);
    const float u = (clip[0] / clip[3] + 1.0f) * 0.5f, v = (1.0f - clip[1] / clip[3]) * 0.5f;
    Check("lobby camera: the meshes land where the realm's rays look (both eyes alike)", Near(u, 0.3f, 1e-3f) &&
                                                                                           Near(v, 0.7f, 1e-3f));
}

void TestLobbyPlaces() {
    mr::Anchor anchor;
    anchor.x = 2.0f;
    anchor.z = -1.0f;
    anchor.forwardX = 1.0f;  // facing +X
    anchor.forwardZ = 0.0f;
    const float at[3] = {2.0f, 1.6f, -1.0f};
    const float identity[4] = {0.0f, 0.0f, 0.0f, 1.0f};
    const ml::Constants c = ml::EyeConstants(at, identity, -1, 1, 1, -1, 0.1f, anchor, 0.0f, 1.0f);
    const float pillar[3] = {0.0f, 0.0f, -ml::kPillarAhead};
    float w[3];
    ml::LocalToWorld(c, pillar, w);
    Check("lobby places: the pillar's mesh stands where the realm draws its beam",
          Near(w[0], c.pillarX, 1e-3f) && Near(w[2], c.pillarZ, 1e-3f) && Near(w[1], 0.1f));
    const float right[3] = {1.0f, 0.0f, 0.0f};
    ml::LocalToWorld(c, right, w);
    // Facing +X (a quarter turn right of -Z), its right is +Z, as the panel's (VrMainMenuPanel.h Place).
    Check("lobby places: the lobby's right is right of the heading (facing +X: +Z)", Near(w[0], 2.0f) && Near(w[2], 0.0f));
    Check("lobby places: the constants are the shader's 60 floats", sizeof(ml::Constants) == 60 * sizeof(float));
}

void TestLobbyLaserHit() {
    // The panel 1.2 m ahead (-Z), facing +Z, 0.96 x 0.64.
    const float panel[3] = {0.0f, 1.5f, -1.2f};
    const float facing[4] = {0.0f, 0.0f, 0.0f, 1.0f};
    const float size[2] = {0.96f, 0.64f};
    // A laser from (0.1, 1.4, -0.2) straight ahead to the panel: its quad's +Y along -Z.
    const float s = std::sqrt(0.5f);
    const float along[4] = {-s, 0.0f, 0.0f, s};  // +Y turned to -Z (about X by -90 degrees)
    const float middle[3] = {0.1f, 1.4f, -0.7f};
    const float length[2] = {0.004f, 1.0f};
    float hit[3];
    Check("lobby laser: a laser ending on the panel lights it",
          ml::LaserHit(panel, facing, size, middle, along, length, hit) && Near(hit[2], -1.2f, 1e-3f) &&
              Near(hit[0], 0.1f, 1e-3f));
    const float shortLength[2] = {0.004f, 0.6f};
    Check("lobby laser: a laser ending short of the panel does not",
          !ml::LaserHit(panel, facing, size, middle, along, shortLength, hit));
    const float wide[3] = {0.9f, 1.4f, -0.7f};
    Check("lobby laser: a laser ending beside the panel does not", !ml::LaserHit(panel, facing, size, wide, along, length, hit));
}

void TestRealmWithLobby() {
    const float identity[4] = {0.0f, 0.0f, 0.0f, 1.0f};
    const float b = -60.0f * 3.14159265f / 180.0f;
    const float downQ[4] = {std::sin(b / 2.0f), 0.0f, 0.0f, std::cos(b / 2.0f)};
    mr::Constants ahead = Eye(identity);
    ahead.lobby = 1.0f;
    const mr::cpu::Rgb lit = mr::cpu::Shade(ahead, 0.5f, 0.5f);
    Check("realm with the lobby: the pillar's halo still red ahead", lit.r > 0.2f && lit.r > 3.0f * lit.g);
    Check("realm with the lobby: its core softer (the 3D cylinders add theirs)",
          lit.r < mr::cpu::Shade(Eye(identity), 0.5f, 0.5f).r);
    // No flat flakes: looking away from the pillar (behind, and up), none of the paper's colour,
    // where the flat realm has some.
    int flat = 0, flakes = 0;
    const float a = 80.0f * 3.14159265f / 180.0f;
    const float turns[2][4] = {{0, 1, 0, 0}, {std::sin(a / 2.0f), 0, 0, std::cos(a / 2.0f)}};
    for (const auto& q : turns) {
        mr::Constants c = Eye(q);
        for (int y = 0; y <= 40; ++y) {
            for (int x = 0; x <= 40; ++x) {
                c.lobby = 0.0f;
                const mr::cpu::Rgb f = mr::cpu::Shade(c, x / 40.0f, y / 40.0f);
                c.lobby = 1.0f;
                const mr::cpu::Rgb p = mr::cpu::Shade(c, x / 40.0f, y / 40.0f);
                if (f.r > 0.3f && f.r < 0.9f && f.g > 0.05f) ++flat;
                if (p.r > 0.3f && p.r < 0.9f && p.g > 0.05f) ++flakes;
            }
        }
    }
    Check("realm with the lobby: no flat flakes (the 3D scraps instead)", flat > 0 && flakes == 0);
    mr::Constants down = Eye(downQ);
    down.lobby = 1.0f;
    const mr::cpu::Rgb ground = mr::cpu::Shade(down, 0.5f, 0.5f);
    Check("realm with the lobby: the ground still dark red", ground.r >= ground.g && Light(ground) < 1.0f);
}


// --- The panel: its buttons, its place and the lasers -------------------------------------

namespace vm = tsv::vrmainmenu;

int Find(const std::vector<vm::Button>& b, vm::Item item, int index = -1) {
    for (size_t i = 0; i < b.size(); ++i) {
        if (b[i].item == item && (index < 0 || b[i].index == index)) return static_cast<int>(i);
    }
    return -1;
}

// The middle of button `i` in the panel's uv.
void Middle(const vm::Button& b, float* u, float* v) {
    *u = (b.x0 + b.x1) * 0.5f / vm::kWidth;
    *v = (b.y0 + b.y1) * 0.5f / vm::kHeight;
}

void TestButtons() {
    vm::View view;
    view.hasSave = false;
    std::vector<vm::Button> b = vm::Buttons(view);
    Check("buttons: the main page has nine", b.size() == 9);
    Check("buttons: Recalibrate lit, between Settings and Quit",
          b[static_cast<size_t>(Find(b, vm::Item::Recalibrate))].enabled &&
              Find(b, vm::Item::Settings) + 1 == Find(b, vm::Item::Recalibrate) &&
              Find(b, vm::Item::Recalibrate) + 1 == Find(b, vm::Item::Quit));
    Check("buttons: no save: Continue greyed", !b[static_cast<size_t>(Find(b, vm::Item::Continue))].enabled);
    Check("buttons: no save: Load greyed", !b[static_cast<size_t>(Find(b, vm::Item::Load))].enabled);
    Check("buttons: New game lit", b[static_cast<size_t>(Find(b, vm::Item::NewGame))].enabled);
    Check("buttons: Practice yard greyed (coming)", !b[static_cast<size_t>(Find(b, vm::Item::PracticeYard))].enabled);
    view.hasSave = true;
    b = vm::Buttons(view);
    Check("buttons: a save: Continue lit", b[static_cast<size_t>(Find(b, vm::Item::Continue))].enabled);
    Check("buttons: a save: Practice yard still greyed",
          !b[static_cast<size_t>(Find(b, vm::Item::PracticeYard))].enabled);
    view.yard = true;
    b = vm::Buttons(view);
    Check("buttons: yard on and a save: Practice yard lit",
          b[static_cast<size_t>(Find(b, vm::Item::PracticeYard))].enabled);
    view.hasSave = false;
    b = vm::Buttons(view);
    Check("buttons: yard on, no save: Practice yard greyed",
          !b[static_cast<size_t>(Find(b, vm::Item::PracticeYard))].enabled);
    view.hasSave = true;
    view.yard = false;
    b = vm::Buttons(view);
    // Every button inside the panel, none overlapping, rows at least 16 px (mm) apart vertically
    // or side by side.
    bool inside = true, apart = true;
    for (size_t i = 0; i < b.size(); ++i) {
        inside = inside && b[i].x0 >= 0 && b[i].y0 >= 0 && b[i].x1 <= vm::kWidth && b[i].y1 <= vm::kHeight &&
                 b[i].x1 - b[i].x0 >= 60 && b[i].y1 - b[i].y0 >= 60;
        for (size_t j = i + 1; j < b.size(); ++j) {
            const bool sideBySide = b[i].x1 + 16 <= b[j].x0 || b[j].x1 + 16 <= b[i].x0;
            const bool stacked = b[i].y1 + 16 <= b[j].y0 || b[j].y1 + 16 <= b[i].y0;
            apart = apart && (sideBySide || stacked);
        }
    }
    Check("buttons: inside the panel, 60 mm or more", inside);
    Check("buttons: 16 mm apart", apart);
    view.page = vm::Page::Load;
    view.saves = 9;
    b = vm::Buttons(view);
    Check("buttons: the load page: the newest six and Back", b.size() == 7 && Find(b, vm::Item::Back) == 6);
    view.page = vm::Page::ConfirmNew;
    b = vm::Buttons(view);
    Check("buttons: new game? Yes and No", b.size() == 2 && Find(b, vm::Item::Yes) == 0 && Find(b, vm::Item::No) == 1);
    view.page = vm::Page::Busy;
    Check("buttons: busy: none", vm::Buttons(view).empty());
}

void TestHitButton() {
    vm::View view;
    view.hasSave = true;
    const std::vector<vm::Button> b = vm::Buttons(view);
    float u = 0, v = 0;
    for (size_t i = 0; i < b.size(); ++i) {
        Middle(b[i], &u, &v);
        Check("hit: each button's middle hits it", vm::HitButton(b, u, v) == static_cast<int>(i));
    }
    Check("hit: the title's corner hits nothing", vm::HitButton(b, 0.01f, 0.01f) == -1);
    Check("hit: off the panel hits nothing", vm::HitButton(b, -0.1f, 0.5f) == -1 && vm::HitButton(b, 0.5f, 1.2f) == -1);
    Check("hit: NaN hits nothing", vm::HitButton(b, std::nanf(""), 0.5f) == -1);
}

void TestPlace() {
    const float head[3] = {0.2f, 1.7f, -0.3f};
    const tsv::prompt::Panel p = vm::Place(head, 0.0f, -1.0f);
    Check("place: 1.2 m ahead", Near(p.centre[2], -0.3f - vm::kDistance) && Near(p.centre[0], 0.2f));
    Check("place: 10 cm under the eyes", Near(p.centre[1], 1.6f));
    Check("place: 0.96 x 0.64 m", Near(p.right[0] * 2.0f, vm::kWidthM) && Near(p.up[1] * 2.0f, vm::kHeightM));
    float fx = 0, fz = 0;
    vm::PanelForward(p, &fx, &fz);
    Check("place: its heading is the head's", Near(fx, 0.0f) && Near(fz, -1.0f));
    // Turned: facing +X.
    const tsv::prompt::Panel q = vm::Place(head, 1.0f, 0.0f);
    vm::PanelForward(q, &fx, &fz);
    Check("place: turned: its heading follows", Near(fx, 1.0f) && Near(fz, 0.0f));
    Check("place: turned: right of +X is +Z", Near(q.right[2], vm::kWidthM * 0.5f));
    // A head looking straight down still gets a heading.
    const float s = std::sqrt(0.5f);
    const float down[4] = {-s, 0.0f, 0.0f, s};
    vm::LevelForward(down, &fx, &fz);
    Check("place: looking straight down: a heading all the same", std::isfinite(fx) && std::isfinite(fz) &&
                                                                       Near(fx * fx + fz * fz, 1.0f, 1e-3f));
}

void TestQuadPose() {
    const float head[3] = {0.0f, 1.6f, 0.0f};
    float pos[3], q[4], size[2];
    vm::QuadPose(vm::Place(head, 0.0f, -1.0f), pos, q, size);
    Check("quad: facing the player: no turn", Near(q[3] * q[3], 1.0f, 1e-4f));
    Check("quad: its size", Near(size[0], vm::kWidthM) && Near(size[1], vm::kHeightM));
    vm::QuadPose(vm::Place(head, 1.0f, 0.0f), pos, q, size);
    const float x[3] = {1.0f, 0.0f, 0.0f}, z[3] = {0.0f, 0.0f, 1.0f};
    float rx[3], rz[3];
    tsv::menurealm::Rotate(q, x, rx);
    tsv::menurealm::Rotate(q, z, rz);
    Check("quad: turned: its X is the panel's right (+Z)", Near(rx[2], 1.0f, 1e-3f));
    Check("quad: turned: it faces the player (-X)", Near(rz[0], -1.0f, 1e-3f));
    // A laser strip: its quad's Y along the ray.
    tsv::vrmenu::Ray ray;
    ray.valid = true;
    ray.origin[0] = 0.2f;
    ray.origin[1] = 1.2f;
    ray.origin[2] = -0.3f;
    ray.dir[0] = 0.0f;
    ray.dir[1] = 0.0f;
    ray.dir[2] = -1.0f;
    tsv::prompt::Panel strip;
    Check("quad: a laser strip", tsv::vrmenu::RayStrip(ray, 1.0f, head, &strip));
    vm::QuadPose(strip, pos, q, size);
    const float y[3] = {0.0f, 1.0f, 0.0f};
    float ry[3];
    tsv::menurealm::Rotate(q, y, ry);
    Check("quad: the laser's Y is the ray", Near(ry[2], -1.0f, 1e-3f) && Near(size[1], 1.0f, 1e-4f));
    Check("quad: the laser is thin", size[0] < 0.01f);
}

tsv::vrmenu::Ray RayAt(const float from[3], const float to[3]) {
    tsv::vrmenu::Ray r;
    float d[3], l = 0.0f;
    for (int i = 0; i < 3; ++i) {
        d[i] = to[i] - from[i];
        l += d[i] * d[i];
    }
    l = std::sqrt(l);
    for (int i = 0; i < 3; ++i) {
        r.origin[i] = from[i];
        r.dir[i] = d[i] / l;
    }
    r.valid = true;
    return r;
}

// The panel's point at (u, v).
void PanelPoint(const tsv::prompt::Panel& p, float u, float v, float out[3]) {
    for (int i = 0; i < 3; ++i) out[i] = p.centre[i] + p.right[i] * (2.0f * u - 1.0f) + p.up[i] * (1.0f - 2.0f * v);
}

void TestLaser() {
    const float head[3] = {0.0f, 1.6f, 0.0f};
    const tsv::prompt::Panel p = vm::Place(head, 0.0f, -1.0f);
    const float hand[3] = {0.25f, 1.2f, -0.35f};
    vm::View view;
    view.hasSave = true;
    const std::vector<vm::Button> b = vm::Buttons(view);
    for (vm::Item item : {vm::Item::Continue, vm::Item::Quit, vm::Item::AutoLoad, vm::Item::NewGame}) {
        float u = 0, v = 0, at[3];
        Middle(b[static_cast<size_t>(Find(b, item))], &u, &v);
        PanelPoint(p, u, v, at);
        float distance = 0.0f;
        const vm::Hand h = vm::Aim(p, RayAt(hand, at), 0.0f, &distance);
        Check("laser: aimed at a button hits the panel there", h.onPanel && Near(h.u, u, 1e-3f) && Near(h.v, v, 1e-3f));
        Check("laser: and that button", vm::HitButton(b, h.u, h.v) == Find(b, item));
        Check("laser: its length is the way to the panel", distance > 0.5f && distance < 1.5f);
    }
    // The left hand, from the other side.
    const float left[3] = {-0.3f, 1.1f, -0.2f};
    float at[3];
    PanelPoint(p, 0.5f, 0.5f, at);
    Check("laser: the left hand hits too", vm::Aim(p, RayAt(left, at), 0.0f, nullptr).onPanel);
    // Pointing away, down, or the panel behind the hand: no hit.
    float away[3] = {hand[0], hand[1], hand[2] + 1.0f};
    Check("laser: pointing back misses", !vm::Aim(p, RayAt(hand, away), 0.0f, nullptr).onPanel);
    float floor[3] = {hand[0], 0.0f, hand[2]};
    Check("laser: pointing at the floor misses", !vm::Aim(p, RayAt(hand, floor), 0.0f, nullptr).onPanel);
    const float past[3] = {0.0f, 1.5f, -1.5f};  // behind the panel
    float far[3] = {0.0f, 1.5f, -3.0f};
    Check("laser: from behind the panel, aimed further, misses", !vm::Aim(p, RayAt(past, far), 0.0f, nullptr).onPanel);
    float wide[3];
    PanelPoint(p, 1.3f, 0.5f, wide);
    Check("laser: past the panel's edge misses", !vm::Aim(p, RayAt(hand, wide), 0.0f, nullptr).onPanel);
    Check("laser: a hand with no pose misses", !vm::Aim(p, tsv::vrmenu::Ray(), 1.0f, nullptr).onPanel);
}

void TestFollow() {
    vm::Follow f;
    Check("follow: looking at it: stays", !f.Update(0.0f, -1.0f, 0.0f, -1.0f, 2.0f));
    Check("follow: 45 degrees away: stays", !f.Update(0.7071f, -0.7071f, 0.0f, -1.0f, 2.0f));
    Check("follow: 90 degrees away, half a second: stays", !f.Update(1.0f, 0.0f, 0.0f, -1.0f, 0.5f));
    Check("follow: a second: comes round", f.Update(1.0f, 0.0f, 0.0f, -1.0f, 0.6f));
    Check("follow: then it starts again", !f.Update(1.0f, 0.0f, 0.0f, -1.0f, 0.5f));
    Check("follow: looking back resets it", !f.Update(0.0f, -1.0f, 0.0f, -1.0f, 0.1f) &&
                                                  !f.Update(1.0f, 0.0f, 0.0f, -1.0f, 0.9f));
}

// --- The menu's state machine --------------------------------------------------------------

std::vector<vm::SaveEntry> Saves() {
    std::vector<vm::SaveFile> files = {{"backup_03.sav", 900}, {"auto.sav", 500}, {"manual_0002.sav", 700},
                                       {"user.sav", 999}, {"auto_old.sav", 950}};
    return vm::SaveList(files);
}

// One frame: the right hand's laser at `item` (or nowhere) with its trigger.
vm::Output Frame(vm::Machine& m, vm::Item item, float trigger, int index = -1, int hand = 1) {
    vm::Input in;
    const std::vector<vm::Button> b = vm::Buttons(m.view());
    const int at = item == vm::Item::None ? -1 : Find(b, item, index);
    if (at >= 0) {
        in.hand[hand].onPanel = true;
        Middle(b[static_cast<size_t>(at)], &in.hand[hand].u, &in.hand[hand].v);
    }
    in.hand[hand].trigger = trigger;
    return m.Update(in);
}

vm::Output Click(vm::Machine& m, vm::Item item, int index = -1, int hand = 1) {
    Frame(m, item, 0.0f, index, hand);
    return Frame(m, item, 1.0f, index, hand);
}

void TestMachineTrigger() {
    vm::Machine m;
    m.Open(true, false, Saves());
    // The trigger held when it opens never clicks.
    vm::Output o = Frame(m, vm::Item::Quit, 1.0f);
    Check("machine: a trigger held at the opening does not click", o.action == vm::Action::None);
    o = Frame(m, vm::Item::Quit, 1.0f);
    Check("machine: nor while held on", o.action == vm::Action::None);
    o = Frame(m, vm::Item::Quit, 0.0f);
    o = Frame(m, vm::Item::Quit, 0.4f);
    Check("machine: between let go and pulled: nothing", o.action == vm::Action::None);
    o = Frame(m, vm::Item::Quit, 0.6f);
    Check("machine: let go, then pulled: Quit", o.action == vm::Action::Quit && o.clickHand == 1);
    Check("machine: Quit: busy", m.page() == vm::Page::Busy);
    // The left hand clicks too.
    vm::Machine l;
    l.Open(true, false, Saves());
    o = Click(l, vm::Item::Settings, -1, 0);
    Check("machine: the left hand's laser clicks", o.action == vm::Action::Settings && o.clickHand == 0);
}

void TestMachineRecalibrate() {
    vm::Machine m;
    m.Open(true, false, Saves());
    const vm::Output o = Click(m, vm::Item::Recalibrate);
    Check("recalibrate: a click asks for it", o.action == vm::Action::Recalibrate && o.clicked == vm::Item::Recalibrate);
    Check("recalibrate: the menu stays on its main page", m.page() == vm::Page::Main);
    Check("recalibrate: says when it comes", m.status() == vm::kRecalibrateStatus);
    Check("recalibrate: names", std::string(vm::ItemName(vm::Item::Recalibrate)) == "Recalibrate" &&
                                    std::string(vm::ActionName(vm::Action::Recalibrate)) == "Recalibrate");
    vm::Machine a;
    a.OpenAuto(true, Saves(), true, false, "Auto load");
    const std::vector<vm::Button> b = vm::Buttons(a.view());
    Check("recalibrate: greyed while the auto load runs", !b[static_cast<size_t>(Find(b, vm::Item::Recalibrate))].enabled);
}

void TestMachineHover() {
    vm::Machine m;
    m.Open(false, false, {});
    vm::Output o = Frame(m, vm::Item::NewGame, 0.0f);
    Check("machine: onto a lit button: a tick", o.hoverTick[1] && !o.hoverTick[0]);
    o = Frame(m, vm::Item::NewGame, 0.0f);
    Check("machine: staying on it: no tick", !o.hoverTick[1]);
    o = Frame(m, vm::Item::Continue, 0.0f);
    Check("machine: onto a greyed button: no tick", !o.hoverTick[1]);
    o = Frame(m, vm::Item::Continue, 1.0f);
    Check("machine: a greyed button refuses", o.refused && o.action == vm::Action::None && o.clicked == vm::Item::Continue);
    Check("machine: and the page stays", m.page() == vm::Page::Main);
    o = Click(m, vm::Item::PracticeYard);
    Check("machine: Practice yard is coming: refused", o.refused && o.action == vm::Action::None);
}

void TestMachineYard() {
    vm::Machine m;
    const std::vector<vm::SaveEntry> saves = Saves();
    m.Open(true, false, saves, true, true);
    vm::Output o = Click(m, vm::Item::PracticeYard);
    Check("yard: Practice yard loads the newest save", o.action == vm::Action::PracticeYard && !o.refused &&
                                                           o.slot == saves[static_cast<size_t>(vm::NewestContinue(saves))].slot);
    Check("yard: busy while it loads", m.page() == vm::Page::Busy);
    Check("yard: the status says so", m.status().find("training yard") != std::string::npos);
    Check("yard: the action is named", std::string(vm::ActionName(vm::Action::PracticeYard)) == "Training yard");
    vm::Machine none;
    none.Open(false, false, {}, true, true);
    o = Click(none, vm::Item::PracticeYard);
    Check("yard: no save: refused", o.refused && o.action == vm::Action::None);
    vm::Machine off;
    off.Open(true, false, saves, true, false);
    o = Click(off, vm::Item::PracticeYard);
    Check("yard: yard off: refused", o.refused && o.action == vm::Action::None);
    Check("yard: switch on by default (a beta gate)", vm::YardFromText("") && vm::YardFromText("vr on\n"));
    Check("yard: yard off", !vm::YardFromText("vr on\nyard off\n"));
    Check("yard: yard on", vm::YardFromText("vr on\nyard on\n"));
    Check("yard: the last line wins", !vm::YardFromText("yard on\nyard off\n") &&
                                          vm::YardFromText("yard off\nYARD ON  # try it\n"));
    Check("yard: a comment is no switch", vm::YardFromText("# yard off\n"));
    Check("yard: another word is no switch", vm::YardFromText("yardstick off\n"));
    Check("yard: vr is not read as yard", vm::VrFromText("yard off\n"));
}

void TestMachineContinueLoad() {
    vm::Machine m;
    const std::vector<vm::SaveEntry> saves = Saves();
    Check("saves: four saves, user.sav and copies left out", saves.size() == 3);
    Check("saves: newest first", saves[0].slot == 1 + 3 && saves[1].slot == 11 + 2 && saves[2].slot == 0);
    m.Open(true, false, saves);
    vm::Output o = Click(m, vm::Item::Continue);
    Check("machine: Continue: the newest that is not a backup", o.action == vm::Action::Continue && o.slot == 13);
    Check("machine: Continue: busy, loading", m.page() == vm::Page::Busy && !m.status().empty());
    m.Open(true, false, saves);
    o = Click(m, vm::Item::Load);
    Check("machine: Load opens the list", m.page() == vm::Page::Load && o.action == vm::Action::None);
    o = Click(m, vm::Item::Save, 2);
    Check("machine: a row of the list loads its slot", o.action == vm::Action::LoadSlot && o.slot == 0);
    m.Open(true, false, saves);
    Click(m, vm::Item::Load);
    o = Click(m, vm::Item::Back);
    Check("machine: Back from the list", m.page() == vm::Page::Main && o.action == vm::Action::None);
    m.Refuse("the game is busy");
    Check("machine: a refusal: the main page and its line", m.page() == vm::Page::Main && m.status() == "the game is busy");
}

void TestMachineNewGame() {
    vm::Machine m;
    m.Open(false, false, {});
    vm::Output o = Click(m, vm::Item::NewGame);
    Check("machine: New game asks first", m.page() == vm::Page::ConfirmNew && o.action == vm::Action::None);
    o = Click(m, vm::Item::No);
    Check("machine: No: back", m.page() == vm::Page::Main && o.action == vm::Action::None);
    Click(m, vm::Item::NewGame);
    o = Click(m, vm::Item::Yes);
    Check("machine: Yes: New game", o.action == vm::Action::NewGame && m.page() == vm::Page::Busy);
}

void TestMachineAutoLoadAndFresh() {
    vm::Machine m;
    m.Open(true, false, Saves());
    vm::Output o = Click(m, vm::Item::AutoLoad);
    Check("machine: the box ticks Auto load", o.action == vm::Action::AutoLoadOn && m.autoLoad());
    o = Click(m, vm::Item::AutoLoad);
    Check("machine: and unticks it", o.action == vm::Action::AutoLoadOff && !m.autoLoad());
    Check("machine: the box stays on the main page", m.page() == vm::Page::Main);
    o = Click(m, vm::Item::StartFresh);
    Check("machine: Start fresh asks the game side", o.action == vm::Action::StartFresh && m.page() == vm::Page::Main);

    // The mod's own save not in use: Start fresh greyed, a click refused.
    vm::Machine off;
    off.Open(true, false, Saves(), false);
    const std::vector<vm::Button> b = vm::Buttons(off.view());
    Check("machine: no mod save: Start fresh greyed", !b[static_cast<size_t>(Find(b, vm::Item::StartFresh))].enabled);
    o = Click(off, vm::Item::StartFresh);
    Check("machine: no mod save: Start fresh refused", o.refused && o.action == vm::Action::None);
}

vm::Output Stick(vm::Machine& m, float y, bool a = false, bool b = false) {
    vm::Input in;
    in.stickY = y;
    in.a = a;
    in.b = b;
    return m.Update(in);
}

void TestMachineSticks() {
    vm::Machine m;
    m.Open(false, false, {});
    const std::vector<vm::Button> b = vm::Buttons(m.view());
    Check("sticks: the highlight starts on the first lit row (New game)", m.focus() == Find(b, vm::Item::NewGame));
    Stick(m, 0.0f);
    Stick(m, -1.0f);  // down
    Check("sticks: down: Start fresh", m.focus() == Find(b, vm::Item::StartFresh));
    Stick(m, -1.0f);
    Check("sticks: held down: one row only", m.focus() == Find(b, vm::Item::StartFresh));
    Stick(m, 0.0f);
    Stick(m, -1.0f);
    Check("sticks: down again: past the greyed Practice yard to Settings", m.focus() == Find(b, vm::Item::Settings));
    Stick(m, 0.0f);
    Stick(m, 1.0f);
    Check("sticks: up: back to Start fresh", m.focus() == Find(b, vm::Item::StartFresh));
    Stick(m, 0.0f);
    Stick(m, 1.0f);
    Stick(m, 0.0f);
    Stick(m, 1.0f);
    Check("sticks: up past the top wraps to Auto load", m.focus() == Find(b, vm::Item::AutoLoad));
    vm::Output o = Stick(m, 0.0f, true);
    Check("sticks: A clicks the highlighted row", o.action == vm::Action::AutoLoadOn && o.clickHand == 2);
    o = Stick(m, 0.0f, true);
    Check("sticks: A held: once", o.action == vm::Action::None);
    Stick(m, 0.0f, false);
    o = Stick(m, 0.0f, true);
    Check("sticks: A again: unticked", o.action == vm::Action::AutoLoadOff);
    vm::Machine held;
    held.Open(false, false, {});
    o = Stick(held, 0.0f, true);
    Check("sticks: A held when it opens does not click", o.action == vm::Action::None && o.clicked == vm::Item::None);
    // B goes back from the list.
    vm::Machine l;
    l.Open(true, false, Saves());
    Click(l, vm::Item::Load);
    Stick(l, 0.0f, false, false);
    Stick(l, 0.0f, false, true);
    Check("sticks: B goes back from the list", l.page() == vm::Page::Main);
    // The laser moves the highlight.
    vm::Machine p;
    p.Open(true, false, Saves());
    Frame(p, vm::Item::Quit, 0.0f);
    Check("sticks: the laser's button is the highlight", p.focus() == Find(vm::Buttons(p.view()), vm::Item::Quit));
}

void TestDraw() {
    vm::Machine m;
    std::vector<vm::SaveEntry> saves = Saves();
    saves[0].label = "Backup 3  2026-12-09 21:14";
    m.Open(true, true, saves);
    tsv::debugpanel::Canvas c(vm::kWidth, vm::kHeight, false);
    vm::Hand hands[2];
    hands[1].onPanel = true;
    hands[1].u = 0.5f;
    hands[1].v = 0.9f;
    vm::Draw(&c, m, hands);
    const uint32_t middle = c.At(vm::kWidth / 2, static_cast<int>(0.9f * vm::kHeight));
    Check("draw: the laser's dot is drawn where it hits", middle == c.Pack(vm::kDot));
    // Not see-through inside its edge (the ink look's edge is soft for its first ~16 px: game/MenuInk.h).
    Check("draw: the panel is not see-through", (c.At(40, 300) >> 24) > 200);
    tsv::debugpanel::Canvas old(vm::kWidth, vm::kHeight, false);
    vm::Draw(&old, m, hands, nullptr, false);
    Check("draw: the old look's panel is not see-through to its edge", (old.At(5, 300) >> 24) > 200);
    Click(m, vm::Item::Load);
    vm::Draw(&c, m, hands);
    Click(m, vm::Item::Back);
    Click(m, vm::Item::NewGame);
    vm::Draw(&c, m, hands);
    Check("draw: every page draws", true);
}

// --- The flow: the switch, Auto load, the decision, holding B ---------------------------------

void TestSwitch() {
    Check("switch: no file: on", vm::VrFromText(""));
    Check("switch: the shipped text: on", vm::VrFromText("vr on\n"));
    Check("switch: vr off", !vm::VrFromText("vr off\n"));
    Check("switch: any case, spaces, CRLF", !vm::VrFromText("  VR   Off \r\n"));
    Check("switch: the last vr line wins", vm::VrFromText("vr off\nvr on\n"));
    Check("switch: a comment is not a line", vm::VrFromText("# vr off\n"));
    Check("switch: after a rule", !vm::VrFromText("hide Legends\nvr off # for a test\n"));
    Check("switch: another word starting vr is not it", vm::VrFromText("vrx off\n"));
    // main_menu.txt's own parser understands the line (not counted as bad).
    int bad = -1;
    tsv::mainmenu::Parse("vr off\nvr on\n", &bad);
    Check("switch: main_menu.txt's rules understand vr on|off", bad == 0);
    tsv::mainmenu::Parse("vr maybe\n", &bad);
    Check("switch: vr with anything else is not understood", bad == 1);
}

void TestAutoLoadState() {
    Check("auto load: no key: not set", vm::AutoLoadFromText("guide_seen=1\nplayed_s=30\n") == vm::AutoLoad::Unset);
    Check("auto load: 1: on", vm::AutoLoadFromText("menu_auto_load=1\n") == vm::AutoLoad::On);
    Check("auto load: 0: off", vm::AutoLoadFromText("guide_seen=1\r\nmenu_auto_load=0\r\n") == vm::AutoLoad::Off);
    Check("auto load: anything else: not set", vm::AutoLoadFromText("menu_auto_load=yes\n") == vm::AutoLoad::Unset);
    Check("auto load: the last one wins", vm::AutoLoadFromText("menu_auto_load=1\nmenu_auto_load=0\n") == vm::AutoLoad::Off);
    const std::string before = "guide_seen=1\nmenu_auto_load=0\nplayed_s=120\n";
    const std::string after = vm::WithAutoLoad(before, true);
    Check("auto load: written: on", vm::AutoLoadFromText(after) == vm::AutoLoad::On);
    Check("auto load: written: the other keys kept",
          after.find("guide_seen=1\n") != std::string::npos && after.find("played_s=120\n") != std::string::npos);
    Check("auto load: written: one line of it", after.find("menu_auto_load=0") == std::string::npos &&
                                                    after.find("menu_auto_load=1") == after.rfind("menu_auto_load="));
    Check("auto load: written into an empty file", vm::WithAutoLoad("", false) == "menu_auto_load=0\n");
    Check("auto load: round trip off", vm::AutoLoadFromText(vm::WithAutoLoad(after, false)) == vm::AutoLoad::Off);
}

void TestDecide() {
    using vm::AutoLoad;
    vm::Boot b = vm::Decide(false, AutoLoad::On, true);
    Check("decide: vr off: no menu, no auto load of its own", !b.menu && !b.autoLoad);
    b = vm::Decide(true, AutoLoad::Unset, true);
    Check("decide: the first launch: the menu", b.menu && !b.autoLoad);
    b = vm::Decide(true, AutoLoad::Off, true);
    Check("decide: Auto load off: the menu", b.menu && !b.autoLoad);
    b = vm::Decide(true, AutoLoad::On, true);
    Check("decide: Auto load on, a save: the auto load", !b.menu && b.autoLoad);
    b = vm::Decide(true, AutoLoad::On, false);
    Check("decide: Auto load on, no save: the menu (New game)", b.menu && !b.autoLoad);
    b = vm::Decide(true, AutoLoad::Unset, false);
    Check("decide: no save at all: the menu", b.menu);
    Check("decide: each says why", std::strlen(vm::Decide(true, AutoLoad::On, true).why) > 0 &&
                                        std::strlen(vm::Decide(true, AutoLoad::Off, true).why) > 0);
}

void TestHoldB() {
    vm::HoldB h;
    Check("hold B: up: nothing", !h.Update(false, 1000));
    Check("hold B: down: not yet", !h.Update(true, 1000));
    Check("hold B: 0.4 s: not yet", !h.Update(true, 1400));
    Check("hold B: 0.5 s: fires", h.Update(true, 1500));
    Check("hold B: held on: once", !h.Update(true, 3000));
    Check("hold B: let go", !h.Update(false, 3100));
    Check("hold B: a tap does nothing", !h.Update(true, 3200) && !h.Update(false, 3300));
    Check("hold B: again: fires again", !h.Update(true, 4000) && h.Update(true, 4600));
}

void TestSaveSlots() {
    Check("slots: auto", vm::SlotOfAnySave("auto.sav") == 0);
    Check("slots: AUTO.SAV", vm::SlotOfAnySave("AUTO.SAV") == 0);
    Check("slots: backup_00", vm::SlotOfAnySave("backup_00.sav") == 1);
    Check("slots: backup_09", vm::SlotOfAnySave("backup_09.sav") == 10);
    Check("slots: backup_10 is not one", vm::SlotOfAnySave("backup_10.sav") == -1);
    Check("slots: manual_0000", vm::SlotOfAnySave("manual_0000.sav") == 11);
    Check("slots: manual_0123", vm::SlotOfAnySave("manual_0123.sav") == 134);
    Check("slots: user.sav is not one", vm::SlotOfAnySave("user.sav") == -1);
    Check("slots: a copy is not one", vm::SlotOfAnySave("auto_old.sav") == -1 && vm::SlotOfAnySave("manual_12.sav") == -1);
    Check("slots: titles", vm::SlotTitle(0) == "Autosave" && vm::SlotTitle(4) == "Backup 3" &&
                               vm::SlotTitle(13) == "Manual save 2");
    std::vector<vm::SaveEntry> only = vm::SaveList({{"backup_01.sav", 5}});
    Check("slots: only backups: no Continue", vm::NewestContinue(only) == -1);
}

// --- The seamless boot's stages with the menu up -------------------------------------------

namespace sb = tsv::seamless;

sb::Settings Boot() {
    int bad = 0;
    return sb::Parse("", true, &bad);  // the defaults (early on)
}

void TestSeamlessMenuHolds() {
    sb::Machine m;
    m.Start(Boot(), true, 1000);
    m.SetMenu(true);
    Check("seamless+menu: no early load while the menu is up", !m.WantEarly());
    m.NoteTitleRow(2000, true);
    Check("seamless+menu: the title's Continue is not taken", !m.TakeLoad(5000));
    sb::Step st = m.Tick(70000, false, -1.0f, 0, false, true);
    Check("seamless+menu: no limit lifts it (70 s, no load)", m.Holding() && !st.changed);
    st = m.Tick(80000, false, -1.0f, 1000, false, true);
    Check("seamless+menu: B held does not lift it (B is the menu's)", m.Holding());
    // No save: the title's labels do not lift it either.
    sb::Machine n;
    n.Start(Boot(), false, 1000);
    n.SetMenu(true);
    n.NoteTitleRow(2000, false);
    n.Tick(9000, false, -1.0f, 0, false, true);
    Check("seamless+menu: no save: the title does not lift it", n.Holding() && n.stage() == sb::Stage::NoSave);
    // Escape still does (the flat way out).
    st = n.Tick(9100, false, -1.0f, 0, true, true);
    Check("seamless+menu: Escape lifts it", !n.Holding() && st.changed);
}

void TestSeamlessMenuLoad() {
    sb::Machine m;
    m.Start(Boot(), true, 1000);
    m.SetMenu(true);
    m.NoteTitleRow(3000, true);
    m.Tick(5000, false, -1.0f, 0, false, true);
    m.NoteMenuLoad(20000);
    Check("seamless+menu: a pick's load: Loading", m.stage() == sb::Stage::Loading && !m.menu());
    Check("seamless+menu: no second load from the title", !m.TakeLoad(21000));
    // The title world is still up (mode 2): its images are not the player's.
    m.NoteWorld(2);
    m.NoteImage(20100, true, false);
    Check("seamless+menu: an image right after the pick is not counted", m.playerAt() == 0);
    m.NoteWorld(1);  // the warp
    m.NoteImage(23000, false, false);
    m.NoteWorld(2);
    m.NoteImage(26000, true, false);
    Check("seamless+menu: the player's image after the warp counts", m.playerAt() == 26000);
    sb::Step st = m.Tick(26010, true, -1.0f, 0, false, true);
    Check("seamless+menu: then ready, as the boot's own load", st.stage == sb::Stage::Settle);
    // After the blind time, an image counts even when the byte was never seen to change.
    sb::Machine q;
    q.Start(Boot(), true, 1000);
    q.SetMenu(true);
    q.NoteMenuLoad(2000);
    q.NoteImage(2000 + sb::kMenuLoadBlindMs + 10, true, false);
    Check("seamless+menu: past the blind time it counts", q.playerAt() != 0);
}

void TestSeamlessMenuOverAutoLoad() {
    // Auto load: the early load is queued; B held brings the menu over it; Continue goes on.
    sb::Machine m;
    m.Start(Boot(), true, 1000);
    Check("seamless+auto: the early load is wanted", m.WantEarly());
    m.NoteEarly(1500);
    m.Tick(1600, false, -1.0f, 0, false, true);
    Check("seamless+auto: loading", m.stage() == sb::Stage::Loading);
    m.SetMenu(true);
    m.NoteImage(9000, true, false);
    sb::Step st = m.Tick(9010, true, -1.0f, 0, false, true);
    Check("seamless+auto: with the menu up Jin's image does not lift it", m.stage() == sb::Stage::Loading && !st.changed);
    m.SetMenu(false);  // Continue: the boot's own load goes on
    st = m.Tick(9020, true, -1.0f, 0, false, true);
    Check("seamless+auto: menu gone: ready at once", st.stage == sb::Stage::Settle);
}

void TestSeamlessMenuLift() {
    sb::Machine m;
    m.Start(Boot(), true, 1000);
    m.SetMenu(true);
    m.MenuLift(5000, "Settings: the game's options", true);
    Check("seamless+menu: Settings lifts the realm", m.stage() == sb::Stage::FadeIn && !m.menu());
    sb::Machine d;
    d.Start(Boot(), true, 1000);
    d.MenuLift(1000, "x", true);
    d.Tick(3000, false, -1.0f, 0, false, true);
    d.MenuLift(4000, "again", true);
    d.NoteMenuLoad(5000);
    Check("seamless+menu: after the lift a pick changes nothing", d.stage() == sb::Stage::Done);
}


// --- The auto load's run (the panel up, B cancels) ------------------------------------------

void TestMenuOnce() {
    Check("menu once: none", !vm::MenuOnceFromText("menu_auto_load=1\n"));
    Check("menu once: set", vm::MenuOnceFromText("guide_seen=1\r\nmenu_once=1\r\n"));
    Check("menu once: 0 is not set", !vm::MenuOnceFromText("menu_once=1\nmenu_once=0\n"));
    const std::string set = vm::WithMenuOnce("menu_auto_load=1\nmenu_once=1\nplayed_s=5\n", true);
    Check("menu once: one line, others kept", set == "menu_auto_load=1\nplayed_s=5\nmenu_once=1\n");
    const std::string gone = vm::WithMenuOnce(set, false);
    Check("menu once: dropped, others kept", gone == "menu_auto_load=1\nplayed_s=5\n");
    Check("menu once: the box is not changed by it", vm::AutoLoadFromText(gone) == vm::AutoLoad::On);
    vm::Boot b = vm::Decide(true, vm::AutoLoad::On, true, true);
    Check("decide: menu once over Auto load: the menu this once", b.menu && !b.autoLoad);
    b = vm::Decide(true, vm::AutoLoad::On, true, false);
    Check("decide: no menu once: the auto load", !b.menu && b.autoLoad);
}

void TestAutoRunInTime() {
    vm::AutoRun r;
    Check("auto run: idle before the start", r.state() == vm::AutoState::Idle && !r.Running());
    r.Start();
    Check("auto run: waiting", r.state() == vm::AutoState::Waiting && r.Running());
    vm::AutoStep s = r.Update(100, false, false, true);
    Check("auto run: nothing yet", !s.changed);
    s = r.Cancel(200, true, false);
    Check("auto run: B in time: the menu", s.changed && s.showMenu && r.state() == vm::AutoState::Cancelled &&
                                               !r.Running());
    s = r.Cancel(250, true, false);
    Check("auto run: B again: nothing", !s.changed && r.state() == vm::AutoState::Cancelled);
    // A pick from the menu: over, and its load never restarts the game.
    s = r.Finish("a pick");
    Check("auto run: a pick ends it", s.changed && r.state() == vm::AutoState::Done);
    s = r.Update(300, true, false, true);
    Check("auto run: the pick's load restarts nothing", !s.changed && !s.restart);
}

void TestAutoRunUntick() {
    vm::AutoRun r;
    r.Start();
    vm::AutoStep s = r.Cancel(100, true, true);
    Check("auto run: unticked in time: the menu", s.showMenu && r.state() == vm::AutoState::Cancelled);
    vm::AutoRun l;
    l.Start();
    l.Update(100, true, false, true);
    Check("auto run: the game's load queued: loading", l.state() == vm::AutoState::Loading);
    s = l.Cancel(200, false, true);
    Check("auto run: unticked while it loads: no restart, it goes on", !s.changed && l.state() == vm::AutoState::Loading);
    vm::AutoRun w;
    w.Start();
    s = w.Cancel(100, false, true);
    Check("auto run: unticked as the load began: it goes on", !s.changed && w.state() == vm::AutoState::Waiting);
}

void TestAutoRunRestart() {
    vm::AutoRun r;
    r.Start();
    r.Update(100, true, false, true);
    vm::AutoStep s = r.Cancel(1000, false, false);
    Check("auto run: B while it loads: restarting", s.changed && !s.showMenu && r.state() == vm::AutoState::Restarting &&
                                                     r.Running());
    Check("auto run: the line says so", vm::AutoLine(r.state(), "x", true) == "Cancelling: restarting to the menu.");
    s = r.Cancel(1100, false, false);
    Check("auto run: a quick second B: nothing", !s.changed && r.state() == vm::AutoState::Restarting);
    s = r.Update(1000 + vm::kRestartNoticeMs - 1, true, false, true);
    Check("auto run: the notice shows first", !s.restart);
    s = r.Update(1000 + vm::kRestartNoticeMs, true, false, true);
    Check("auto run: then the restart, once", s.restart && r.state() == vm::AutoState::Restarted);
    int more = 0;
    for (uint64_t t = 3000; t < 20000; t += 100) more += r.Update(t, true, false, true).restart ? 1 : 0;
    more += r.Cancel(20000, false, false).changed ? 1 : 0;
    Check("auto run: never a second restart", more == 0);
    // B the moment the load is taken (the boot refused the cancel): a restart, not the menu.
    vm::AutoRun late;
    late.Start();
    s = late.Cancel(500, false, false);
    Check("auto run: B as the load began: restarting", late.state() == vm::AutoState::Restarting && !s.showMenu);
    // The early load's request already on its way when B came: the load after the cancel.
    vm::AutoRun race;
    race.Start();
    race.Cancel(100, true, false);
    s = race.Update(150, true, false, true);
    Check("auto run: a load after the cancel: restarting", s.changed && race.state() == vm::AutoState::Restarting);
    s = race.RestartFailed();
    Check("auto run: a failed restart ends the run", race.state() == vm::AutoState::Done && !race.Running());
}

void TestAutoRunArrive() {
    vm::AutoRun r;
    r.Start();
    r.Update(100, true, false, true);
    vm::AutoStep s = r.Update(200, true, true, true);
    Check("auto run: Jin in: arriving", s.changed && r.state() == vm::AutoState::Arriving);
    s = r.Cancel(300, false, false);
    Check("auto run: B as Jin arrives: nothing", !s.changed && r.state() == vm::AutoState::Arriving);
    s = r.Update(400, true, false, false);
    Check("auto run: the realm lifted: done", s.changed && r.state() == vm::AutoState::Done && !r.Running());
    Check("auto run: lines", vm::AutoLine(vm::AutoState::Waiting, "Autosave", true).find("B cancels") != std::string::npos &&
                                 vm::AutoLine(vm::AutoState::Loading, "Autosave", false).find("next start") != std::string::npos);
}

void TestMachineAuto() {
    vm::Machine m;
    m.OpenAuto(true, Saves(), true, false, "Auto load: Autosave in a moment. B cancels.");
    Check("machine auto: the run is up", m.autoRun() && m.autoLoad() && m.page() == vm::Page::Main);
    const std::vector<vm::Button> b = vm::Buttons(m.view());
    int lit = 0;
    for (const vm::Button& x : b) lit += x.enabled ? 1 : 0;
    Check("machine auto: only the box is lit", lit == 1 && b[static_cast<size_t>(Find(b, vm::Item::AutoLoad))].enabled);
    Check("machine auto: the focus is on the box", m.focus() == Find(b, vm::Item::AutoLoad));
    vm::Output o = Stick(m, 0.0f, false, true);
    Check("machine auto: B held at the opening does not cancel", !o.cancel);
    o = Click(m, vm::Item::Continue);
    Check("machine auto: Continue is greyed", o.refused && o.action == vm::Action::None);
    Stick(m, 0.0f, false, false);
    o = Stick(m, 0.0f, false, true);
    Check("machine auto: a tap of B cancels", o.cancel);
    o = Stick(m, 0.0f, false, true);
    Check("machine auto: B held: once", !o.cancel);
    o = Click(m, vm::Item::AutoLoad);
    Check("machine auto: the box unticks", o.action == vm::Action::AutoLoadOff && !m.autoLoad());
    m.EndAuto("Auto load cancelled");
    Check("machine auto: the full menu after", !m.autoRun() && m.status() == "Auto load cancelled" &&
                                                   vm::Buttons(m.view())[0].enabled);
    Stick(m, 0.0f, false, false);
    o = Stick(m, 0.0f, false, true);
    Check("machine auto: B is no cancel after", !o.cancel);
    vm::Machine r;
    r.OpenAuto(true, Saves(), true, false, "x");
    r.ShowRestart("Cancelling: restarting to the menu", "note");
    Check("machine auto: the restart's page", r.page() == vm::Page::Busy && r.busyNote() == "note" &&
                                                  vm::Buttons(r.view()).empty());
    tsv::debugpanel::Canvas c(vm::kWidth, vm::kHeight, false);
    vm::Hand hands[2];
    vm::Machine d;
    d.OpenAuto(true, Saves(), true, false, "Auto load: loading Autosave. B cancels.");
    d.SetSpin(3);
    vm::Draw(&c, d, hands);
    const vm::Button box = vm::Buttons(d.view())[static_cast<size_t>(Find(vm::Buttons(d.view()), vm::Item::AutoLoad))];
    // The spinner's bright dot at step 3 of 8: 135 degrees round from the top.
    const int cx = box.x1 - 34, cy = (box.y0 + box.y1) / 2;
    const int x = cx + static_cast<int>(std::lround(std::sin(6.2831853f * 3 / 8) * 20.0f));
    const int y = cy - static_cast<int>(std::lround(std::cos(6.2831853f * 3 / 8) * 20.0f));
    Check("draw: the spinner's bright dot", c.At(x, y) == c.Pack(vm::kPaper));
    vm::Draw(&c, r, hands);
}

void TestRestartPid() {
    using A = std::vector<std::wstring>;
    Check("restart pid: there", vm::RestartPid(A{L"x.exe", L"--restart-game", L"1234"}) == 1234);
    Check("restart pid: none", vm::RestartPid(A{L"x.exe", L"--page", L"2"}) == 0);
    Check("restart pid: no value", vm::RestartPid(A{L"x.exe", L"--restart-game"}) == 0);
    Check("restart pid: not a number", vm::RestartPid(A{L"x.exe", L"--restart-game", L"12a"}) == 0);
    Check("restart pid: zero", vm::RestartPid(A{L"x.exe", L"--restart-game", L"0"}) == 0);
    Check("restart pid: too big", vm::RestartPid(A{L"x.exe", L"--restart-game", L"99999999999"}) == 0);
}

void TestSeamlessCancelForMenu() {
    sb::Machine m;
    m.Start(Boot(), true, 1000);
    Check("seamless cancel: in time before the title", m.CancelForMenu() && m.menu());
    m.NoteTitleRow(2000, true);
    Check("seamless cancel: then no load is taken", !m.TakeLoad(5000) && !m.loadTaken());
    sb::Machine t;
    t.Start(Boot(), true, 1000);
    t.NoteTitleRow(2000, true);
    Check("seamless cancel: the load taken", t.TakeLoad(5000) && t.loadTaken());
    Check("seamless cancel: too late after it", !t.CancelForMenu() && !t.menu());
    sb::Machine e;
    e.Start(Boot(), true, 1000);
    e.NoteEarly(1500);
    Check("seamless cancel: too late after the early load", !e.CancelForMenu() && e.loadTaken());
}
}  // namespace

int main() {
    TestRealmPack();
    TestRealmDirection();
    TestRealmColours();
    TestLobbyWords();
    TestLobbyMesh();
    TestLobbyCamera();
    TestLobbyPlaces();
    TestLobbyLaserHit();
    TestRealmWithLobby();
    TestButtons();
    TestMachineRecalibrate();
    TestHitButton();
    TestPlace();
    TestQuadPose();
    TestLaser();
    TestFollow();
    TestMachineTrigger();
    TestMachineHover();
    TestMachineContinueLoad();
    TestMachineYard();
    TestMachineNewGame();
    TestMachineAutoLoadAndFresh();
    TestMachineSticks();
    TestDraw();
    TestSwitch();
    TestAutoLoadState();
    TestDecide();
    TestHoldB();
    TestSaveSlots();
    TestSeamlessMenuHolds();
    TestSeamlessMenuLoad();
    TestSeamlessMenuOverAutoLoad();
    TestSeamlessMenuLift();
    TestMenuOnce();
    TestAutoRunInTime();
    TestAutoRunUntick();
    TestAutoRunRestart();
    TestAutoRunArrive();
    TestMachineAuto();
    TestRestartPid();
    TestSeamlessCancelForMenu();
    std::printf("vr_main_menu_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
