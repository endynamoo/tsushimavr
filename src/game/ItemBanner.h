#pragma once

// New items without a stop (item_banner.txt; the owner, 2026-12-10: when the game hands Jin
// gear, tools or rewards it must not freeze or pause the game and must not put up a full-screen
// card; "a small banner in the bottom-left corner of the HUD" instead). Pure logic, no game or
// Windows code: tests/item_banner_selftest.cpp. The game side is ItemBannerGame.cpp; the banner
// is drawn by xr/DebugPanelLayer.cpp (ShowBanner) with debug/DebugPanel.h's font.
//
// What the game does today (tsushimavr.log, 2026-12-10 13:18:47): a new item's trainer stops
// the world's time with a script dilation (PromptStop.h: dilation 1, factor 0, an endless hold),
// and its card comes up in the middle of the game's UI ("hud: a card held on its own quad",
// 14 ms later). The mod used to press A six times over 2.4 s with the time stopped, then take
// the stop away; the card stayed on its quad for 13 s. The progression cards (Progression.h:
// 83 RewardCelebration, 85 ToolUnlockFullscreen) pause through the game's menus instead
// ("options pause, pause kind 9") and were confirmed with A for 2 s before the game's Hide.
//
// With item_banner.txt on (the default, ShippedDefaults.h):
// - a script's time stop in play is taken away at once (kStopReleaseMs, no A pressed: the
//   game's time never stops for the player), PromptStopGame.cpp;
// - a RewardCelebration or ToolUnlockFullscreen card gets no A and is closed at kCardCloseMs
//   with the game's Hide (and SetActive(0), which unpauses), Progression.h `quick`;
// - the HUD's card (HudLayer.cpp, the card quad) that comes with one of them, within kPairMs, is
//   kept off the headset until it goes (Tracker::HudCard);
// - and a banner says "Got: <name>" for `seconds` at the lower left.
//
// The item's name: no reader of the card's text or of the granted item is found or signed yet
// (docs/ITEMS-AND-INVENTORY.md, open question 1), so the banner says "Got: new item" or "Got:
// new tool" (by the card's screen). A later equipment system passes the real name to
// itembanner::Show (ItemBannerGame.h); the text is cleaned here (BannerText).
//
// A script stop with no card (a fight's tutorial prompt) gets no banner: only a stop that a HUD
// card or a reward screen comes with is an item. Its time stop is taken away all the same.
//
// Since 2026-12-11 (the owner: the banner only for genuinely new mod loot) the game's own items
// get no banner: their notices are stamped out at the source (items.txt, HudNotices.h) and a card
// that still comes is only kept off the headset. The word `game` brings the generic banner back.
//
// item_banner.txt words: `on` (an empty file is on) or `off` (the old handling: A for the
// cards, prompt_stop.txt and progression.txt as they say); `game` (a generic "Got: new item"
// banner for the game's own items too); `seconds <1..15>` the banner's time;
// `yaw <deg>` left of the view's centre and `pitch <deg>` (negative: down) for its place.
// `#` starts a comment.

#include <cstdint>
#include <cstdlib>
#include <string>

namespace tsv::itembanner {

inline constexpr uint64_t kStopReleaseMs = 100;  // a script stop seen this long in play: away
inline constexpr uint64_t kCardCloseMs = 150;    // a reward / tool card: closed this soon
inline constexpr uint64_t kCardRetryMs = 200;    // and again this often while it stays
inline constexpr uint64_t kPairMs = 3000;        // a HUD card this near a stop or a screen
inline constexpr uint64_t kSameBannerMs = 1500;  // one banner for one item's stop, card, screen
inline constexpr int kMostChars = 72;            // the banner's text at most (with "Got: "): two of
                                                 // the wrapped strip's 36-letter rows (xr/BannerLayout.h)

inline constexpr int kRewardCelebration = 83;
inline constexpr int kToolUnlockFullscreen = 85;

struct Config {
    bool on = true;
    float seconds = 4.0f;
    float yawDeg = 20.0f;    // left of the view's centre
    float pitchDeg = -30.0f; // below it
    bool gameBanners = false; // `game`: the game's own items get the generic banner too
    bool unknown = false;    // a word not understood (logged)
};

// item_banner.txt's text (`there`: the file is there or the run says on). No file is off: the
// mod ships it on (ShippedDefaults.h), so a player who deletes it gets the old handling.
inline Config Parse(bool there, const std::string& text) {
    Config c;
    c.on = there;
    if (!there) return c;
    std::string word;
    std::string pending;  // a number's word: seconds, yaw, pitch
    bool comment = false;
    const auto number = [&](const std::string& w, float* out) {
        char* end = nullptr;
        const float v = std::strtof(w.c_str(), &end);
        if (!end || *end != '\0' || !(v == v)) return false;
        *out = v;
        return true;
    };
    const auto take = [&]() {
        if (word.empty()) return;
        if (!pending.empty()) {
            float v = 0.0f;
            if (!number(word, &v)) {
                c.unknown = true;
            } else if (pending == "seconds") {
                c.seconds = v < 1.0f ? 1.0f : (v > 15.0f ? 15.0f : v);
            } else if (pending == "yaw") {
                c.yawDeg = v < -60.0f ? -60.0f : (v > 60.0f ? 60.0f : v);
            } else {
                c.pitchDeg = v < -60.0f ? -60.0f : (v > 30.0f ? 30.0f : v);
            }
            pending.clear();
        } else if (word == "on" || word == "1" || word == "yes") {
            c.on = true;
        } else if (word == "off" || word == "0" || word == "no") {
            c.on = false;
        } else if (word == "game") {
            c.gameBanners = true;
        } else if (word == "seconds" || word == "yaw" || word == "pitch") {
            pending = word;
        } else {
            c.unknown = true;
        }
        word.clear();
    };
    for (char ch : text) {
        if (ch == '\n' || ch == '\r') {
            take();
            comment = false;
            continue;
        }
        if (comment) continue;
        if (ch == '#') {
            take();
            comment = true;
            continue;
        }
        if (ch == ' ' || ch == '\t' || ch == ',' || ch == ';') {
            take();
            continue;
        }
        word += static_cast<char>(ch >= 'A' && ch <= 'Z' ? ch - 'A' + 'a' : ch);
    }
    take();
    if (!pending.empty()) c.unknown = true;  // a number's word with no number
    return c;
}

// What came: the name the banner shows when nobody has a better one.
enum class Source { PromptStop, RewardCard, ToolCard, Named };

inline const char* SourceName(Source s) {
    switch (s) {
        case Source::PromptStop: return "a script's time stop and its HUD card";
        case Source::RewardCard: return "the game's RewardCelebration";
        case Source::ToolCard: return "the game's ToolUnlockFullscreen";
        case Source::Named: return "a named item";
    }
    return "?";
}

inline const char* DefaultName(Source s) {
    return s == Source::ToolCard ? "new tool" : "new item";
}

// An item screen's source (the caller checks IsItemScreen first).
inline Source ScreenSource(int screen) {
    return screen == kToolUnlockFullscreen ? Source::ToolCard : Source::RewardCard;
}
inline bool IsItemScreen(int screen) {
    return screen == kRewardCelebration || screen == kToolUnlockFullscreen;
}

// "Got: <name>": printable ASCII only (the font's), blanks run together, cut to kMostChars with
// "..."; an empty or unprintable name is `fallback`.
// equip-loot: `prefix` another lead-in ("New: " for the mod's loot entering the inventory).
inline std::string BannerText(const std::string& name, const char* fallback = "new item", const char* prefix = "Got: ") {
    std::string clean;
    bool blank = false;
    for (char ch : name) {
        const unsigned char u = static_cast<unsigned char>(ch);
        if (u == ' ' || u == '\t' || u == '\n' || u == '\r') {
            blank = !clean.empty();
            continue;
        }
        if (u < 33 || u > 126) continue;
        if (blank) clean += ' ';
        blank = false;
        clean += ch;
    }
    if (clean.empty()) clean = fallback ? fallback : "new item";
    std::string text = (prefix ? prefix : "Got: ") + clean;
    if (static_cast<int>(text.size()) > kMostChars) {
        text.resize(static_cast<size_t>(kMostChars - 3));
        while (!text.empty() && text.back() == ' ') text.pop_back();
        text += "...";
    }
    return text;
}

// What the tracker says to do.
struct Verdict {
    bool banner = false;   // show `text` now
    std::string text;
    Source source = Source::PromptStop;
    bool hideCard = false; // keep the HUD's card off the headset this frame
    bool cardHidden = false;  // the card was first kept off now (logged)
    bool cardBack = false;    // a kept-off card went (logged)
};

// Whether a verdict's banner is drawn: the mod's own named loot always; the game's own items (a
// stop's card, a reward or tool screen) only with `game`.
inline bool ShowsBanner(const Verdict& v, const Config& c) {
    return v.banner && (v.source == Source::Named || c.gameBanners);
}

// Pairs the game's signs of a new item: a script stop taken away (game thread), a reward or tool
// screen (game thread), and the HUD's card (XR thread). The caller holds a lock around it. A HUD
// card within kPairMs of a stop or a screen is an item's: it is kept off the headset until it
// goes, and if no banner went out for that item yet (a stop has none of its own) one does.
class Tracker {
public:
    // A script's time stop in play (PromptStop.h) taken away.
    Verdict NoteStop(uint64_t now) {
        stopAt_ = now ? now : 1;
        return Pair(now);
    }

    // A reward or tool screen came up: its banner now (the screen is the item, card or not).
    Verdict NoteScreen(int screen, uint64_t now) {
        Verdict v;
        if (!IsItemScreen(screen)) return v;
        screenAt_ = now ? now : 1;
        const Source s = ScreenSource(screen);
        Give(&v, s, BannerText("", DefaultName(s)), now);
        const Verdict pair = Pair(now);
        v.hideCard = pair.hideCard;
        v.cardHidden = pair.cardHidden;
        return v;
    }

    // A name from elsewhere (an equipment system): its banner now.
    Verdict NoteNamed(const std::string& name, uint64_t now, const char* prefix = "Got: ") {
        Verdict v;
        Give(&v, Source::Named, BannerText(name, "new item", prefix), now);
        return v;
    }

    // The HUD's card this frame (XR thread): whether to keep it off the headset.
    Verdict HudCard(bool cardOn, uint64_t now) {
        Verdict v;
        if (!cardOn) {
            if (cardOn_ && hiding_) v.cardBack = true;
            cardOn_ = false;
            hiding_ = false;
            return v;
        }
        if (!cardOn_) {
            cardOn_ = true;
            cardAt_ = now ? now : 1;
        }
        return Pair(now);
    }

    bool Hiding() const { return hiding_; }

private:
    static bool Near(uint64_t a, uint64_t b) {
        if (!a || !b) return false;
        return (a > b ? a - b : b - a) <= kPairMs;
    }

    void Give(Verdict* v, Source s, const std::string& text, uint64_t now) {
        v->banner = true;
        v->text = text;
        v->source = s;
        bannerAt_ = now ? now : 1;
    }

    Verdict Pair(uint64_t now) {
        Verdict v;
        if (!cardOn_) return v;
        if (hiding_) {
            v.hideCard = true;
            return v;
        }
        const bool byStop = Near(cardAt_, stopAt_);
        const bool byScreen = Near(cardAt_, screenAt_);
        if (!byStop && !byScreen) return v;
        hiding_ = true;
        v.hideCard = true;
        v.cardHidden = true;
        // One banner for one item: a screen gave its own; a stop's card gives one unless a banner
        // went out just now.
        const bool justGiven =
            bannerAt_ && (now > bannerAt_ ? now - bannerAt_ : bannerAt_ - now) < kSameBannerMs;
        if (!byScreen && !justGiven) {
            Give(&v, Source::PromptStop, BannerText("", DefaultName(Source::PromptStop)), now);
        }
        return v;
    }

    uint64_t stopAt_ = 0;
    uint64_t screenAt_ = 0;
    uint64_t cardAt_ = 0;
    uint64_t bannerAt_ = 0;
    bool cardOn_ = false;
    bool hiding_ = false;
};

}  // namespace tsv::itembanner
