#pragma once

// The map scroll (map_scroll.txt; the owner, 2026-12-09: "When we grab that scroll, the map
// opens up"). A rolled scroll lies on Jin's RIGHT forearm, mirrored from the kunai on his left
// one (TorsoGadgets.h kPlaces, bouts 107 to 120): the LEFT grip closes on it and the game's map
// opens (the game menu, then its Map tab: MapOpener below, as the VR menu's Map row); letting go
// of the grip puts it back and closes the map (B, the game's own back), unless the player closed
// it already.
//
// Or, with the word `quiver`, no scroll: the RIGHT hand at the quiver behind his lower back with
// ONLY its thumb on the thumb rest for kRestMs opens the map (again: closes it). Any trigger,
// grip or button cancels it, and it waits for the thumb to be lifted, so a grab of an arrow is
// never held up (the owner: "if you're holding the trigger or anything else, it's cancelled").
//
// The scroll is the mod's own shape (render/GadgetMeshData.h kScroll) until the game's own model
// is found: none was among the unpacked meshes on 2026-12-09 (no scroll, letter or makimono prop
// outside the levels' sets); a gadget_models.bin with shape 5 replaces it, as the kunai's.
//
// The same file holds the focus grip's words (game/FocusGrip.h): `focus_grip on|off` (on with no
// file) and `focus_end tap|release`.
//
// No game or OpenXR code here, so it is tested on its own (tests/map_scroll_selftest.cpp).

#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <vector>

#include "game/TorsoGadgets.h"

namespace tsv::mapscroll {

enum class Mode : uint8_t { Off, Forearm, Quiver, Hip };

// The scroll is worn (at the hip or on the forearm), and the hand that takes it: the right one at
// the right hip, the left one on the right forearm.
inline bool Worn(Mode mode) { return mode == Mode::Forearm || mode == Mode::Hip; }
inline int TakingHand(Mode mode) { return mode == Mode::Hip ? 1 : 0; }

inline const char* ModeName(Mode mode) {
    switch (mode) {
        case Mode::Off: return "off";
        case Mode::Forearm: return "forearm";
        case Mode::Quiver: return "quiver";
        case Mode::Hip: return "hip";
    }
    return "?";
}

// How the focus grip ends the game's focus when its hand lets go (FocusGrip.h): `tap` presses the
// game's focus button again (the game's focus is a toggle), `release` only lets go (for a game
// whose focus ends by itself).
enum class FocusEnd : uint8_t { Tap, Release };

inline const char* FocusEndName(FocusEnd end) {
    return end == FocusEnd::Release ? "release" : "tap";
}

struct Settings {
    Mode mode = Mode::Off;
    bool focusGrip = true;             // the focus grip at either side of the head (FocusGrip.h)
    FocusEnd focusEnd = FocusEnd::Tap;
    // `hip_place <forward> <left> <up>`, cm from his hip joint along his heading (kHipPlace), live.
    // The middle of his right side, over the smoke bomb (bout 370, the owner: "Put map above the smoke
    // bomb around mid right side"; at 2 -19 12 it lay between the gourd and the quiver).
    float hipPlace[3] = {7.0f, -18.0f, 24.0f};
    bool unknown = false;              // a word not understood (logged)
};

// map_scroll.txt: no file is off; a file with no mode word, or `hip`, the scroll at the right hip,
// since bout 370 on the middle of his right side, over the smoke bomb (the owner, 2026-12-17: "put map scroll on the other side of the hip away from
// the katana to not interfere or put it above gourd and make the map scroll smaller"); `forearm`
// the right forearm, as before; `quiver` the thumb rest at the quiver; `off` the scroll off. Anything else not
// understood: the scroll. Also `focus_grip on|off` (the focus grip; on with no file or no word)
// and `focus_end tap|release`. Words in any order, `#` starts a comment to the end of its line.
inline Settings Parse(bool exists, const std::string& text) {
    Settings s;
    if (!exists) {
        return s;
    }
    std::vector<std::string> words;
    std::string word;
    bool comment = false;
    for (char c : text) {
        if (c == '\n' || c == '\r') comment = false;
        if (comment) continue;
        if (c == '#') {
            comment = true;
        }
        if (comment || std::isspace(static_cast<unsigned char>(c))) {
            if (!word.empty()) words.push_back(word);
            word.clear();
            continue;
        }
        word.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(c))));
    }
    if (!word.empty()) words.push_back(word);
    s.mode = Mode::Hip;
    bool modeSeen = false;
    for (size_t i = 0; i < words.size(); ++i) {
        const std::string& w = words[i];
        const std::string next = i + 1 < words.size() ? words[i + 1] : std::string();
        if (w == "focus_grip") {
            if (next == "off" || next == "0") {
                s.focusGrip = false;
                ++i;
            } else if (next == "on" || next == "1") {
                s.focusGrip = true;
                ++i;
            } else {
                s.unknown = true;
            }
        } else if (w == "focus_end") {
            if (next == "tap" || next == "release") {
                s.focusEnd = next == "release" ? FocusEnd::Release : FocusEnd::Tap;
                ++i;
            } else {
                s.unknown = true;
            }
        } else if (w == "hip_place") {
            float at[3];
            bool ok = i + 3 < words.size();
            for (int k = 0; ok && k < 3; ++k) {
                char* end = nullptr;
                at[k] = std::strtof(words[i + 1 + k].c_str(), &end);
                ok = end && *end == 0 && std::isfinite(at[k]) && std::fabs(at[k]) <= 40.0f;
            }
            if (ok) {
                for (int k = 0; k < 3; ++k) s.hipPlace[k] = at[k];
                i += 3;
            } else {
                s.unknown = true;
            }
        } else if (!modeSeen && (w == "off" || w == "quiver" || w == "forearm" || w == "hip")) {
            modeSeen = true;
            s.mode = w == "off"       ? Mode::Off
                     : w == "quiver"  ? Mode::Quiver
                     : w == "forearm" ? Mode::Forearm
                                      : Mode::Hip;
        } else {
            s.unknown = true;
        }
    }
    return s;
}

// ---------------------------------------------------------------------------------------
// The scroll on the right forearm.

// Its middle in the right wrist's frame (torsogadgets::Anchor::Wrist, made from the right arm):
// the kunai's place {-3, 3.25, 5.63} mirrored (its "left" turned to his right, the outside of
// the right forearm), and 5 cm further up the arm so the 14 cm scroll lies along it, its near
// end at the wrist: 6.5 cm from the forearm's line, on the bracer as the kunai is.
inline constexpr float kPlace[3] = {-8.0f, -3.25f, 5.63f};
inline constexpr float kScale = 0.6f;        // of the first scroll's 17 cm (2026-12-17: smaller)
inline constexpr float kHalfLength = 7.0f * kScale;  // cm, the middle to each end
inline constexpr float kReachCm = 10.0f;    // the left grip to the scroll's line

// The right forearm as an anchor: its wrist and elbow as posed, and the back of the right hand
// (its fingers x its thumb: palm down, fingers forward and thumb to his left, that is up).
// `forearmTop`, when given: the forearm's own top as posed (ForearmTwist.h WornBack), its up
// instead of the back of the hand, so the scroll stays on the sleeve as the wrist turns
// (fix/forearm-kunai-twist, as the kunai on the left).
inline torsogadgets::Body RightForearm(const float wrist[3], const float elbow[3], bool elbowKnown,
                                       const float fingers[3], const float thumb[3],
                                       const float* forearmTop = nullptr) {
    torsogadgets::Body body;
    for (int i = 0; i < 3; ++i) {
        body.wrist[i] = wrist[i];
        body.elbow[i] = elbow[i];
        body.wristForward[i] = fingers[i];
    }
    body.wristKnown = std::isfinite(wrist[0]) && std::isfinite(wrist[1]) && std::isfinite(wrist[2]);
    body.elbowKnown = elbowKnown;
    float back[3];
    torsogadgets::Cross(fingers, thumb, back);
    if (torsogadgets::Unit(back)) {
        body.wristUpKnown = true;
        for (int i = 0; i < 3; ++i) body.wristUp[i] = back[i];
    }
    if (forearmTop && elbowKnown && std::isfinite(forearmTop[0]) && std::isfinite(forearmTop[1]) &&
        std::isfinite(forearmTop[2])) {
        body.forearmTopKnown = true;
        for (int i = 0; i < 3; ++i) body.forearmTop[i] = forearmTop[i];
    }
    return body;
}

// The scroll as worn (his model space): its +Z along the forearm toward the elbow, its X turned
// as the kunai pair's, mirrored. False when the arm is not known.
inline bool WornPose(const torsogadgets::Body& rightArm, torsogadgets::Pose* out) {
    namespace tg = torsogadgets;
    tg::Frame f;
    if (!tg::AnchorFrame(rightArm, tg::Anchor::Wrist, &f)) {
        return false;
    }
    float z[3], x[3], y[3];
    for (int i = 0; i < 3; ++i) {
        out->at[i] = f.at[i] + kPlace[0] * f.forward[i] + kPlace[1] * f.left[i] +
                     kPlace[2] * f.up[i];
        z[i] = -f.forward[i];
        x[i] = -tg::kKunaiRoundSin * f.up[i] - tg::kKunaiRoundCos * f.left[i];
    }
    if (!tg::Unit(z)) {
        return false;
    }
    const float along = x[0] * z[0] + x[1] * z[1] + x[2] * z[2];
    for (int i = 0; i < 3; ++i) x[i] -= z[i] * along;
    if (!tg::Unit(x)) {
        return false;
    }
    tg::Cross(z, x, y);
    for (int i = 0; i < 3; ++i) {
        out->x[i] = x[i];
        out->y[i] = y[i];
        out->z[i] = z[i];
    }
    return std::isfinite(out->at[0]) && std::isfinite(out->at[1]) && std::isfinite(out->at[2]);
}

// Whether it may be taken now (bout 370, the owner: "add guards that make it so when you hold a weapon
// or are attacking(h2h) it wont grab the map scroll"): not with a weapon in either hand, nor in a
// fight, armed or not. One that is held already is let go as ever.
inline bool MayTake(bool weaponInHand, bool fighting) { return !weaponInHand && !fighting; }

// The scroll on his right side, tucked in the belt's frame: level, along the belt's line
// (forward and back), from the belt's own frame, so it turns with him and does not lean.
inline bool HipPose(const torsogadgets::Body& body, const float place[3], torsogadgets::Pose* out) {
    namespace tg = torsogadgets;
    tg::Frame f;
    if (!tg::AnchorFrame(body, tg::Anchor::Belt, &f)) return false;
    for (int i = 0; i < 3; ++i) {
        out->at[i] = f.at[i] + place[0] * f.forward[i] + place[1] * f.left[i] + place[2] * f.up[i];
        out->z[i] = f.forward[i];
        out->x[i] = f.left[i];
        out->y[i] = f.up[i];
    }
    out->at[2] += body.beltLift;
    return std::isfinite(out->at[0]) && std::isfinite(out->at[1]) && std::isfinite(out->at[2]);
}

// How far a grip is from the scroll, anywhere along it (cm).
inline float GripDistance(const torsogadgets::Pose& pose, const float grip[3]) {
    float a[3], b[3];
    for (int i = 0; i < 3; ++i) {
        a[i] = pose.at[i] - kHalfLength * pose.z[i];
        b[i] = pose.at[i] + kHalfLength * pose.z[i];
    }
    return torsogadgets::DistanceToSegment(grip, a, b);
}

// ---------------------------------------------------------------------------------------
// The left grip on the scroll (the input thread).

// The take waits this long with the grip held (2026-12-18, docs/GESTURES.md): Ibuki's chamber at the
// right ribs took the scroll as the right hand closed into a fist (bout 380, 08:03:04.386), on the
// one image before the fist gate kept that grip from everything. A fist forming lets go of the
// pad's grip (or the gesture guard holds the take off) within it; a real take holds on.
inline constexpr uint64_t kTakeDwellMs = 100;

struct GrabInput {
    bool grip = false;         // the taking hand's grip (TakingHand)
    float distance = -1.0f;    // cm from that grip to the scroll, -1 not known (stale)
    float gadgetCm = -1.0f;    // cm to the nearest torso gadget for that hand, -1 none
    bool busy = false;         // that hand is the sword's, the bow's or holds a gadget
    float reach = kReachCm;
    uint64_t now = 0;
    uint64_t dwellMs = 0;      // the take waits this long (kTakeDwellMs in the game; 0: at once)
    bool heldOff = false;      // the gesture guard holds the take off now (GestureGuard.h)
};

struct GrabOutput {
    bool took = false;     // the grip closed on the scroll now: open the map
    bool letGo = false;    // the grip opened now: the scroll goes back, close the map
    bool held = false;     // the scroll is in the left hand after this update
    bool nearby = false;    // a free left hand in reach (a light tick when it comes)
    bool pending = false;  // the grip closed on it and the take waits (dwellMs)
    bool refused = false;  // a take held off now (the gesture guard, or busy during the wait)
    bool kept = false;     // the grip is the scroll's (pending, or refused until it opens): not LB/RB
};

class Grab {
public:
    GrabOutput Update(const GrabInput& in) {
        GrabOutput out;
        if (held_) {
            if (!in.grip) {
                held_ = false;
                out.letGo = true;
            } else {
                out.held = true;
            }
            wasGrip_ = in.grip;
            return out;
        }
        if (refusedGrip_) {
            refusedGrip_ = in.grip;  // a refused grip takes nothing else until it opens
            out.kept = in.grip;
            wasGrip_ = in.grip;
            return out;
        }
        if (pending_) {
            pending_ = false;
            if (!in.grip) {
                // Let go within the wait (a fist's grip kept from the pad, or a tap): nothing.
            } else if (in.heldOff || in.busy) {
                out.refused = true;
                out.kept = true;
                refusedGrip_ = true;
            } else if (in.now >= pendingAt_ && in.now - pendingAt_ < in.dwellMs) {
                pending_ = true;
                out.pending = true;
                out.kept = true;
            } else {
                held_ = true;
                out.took = true;
                out.held = true;
            }
            wasGrip_ = in.grip;
            return out;
        }
        // Nearest wins against the torso gadgets (the sticky bomb on his right chest).
        const bool inReach = in.distance >= 0.0f && in.distance <= in.reach &&
                             (in.gadgetCm < 0.0f || in.distance <= in.gadgetCm);
        out.nearby = inReach && !in.busy && !in.grip && !in.heldOff;
        // Only a grip that closes there: one already closed elsewhere (LB) takes nothing.
        if (in.grip && !wasGrip_ && inReach && !in.busy) {
            if (in.heldOff) {
                out.refused = true;
                out.kept = true;
                refusedGrip_ = true;
            } else if (in.dwellMs == 0) {
                held_ = true;
                out.took = true;
                out.held = true;
            } else {
                pending_ = true;
                pendingAt_ = in.now;
                out.pending = true;
                out.kept = true;
            }
        }
        wasGrip_ = in.grip;
        return out;
    }
    bool held() const { return held_; }
    void Reset() { held_ = wasGrip_ = pending_ = refusedGrip_ = false; }

private:
    bool held_ = false;
    bool wasGrip_ = false;
    bool pending_ = false;
    bool refusedGrip_ = false;
    uint64_t pendingAt_ = 0;
};

// ---------------------------------------------------------------------------------------
// The game's map (2026-12-16).
//
// The owner (14:40, in the headset): "The map scroll on the right arm is actually focus mode".
// Each take sent the pad's BACK (14:32:21, 14:32:59, 14:34:37: "map scroll: the left grip took
// the scroll: BACK (the map)"), and no map screen came. Why [static: the game's btnk table at
// +0x1130200, 6 columns per btnk, names from +0x17C8050; build v1053.9.1110.1020, a read-only
// copy]: BACK is the pad's raw bit 18 (TouchClick: the PlayStation touch pad's press, the Xbox
// View), and in every pad column bit 18 is btnk 21 `Focus` (keyboard slot 33) and btnk 88
// `OpenPaintingMap` (not remappable; its own key only on the keyboard, slot 108). In play the
// Focus takes it: BACK is the focused hearing ("Focused Hearing" is the touch pad's press in the
// game's own control lists [public: GamePressure's and USgamer's control lists]), never the map.
// The pad's way to the map is the game menu (START, btnk 5 `GameMenu`) and its Map tab: L1 and R1
// move between the tabs [public: Twinfinite's map guide], and Map is the first tab (the tab
// labels laid out at boot: Map, Journal, Gear, Techniques, ...; MainMenu.h). The game menu opens
// on its last tab (docs/GAME-MENU.md 1.3), so: START, then LB until the map's own screen (36
// WorldMap) is up (MapOpener). The VR menu's Map row sent BACK too, and now asks the same.

// The map's screen (GameMenu.h's table): up (shown and active) while the Map tab is.
inline constexpr int kWorldMapScreen = 36;

// What to press for the map. `screensUp`: the game's menu screens up now (GameMenuGame.h
// MenuScreens), -1 when they cannot be read.
enum class MapPress : uint8_t { None, Map, B };

inline const char* MapPressName(MapPress press) {
    switch (press) {
        case MapPress::None: return "nothing";
        case MapPress::Map: return "the map (START, then LB to the game menu's Map tab)";
        case MapPress::B: return "B (back to play)";
    }
    return "?";
}

// The scroll taken: the map, unless a screen is up already (the map or a menu).
inline MapPress OnTake(int screensUp) {
    return screensUp > 0 ? MapPress::None : MapPress::Map;
}

// The scroll let go: B while a screen is up; when they cannot be read, B only if the take
// opened the map (B in play is the crouch).
inline MapPress OnLetGo(int screensUp, bool opened) {
    if (screensUp > 0) return MapPress::B;
    if (screensUp < 0 && opened) return MapPress::B;
    return MapPress::None;
}

// The way to the map (the input thread): START once, then, with the game menu up, LB every
// kStepMs until the map's screen is up, kMaxSteps at most (Map is the first tab: LB reaches it
// from any tab, whether the tab bar wraps or not).
inline constexpr uint64_t kMenuWaitMs = 1500;  // START to the game menu up, at most
inline constexpr uint64_t kSettleMs = 350;     // the menu up: its last tab's screen comes up
inline constexpr uint64_t kStepMs = 350;       // between LB presses (a tab's screen loads)
inline constexpr int kMaxSteps = 8;            // the tabs: Map, Journal, Gear, Techniques, ...

enum class OpenerEvent : uint8_t {
    None,
    MenuUp,     // the game menu came up
    MapUp,      // the map's screen is up: done
    Stepped,    // LB pressed (one tab to the left)
    GaveUp,     // kMaxSteps pressed and still no map: left to the player
    NoMenu,     // no game menu came within kMenuWaitMs
    MenuGone,   // the game menu went (the player closed it)
    NotRead,    // the screens cannot be read: START alone (the menu on its last tab)
    ClosedLate, // let go before the menu came: it came, B closed it
};

inline const char* OpenerEventName(OpenerEvent e) {
    switch (e) {
        case OpenerEvent::None: return "nothing";
        case OpenerEvent::MenuUp: return "the game menu is up";
        case OpenerEvent::MapUp: return "the map is up";
        case OpenerEvent::Stepped: return "LB: one tab to the left";
        case OpenerEvent::GaveUp: return "still no map after every LB: left to the player";
        case OpenerEvent::NoMenu: return "no game menu came";
        case OpenerEvent::MenuGone: return "the game menu went";
        case OpenerEvent::NotRead: return "the game's screens cannot be read: START alone (its last tab)";
        case OpenerEvent::ClosedLate: return "let go before the menu came: B closed it";
    }
    return "?";
}

struct OpenerIn {
    uint64_t now = 0;
    int screensUp = -1;  // the game's menu screens up (-1 not read)
    bool mapUp = false;  // the map's screen (kWorldMapScreen) up
};

struct OpenerOut {
    bool pressLb = false;
    bool pressB = false;
    OpenerEvent event = OpenerEvent::None;
    int steps = 0;        // LB presses so far
    uint64_t ms = 0;      // since START
};

class MapOpener {
public:
    // START is pressed now by the caller (always true: the caller presses it).
    void Begin(uint64_t now) {
        stage_ = Stage::Wait;
        at_ = begun_ = now;
        steps_ = 0;
    }
    // Walking to the map (or waiting to close it): the game's Gear tab is passed, not acted on.
    bool Busy() const { return stage_ != Stage::Idle; }
    bool Walking() const { return stage_ == Stage::Wait || stage_ == Stage::Settle || stage_ == Stage::Step; }
    void Reset() { stage_ = Stage::Idle; }

    // The scroll let go (or the rest's beat to close): what to press now. Before the menu came
    // up, B waits for it (ClosedLate), kMenuWaitMs at most.
    MapPress LetGo(uint64_t now, int screensUp, bool opened) {
        if (stage_ == Stage::Wait && opened && screensUp == 0) {
            stage_ = Stage::ClosePending;
            at_ = now;
            return MapPress::None;
        }
        stage_ = Stage::Idle;
        return OnLetGo(screensUp, opened);
    }

    OpenerOut Update(const OpenerIn& in) {
        OpenerOut out;
        out.steps = steps_;
        out.ms = in.now >= begun_ ? in.now - begun_ : 0;
        const uint64_t since = in.now >= at_ ? in.now - at_ : 0;
        switch (stage_) {
            case Stage::Idle:
                break;
            case Stage::Wait:
                if (in.mapUp) {
                    Done(&out, OpenerEvent::MapUp);
                } else if (in.screensUp < 0) {
                    Done(&out, OpenerEvent::NotRead);
                } else if (in.screensUp > 0) {
                    stage_ = Stage::Settle;
                    at_ = in.now;
                    out.event = OpenerEvent::MenuUp;
                } else if (since >= kMenuWaitMs) {
                    Done(&out, OpenerEvent::NoMenu);
                }
                break;
            case Stage::Settle:
            case Stage::Step:
                if (in.mapUp) {
                    Done(&out, OpenerEvent::MapUp);
                } else if (in.screensUp < 0) {
                    Done(&out, OpenerEvent::NotRead);
                } else if (in.screensUp == 0) {
                    Done(&out, OpenerEvent::MenuGone);
                } else if (since >= (stage_ == Stage::Settle ? kSettleMs : kStepMs)) {
                    if (steps_ >= kMaxSteps) {
                        Done(&out, OpenerEvent::GaveUp);
                    } else {
                        ++steps_;
                        out.steps = steps_;
                        out.pressLb = true;
                        out.event = OpenerEvent::Stepped;
                        stage_ = Stage::Step;
                        at_ = in.now;
                    }
                }
                break;
            case Stage::ClosePending:
                if (in.screensUp != 0) {
                    out.pressB = true;  // the menu came (or cannot be read: as OnLetGo)
                    Done(&out, OpenerEvent::ClosedLate);
                } else if (since >= kMenuWaitMs) {
                    Done(&out, OpenerEvent::NoMenu);
                }
                break;
        }
        return out;
    }

private:
    enum class Stage : uint8_t { Idle, Wait, Settle, Step, ClosePending };
    void Done(OpenerOut* out, OpenerEvent e) {
        out->event = e;
        stage_ = Stage::Idle;
    }
    Stage stage_ = Stage::Idle;
    uint64_t at_ = 0;
    uint64_t begun_ = 0;
    int steps_ = 0;
};

// ---------------------------------------------------------------------------------------
// The thumb rest at the quiver (map_scroll.txt `quiver`; the input thread).

inline constexpr uint64_t kRestMs = 300;

struct RestInput {
    uint64_t now = 0;
    bool inZone = false;    // the right hand at the quiver (BowGrips.h's reach), fresh
    int rest = -1;          // the right thumb down (ThumbSense.h DownOf: the rest, or the stick
                            // where there is none): -1 no sensor, 0 or 1
    bool trigger = false;   // the right trigger pressed at all
    bool grip = false;      // the right grip pressed at all
    bool buttons = false;   // A, B or the right stick's click
};

struct RestOutput {
    bool fire = false;       // the beat is complete: the map now (or closed)
    bool resting = false;    // counting
    bool cancelled = false;  // a press ended a count now
};

class RestBeat {
public:
    RestOutput Update(const RestInput& in) {
        RestOutput out;
        if (in.trigger || in.grip || in.buttons) {
            out.cancelled = since_ != 0;
            since_ = 0;
            blocked_ = true;  // until the thumb is lifted
            return out;
        }
        if (in.rest != 1) {
            since_ = 0;
            blocked_ = spent_ = false;
            return out;
        }
        if (!in.inZone || blocked_ || spent_) {
            since_ = 0;
            return out;
        }
        if (since_ == 0) {
            since_ = in.now == 0 ? 1 : in.now;
        }
        out.resting = true;
        if (in.now >= since_ && in.now - since_ >= kRestMs) {
            out.fire = true;
            spent_ = true;  // once per rest: lift the thumb for the next
            since_ = 0;
        }
        return out;
    }
    void Reset() {
        since_ = 0;
        blocked_ = spent_ = false;
    }

private:
    uint64_t since_ = 0;
    bool blocked_ = false;
    bool spent_ = false;
};

// The thumb's beat fired: the map when nothing is up, B when a screen is.
inline MapPress OnRest(int screensUp) {
    return screensUp > 0 ? MapPress::B : MapPress::Map;
}

}  // namespace tsv::mapscroll
