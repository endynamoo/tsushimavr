#pragma once

// The mod's own text in the headset (the VR UI swarm; the owner, 2026-12-15: "Swarm a VR UI
// fix"): how a banner's text fits its strip, which banner is up when several want the one strip,
// and where the strip sits so it does not cover the HUD, the subtitles or the debug panel.
// Pure (no Windows, D3D, OpenXR or game code): banner_layout_selftest. Used by
// xr/DebugPanelLayer.cpp (ShowBanner, UpdateBanner, BannerLayer, Layer).
//
// What today's logs showed (tsushimavr*.log, 2026-12-15):
// - Text cut at the item strip's 27 letters: "Town: stronghold (level 3): +6 Mongols, 2 Oni, a
//   counter wave, the fallen around it" (84), "The war: Resistance, a village is free: raids begin"
//   (51), "Hachiman's Fury: 3.8 Ki, you have 1 (+0.8)" (42), "Ki [###--] 3/5, next 25%  +1 Ki"
//   (31: the "+1 Ki" lost). Fit: a short title row (up to the last ": " that fits), then the
//   detail wrapped at words, at most kRows rows of kCols letters, the last cut with "...".
// - One strip, two owners: in a fight at low health the LOW HEALTH prompt (HeadTracking.cpp, 4 a
//   second) and the Ki readout (KiGame.cpp) took the strip from each other every 100 to 250 ms
//   (13:21:12.915 to 13:21:16.164, 2026-12-15: 26 swaps in 3 s; 146 "LOW HEALTH" banners in a
//   day), each swap placed afresh: a flicker. Queue: a prompt holds the strip; a one-shot banner
//   (an item, a fortress level, a quest, an ability) waits its turn; a live readout (Ki, Resolve,
//   a cooldown, the coach) only takes a free strip.
// - A one-shot banner put up while another was up replaced it at once (ShowBanner): two fortress
//   levels in a row showed only the second. Queue: they wait (at most kMostWaiting, the same text
//   once), each up at least kLeastShowMs when others wait and never more than kMostShowMs.
// - The banners sat 20 deg left and 26 (30 for the item) deg down: on the HUD's bottom left, over
//   health, Resolve and the tools. Layout: the left band sits just above that corner's content,
//   right of the subtitles' quad, under the top-left corner (Place).
// - The debug panel's default (35 deg left, 20 down, head-followed) covered the left band's
//   outer end: with vr_ui.txt on and the panel at its default place, it goes up just clear of
//   the band (PanelPitch).

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <deque>
#include <string>
#include <vector>

#include "debug/DebugPanel.h"
#include "xr/HudLayout.h"
#include "xr/VrUi.h"

namespace tsv::bannerlayout {

namespace dp = tsv::debugpanel;

// --- Fit: the text into rows ------------------------------------------------------------------

inline constexpr int kCols = dp::BannerColumns(dp::kWrapBanner);  // 36
inline constexpr int kRows = dp::kWrapRows;                         // 3

struct Fit {
    std::vector<std::string> rows;
    bool cut = false;     // something did not fit (the last row ends in "...")
    bool titled = false;  // the first row is a title (split at ": ")
    std::string Joined() const {
        std::string s;
        for (size_t i = 0; i < rows.size(); ++i) {
            if (i) s += '\n';
            s += rows[i];
        }
        return s;
    }
};

// `rows` lines (word-wrapped at `cols`) put into *out, at most `room` of them; true when all fit.
inline bool PutWrapped(const std::string& text, int cols, int room, std::vector<std::string>* out) {
    const std::vector<std::string> lines = dp::Wrap(text, cols);
    const int n = static_cast<int>(lines.size());
    for (int i = 0; i < n && i < room; ++i) out->push_back(lines[static_cast<size_t>(i)]);
    return n <= room;
}

// The last row cut with "..." (the text went on).
inline void MarkCut(std::vector<std::string>* rows, int cols) {
    if (rows->empty()) return;
    std::string& last = rows->back();
    if (static_cast<int>(last.size()) > cols - 3) last.resize(static_cast<size_t>(cols - 3));
    while (!last.empty() && last.back() == ' ') last.pop_back();
    last += "...";
}

// `text` into at most `maxRows` rows of `cols` letters. Rows the caller split with '\n' stay rows
// (each wrapped). Otherwise, a text longer than one row is split into a title (up to the last
// ": " whose title fits a row; failing that the first) and the detail, wrapped at words.
inline Fit FitText(const std::string& text, int cols = kCols, int maxRows = kRows) {
    Fit f;
    if (cols < 4 || maxRows < 1) return f;
    std::string clean;
    for (char ch : text) {  // tabs and CRs as spaces, other control letters dropped
        if (ch == '\t' || ch == '\r') ch = ' ';
        if (ch == '\n' || static_cast<unsigned char>(ch) >= 32) clean += ch;
    }
    if (clean.find('\n') != std::string::npos) {
        size_t at = 0;
        bool all = true;
        while (at <= clean.size()) {
            size_t end = clean.find('\n', at);
            if (end == std::string::npos) end = clean.size();
            const int room = maxRows - static_cast<int>(f.rows.size());
            if (room <= 0) {
                all = false;
                break;
            }
            const std::string line = clean.substr(at, end - at);
            if (line.empty()) f.rows.push_back(std::string());
            else if (!PutWrapped(line, cols, room, &f.rows)) all = false;
            at = end + 1;
        }
        if (!all) {
            f.cut = true;
            MarkCut(&f.rows, cols);
        }
        return f;
    }
    if (static_cast<int>(clean.size()) <= cols) {
        f.rows.push_back(clean);
        return f;
    }
    if (maxRows >= 2) {
        // The title: the last ": " that leaves a title of one row, else the first.
        size_t split = std::string::npos;
        for (size_t p = clean.find(": "); p != std::string::npos; p = clean.find(": ", p + 1)) {
            if (static_cast<int>(p) <= cols) split = p;
        }
        if (split != std::string::npos && split > 0) {
            f.rows.push_back(clean.substr(0, split));
            f.titled = true;
            if (!PutWrapped(clean.substr(split + 2), cols, maxRows - 1, &f.rows)) {
                f.cut = true;
                MarkCut(&f.rows, cols);
            }
            return f;
        }
    }
    if (!PutWrapped(clean, cols, maxRows, &f.rows)) {
        f.cut = true;
        MarkCut(&f.rows, cols);
    }
    return f;
}

// --- The queue: who has the strip ------------------------------------------------------------

inline constexpr uint64_t kMostShowMs = 8000;   // no banner up longer in one go
inline constexpr uint64_t kLeastShowMs = 1500;  // a one-shot up at least this long when others wait
inline constexpr uint64_t kMostWaitMs = 20000;  // a waiting one-shot older than this is dropped
inline constexpr size_t kMostWaiting = 4;       // one-shots waiting at most (the oldest dropped)

// Live: a readout that updates (Ki, Resolve, a cooldown, the coach): only a free strip, never
// queued. Once: an event's banner (an item, a fortress level, a quest, an ability): waits its
// turn. Prompt: what to do now (LOW HEALTH, DOWNED): holds the strip while it is asked.
enum class Kind : uint8_t { Live, Once, Prompt };

inline const char* KindName(Kind k) {
    switch (k) {
        case Kind::Live: return "live";
        case Kind::Once: return "one-shot";
        case Kind::Prompt: return "prompt";
    }
    return "?";
}

struct Item {
    std::string text;
    uint64_t ms = 0;
    Kind kind = Kind::Once;
    int tag = 0;          // the caller's (DebugPanelLayer: the coach's strip or the left band)
    int rows = 1;         // the caller's: its rows
    float yawDeg = 0.0f, pitchDeg = 0.0f;  // the caller's own place (without the band)
    uint64_t askedAt = 0; // when it was asked (a waiting one's age)
    uint8_t art = 0;      // the caller's: its look's kind (xr/BannerArt.h Kind; 0 Auto: from the words)
};

enum class Verdict : uint8_t {
    Show,       // up now
    Same,       // the same banner's new text (place and time kept, time runs on)
    Queued,     // waits its turn
    Duplicate,  // the same text is up or waiting: dropped
    Refused,    // a live readout while the strip is taken
};

inline const char* VerdictName(Verdict v) {
    switch (v) {
        case Verdict::Show: return "shown";
        case Verdict::Same: return "the same banner's new text";
        case Verdict::Queued: return "queued";
        case Verdict::Duplicate: return "a duplicate, dropped";
        case Verdict::Refused: return "refused (the strip is taken)";
    }
    return "?";
}

// One strip, any thread (the caller holds a lock). Times in ms (GetTickCount64).
class Queue {
public:
    // A banner asked now. Show and Same: `Current()` is it (the caller puts it up).
    Verdict Ask(Item item, uint64_t now) {
        item.askedAt = now;
        if (item.ms > kMostShowMs) item.ms = kMostShowMs;
        if (item.ms == 0) item.ms = 1;
        const bool up = Up(now);
        switch (item.kind) {
            case Kind::Prompt:
                if (up && cur_.kind == Kind::Prompt) return Take(item, now, true);
                if (up && cur_.kind == Kind::Once) {
                    // The one-shot comes back after the prompt with what it had left (at least
                    // kLeastShowMs).
                    Item back = cur_;
                    const uint64_t left = until_ > now ? until_ - now : 0;
                    back.ms = left > kLeastShowMs ? left : kLeastShowMs;
                    back.askedAt = now;
                    waiting_.push_front(back);
                    Trim();
                }
                return Take(item, now, false);
            case Kind::Once:
                if (up && (cur_.kind == Kind::Once || cur_.kind == Kind::Prompt)) {
                    if (cur_.text == item.text) return Verdict::Duplicate;
                    for (const Item& w : waiting_) {
                        if (w.text == item.text) return Verdict::Duplicate;
                    }
                    waiting_.push_back(item);
                    dropped_ += Trim();
                    return Verdict::Queued;
                }
                return Take(item, now, false);
            case Kind::Live:
                if (up && cur_.kind != Kind::Live) return Verdict::Refused;
                if (!waiting_.empty()) return Verdict::Refused;  // Pump puts the next one up
                return Take(item, now, up && cur_.tag == item.tag);
        }
        return Verdict::Refused;
    }

    // Each frame: the next waiting one-shot when the strip frees (or the current one-shot has had
    // kLeastShowMs and others wait). True: `Current()` is a new banner to put up.
    bool Pump(uint64_t now) {
        while (!waiting_.empty() && now - waiting_.front().askedAt > kMostWaitMs) {
            waiting_.pop_front();
            ++dropped_;
        }
        if (waiting_.empty()) return false;
        if (Up(now)) {
            if (cur_.kind == Kind::Prompt) return false;
            if (cur_.kind == Kind::Once && now - since_ < kLeastShowMs) return false;
            // A live readout gives way at once; a one-shot after kLeastShowMs.
        }
        Item next = waiting_.front();
        waiting_.pop_front();
        Take(next, now, false);
        return true;
    }

    // The strip given up (the banner's layer is gone).
    void Clear() {
        until_ = 0;
        waiting_.clear();
    }

    bool Up(uint64_t now) const { return until_ != 0 && now < until_; }
    const Item& Current() const { return cur_; }
    uint64_t Until() const { return until_; }
    size_t Waiting() const { return waiting_.size(); }
    uint32_t Dropped() const { return dropped_; }

private:
    Verdict Take(const Item& item, uint64_t now, bool same) {
        cur_ = item;
        if (!same) since_ = now;
        until_ = now + item.ms;
        return same ? Verdict::Same : Verdict::Show;
    }
    uint32_t Trim() {
        uint32_t n = 0;
        while (waiting_.size() > kMostWaiting) {
            waiting_.pop_front();
            ++n;
        }
        return n;
    }

    Item cur_;
    uint64_t since_ = 0;
    uint64_t until_ = 0;
    std::deque<Item> waiting_;
    uint32_t dropped_ = 0;
};

// --- Layout: the bands --------------------------------------------------------------------------
//
// Angles in degrees from the body's forward and the horizon: yaw left positive, pitch up
// positive. A box's left > right (left is further left), top > bottom.

struct Box {
    float left = 0, right = 0, top = 0, bottom = 0;
    float Yaw() const { return 0.5f * (left + right); }
    float Pitch() const { return 0.5f * (top + bottom); }
};

inline bool Overlap(const Box& a, const Box& b, float gap = 0.0f) {
    return a.right < b.left + gap && b.right < a.left + gap && a.bottom < b.top + gap && b.bottom < a.top + gap;
}

inline Box Centred(float yaw, float pitch, float w, float h) {
    return Box{yaw + 0.5f * w, yaw - 0.5f * w, pitch + 0.5f * h, pitch - 0.5f * h};
}

// The game image's height over its width as the eyes see it (hud::ImageAspect). The HUD layer
// has the eyes' tangents; the banners do not, so they take Quest 3's: the HUD's log line "banner
// ... 14.0 deg wide ... pitch -1.8; pop-ups ... pitch 12.0" (2026-12-15 14:42:12) gives 1.11.
inline constexpr float kAssumedAspect = 1.11f;

// The part of a HUD corner that holds its content (health, Resolve, the tools: from v 0.74 of
// the image down; tsushimavr bouts 202 and 257: the bow's names from 0.672 are in the banner at
// the right since then).
inline constexpr float kCornerContentV = 0.74f;

// A HUD part's box as HudLayer places it (hud::PlacePart), rows v0..v1 of it only.
inline Box PartBox(const hud::Settings& s, const hud::Part& p, float aspect, float v0, float v1) {
    const float yaw = hud::PartYaw(s, p) * s.spread;
    const float up = hud::PartPitch(s, p, aspect);
    const float pitch = up < s.upMax ? up : s.upMax;  // the part's middle
    const float w = (p.u1 - p.u0) * s.size;
    const float vMid = 0.5f * (p.v0 + p.v1);
    const float scale = s.size * aspect;  // degrees a unit of v
    return Box{yaw + 0.5f * w, yaw - 0.5f * w, pitch - (v0 - vMid) * scale, pitch - (v1 - vMid) * scale};
}

// The subtitles' own quad (vr_ui.txt subtitles own, VrUi.h PlaceSubtitles) at the body's yaw.
inline Box SubtitlesBox(const hud::Settings& s, const vrui::Settings& v, float aspect) {
    const hud::Part& p = hud::Parts()[4];
    const float w = (p.u1 - p.u0) * s.size;
    const float h = (p.v1 - p.v0) * s.size * aspect;
    return Centred(0.0f, v.subtitlePitch, w, h);
}

// A strip's size in degrees (debugpanel::PlaceBanner: the same angle at any distance, times the
// scale).
inline void StripDegrees(const dp::BannerStyle& style, float scale, float* w, float* h) {
    const float k = scale;  // widthM is for kBannerBaseDistance
    *w = vrui::AngleDeg(style.widthM * k, dp::kBannerBaseDistance);
    *h = vrui::AngleDeg(dp::BannerHeightM(style) * k, dp::kBannerBaseDistance);
}

// A letter's height in degrees on a strip of `style`.
inline float LetterDeg(const dp::BannerStyle& style, float scale) {
    return vrui::LetterDeg(static_cast<float>(dp::kGlyphH * style.textScale), static_cast<float>(style.widthPx),
                           style.widthM * scale, dp::kBannerBaseDistance);
}

inline constexpr float kGap = 0.6f;         // degrees kept between a band and what it avoids
inline constexpr float kMostOutDeg = 35.0f; // a band's outer edge at most this far to the side
inline constexpr float kLowestDeg = -35.0f; // and its bottom no lower (a glance down, not a bow)

struct Placed {
    float yaw = 0, pitch = 0;  // the strip's middle
    Box box;
    bool clear = true;         // nothing it avoids is under it
};

// The left band: the mod's banners (items, Ki, Resolve, fortress, quests, abilities, prompts).
// Just above the HUD's bottom-left content, under the top-left corner, right of nothing: its
// inner edge kept left of the subtitles' quad when they share rows. Grows up with its rows.
// `tallest`: the look's tallest strip (the wrapped strip's three rows, or the ink look's,
// xr/BannerArt.h kTallestStrip), so the band's yaw is the same for any of its strips.
inline Placed PlaceLeft(const hud::Settings& s, const vrui::Settings& v, const dp::BannerStyle& style,
                        float aspect = kAssumedAspect, const dp::BannerStyle& tallest = dp::kWrapBanner) {
    float w = 0, h = 0;
    StripDegrees(style, vrui::Active(v) ? v.bannerScale : 1.0f, &w, &h);
    const hud::Part* parts = hud::Parts();
    const Box corner = PartBox(s, parts[0], aspect, kCornerContentV, parts[0].v1);
    const Box top = PartBox(s, parts[2], aspect, parts[2].v0, parts[2].v1);
    Placed out;
    const float bottom = corner.top + kGap;
    out.pitch = bottom + 0.5f * h;
    out.yaw = corner.Yaw();
    std::vector<Box> avoid = {corner, top};
    if (vrui::SubtitlesOwn(v)) avoid.push_back(SubtitlesBox(s, v, aspect));
    // Pushed out to the left past whatever it meets (the subtitles), at most to kMostOutDeg. The
    // push is for its tallest (`tallest`'s rows, the same bottom edge), so the band's yaw does
    // not jump when a readout's rows change.
    float tallW = 0, tallH = 0;
    StripDegrees(tallest, vrui::Active(v) ? v.bannerScale : 1.0f, &tallW, &tallH);
    if (tallW > w) w = tallW;
    if (tallH < h) tallH = h;
    const float tallPitch = bottom + 0.5f * tallH;
    for (int i = 0; i < 4; ++i) {
        out.box = Centred(out.yaw, tallPitch, w, tallH);
        bool moved = false;
        for (const Box& b : avoid) {
            if (!Overlap(out.box, b, kGap * 0.5f)) continue;
            if (b.top <= out.box.bottom + kGap || b.bottom >= out.box.top - kGap) continue;  // rows apart
            const float want = b.left + kGap + 0.5f * w;
            if (want > out.yaw && want + 0.5f * w <= kMostOutDeg) {
                out.yaw = want;
                moved = true;
            }
        }
        if (!moved) break;
    }
    StripDegrees(style, vrui::Active(v) ? v.bannerScale : 1.0f, &w, &h);
    out.box = Centred(out.yaw, out.pitch, w, h);
    for (const Box& b : avoid) {
        if (Overlap(out.box, b)) out.clear = false;
    }
    if (out.box.bottom < kLowestDeg || out.box.left > kMostOutDeg + 0.01f) out.clear = false;
    return out;
}

// The left band's tallest box (three rows): what the debug panel keeps clear of.
inline Box LeftBandBox(const hud::Settings& s, const vrui::Settings& v, float aspect = kAssumedAspect,
                       const dp::BannerStyle& tallest = dp::kWrapBanner) {
    return PlaceLeft(s, v, tallest, aspect, tallest).box;
}

// The debug panel's pitch (head-followed: the same angles while looking ahead): at its own
// place unless that covers the left band; then raised just clear of it (its yaw kept).
inline float PanelPitch(const dp::Settings& panel, const Box& band) {
    const float w = vrui::AngleDeg(dp::kWidthM * panel.scale, panel.distance);
    const float h = vrui::AngleDeg(dp::kHeightM * panel.scale, panel.distance);
    const Box b = Centred(panel.yawDeg, panel.pitchDeg, w, h);
    if (!Overlap(b, band, kGap)) return panel.pitchDeg;
    return band.top + kGap + 0.5f * h;
}

// Whether debug_panel.txt left the panel at its default place (only then is it moved).
inline bool PanelAtDefault(const dp::Settings& panel) {
    const dp::Settings d;
    return panel.yawDeg == d.yawDeg && panel.pitchDeg == d.pitchDeg;
}

}  // namespace tsv::bannerlayout
