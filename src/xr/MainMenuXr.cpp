#include "xr/MainMenuXr.h"

#include <cmath>
#include <fstream>
#include <sstream>

#include "common/Log.h"
#include "game/InGameMenuGame.h"
#include "game/SeamlessBootGame.h"
#include "game/VrMainMenu.h"
#include "game/VrMainMenuGame.h"
#include "render/MenuLobby.h"
#include "render/MenuRealm.h"
#include "xr/MenuPanelLayer.h"
#include "xr/MenuRealmLayer.h"

namespace tsv::xr::mainmenuxr {
namespace {

bool g_anchored = false;
menurealm::Anchor g_anchor;
uint64_t g_lastUs = 0;
double g_time = 0.0;  // the realm's clock, s
XrCompositionLayerProjection g_realm{XR_TYPE_COMPOSITION_LAYER_PROJECTION};
XrCompositionLayerProjectionView g_realmViews[2] = {{XR_TYPE_COMPOSITION_LAYER_PROJECTION_VIEW},
                                                    {XR_TYPE_COMPOSITION_LAYER_PROJECTION_VIEW}};
XrCompositionLayerQuad g_panelQuad{XR_TYPE_COMPOSITION_LAYER_QUAD};
XrCompositionLayerQuad g_laserQuads[2] = {{XR_TYPE_COMPOSITION_LAYER_QUAD}, {XR_TYPE_COMPOSITION_LAYER_QUAD}};
uint64_t g_realmShownAt = 0;  // GetTickCount64 of the last frame with the realm

uint64_t NowUs() {
    static LARGE_INTEGER frequency{};
    if (!frequency.QuadPart) QueryPerformanceFrequency(&frequency);
    LARGE_INTEGER now{};
    QueryPerformanceCounter(&now);
    return static_cast<uint64_t>(static_cast<double>(now.QuadPart) * 1.0e6 / static_cast<double>(frequency.QuadPart));
}

// The head between the eyes, and its level forward.
void Head(const XrView views[2], float head[3], float forward[2]) {
    head[0] = (views[0].pose.position.x + views[1].pose.position.x) * 0.5f;
    head[1] = (views[0].pose.position.y + views[1].pose.position.y) * 0.5f;
    head[2] = (views[0].pose.position.z + views[1].pose.position.z) * 0.5f;
    const float q[4] = {views[0].pose.orientation.x, views[0].pose.orientation.y, views[0].pose.orientation.z,
                        views[0].pose.orientation.w};
    static constexpr float kForward[3] = {0.0f, 0.0f, -1.0f};
    float f[3];
    menurealm::Rotate(q, kForward, f);
    const float length = std::sqrt(f[0] * f[0] + f[2] * f[2]);
    forward[0] = length > 1.0e-3f ? f[0] / length : 0.0f;
    forward[1] = length > 1.0e-3f ? f[2] / length : -1.0f;
}

}  // namespace

void Init(ID3D12Device* device, ID3D12CommandQueue* queue, XrSession session, DXGI_FORMAT format,
          uint32_t eyeWidth, uint32_t eyeHeight, const std::wstring& dir) {
    // The 3D lobby's words in main_menu.txt (render/MenuLobby.h): read once.
    static bool read = false;
    if (!read) {
        read = true;
        std::ifstream file(dir + L"main_menu.txt", std::ios::binary);
        std::stringstream text;
        if (file) text << file.rdbuf();
        const menulobby::Settings lobby = menulobby::FromText(text.str());
        menurealmlayer::Configure(lobby);
        Log("menu lobby: main_menu.txt %s: lobby %s, density %.2f (%u scraps, %u embers), MSAA %dx asked",
            file ? "read" : "not there", lobby.on ? "3d" : "flat", lobby.density, menulobby::Flakes(lobby.density),
            menulobby::Embers(lobby.density), lobby.msaa);
    }
    menurealmlayer::Init(device, queue, session, format, eyeWidth, eyeHeight);
    menupanellayer::Init(device, queue, session, format);
}

bool RealmWanted() { return seamless::FadeWanted(); }

bool MakeRealm() { return menurealmlayer::MakePipeline(); }

bool LobbyWanted() { return menurealmlayer::LobbyWanted(); }

bool MakeLobby() { return menurealmlayer::MakeLobbyPipeline(); }

uint32_t Layers(const XrView views[2], XrSpace space, float floorHeight, const XrCompositionLayerBaseHeader* black,
                const XrCompositionLayerBaseHeader** out, uint32_t room) {
    if (!views || !out || room < 1) return 0;
    g_realmShownAt = GetTickCount64();
    float head[3], forward[2];
    Head(views, head, forward);
    if (!g_anchored) {
        g_anchored = true;
        g_anchor.x = head[0];
        g_anchor.z = head[2];
        g_anchor.forwardX = forward[0];
        g_anchor.forwardZ = forward[1];
        Log("menu realm: anchored at (%.2f, %.2f), facing (%.2f, %.2f)", head[0], head[2], forward[0], forward[1]);
    }
    const uint64_t now = NowUs();
    const double dt = g_lastUs && now > g_lastUs ? std::fmin(static_cast<double>(now - g_lastUs) * 1.0e-6, 0.1) : 0.0;
    g_lastUs = now;
    g_time += dt;
    // The real floor; not known: 1.65 m under the eyes.
    const float floorY = std::isfinite(floorHeight) ? -floorHeight : head[1] - 1.65f;
    // The menu's panel and lasers this frame: their quads over the realm, and the torii round
    // the panel in the realm (lit where a laser meets the panel).
    bool changed = false;
    const uint32_t* pixels = vrmainmenu::Pixels(&changed);
    menurealmlayer::LobbyFrame lobby;
    float lp[2][3], lq[2][4], ls[2][2];
    int lasers = 0;
    if (pixels) {
        lobby.panel = vrmainmenu::PanelPose(lobby.panelPosition, lobby.panelOrientation, lobby.panelSize);
        lasers = vrmainmenu::Lasers(lp, lq, ls);
        for (int i = 0; i < lasers && lobby.panel; ++i) {
            if (menulobby::LaserHit(lobby.panelPosition, lobby.panelOrientation, lobby.panelSize, lp[i], lq[i], ls[i],
                                    lobby.hit[lobby.hits])) {
                ++lobby.hits;
            }
        }
    }
    uint32_t count = 0;
    if (menurealmlayer::Ready() &&
        menurealmlayer::Draw(views, space, floorY, g_anchor, static_cast<float>(std::fmod(g_time, 3600.0)), 1.0f,
                             lobby, &g_realm, g_realmViews)) {
        out[count++] = reinterpret_cast<const XrCompositionLayerBaseHeader*>(&g_realm);
    } else if (black) {
        out[count++] = black;  // the realm is not made (yet, or at all): the menu over the black
    }
    // The menu's panel and lasers over it, while the menu is up.
    if (pixels && room > count) {
        if (!menupanellayer::Make()) {
            vrmainmenu::PanelFailed();
            return count;
        }
        if (changed && menupanellayer::Upload(pixels, vrmainmenu::kWidth, vrmainmenu::kHeight)) {
            vrmainmenu::PixelsSent();
        }
        if (lobby.panel && menupanellayer::PanelQuad(space, lobby.panelPosition, lobby.panelOrientation, lobby.panelSize,
                                                     &g_panelQuad)) {
            out[count++] = reinterpret_cast<const XrCompositionLayerBaseHeader*>(&g_panelQuad);
        }
        for (int i = 0; i < lasers && room > count; ++i) {
            if (menupanellayer::LaserQuad(space, lp[i], lq[i], ls[i], &g_laserQuads[i])) {
                out[count++] = reinterpret_cast<const XrCompositionLayerBaseHeader*>(&g_laserQuads[i]);
            }
        }
    }
    return count;
}

uint32_t InGameLayers(XrSpace space, const XrCompositionLayerBaseHeader** out, uint32_t room) {
    if (!out || room < 1) return 0;
    bool changed = false;
    const uint32_t* pixels = ingamemenu::Pixels(&changed);
    if (!pixels) return 0;
    if (!menupanellayer::Make()) {
        ingamemenu::PanelFailed();
        return 0;
    }
    if (changed && menupanellayer::Upload(pixels, ingamemenu::kWidth, ingamemenu::kHeight)) {
        ingamemenu::PixelsSent();
    }
    uint32_t count = 0;
    float position[3], orientation[4], size[2];
    if (ingamemenu::PanelPose(position, orientation, size) &&
        menupanellayer::PanelQuad(space, position, orientation, size, &g_panelQuad)) {
        out[count++] = reinterpret_cast<const XrCompositionLayerBaseHeader*>(&g_panelQuad);
    }
    float lp[2][3], lq[2][4], ls[2][2];
    const int lasers = ingamemenu::Lasers(lp, lq, ls);
    for (int i = 0; i < lasers && room > count; ++i) {
        if (menupanellayer::LaserQuad(space, lp[i], lq[i], ls[i], &g_laserQuads[i])) {
            out[count++] = reinterpret_cast<const XrCompositionLayerBaseHeader*>(&g_laserQuads[i]);
        }
    }
    return count;
}

bool BootShown() { return g_realmShownAt && GetTickCount64() - g_realmShownAt < 500; }

bool Bgra() { return menupanellayer::Bgra(); }

void Destroy() {
    menurealmlayer::Destroy();
    menupanellayer::Destroy();
    g_realmShownAt = 0;
    g_anchored = false;
    g_lastUs = 0;
}

}  // namespace tsv::xr::mainmenuxr
