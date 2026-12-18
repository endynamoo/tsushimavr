#pragma once

// The VR main menu's panel (docs/VR-MAIN-MENU.md 3.3): where it stands, what a hand's laser
// hits, the quads' poses, and its picture (drawn on the CPU with the debug panel's canvas and
// font; xr/MenuPanelLayer.cpp copies it into the quad's swapchain).
//
// World-locked where it opens: 1.2 m ahead on the head's level heading, its middle 10 cm under
// the eyes, facing the player, 0.96 x 0.64 m (about 44 degrees across). Turned away more than
// 60 degrees for a second, it comes round to where the player looks.
//
// No Windows, D3D or OpenXR code: tested by vr_main_menu_selftest.

#include <cmath>
#include <cstdio>
#include <string>

#include "debug/DebugPanel.h"
#include "game/MenuInk.h"
#include "game/VrMainMenu.h"
#include "game/VrMenu.h"

namespace tsv::vrmainmenu {

inline constexpr float kDistance = 1.2f;   // m ahead of the eyes
inline constexpr float kBelowEyes = 0.10f; // its middle under the eyes
inline constexpr float kTurnAwayCos = 0.5f;  // cos 60 degrees
inline constexpr float kTurnAwayS = 1.0f;

// Level, unit forward of a head turn (x, y, z, w); straight up or down: -Z.
inline void LevelForward(const float q[4], float* fx, float* fz) {
    static constexpr float kForward[3] = {0.0f, 0.0f, -1.0f};
    float f[3];
    cameramath::Rotate(q, kForward, f);
    const float length = std::sqrt(f[0] * f[0] + f[2] * f[2]);
    if (!(length > 1.0e-3f)) {
        *fx = 0.0f;
        *fz = -1.0f;
        return;
    }
    *fx = f[0] / length;
    *fz = f[2] / length;
}

// The panel in front of the head along the level heading (fx, fz).
inline prompt::Panel Place(const float head[3], float fx, float fz) {
    prompt::Panel p;
    p.centre[0] = head[0] + fx * kDistance;
    p.centre[1] = head[1] - kBelowEyes;
    p.centre[2] = head[2] + fz * kDistance;
    // Right of the heading: (-fz, 0, fx).
    p.right[0] = -fz * kWidthM * 0.5f;
    p.right[1] = 0.0f;
    p.right[2] = fx * kWidthM * 0.5f;
    p.up[0] = 0.0f;
    p.up[1] = kHeightM * 0.5f;
    p.up[2] = 0.0f;
    return p;
}

// A quad's pose from a panel (its half axes right and up, orthogonal): the middle, the turn
// (x, y, z, w) whose X is right and Y is up (OpenXR's quad faces its +Z), and its size.
inline void QuadPose(const prompt::Panel& p, float position[3], float orientation[4], float size[2]) {
    float r[3], u[3];
    const float rl = std::sqrt(p.right[0] * p.right[0] + p.right[1] * p.right[1] + p.right[2] * p.right[2]);
    const float ul = std::sqrt(p.up[0] * p.up[0] + p.up[1] * p.up[1] + p.up[2] * p.up[2]);
    for (int i = 0; i < 3; ++i) {
        position[i] = p.centre[i];
        r[i] = rl > 0.0f ? p.right[i] / rl : (i == 0 ? 1.0f : 0.0f);
        u[i] = ul > 0.0f ? p.up[i] / ul : (i == 1 ? 1.0f : 0.0f);
    }
    const float n[3] = {r[1] * u[2] - r[2] * u[1], r[2] * u[0] - r[0] * u[2], r[0] * u[1] - r[1] * u[0]};
    // The rotation's columns are r, u, n.
    const float m00 = r[0], m01 = u[0], m02 = n[0];
    const float m10 = r[1], m11 = u[1], m12 = n[1];
    const float m20 = r[2], m21 = u[2], m22 = n[2];
    const float trace = m00 + m11 + m22;
    float x, y, z, w;
    if (trace > 0.0f) {
        const float s = std::sqrt(trace + 1.0f) * 2.0f;
        w = 0.25f * s;
        x = (m21 - m12) / s;
        y = (m02 - m20) / s;
        z = (m10 - m01) / s;
    } else if (m00 > m11 && m00 > m22) {
        const float s = std::sqrt(1.0f + m00 - m11 - m22) * 2.0f;
        w = (m21 - m12) / s;
        x = 0.25f * s;
        y = (m01 + m10) / s;
        z = (m02 + m20) / s;
    } else if (m11 > m22) {
        const float s = std::sqrt(1.0f + m11 - m00 - m22) * 2.0f;
        w = (m02 - m20) / s;
        x = (m01 + m10) / s;
        y = 0.25f * s;
        z = (m12 + m21) / s;
    } else {
        const float s = std::sqrt(1.0f + m22 - m00 - m11) * 2.0f;
        w = (m10 - m01) / s;
        x = (m02 + m20) / s;
        y = (m12 + m21) / s;
        z = 0.25f * s;
    }
    orientation[0] = x;
    orientation[1] = y;
    orientation[2] = z;
    orientation[3] = w;
    size[0] = 2.0f * rl;
    size[1] = 2.0f * ul;
}

// The panel comes round when the head has looked more than 60 degrees away from it for a second.
class Follow {
public:
    // The head's and the panel's level headings; dt in s. True: place it again now.
    bool Update(float headFx, float headFz, float panelFx, float panelFz, float dt) {
        const float cosine = headFx * panelFx + headFz * panelFz;
        if (cosine >= kTurnAwayCos) {
            away_ = 0.0f;
            return false;
        }
        away_ += dt > 0.0f && dt < 1.0f ? dt : 0.0f;
        if (away_ >= kTurnAwayS) {
            away_ = 0.0f;
            return true;
        }
        return false;
    }

private:
    float away_ = 0.0f;
};

// R9 of the VR UI rework (vr_ui.txt menu_glide): when Follow says the panel comes round, its
// heading glides there (time constant `tau` s) instead of jumping; the panel is placed at the
// glide's heading each frame. Within half a degree the glide is done.
class HeadingGlide {
public:
    void Start(float fromFx, float fromFz, float toFx, float toFz) {
        yaw_ = std::atan2(fromFx, fromFz);
        target_ = std::atan2(toFx, toFz);
        active_ = std::isfinite(yaw_) && std::isfinite(target_);
    }
    void Stop() { active_ = false; }
    bool active() const { return active_; }
    // dt and tau in s; the heading now into (fx, fz). False: no glide (nothing written).
    bool Update(float dt, float tau, float* fx, float* fz) {
        if (!active_) return false;
        if (!std::isfinite(dt) || dt < 0.0f) dt = 0.0f;
        if (dt > 0.5f) dt = 0.5f;
        const float off = Wrap(target_ - yaw_);
        const float k = tau > 1.0e-3f ? 1.0f - std::exp(-dt / tau) : 1.0f;
        yaw_ = Wrap(yaw_ + off * k);
        if (std::fabs(Wrap(target_ - yaw_)) < 0.5f * 3.14159265f / 180.0f) {
            yaw_ = target_;
            active_ = false;
        }
        *fx = std::sin(yaw_);
        *fz = std::cos(yaw_);
        return true;
    }

private:
    static float Wrap(float a) {
        const float pi = 3.14159265f;
        if (!std::isfinite(a)) return 0.0f;
        a = std::fmod(a + pi, 2.0f * pi);
        if (a < 0.0f) a += 2.0f * pi;
        return a - pi;
    }
    bool active_ = false;
    float yaw_ = 0.0f, target_ = 0.0f;
};

// The panel's level heading (toward it from the player): -its normal.
inline void PanelForward(const prompt::Panel& p, float* fx, float* fz) {
    const float l = std::sqrt(p.right[0] * p.right[0] + p.right[2] * p.right[2]);
    // right = (-fz, 0, fx) * w: fx = right.z, fz = -right.x
    *fx = l > 0.0f ? p.right[2] / l : 0.0f;
    *fz = l > 0.0f ? -p.right[0] / l : -1.0f;
}

// One hand's laser on the panel: where it meets it (u, v) and how far, or not.
inline Hand Aim(const prompt::Panel& panel, const vrmenu::Ray& ray, float trigger, float* distance) {
    Hand h;
    h.trigger = trigger;
    float d = 0.0f;
    h.onPanel = vrmenu::HitPanel(panel, ray, &h.u, &h.v, &d);
    if (distance) *distance = h.onPanel ? d : 0.0f;
    return h;
}

// The laser's length: to the panel when it hits it, else this far.
inline constexpr float kLaserFree = 1.5f;

// --- The picture ---------------------------------------------------------------------------

namespace dp = tsv::debugpanel;

// The shared panel look (debug/DebugPanel.h style; the VR UI rework): the same colours for every
// mod panel and the banners.
inline constexpr dp::Rgba kBack = dp::style::kBack;
inline constexpr dp::Rgba kRow = dp::style::kRow;
inline constexpr dp::Rgba kRowLit = dp::style::kRowLit;
inline constexpr dp::Rgba kRowGrey = dp::style::kRowGrey;
inline constexpr dp::Rgba kEdge = dp::style::kEdge;
inline constexpr dp::Rgba kPaper = dp::style::kPaper;
// The home page's title: the project's name (2026-12-09; formerly Tsushima VR), drawn with
// a macron over its o (Draw).
inline constexpr const char* kTitle = "Genko: Fallen Tsushima";
inline constexpr dp::Rgba kDim = dp::style::kDim;
inline constexpr dp::Rgba kNote = dp::style::kNote;
inline constexpr dp::Rgba kDot = dp::style::kDot;

inline void Frame(dp::Canvas* c, int x0, int y0, int x1, int y1, uint32_t v, int thick) {
    c->Fill(x0, y0, x1, y0 + thick, v);
    c->Fill(x0, y1 - thick, x1, y1, v);
    c->Fill(x0, y0, x0 + thick, y1, v);
    c->Fill(x1 - thick, y0, x1, y1, v);
}

inline void Dot(dp::Canvas* c, int cx, int cy, int r, uint32_t v) {
    for (int y = -r; y <= r; ++y) {
        for (int x = -r; x <= r; ++x) {
            if (x * x + y * y <= r * r) c->Set(cx + x, cy + y, v);
        }
    }
}

// The auto load's spinner: kSpinDots dots round (cx, cy), the one at `spin` (mod kSpinDots)
// bright and the two behind it fading.
inline constexpr int kSpinDots = 8;
inline void Spinner(dp::Canvas* c, int cx, int cy, int r, int spin, uint32_t bright, uint32_t dim) {
    const int head = ((spin % kSpinDots) + kSpinDots) % kSpinDots;
    for (int i = 0; i < kSpinDots; ++i) {
        const float a = 6.2831853f * static_cast<float>(i) / static_cast<float>(kSpinDots);
        const int x = cx + static_cast<int>(std::lround(std::sin(a) * static_cast<float>(r)));
        const int y = cy - static_cast<int>(std::lround(std::cos(a) * static_cast<float>(r)));
        const int behind = (head - i + kSpinDots) % kSpinDots;
        Dot(c, x, y, behind == 0 ? 6 : behind <= 2 ? 5 : 4, behind <= 2 ? bright : dim);
    }
}

// The text a button shows (Continue's second line apart): one word each (the owner, 2026-12-16;
// InGameMenu.h OneWord, in_game_menu_selftest). A greyed one is its word greyed: Training needs a
// save (Continue's "No save yet" says so). The Auto load box is a setting (a box and its words).
inline std::string Label(const Button& b, const Machine& m) {
    switch (b.item) {
        case Item::Continue: return "Continue";
        case Item::Load: return "Load";
        case Item::NewGame: return "New";      // a new game (the story from the beginning)
        case Item::StartFresh: return "Fresh";  // a new save of the mod's own
        case Item::PracticeYard: return "Training";
        case Item::Settings: return "Settings";
        case Item::Quit: return "Quit";
        case Item::Recalibrate: return "Recalibrate";
        case Item::AutoLoad: return "Auto load";
        case Item::Back: return "Back";
        case Item::Yes: return "Yes";
        case Item::No: return "No";
        case Item::Save: {
            const auto& saves = m.saves();
            if (b.index < 0 || b.index >= static_cast<int>(saves.size())) return "?";
            const SaveEntry& e = saves[static_cast<size_t>(b.index)];
            return e.label.empty() ? SlotTitle(e.slot) : e.label;
        }
        default: return "";
    }
}

// The whole panel as it was before the ink look (vr_ui.txt `style shared` or `style old`): the
// page's rows, the highlight, the status line, and where the lasers meet it.
inline void DrawOld(dp::Canvas* c, const Machine& m, const Hand hands[2]) {
    const uint32_t back = c->Pack(kBack);
    c->Fill(0, 0, c->width, c->height, back);
    Frame(c, 0, 0, c->width, c->height, c->Pack(kEdge), 3);
    const Page page = m.page();
    // The home page shows the project's name, Genko: Fallen Tsushima, with the macron over the o
    // (the 5x8 font is ASCII only): a bar over the 'o' (the 5th letter), on the glyph's top row,
    // which the lower-case o leaves empty.
    const char* title = page == Page::Load ? "Load" : page == Page::ConfirmNew ? "New game" : kTitle;
    c->Text(40, 28, title, c->Pack(kPaper), 5, c->width - 40);
    if (title == kTitle) {
        const int scale = 5, ox = 40 + 4 * dp::kCellW * scale;
        c->Fill(ox + 1 * scale, 28, ox + 4 * scale, 28 + scale, c->Pack(kPaper));
    }
    const std::vector<Button> buttons = Buttons(m.view());
    for (size_t i = 0; i < buttons.size(); ++i) {
        const Button& b = buttons[i];
        const bool lit = b.enabled && (static_cast<int>(i) == m.focus() || static_cast<int>(i) == m.hover(0) ||
                                       static_cast<int>(i) == m.hover(1));
        const uint32_t text = c->Pack(b.enabled ? kPaper : kDim);
        if (b.item == Item::AutoLoad) {
            // A box and its words, no row behind them.
            if (lit) c->Fill(b.x0, b.y0, b.x1, b.y1, c->Pack(kRow));
            const int box = 40, bx = b.x0 + 10, by = b.y0 + (b.y1 - b.y0 - box) / 2;
            Frame(c, bx, by, bx + box, by + box, c->Pack(lit ? kPaper : kEdge), 4);
            if (m.autoLoad()) c->Fill(bx + 10, by + 10, bx + box - 10, by + box - 10, c->Pack(kRowLit));
            if (m.autoRun()) {
                // The run: the spinner at the row's right end, what it does under the words.
                c->Text(bx + box + 20, b.y0 + 6, "Auto load", text, 3, b.x1 - 70);
                Spinner(c, b.x1 - 34, (b.y0 + b.y1) / 2, 20, m.spin(), c->Pack(kPaper), c->Pack(kEdge));
                c->Text(bx + box + 20, b.y0 + 40, m.autoLine(), c->Pack(kNote), 2, b.x1 - 70);
                continue;
            }
            c->Text(bx + box + 20, b.y0 + 6, "Auto load", text, 3, b.x1 - 10);
            c->Text(bx + box + 20, b.y0 + 40, "Next time, load the newest save at once (B cancels it).",
                    c->Pack(kDim), 2, b.x1 - 10);
            continue;
        }
        c->Fill(b.x0, b.y0, b.x1, b.y1, c->Pack(!b.enabled ? kRowGrey : lit ? kRowLit : kRow));
        if (lit) Frame(c, b.x0, b.y0, b.x1, b.y1, c->Pack(kPaper), 3);
        const std::string label = Label(b, m);
        if (b.item == Item::Continue) {
            c->Text(b.x0 + 20, b.y0 + 14, label, text, 4, b.x1 - 10);
            const int i2 = NewestContinue(m.saves());
            const std::string sub = i2 >= 0 ? (m.saves()[static_cast<size_t>(i2)].label.empty()
                                                   ? SlotTitle(m.saves()[static_cast<size_t>(i2)].slot)
                                                   : m.saves()[static_cast<size_t>(i2)].label)
                                            : "No save yet";
            c->Text(b.x0 + 20, b.y0 + 62, sub, c->Pack(b.enabled ? kNote : kDim), 2, b.x1 - 10);
            continue;
        }
        int scale = b.item == Item::Save ? 3 : 4;
        // A label too long for its row at 4 (Recalibrate in the right column) is drawn at 3.
        if (scale == 4 && static_cast<int>(label.size()) * dp::kCellW * 4 > b.x1 - b.x0 - 30) scale = 3;
        const int h = dp::kGlyphH * scale;
        c->Text(b.x0 + 20, b.y0 + (b.y1 - b.y0 - h) / 2, label, text, scale, b.x1 - 10);
    }
    if (page == Page::ConfirmNew) {
        const uint32_t t = c->Pack(kPaper);
        c->Text(40, 120, "Start the story from the beginning?", t, 3, c->width - 40);
        c->Text(40, 180, "Your saves stay in the Load list, but the game may", c->Pack(kDim), 2, c->width - 40);
        c->Text(40, 206, "write over its autosave as the new game goes on.", c->Pack(kDim), 2, c->width - 40);
        c->Text(40, 260, "B goes back.", c->Pack(kDim), 2, c->width - 40);
    }
    if (page == Page::Load && m.saves().size() > static_cast<size_t>(kMaxSaveRows)) {
        c->Text(360, 556, "(the newest " + std::to_string(kMaxSaveRows) + " shown)", c->Pack(kDim), 2, c->width - 40);
    }
    if (!m.status().empty()) {
        const int y = page == Page::Busy ? 280 : 512;
        const int scale = page == Page::Busy ? 4 : 2;
        c->Text(40, y, m.status(), c->Pack(kNote), scale, c->width - 40);
    }
    if (page == Page::Busy) {
        c->Text(40, 560, m.busyNote().empty() ? std::string("The realm stays until you are in the world.") : m.busyNote(),
                c->Pack(kDim), 2, c->width - 40);
    }
    // The lasers' dots.
    for (int h = 0; h < 2; ++h) {
        if (!hands[h].onPanel) continue;
        const int x = static_cast<int>(hands[h].u * static_cast<float>(c->width));
        const int y = static_cast<int>(hands[h].v * static_cast<float>(c->height));
        Dot(c, x, y, 9, c->Pack(kEdge));
        Dot(c, x, y, 6, c->Pack(kDot));
    }
}

// --- The ink look (game/MenuInk.h; the owner, 2026-12-16: "The entire VR menu needs the same
// makeover as our banners") ----------------------------------------------------------------------

namespace mi = tsv::menuink;

// The home page's title in the ink look: the project's name with its o's line (the serif has it).
inline constexpr const char* kInkTitle = "Genk\xC5\x8D: Fallen Tsushima";

// What the picture shows but the pointers' dots (menuink::Painter keeps the picture until it changes).
inline uint64_t StateKey(const Machine& m) {
    mi::Key k;
    const View v = m.view();
    k.Add(static_cast<int64_t>(v.page)).Add(static_cast<int64_t>(v.hasSave)).Add(static_cast<int64_t>(v.saves));
    k.Add(static_cast<int64_t>(v.startFresh) | static_cast<int64_t>(v.yard) << 1 | static_cast<int64_t>(v.autoRun) << 2 |
          static_cast<int64_t>(m.autoLoad()) << 3);
    k.Add(static_cast<int64_t>(m.focus())).Add(static_cast<int64_t>(m.hover(0))).Add(static_cast<int64_t>(m.hover(1)));
    k.Add(static_cast<int64_t>(m.spin())).Add(m.autoLine()).Add(m.busyNote()).Add(m.status());
    for (const SaveEntry& e : m.saves()) k.Add(static_cast<int64_t>(e.slot)).Add(e.label);
    return k.value();
}

// The picture without the pointers, in the ink look, into `c` (the panel's wash already in it).
inline void Compose(dp::Canvas* c, mi::Painter* p, const Machine& m) {
    const mi::Metrics mm = mi::MenuMetrics();
    const Page page = m.page();
    const char* title = page == Page::Load ? "Load" : page == Page::ConfirmNew ? "New game" : kInkTitle;
    const char* seal = page == Page::Load ? "Load" : page == Page::ConfirmNew ? "New" : page == Page::Busy ? "Busy" : "Home";
    // The art (game/MenuArt.h, phase 2): the realm's painting behind the title, a picture on each button,
    // the realm under its red moon in the first page's empty corner.
    namespace ma = tsv::menuart;
    ma::Library* art = p->Art();
    if (const ma::data::Picture* pic = ma::Find(ma::BootHeader(seal))) {
        ma::Draw(c, art, pic->name, 930 - pic->w, mm.ruleY + 2 - pic->h, 0, 0, ma::kHeader);
    }
    if (page == Page::Main) {
        if (const ma::data::Picture* scene = ma::Find(ma::kRealmScene)) {
            ma::Draw(c, art, scene->name, 640, 316, 0, 0, ma::kHeader);
        }
    }
    mi::Header(c, mm, title, p->Seal(seal, mm.seal, c->bgra));
    const auto line = [&](int x, int top, const std::string& text, int right, dp::Rgba colour) {
        mi::Words(c, x, top + mm.lineCap, text, mi::Face::Body, mm.lineCap, mm.lineMinCap, right - x, colour);
    };
    const std::vector<Button> buttons = Buttons(m.view());
    for (size_t i = 0; i < buttons.size(); ++i) {
        const Button& b = buttons[i];
        const bool lit = b.enabled && (static_cast<int>(i) == m.focus() || static_cast<int>(i) == m.hover(0) ||
                                       static_cast<int>(i) == m.hover(1));
        const dp::Rgba ink = b.enabled ? mi::kPaper : mi::kDim;
        if (b.item == Item::AutoLoad) {
            // A box and its words, a stroke behind them only when lit.
            if (lit) mi::Stroke(c, p, b.x0, b.y0, b.x1, b.y1, mi::State::Plain);
            const int box = 40, bx = b.x0 + 10, by = b.y0 + (b.y1 - b.y0 - box) / 2;
            mi::Box(c, bx, by, box, lit, false, m.autoLoad());
            const int x = bx + box + 20;
            mi::Words(c, x, b.y0 + 6 + mm.navCap, "Auto load", mi::Face::Title, mm.navCap, mm.navMinCap, b.x1 - 80 - x, ink);
            if (m.autoRun()) {
                Spinner(c, b.x1 - 34, (b.y0 + b.y1) / 2, 20, m.spin(), c->Pack(kPaper), c->Pack(mi::kDim));
                line(x, b.y0 + 40, m.autoLine(), b.x1 - 70, mi::kGold);
            } else {
                line(x, b.y0 + 40, "Next time, load the newest save at once (B cancels it).", b.x1 - 10, mi::kDim);
            }
            continue;
        }
        mi::Stroke(c, p, b.x0, b.y0, b.x1, b.y1, !b.enabled ? mi::State::Grey : lit ? mi::State::Lit : mi::State::Plain);
        const std::string label = Label(b, m);
        int x = b.x0 + 20, right = b.x1 - 18;
        const std::string icon = b.item == Item::Save ? std::string(ma::kSaveIcon) : ma::BootIcon(label);
        const ma::Tint tint = b.enabled ? ma::kPlain : ma::kGrey;
        if (b.item == Item::Continue && ma::Has(icon)) {
            const int size = b.y1 - b.y0 - 16;  // at the right end of the tall button, as Resume's
            ma::Draw(c, art, icon, b.x1 - 30 - size, b.y0 + 8, size, size, tint);
            right = b.x1 - 30 - size - 12;
        } else if (ma::Has(icon)) {
            const int size = std::min(44, b.y1 - b.y0 - 10);
            ma::Draw(c, art, icon, x - 6, b.y0 + (b.y1 - b.y0 - size) / 2, size, size, tint);
            x += size + 4;
        }
        if (b.item == Item::Continue) {
            mi::Words(c, x, b.y0 + 18 + mm.navCap, label, mi::Face::Title, mm.navCap, mm.navMinCap, right - x, ink);
            const int i2 = NewestContinue(m.saves());
            const std::string sub = i2 >= 0 ? (m.saves()[static_cast<size_t>(i2)].label.empty()
                                                   ? SlotTitle(m.saves()[static_cast<size_t>(i2)].slot)
                                                   : m.saves()[static_cast<size_t>(i2)].label)
                                            : "No save yet";
            line(x, b.y0 + 62, sub, right, b.enabled ? mi::kGold : mi::kDim);
            continue;
        }
        // The one-word buttons in the title's serif; a save (the player's own) in Segoe UI.
        const bool save = b.item == Item::Save;
        const mi::Face face = save ? mi::Face::Body : mi::Face::Title;
        const int cap = save ? mm.rowCap : mm.navCap, least = save ? mm.rowMinCap : mm.navMinCap;
        const int size = mi::FitCap(face, label, cap, least, right - x);
        mi::Words(c, x, mi::MiddleBase(b.y0, b.y1, size), label, face, size, least, right - x, ink);
    }
    if (page == Page::ConfirmNew) {
        mi::Words(c, 40, 120 + mm.navCap, "Start the story from the beginning?", mi::Face::Title, mm.navCap, mm.navMinCap,
                  c->width - 80, mi::kPaper);
        line(40, 180, "Your saves stay in the Load list, but the game may", c->width - 40, mi::kDim);
        line(40, 206, "write over its autosave as the new game goes on.", c->width - 40, mi::kDim);
        line(40, 260, "B goes back.", c->width - 40, mi::kDim);
    }
    if (page == Page::Load && m.saves().size() > static_cast<size_t>(kMaxSaveRows)) {
        line(360, 556, "(the newest " + std::to_string(kMaxSaveRows) + " shown)", c->width - 40, mi::kDim);
    }
    if (!m.status().empty()) {
        if (page == Page::Busy) {
            mi::Words(c, 40, 280 + mm.titleCap, m.status(), mi::Face::Title, mm.titleCap, mm.navMinCap, c->width - 80,
                      mi::kGold);
        } else {
            line(40, 512, m.status(), c->width - 40, mi::kGold);
        }
    }
    if (page == Page::Busy) {
        line(40, 560, m.busyNote().empty() ? std::string("The realm stays until you are in the world.") : m.busyNote(),
             c->width - 40, mi::kDim);
    }
}

// The whole panel: in the ink look (`ink`, vr_ui.txt `style ink`, the default) composed once per
// state into `painter`'s kept picture (none: composed now) and copied, the lasers' dots over it;
// else as before (DrawOld).
inline void Draw(dp::Canvas* c, const Machine& m, const Hand hands[2], mi::Painter* painter = nullptr, bool ink = true) {
    if (!ink) {
        DrawOld(c, m, hands);
        return;
    }
    mi::Painter local;
    mi::Painter* p = painter ? painter : &local;
    const uint64_t key = StateKey(m);
    if (!p->Has(key, c->width, c->height, c->bgra)) {
        dp::Canvas* base = p->Begin(c->width, c->height, c->bgra);
        Compose(base, p, m);
        p->Done(key);
    }
    p->CopyTo(c);
    for (int h = 0; h < 2; ++h) {
        if (!hands[h].onPanel) continue;
        const int x = static_cast<int>(hands[h].u * static_cast<float>(c->width));
        const int y = static_cast<int>(hands[h].v * static_cast<float>(c->height));
        mi::Dot(c, x, y, 9, c->Pack(kEdge));
        mi::Dot(c, x, y, 6, c->Pack(kDot));
    }
}

}  // namespace tsv::vrmainmenu
