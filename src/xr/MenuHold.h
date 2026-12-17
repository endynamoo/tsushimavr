#pragma once

// What a long press of the menu button leads to, in one log line (HeadTracking.cpp feeds it,
// tests/menu_hold_selftest.cpp checks it). Pure: no Windows, OpenXR or game code.
//
// Virtual Desktop takes a long press of the left controller's menu button for its own menu
// (public: steamcommunity.com/app/382110/discussions/0/2439210120845317019, the developer on
// "the long press time"). In the mod's log the press always reads as let go after 1203-1235 ms,
// often with another input let go in the same poll: the runtime took the controllers. The XR
// session stayed FOCUSED. 1.8-3.3 s after the let-go the desktop's foreground left the game's
// window (WindowsTerminal.exe on 2026-12-16), the game paused itself with its map, and with its
// window covered and silent Windows slowed it (its frames 0.4-6/s, the XR loop 57-83/s).
//
// The watch: from a let-go after kLongMs or more, for kWatchMs: the desktop's foreground, the
// game's window activations kept from the game (platform/FocusKeep.h), the XR session's state,
// the game's own menu and the XR loop's rate. Then one line, and "smooth" or why not.

#include <cstdint>
#include <cstdio>
#include <string>

namespace tsv::menuhold {

inline constexpr uint32_t kLongMs = 1000;   // Virtual Desktop's own long press: about 1.2 s
inline constexpr uint64_t kWatchMs = 8000;  // the foreground moved 1.8-3.3 s after the let-go
inline constexpr double kSmooth = 0.95;     // the loop at 95% of the headset's rate or more

class Watch {
public:
    // The menu button let go after heldMs; othersUp: other inputs let go in the same poll; the
    // desktop's foreground now (the game's own window or not, its exe). A long hold starts a
    // watch (true); one still open is written first (Due gives it).
    bool Released(uint64_t nowMs, uint32_t heldMs, int othersUp, bool foregroundGame,
                  const char* foregroundExe) {
        if (heldMs < kLongMs) return false;
        std::string pending = active_ ? Build(nowMs, lastHz_, true) : pending_;
        Reset();
        pending_ = pending;
        active_ = true;
        start_ = nowMs;
        held_ = heldMs;
        others_ = othersUp;
        awayAtStart_ = !foregroundGame;
        if (awayAtStart_) {
            away_ = true;
            awayNow_ = true;
            awayExe_ = foregroundExe ? foregroundExe : "?";
        }
        return true;
    }

    // A change of the desktop's foreground.
    void Foreground(uint64_t nowMs, bool game, const char* exe) {
        if (!active_) return;
        ++changes_;
        if (!game) {
            if (!away_) {
                away_ = true;
                awayAt_ = Since(nowMs);
                awayExe_ = exe ? exe : "?";
            }
            awayNow_ = true;
        } else if (awayNow_) {
            awayNow_ = false;
            if (!back_) {
                back_ = true;
                backAt_ = Since(nowMs);
            }
        }
    }

    // Losses of the game's window activation kept from the game since the last call.
    void Kept(uint64_t, uint32_t count) {
        if (active_) kept_ += count;
    }

    // The XR session's state changed (focused or not, its name).
    void Session(uint64_t nowMs, bool focused, const char* state) {
        if (!active_) return;
        if (!focused && !sessionLeft_) {
            sessionLeft_ = true;
            sessionAt_ = Since(nowMs);
            sessionState_ = state ? state : "?";
        } else if (focused && sessionLeft_ && !sessionBack_) {
            sessionBack_ = true;
            sessionBackAt_ = Since(nowMs);
        }
    }

    // The game's own menu came up (its first screen's name) or went.
    void GameMenu(uint64_t nowMs, bool up, const char* screen) {
        if (!active_ || !up || menuOpened_) return;
        menuOpened_ = true;
        menuAt_ = Since(nowMs);
        menuScreen_ = screen && *screen ? screen : "a screen not read";
    }

    // One XR loop.
    void Loop(uint64_t) {
        if (active_) ++loops_;
    }

    // Each loop: the watch's line once it is over (or an earlier one cut short by a new press).
    bool Due(uint64_t nowMs, double headsetHz, std::string* line) {
        if (headsetHz > 1.0) lastHz_ = headsetHz;
        if (!pending_.empty()) {
            if (line) *line = pending_;
            pending_.clear();
            return true;
        }
        if (!active_ || nowMs < start_ || nowMs - start_ < kWatchMs) return false;
        if (line) *line = Build(nowMs, lastHz_, false);
        Reset();
        return true;
    }

    bool Active() const { return active_; }

private:
    double Since(uint64_t nowMs) const {
        return nowMs > start_ ? static_cast<double>(nowMs - start_) / 1000.0 : 0.0;
    }

    void Reset() {
        const double hz = lastHz_;
        *this = Watch();
        lastHz_ = hz;
    }

    std::string Build(uint64_t endMs, double hz, bool cut) const {
        const double seconds = Since(endMs);
        const double rate = seconds > 0.0 ? loops_ / seconds : 0.0;
        char press[200];
        if (others_ > 0) {
            std::snprintf(press, sizeof(press),
                          "a long press (the runtime's own: Virtual Desktop opens its menu at "
                          "about 1.2 s; %d other input%s let go in the same poll: the runtime "
                          "took the controllers)",
                          others_, others_ == 1 ? "" : "s");
        } else {
            std::snprintf(press, sizeof(press),
                          "a long press (the runtime's own: Virtual Desktop opens its menu at "
                          "about 1.2 s)");
        }
        char fg[200];
        if (!away_) {
            std::snprintf(fg, sizeof(fg), "the desktop's foreground stayed on the game");
        } else if (awayAtStart_) {
            std::snprintf(fg, sizeof(fg), "the desktop's foreground was already on %s%s",
                          awayExe_.c_str(), back_ ? " and came back to the game" : "");
        } else if (back_) {
            std::snprintf(fg, sizeof(fg),
                          "the desktop's foreground went to %s after %.1f s and came back after "
                          "%.1f s (%d changes)",
                          awayExe_.c_str(), awayAt_, backAt_, changes_);
        } else {
            std::snprintf(fg, sizeof(fg),
                          "the desktop's foreground went to %s after %.1f s (still away, %d "
                          "change%s)",
                          awayExe_.c_str(), awayAt_, changes_, changes_ == 1 ? "" : "s");
        }
        char kept[160];
        if (kept_ == 0) {
            std::snprintf(kept, sizeof(kept), "the game's window kept its activation");
        } else {
            std::snprintf(kept, sizeof(kept),
                          "the game's window lost its activation %u time%s, kept from the game "
                          "(its focus held)",
                          kept_, kept_ == 1 ? "" : "s");
        }
        char session[160];
        if (!sessionLeft_) {
            std::snprintf(session, sizeof(session), "the XR session stayed focused");
        } else if (sessionBack_) {
            std::snprintf(session, sizeof(session),
                          "the XR session went %s after %.1f s and was focused again after %.1f s",
                          sessionState_.c_str(), sessionAt_, sessionBackAt_);
        } else {
            std::snprintf(session, sizeof(session), "the XR session went %s after %.1f s",
                          sessionState_.c_str(), sessionAt_);
        }
        char menu[160];
        if (!menuOpened_) {
            std::snprintf(menu, sizeof(menu), "the game's own pause stayed shut");
        } else {
            std::snprintf(menu, sizeof(menu), "the game's own menu OPENED after %.1f s (%s)",
                          menuAt_, menuScreen_.c_str());
        }
        const bool fast = hz <= 1.0 || rate >= kSmooth * hz;
        const char* verdict = menuOpened_ && !fast ? "NOT smooth: the game's pause came up and the loop fell"
                              : menuOpened_       ? "NOT smooth: the game's pause came up"
                              : !fast             ? "NOT smooth: the loop under the headset's rate"
                                                  : "smooth";
        char out[1100];
        std::snprintf(out, sizeof(out),
                      "menu hold: %u ms, %s; in the %.1f s after%s: %s; %s; %s; %s; the loop "
                      "%.1f/s of %.0f Hz: %s",
                      held_, press, seconds, cut ? " (cut short by the next long press)" : "", fg,
                      kept, session, menu, rate, hz, verdict);
        return out;
    }

    bool active_ = false;
    uint64_t start_ = 0;
    uint32_t held_ = 0;
    int others_ = 0;
    bool awayAtStart_ = false;
    bool away_ = false;
    bool awayNow_ = false;
    double awayAt_ = 0.0;
    std::string awayExe_;
    bool back_ = false;
    double backAt_ = 0.0;
    int changes_ = 0;
    uint32_t kept_ = 0;
    bool sessionLeft_ = false;
    double sessionAt_ = 0.0;
    std::string sessionState_;
    bool sessionBack_ = false;
    double sessionBackAt_ = 0.0;
    bool menuOpened_ = false;
    double menuAt_ = 0.0;
    std::string menuScreen_;
    uint32_t loops_ = 0;
    std::string pending_;
    double lastHz_ = 90.0;
};

}  // namespace tsv::menuhold
