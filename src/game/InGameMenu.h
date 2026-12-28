#pragma once

// The in-game VR menu on the menu button (docs/VR-MAIN-MENU.md section 4.6; the owner,
// 2026-12-09: "Right now the Oculus Touch menu button opens the game's menu. Switch it to open
// our VR menu, and keep it from opening the game menu ... we rework the equipment system and
// wire it into our VR menu so it opens how we want").
//
// In play, the left controller's menu button opens the mod's own panel (the VR main menu's
// panel and lasers, with an in-game page set) and never sends START to the game. Pressing it
// again, or B on the first page, closes it. Its pages: Resume; Game (the game's own pause
// menu, by one START: the way to skills, the map's options and the game's settings until ours
// replace them); Map (the game's map: the game menu's Map tab, MapScroll.h MapOpener); the pages the mod's parts
// add (AddPage: Equipment, Settings); Quit (with a confirm).
//
// menu_button.txt: `vr` (the default, also with no file) or `game` (the old way: the button is
// the game's START); `pause on|off` (on with no line): the game's time stopped while the panel
// is up, as the game's own pause does (its clock at 0); `screen on|off` (on with no line): while
// a game menu screen is up, the floating screen shows it and the player's buttons go straight to
// the game (GameMenuWatch below).
//
// The pure part, tested offline by in_game_menu_selftest: the switch, the button's routing,
// the let-go after closing, and the menu's pages and state machine. No game, Windows or OpenXR
// code: the game side is InGameMenuGame.cpp, the picture InGameMenuPanel.h.
//
// One word per button: every page name and button the mod's menus offer is one word (OneWord).

#include <cstdint>
#include <string>
#include <vector>

#include "game/ItemCell.h"
#include "game/VrMainMenu.h"

namespace tsv::ingamemenu {

// --- The switch: menu_button.txt ------------------------------------------------------------

inline constexpr const wchar_t* kSwitchFile = L"menu_button.txt";

enum class ButtonMode { Vr, Game };

inline const char* ModeName(ButtonMode m) { return m == ButtonMode::Game ? "game" : "vr"; }

struct Settings {
    ButtonMode mode = ButtonMode::Vr;
    bool pause = true;  // the game's time stopped while the panel is up
    // A game menu screen up (its pause count, or its menu camera): the headset shows the game's
    // image on the floating screen, and the player's buttons go straight to the game (bout 251:
    // the Skills tab was up while the headset still showed Jin's eyes, and could not be left).
    bool screen = true;
};

// menu_button.txt's text: a `vr` or `game` line (the last wins), `pause on|off`; '#' starts a
// comment. No file, or nothing known: vr, pause on.
inline Settings SettingsFromText(const std::string& text) {
    Settings s;
    size_t from = 0;
    while (from <= text.size()) {
        size_t to = text.find('\n', from);
        if (to == std::string::npos) to = text.size();
        std::string line = text.substr(from, to - from);
        from = to + 1;
        const size_t hash = line.find('#');
        if (hash != std::string::npos) line.resize(hash);
        line = vrmainmenu::detail::Lower(vrmainmenu::detail::Trim(line));
        if (line == "vr") s.mode = ButtonMode::Vr;
        if (line == "game") s.mode = ButtonMode::Game;
        bool* flag = nullptr;
        size_t n = 0;
        if (line.rfind("pause", 0) == 0) flag = &s.pause, n = 5;
        if (line.rfind("screen", 0) == 0) flag = &s.screen, n = 6;
        if (flag && (line.size() == n || line[n] == ' ' || line[n] == '\t')) {
            const std::string value = vrmainmenu::detail::Trim(line.substr(n));
            if (value == "on" || value.empty()) *flag = true;
            if (value == "off") *flag = false;
        }
    }
    return s;
}

// --- The button's routing -------------------------------------------------------------------

struct RouteIn {
    bool button = false;       // the menu button down now
    ButtonMode mode = ButtonMode::Vr;
    bool open = false;         // our panel is up
    bool bootMenu = false;     // the VR main menu (the boot's realm) has the hands
    bool guideOpen = false;    // the controls guide (VrMenu.h) is open
    bool gameMenu = false;     // a game menu screen is up (its pause menu, the map, the title: GameMenu.h)
};

struct RouteOut {
    bool startToGame = false;  // the game's START is down this frame
    bool open = false;         // open our panel now
    bool close = false;        // close it now
    bool press = false;        // a new press this frame (the log says what it did: `why`)
    const char* why = "";
};

// Where each press of the menu button goes. `game`: always the game's START. `vr`: a press
// opens or closes our panel and never reaches the game, but when the game's own menu is up (one
// the Game row opened, the map, the title) the press is the game's, held as long as the
// button is: START closes the game's menus.
class Router {
public:
    RouteOut Update(const RouteIn& in) {
        RouteOut out;
        const bool edge = in.button && !was_;
        was_ = in.button;
        if (in.mode == ButtonMode::Game) {
            passing_ = false;
            out.startToGame = in.button;
            out.press = edge;
            out.why = "menu_button.txt game: START to the game";
            return out;
        }
        if (passing_) {
            if (in.button) {
                out.startToGame = true;
                return out;
            }
            passing_ = false;
        }
        if (!edge) return out;
        out.press = true;
        if (in.open) {
            out.close = true;
            out.why = "closes the VR menu";
        } else if (in.bootMenu) {
            out.why = "nothing (the VR main menu has the hands)";
        } else if (in.gameMenu) {
            passing_ = true;
            out.startToGame = true;
            out.why = "START to the game (the game's own menu is up: it closes it)";
        } else if (in.guideOpen) {
            out.why = "nothing (the controls guide is open: B closes it)";
        } else {
            out.open = true;
            out.why = "opens the VR menu (no START to the game)";
        }
        return out;
    }

private:
    bool was_ = false;
    bool passing_ = false;  // this press is the game's until it is let go
};

// After the panel closes, each button that was down at the close (a trigger's click, A, B, a
// grip) is kept from the game until THAT button is let go, so Resume never swings the sword and
// a held grip never grabs. Nothing else is held: the sticks and every other button reach the
// game at once (the owner, 2026-12-14: "When I come out of the War table, if I have a grip
// pressed I can't move till I release it": the old let-go kept the whole pad, sticks too,
// neutral until everything was let go).
struct Buttons {
    bool a = false;  // A or X
    bool b = false;  // B or Y
    bool trigger[2] = {false, false};
    bool grip[2] = {false, false};
    bool any() const { return a || b || trigger[0] || trigger[1] || grip[0] || grip[1]; }
};

class LetGo {
public:
    void Arm() { armed_ = true; }
    // `down`: the buttons down now. The answer: the ones still kept from the game (those down at
    // the first update after Arm, each until its own release; a new press is the game's).
    Buttons Update(const Buttons& down) {
        if (armed_) {
            armed_ = false;
            held_ = down;
        }
        held_.a = held_.a && down.a;
        held_.b = held_.b && down.b;
        for (int i = 0; i < 2; ++i) {
            held_.trigger[i] = held_.trigger[i] && down.trigger[i];
            held_.grip[i] = held_.grip[i] && down.grip[i];
        }
        return held_;
    }
    bool holding() const { return armed_ || held_.any(); }

private:
    bool armed_ = false;
    Buttons held_;
};

// --- One word per button ------------------------------------------------------------------------
// The owner, 2026-12-16: "Instead of saying 'Make your samurai', it should say 'Samurai'. That way
// it fits cleanly with the rest of the options in the menu. We should make a rule that it's only
// one word per button that we're offering." Every button the mod's menus offer (this menu's first
// page and the pages' names, the pages' links and actions, the VR main menu's buttons) is ONE
// word. A value after the word is not a word: a setting's ": value" ("Hair: 3", "Sort: newest"), a
// count ("Worn (3)", "Next (1 of 2)", "Tales (2 open)", "Inspect 2", "Inventory 3/24") and a
// "(new)" mark. A button not ready yet is its word greyed, never "Jutsu (soon)". Rows that name
// the player's own things (a save, a tale, a jutsu, a worn piece, a loadout) show those names.
// Checked by in_game_menu_selftest (the tables here and in VrMainMenuPanel.h, the pages' rows,
// and every literal label in src/); AddPage logs a name that breaks it.

namespace detail {
inline bool Digit(char c) { return c >= '0' && c <= '9'; }
}  // namespace detail

// A button's word: its label up to the value after it (above), without spaces round it.
inline std::string ButtonWord(const std::string& label) {
    size_t end = label.size();
    const size_t colon = label.find(':');
    if (colon != std::string::npos) end = colon;
    for (size_t i = 0; i + 1 < end; ++i) {
        if (label[i] != ' ') continue;
        const char next = label[i + 1];
        // A count: a number, or brackets with one (or "(new)"); a label's start that a count is
        // added to ("Next (" + ...) ends with its bracket.
        const bool count = detail::Digit(next) ||
                           (next == '(' && (i + 2 == label.size() || detail::Digit(label[i + 2]) ||
                                            label.compare(i + 1, 5, "(new)") == 0));
        if (count) {
            end = i;
            break;
        }
    }
    size_t from = 0;
    while (from < end && label[from] == ' ') ++from;
    while (end > from && label[end - 1] == ' ') --end;
    return label.substr(from, end - from);
}

// The rule: the button's word is there and is one word (no space in it).
inline bool OneWord(const std::string& label) {
    const std::string word = ButtonWord(label);
    return !word.empty() && word.find(' ') == std::string::npos;
}

// The pages the mod's parts add (AddPage), by name: the first page's right column, in its order.
inline constexpr const char* kPageInventory = "Inventory";  // InGameMenuInventory.h
inline constexpr const char* kPageWar = "War";              // the war table, WarTable.h
inline constexpr const char* kPageEquipment = "Equipment";  // InGameMenuEquipment.h
inline constexpr const char* kPageSamurai = "Samurai";      // the samurai creator, SamuraiCreator.h
inline constexpr const char* kPageSettings = "Settings";    // xr/HeadTracking.cpp
// The skill tree and the loadout in it (SkillTree.h, 2026-12-16): it took the Jutsu page's place, and its
// name (the owner, 2026-12-18: "Instead of skills can we actually call it jutsus so it's inline with what we
// are describing"; one word: Jutsu).
inline constexpr const char* kPageSkills = "Jutsu";
inline constexpr const char* kPageJutsu = "Jutsu";          // the jutsu loadout's page before the Skills page
inline constexpr const char* kPageTraining = "Training";    // the training yard, TrainingYard.h
inline constexpr const char* kPageNames[] = {kPageInventory, kPageWar,    kPageEquipment, kPageSamurai,
                                             kPageSettings,  kPageSkills, kPageTraining};
// The Talk page (InGameMenuTalk.h): opened by walking up to someone, never from the first page, so it
// has no button there and takes none of its places (kMaxPages). Back and B on it close the menu.
inline constexpr const char* kPageTalk = "Talk";
inline bool HiddenPage(const std::string& name) { return name == kPageTalk; }

// The Settings page's rows (xr/HeadTracking.cpp; the controls card's are ControlsCard.h's).
inline constexpr const char* kSettingsControls = "Controls";  // the controls guide (VrMenu.h)
inline constexpr const char* kSettingsDebug = "Debug";        // the debug panel, shown or hidden

// The pages' names before the rule (2026-12-16), each with its name now: a page asked for by its
// old name (AddPage, HasPage, OpenPage, PageShown) is the new one, so a link or a part that still
// says it opens the page.
struct OldPageName {
    const char* old;
    const char* now;
};
inline constexpr OldPageName kOldPageNames[] = {
    {"War table", kPageWar},
    {"Training yard", kPageTraining},
    {"Make your samurai", kPageSamurai},
    {"Jutsu loadout", kPageSkills},
};

inline std::string PageNameNow(const std::string& name) {
    for (const OldPageName& o : kOldPageNames) {
        if (name == o.old) return o.now;
    }
    return name;
}

// --- The pages the mod's parts add (AddPage) --------------------------------------------------

struct PageRow {
    std::string id;     // what the page's handler is told
    std::string label;
    bool enabled = true;
    bool toggle = false;  // drawn with a box
    bool ticked = false;
    // The one picked of a list (the war table's tracked tale; the owner, 2026-12-16: "I didn't see a
    // real good visual feedback that a Tale was selected"): drawn chosen (a filled gold bar at its
    // left, a brush check in its box, the row a warmer red) with `tag` at its right ("Tracked").
    bool chosen = false;
    std::string tag;
    // Its picture at its left (game/MenuArt.h; the owner, 2026-12-18: "We need artwork in our VR menu
    // in game for everything"): a picture's name, or "" for the one its id gives (menuart::RowIcon).
    std::string icon;
    // A short note in a gold pill at its right, chosen or not (docs/VR-MENU-QUALITY.md: the Equipment
    // page's Inventory row says "New" there, its label one word that fits); "" none.
    std::string badge;
};

// A dot on a page's little map (the war table, WarTable.h): u, v in 0..1 across the map's box
// (kMap*), `kind` the colour (InGameMenuPanel.h kDotColours: 0 occupied, 1 clearing, 2 freed,
// 3 raided, 4 lost), `big` a settlement. `you`: the player's own marker (a white ring, with a
// short line where the head looks when `facing`; `yaw` radians on the map, 0 right, + up).
struct MapDot {
    float u = 0.0f, v = 0.0f;
    int kind = 0;
    bool big = false;
    bool you = false;
    bool facing = false;
    float yaw = 0.0f;
};

// A tile of a page's strip of pictures (PageContent::tiles): the Equipment page's worn slots, the
// loadout's arts. `frame` a rarity's frame (0..4, -1 none); `dim` an empty place.
struct ArtTile {
    std::string icon;
    int frame = -1;
    bool dim = false;
};

// A cell of a page's grid of pictures (PageContent::grid; the owner, 2026-12-18: "it's too much text
// and we need images"): a large picture with a short caption under it, standing for one of the page's
// lines (`line`: that line is not drawn while the grid is, the picture says it) or for nothing but
// itself (-1). `row`: the row it stands for (lit with it); `detail`: the line shown under the grid
// while it is lit. `mesh`: a game model drawn in its place (ItemShelf.h cells, item_models.txt).
struct GridCell {
    std::string icon;
    std::string caption;
    std::string badge;   // at its top right: a rank, a price, "NEW"
    int frame = -1;      // a rarity's frame (0..4)
    bool dim = false;    // not learned, empty, locked
    int line = -1;
    std::string row;
    std::string detail;
    std::string mesh;
};

// A note in the right column under the rows (PageContent::sideNotes; the Talk page: a village's needs):
// a picture and its words. `tone`: 0 well, 1 so-so, 2 badly (a colour; the words say it as well).
struct SideNote {
    std::string icon;
    std::string text;
    int tone = 0;
};

struct PageContent {
    std::string title;
    std::vector<std::string> lines;  // text above the rows (kMaxLines at most are shown)
    std::vector<PageRow> rows;       // what fits under the lines (RowsLayout: tight or two columns when many)
    // With dots, a map box at the right (kMapX0..kMapX1, kMapY0..kMapY1) and the lines kept left
    // of it: a page with a map keeps its rows below kMapY1 (enough lines above them).
    std::vector<MapDot> dots;
    // The rows in the right column (kSideX0..kSideX1, kSideRows at most), the lines kept left of
    // it, as the first page's pages (the Equipment page's views: a list of what is worn on the
    // left, where to go on the right). Not with dots.
    bool side = false;
    // The art (game/MenuArt.h, InGameMenuPanel.h Compose). `art`: the picture of what the page is about
    // (a jutsu, a piece of gear), drawn large under the lines on a side page, with `artCaption` (its
    // kanji, its rarity) and `artNote` beside it; `artFrame` a rarity's frame round it (0..4, -1 none).
    // `lineIcons`: a picture for line i ("" or missing: the one its first words give, menuart::LineIcon).
    std::string art;
    int artFrame = -1;
    std::string artCaption;
    std::string artNote;
    std::vector<std::string> lineIcons;
    // A strip of pictures in the plate's place (a side page; drawn in place of `art`).
    std::vector<ArtTile> tiles;
    // Inventory v2 (game/ItemCell.h, docs/INVENTORY-3D.md): the items' models (or icons) in boxes of
    // the picture, drawn over the page (ItemShelf.h DrawCells); the page leaves its lines blank there.
    std::vector<itemshelf::Cell> models;
    // Pictures before words (a side page; InGameMenuPanel.h Compose, GridPlan below). `hero`: `art` at
    // the top left with its caption, `artNote` and `artSub` beside it, standing for line 0 (the page's
    // heading, kept in `lines` for the More paging, not drawn). `grid`: large pictures under the lines.
    bool hero = false;
    std::string artSub;
    std::vector<GridCell> grid;
    bool gridModels = false;  // `models` are the grid's own (AddGridModels), not the page's cells
    // The hero's picture size (0: kHeroSize). A piece of gear's own view shows it larger (kHeroLarge:
    // docs/VR-MENU-QUALITY.md), its game model turning there with item_models.txt (AddHeroModel).
    int heroSize = 0;
    // What someone says (the Talk page, InGameMenuTalk.h): rows of words in larger letters than the
    // lines', under the hero and over the lines (kSpeechRows at most, each about kSpeechCols letters).
    std::vector<std::string> speech;
    // A word and up to kSideNotesMost notes under the rows of a side page (kSideNotesRows rows at most
    // leave the room): how the village's people are.
    std::string sideTitle;
    std::vector<SideNote> sideNotes;
};

// Line `line`'s picture (PageContent::lineIcons), the ones before it left to their first words.
inline void SetLineIcon(PageContent* p, size_t line, const std::string& icon) {
    if (p->lineIcons.size() <= line) p->lineIcons.resize(line + 1);
    p->lineIcons[line] = icon;
}

inline constexpr int kMapX0 = 640, kMapY0 = 96, kMapX1 = 920, kMapY1 = 356;

inline constexpr int kSideX0 = 640, kSideX1 = 920;
inline constexpr int kSideRows = 8;      // rows in the right column (the last ends at 536)
inline constexpr int kSideTop = 96, kSideStep = 56, kSideH = 48;
// The side notes: under four rows (the last ends at 312), always there however many rows there are.
inline constexpr size_t kSideNotesRows = 4, kSideNotesMost = 4;
inline constexpr int kSideNotesTop = 338, kSideNoteTitleH = 40, kSideNoteH = 30, kSideNoteIcon = 26;
inline bool SideNotesFit(const PageContent& c) {
    return c.side && c.dots.empty() && !c.sideNotes.empty() && c.rows.size() <= kSideNotesRows;
}

// --- The panel's buttons ----------------------------------------------------------------------
// The same picture size as the main menu's (the same swapchain): kWidth x kHeight pixels.

using vrmainmenu::kHeight;
using vrmainmenu::kWidth;

// The first page's right column: 7 pages (kPageNames: Inventory first, then War, Equipment,
// Samurai, Settings, Skills and Training). Up to kRoomyPages they are 60 px tall, 76 apart; more, 52 and 62, so
// the seventh still ends above Quit (540).
inline constexpr int kMaxPages = 7;
inline constexpr int kRoomyPages = 5;
inline constexpr int kPageStep = 62, kPageH = 52;
inline constexpr int kMaxLines = 10;  // a page's text lines

// Which of the pages added (`names`, in the order added) the panel opens with: the first kMaxPages that
// have a button on the first page, and every hidden one besides (HiddenPage: the Talk page takes none of
// their places). By place in `names`, in its order. The machine and the game side (InGameMenuGame.cpp
// OpenLocked) both ask here: a page is found by its place, so the two lists must be one and the same. The
// game side cut its own at kMaxPages before, and the Talk page, added last, was the one cut.
inline std::vector<size_t> OpenedPages(const std::vector<std::string>& names) {
    std::vector<size_t> out;
    int listed = 0;
    for (size_t i = 0; i < names.size(); ++i) {
        if (HiddenPage(names[i]) || listed++ < kMaxPages) out.push_back(i);
    }
    return out;
}
inline constexpr int kMaxRows = 6;
inline constexpr int kLineH = 28;     // a text line (scale 2)
inline constexpr int kRowsBottom = 500;  // the status line under them (506)

// --- Pictures before words: the hero and the grid's places (pure; the panel and the pages agree) --

inline constexpr int kHeroSize = 96;           // the hero's picture, at (40, 96)
inline constexpr int kHeroLinesTop = 96 + kHeroSize + 14;
inline constexpr int kHeroLarge = 160;         // a piece of gear's own view (PageContent::heroSize)
inline int HeroSizeOf(const PageContent& c) { return c.heroSize > 0 ? c.heroSize : kHeroSize; }
// The lines under the hero start here, so many of them fit above kGridBottom.
inline int HeroLinesTop(const PageContent& c) { return 96 + HeroSizeOf(c) + 14; }
// A page's speech (PageContent::speech; a side page): its rows, and the room it takes over the lines.
inline constexpr size_t kSpeechRows = 3;
inline constexpr size_t kSpeechCols = 42;
inline constexpr int kSpeechH = 34;
inline int SpeechRoom(const PageContent& c) {
    const size_t n = c.speech.size() < kSpeechRows ? c.speech.size() : kSpeechRows;
    return n ? static_cast<int>(n) * kSpeechH + 10 : 0;
}
inline constexpr int kGridLeft = 40, kGridRight = 624;
inline constexpr int kGridW = 108, kGridH = 112, kGridGapX = 8, kGridGapY = 6;
inline constexpr int kGridCols = (kGridRight - kGridLeft + kGridGapX) / (kGridW + kGridGapX);  // 5
inline constexpr int kGridBottom = 500;        // above the status line (506)
inline constexpr int kGridDetailH = 26;        // the lit cell's line under the grid

struct GridPlan {
    bool hero = false;                // the hero is drawn (line 0 stands under it)
    bool grid = false;                // the grid is drawn (its cells' lines stand under it)
    int speechTop = 0;                // the speech's first row (0: none)
    int linesTop = 96;
    std::vector<size_t> shown;        // the lines drawn, in order (at most kMaxLines)
    int gridTop = 0;
    struct Box {
        int x0 = 0, y0 = 0, x1 = 0, y1 = 0;
    };
    std::vector<Box> boxes;           // the grid's cells
    int detailTop = 0;                // the lit cell's line (0: no room)
};

// Where a side page's hero, lines and grid go. The grid is drawn only when all its cells fit above
// kGridBottom under the lines left (else the page is words, as before).
inline GridPlan PlanOf(const PageContent& c, bool heroArt) {
    GridPlan g;
    if (!c.side || !c.dots.empty() || (!c.models.empty() && !c.gridModels)) {
        for (size_t i = 0; i < c.lines.size() && i < static_cast<size_t>(kMaxLines); ++i) g.shown.push_back(i);
        return g;
    }
    g.hero = c.hero && heroArt && !c.lines.empty();
    g.linesTop = g.hero ? HeroLinesTop(c) : 96;
    if (!c.speech.empty()) {
        g.speechTop = g.linesTop;
        g.linesTop += SpeechRoom(c);
    }
    const auto lines = [&](bool grid) {
        std::vector<size_t> out;
        for (size_t i = 0; i < c.lines.size(); ++i) {
            if (g.hero && i == 0) continue;
            bool under = false;
            for (const GridCell& cell : c.grid) under = under || (grid && cell.line == static_cast<int>(i));
            if (!under) out.push_back(i);
        }
        // At most kMaxLines, and (under a hero) only those above kGridBottom: never under Back.
        const int fit = (kGridBottom - g.linesTop) / kLineH;
        const size_t most = static_cast<size_t>(fit < kMaxLines ? fit : kMaxLines);
        if (out.size() > most) out.resize(most);
        return out;
    };
    if (!c.grid.empty()) {
        const std::vector<size_t> left = lines(true);
        const int top = g.linesTop + static_cast<int>(left.size()) * kLineH + (left.empty() ? 0 : 10);
        const int n = static_cast<int>(c.grid.size());
        const int rows = (n + kGridCols - 1) / kGridCols;
        const int bottom = top + rows * kGridH + (rows - 1) * kGridGapY;
        if (bottom <= kGridBottom) {
            g.grid = true;
            g.shown = left;
            g.gridTop = top;
            for (int i = 0; i < n; ++i) {
                GridPlan::Box b;
                b.x0 = kGridLeft + (i % kGridCols) * (kGridW + kGridGapX);
                b.y0 = top + (i / kGridCols) * (kGridH + kGridGapY);
                b.x1 = b.x0 + kGridW;
                b.y1 = b.y0 + kGridH;
                g.boxes.push_back(b);
            }
            g.detailTop = bottom + 4 + kGridDetailH <= kGridBottom + 4 ? bottom + 4 : 0;
            return g;
        }
    }
    g.shown = lines(false);
    return g;
}

// The grid's picture box inside cell box `b` (its caption under it).
inline constexpr int kGridPicture = 72;
inline void GridPicture(const GridPlan::Box& b, int* x, int* y, int* size) {
    *size = kGridPicture;
    *x = b.x0 + (b.x1 - b.x0 - kGridPicture) / 2;
    *y = b.y0 + 6;
}

// The grid's game models (GridCell::mesh) as ItemShelf cells in their pictures' places: call when the
// page is built (the models are drawn over the composed page). `heroArt`: the hero's picture exists.
inline void AddGridModels(PageContent* p, bool heroArt = true) {
    const GridPlan g = PlanOf(*p, heroArt);
    if (!g.grid) return;
    for (size_t i = 0; i < p->grid.size() && i < g.boxes.size(); ++i) {
        const GridCell& cell = p->grid[i];
        if (cell.mesh.empty()) continue;
        int x = 0, y = 0, size = 0;
        GridPicture(g.boxes[i], &x, &y, &size);
        itemshelf::Cell m;
        m.mesh = cell.mesh;
        m.icon = cell.icon;
        m.x0 = x;
        m.y0 = y;
        m.x1 = x + size;
        m.y1 = y + size;
        m.rarity = cell.frame;
        m.dim = cell.dim;
        p->models.push_back(m);
        p->gridModels = true;
    }
}

// The hero's picture box (inside its rarity's frame when it has one): InGameMenuPanel.h Compose.
inline void HeroPicture(const PageContent& c, int* x, int* y, int* size) {
    const int hs = HeroSizeOf(c);
    const int pad = c.artFrame >= 0 ? hs / 10 : 0;
    *x = 40 + pad;
    *y = 96 + pad;
    *size = hs - 2 * pad;
}

// The hero's game model (item_models.txt; docs/INVENTORY-3D.md) in its picture's place, turning or
// still: call when the page is built, after its `art` and `artFrame` (the model is drawn over the
// composed page, its icon in its place while it is not read). The hero's icon is then left to it.
inline void AddHeroModel(PageContent* p, const std::string& mesh, bool turning) {
    if (mesh.empty() || !p->hero) return;
    int x = 0, y = 0, size = 0;
    HeroPicture(*p, &x, &y, &size);
    itemshelf::Cell m;
    m.mesh = mesh;
    m.icon = p->art;
    m.x0 = x;
    m.y0 = y;
    m.x1 = x + size;
    m.y1 = y + size;
    m.rarity = p->artFrame;
    m.turning = turning;
    p->models.push_back(m);
    p->gridModels = true;
}

// Whether the hero's picture is a model's (AddHeroModel): the page leaves its icon to it.
inline bool HeroModelled(const PageContent& c) {
    if (!c.gridModels || !c.hero) return false;
    int x = 0, y = 0, size = 0;
    HeroPicture(c, &x, &y, &size);
    for (const itemshelf::Cell& m : c.models) {
        if (!m.mesh.empty() && m.x0 == x && m.y0 == y && m.x1 == x + size) return true;
    }
    return false;
}

enum class Page { Main, Added, ConfirmQuit };

inline const char* PageName(Page p) {
    switch (p) {
        case Page::Main: return "main";
        case Page::Added: return "added";
        case Page::ConfirmQuit: return "quit?";
    }
    return "?";
}

enum class Item { None, Resume, GameMenu, Map, OpenPage, Quit, Row, Back, Yes, No };

inline const char* ItemName(Item i) {
    switch (i) {
        case Item::None: return "none";
        case Item::Resume: return "Resume";
        case Item::GameMenu: return "Game menu";
        case Item::Map: return "Map";
        case Item::OpenPage: return "a page";
        case Item::Quit: return "Quit game";
        case Item::Row: return "a row";
        case Item::Back: return "Back";
        case Item::Yes: return "Yes";
        case Item::No: return "No";
    }
    return "?";
}

struct Button {
    Item item = Item::None;
    int index = -1;  // OpenPage: the page; Row: the row
    int x0 = 0, y0 = 0, x1 = 0, y1 = 0;
    bool enabled = true;
};

// Where an added page's rows start, below its lines.
inline int RowsTop(size_t lines) {
    const size_t shown = lines < static_cast<size_t>(kMaxLines) ? lines : kMaxLines;
    return 96 + static_cast<int>(shown) * kLineH + (shown ? 16 : 0);
}

// Where an added page's rows go under its lines (VR UI swarm, 2026-12-15). Full size first (60 px
// tall, 70 apart, the whole width); when they do not all fit above kRowsBottom, tight (48 tall, 54
// apart); still not, tight in two columns (kColumnGap between them). Before, the rows past what fit
// at full size were never drawn and could not be clicked: the war table's map, whose 9 lines leave
// room for two rows, lost Tales and Loadouts whenever fortress_react.txt `dev` put its two test rows
// first (the owner opened it 12 times on 2026-12-15 and clicked only the test row).
inline constexpr int kRowStep = 70, kRowH = 60;
inline constexpr int kTightStep = 54, kTightH = 48;
inline constexpr int kRowsLeft = 40, kRowsRight = 920, kColumnGap = 20;

struct RowGrid {
    int top = 96;
    int step = kRowStep;
    int h = kRowH;
    int columns = 1;
    size_t shown = 0;  // the rows drawn and clickable, the first ones
    bool Tight() const { return h != kRowH; }
    // Row i's box (i < shown): column by column, top to bottom.
    void Box(size_t i, int* x0, int* y0, int* x1, int* y1) const {
        const size_t perColumn = columns > 1 ? (shown + 1) / 2 : shown;
        const int column = perColumn && i >= perColumn ? 1 : 0;
        const size_t at = column ? i - perColumn : i;
        const int width = columns > 1 ? (kRowsRight - kRowsLeft - kColumnGap) / 2 : kRowsRight - kRowsLeft;
        *x0 = kRowsLeft + column * (width + kColumnGap);
        *x1 = *x0 + width;
        *y0 = top + static_cast<int>(at) * step;
        *y1 = *y0 + h;
    }
};

// How many rows of `step` and height `h` fit from `top` down to kRowsBottom.
inline size_t RowsFitting(int top, int step, int h) {
    size_t fit = 0;
    while (top + static_cast<int>(fit) * step + h <= kRowsBottom) ++fit;
    return fit;
}

inline RowGrid RowsLayout(size_t lines, size_t rows) {
    RowGrid g;
    g.top = RowsTop(lines);
    const size_t full = RowsFitting(g.top, kRowStep, kRowH);
    const size_t fullCap = full < static_cast<size_t>(kMaxRows) ? full : kMaxRows;
    if (rows <= fullCap) {
        g.shown = rows;
        return g;
    }
    g.step = kTightStep;
    g.h = kTightH;
    const size_t tight = RowsFitting(g.top, kTightStep, kTightH);
    const size_t tightCap = tight < static_cast<size_t>(kMaxRows) ? tight : kMaxRows;
    if (rows <= tightCap) {
        g.shown = rows;
        return g;
    }
    g.columns = 2;
    g.shown = rows < 2 * tightCap ? rows : 2 * tightCap;
    return g;
}

// How many of `rows` fit under `lines`.
inline size_t RowsShown(size_t lines, size_t rows) { return RowsLayout(lines, rows).shown; }

// --- The state machine ------------------------------------------------------------------------

enum class Action { None, Close, Resume, GameMenu, Map, OpenPage, Row, Quit };

inline const char* ActionName(Action a) {
    switch (a) {
        case Action::None: return "none";
        case Action::Close: return "Close";
        case Action::Resume: return "Resume";
        case Action::GameMenu: return "Game menu";
        case Action::Map: return "Map";
        case Action::OpenPage: return "Open a page";
        case Action::Row: return "A page's row";
        case Action::Quit: return "Quit game";
    }
    return "?";
}

using vrmainmenu::Hand;
using vrmainmenu::kPress;
using vrmainmenu::kRelease;
using vrmainmenu::kStickFlick;
using vrmainmenu::kStickRest;

struct Input {
    Hand hand[2];
    float stickY = 0.0f;
    bool a = false;  // A or X: click the highlighted row
    bool b = false;  // B or Y: back (on the first page: close)
};

struct Output {
    Action action = Action::None;
    int page = -1;        // OpenPage, Row: the added page
    std::string rowId;    // Row: the row's id
    int clickHand = -1;   // -1 none, 0/1 a laser, 2 the stick's A, 3 B
    bool hoverTick[2] = {false, false};
    bool refused = false;
    Item clicked = Item::None;
    bool changed = false;
};

class Machine {
public:
    // Opened: the first page; the triggers and buttons must be let go first (the press that
    // opened it, a trigger already held). `pages`: the added pages' names (the right column).
    void Open(const std::vector<std::string>& pages) {
        pages_.clear();
        for (const size_t i : OpenedPages(pages)) pages_.push_back(pages[i]);
        page_ = Page::Main;
        added_ = -1;
        content_ = PageContent{};
        armed_[0] = armed_[1] = false;
        aArmed_ = bArmed_ = false;
        stickArmed_ = false;
        hover_[0] = hover_[1] = -1;
        focus_ = FirstLit();
        status_.clear();
        toast_.clear();
    }

    // Opened straight on added page `index` (ingamemenu::OpenPage: the game's Gear tab sent to the
    // Equipment page), or, already open, moved to it. False: no such page (the first page then).
    bool ShowPage(int index) {
        if (index < 0 || index >= static_cast<int>(pages_.size())) return false;
        added_ = index;
        Go(Page::Added);
        return true;
    }

    // An added page's content (the game side asks its handler on OpenPage, and after a Row).
    void SetContent(const PageContent& content) {
        content_ = content;
        if (focus_ >= static_cast<int>(Buttons().size())) focus_ = FirstLit();
    }
    void SetStatus(const std::string& s) { status_ = s; }
    // A pick confirmed (ingamemenu::Confirm from a row's handler: "Tracking: Town"): shown in the
    // banners' ink look at the panel's foot until `untilMs`, in place of the status line.
    void SetToast(const std::string& text, uint64_t untilMs) {
        toast_ = text;
        toastUntil_ = untilMs;
    }
    // The toast's time over at `nowMs`: taken down. True when that changed the picture.
    bool ExpireToast(uint64_t nowMs) {
        if (toast_.empty() || nowMs < toastUntil_) return false;
        toast_.clear();
        return true;
    }
    const std::string& toast() const { return toast_; }

    // On a page the first page does not list (the Talk page): its foot button and B leave the menu, not
    // to the first page, and the button says so (InGameMenuPanel.h Label).
    bool OnHidden() const {
        return page_ == Page::Added && added_ >= 0 && added_ < static_cast<int>(pages_.size()) &&
               HiddenPage(pages_[static_cast<size_t>(added_)]);
    }

    std::vector<Button> Buttons() const {
        std::vector<Button> out;
        switch (page_) {
            case Page::Main:
                out.push_back({Item::Resume, -1, 40, 96, 600, 196, true});
                out.push_back({Item::GameMenu, -1, 40, 212, 600, 272, true});
                out.push_back({Item::Map, -1, 40, 288, 600, 348, true});
                {
                    size_t listed = 0;
                    for (const std::string& p : pages_) listed += HiddenPage(p) ? 0 : 1;
                    const bool roomy = listed <= static_cast<size_t>(kRoomyPages);
                    int at = 0;
                    for (size_t i = 0; i < pages_.size(); ++i) {
                        if (HiddenPage(pages_[i])) continue;
                        const int y = 96 + at++ * (roomy ? 76 : kPageStep);
                        out.push_back({Item::OpenPage, static_cast<int>(i), 640, y, 920, y + (roomy ? 60 : kPageH), true});
                    }
                }
                out.push_back({Item::Quit, -1, 640, 540, 920, 600, true});
                break;
            case Page::Added: {
                if (content_.side && content_.dots.empty()) {
                    const size_t n = content_.rows.size() < static_cast<size_t>(kSideRows) ? content_.rows.size()
                                                                                          : kSideRows;
                    for (size_t i = 0; i < n; ++i) {
                        const int y = kSideTop + static_cast<int>(i) * kSideStep;
                        out.push_back({Item::Row, static_cast<int>(i), kSideX0, y, kSideX1, y + kSideH,
                                       content_.rows[i].enabled});
                    }
                    out.push_back({Item::Back, -1, 40, 540, 320, 600, true});
                    break;
                }
                const RowGrid grid = RowsLayout(content_.lines.size(), content_.rows.size());
                for (size_t i = 0; i < grid.shown; ++i) {
                    int x0 = 0, y0 = 0, x1 = 0, y1 = 0;
                    grid.Box(i, &x0, &y0, &x1, &y1);
                    out.push_back({Item::Row, static_cast<int>(i), x0, y0, x1, y1, content_.rows[i].enabled});
                }
                out.push_back({Item::Back, -1, 40, 540, 320, 600, true});
                break;
            }
            case Page::ConfirmQuit:
                out.push_back({Item::Yes, -1, 40, 420, 440, 490, true});
                out.push_back({Item::No, -1, 520, 420, 920, 490, true});
                break;
        }
        return out;
    }

    Output Update(const Input& in) {
        Output out;
        const std::vector<Button> buttons = Buttons();
        for (int h = 0; h < 2; ++h) {
            const Hand& hand = in.hand[h];
            const int hit = hand.onPanel ? vrmainmenu::HitButton(ToMain(buttons), hand.u, hand.v) : -1;
            if (hit != hover_[h]) {
                if (hit >= 0 && buttons[static_cast<size_t>(hit)].enabled) out.hoverTick[h] = true;
                hover_[h] = hit;
                out.changed = true;
            }
            if (hit >= 0 && buttons[static_cast<size_t>(hit)].enabled && hit != focus_) {
                focus_ = hit;
                out.changed = true;
            }
            const bool click = Trigger(h, hand.trigger);
            if (click && out.clicked == Item::None && hit >= 0) {
                out.clickHand = h;
                Press(buttons[static_cast<size_t>(hit)], &out);
            }
        }
        const float y = in.stickY;
        if (stickArmed_ && (y >= kStickFlick || y <= -kStickFlick)) {
            stickArmed_ = false;
            const int next = Step(buttons, y > 0.0f ? -1 : 1);
            if (next != focus_) {
                focus_ = next;
                out.changed = true;
            }
        }
        if (y < kStickRest && y > -kStickRest) stickArmed_ = true;
        const bool aClick = in.a && aArmed_;
        aArmed_ = !in.a;
        if (aClick && out.clicked == Item::None && focus_ >= 0 && focus_ < static_cast<int>(buttons.size())) {
            out.clickHand = 2;
            Press(buttons[static_cast<size_t>(focus_)], &out);
        }
        const bool bClick = in.b && bArmed_;
        bArmed_ = !in.b;
        if (bClick && out.clicked == Item::None) {
            out.clickHand = 3;
            out.clicked = Item::Back;
            out.changed = true;
            if (page_ == Page::Main || OnHidden()) {
                out.action = Action::Close;
            } else {
                Go(Page::Main);
            }
        }
        if (focus_ >= static_cast<int>(Buttons().size())) focus_ = FirstLit();
        return out;
    }

    Page page() const { return page_; }
    int added() const { return added_; }  // the added page shown (Page::Added)
    const std::vector<std::string>& pages() const { return pages_; }
    const PageContent& content() const { return content_; }
    int hover(int hand) const { return hand == 0 || hand == 1 ? hover_[hand] : -1; }
    int focus() const { return focus_; }
    const std::string& status() const { return status_; }

private:
    static std::vector<vrmainmenu::Button> ToMain(const std::vector<Button>& b) {
        std::vector<vrmainmenu::Button> out;
        out.reserve(b.size());
        for (const Button& x : b) {
            vrmainmenu::Button m;
            m.x0 = x.x0;
            m.y0 = x.y0;
            m.x1 = x.x1;
            m.y1 = x.y1;
            m.enabled = x.enabled;
            out.push_back(m);
        }
        return out;
    }

    bool Trigger(int h, float t) {
        if (t < kRelease) {
            armed_[h] = true;
            return false;
        }
        if (armed_[h] && t >= kPress) {
            armed_[h] = false;
            return true;
        }
        return false;
    }

    int FirstLit() const {
        const std::vector<Button> b = Buttons();
        for (size_t i = 0; i < b.size(); ++i) {
            if (b[i].enabled) return static_cast<int>(i);
        }
        return -1;
    }

    int Step(const std::vector<Button>& b, int way) const {
        const int n = static_cast<int>(b.size());
        if (n == 0) return -1;
        int at = focus_ < 0 ? (way > 0 ? -1 : 0) : focus_;
        for (int k = 0; k < n; ++k) {
            at = (at + way + n) % n;
            if (b[static_cast<size_t>(at)].enabled) return at;
        }
        return focus_;
    }

    void Go(Page p) {
        page_ = p;
        if (p != Page::Added) {
            added_ = -1;
            content_ = PageContent{};
        }
        hover_[0] = hover_[1] = -1;
        focus_ = FirstLit();
        status_.clear();
        toast_.clear();
    }

    void Press(const Button& b, Output* out) {
        out->clicked = b.item;
        out->changed = true;
        if (!b.enabled) {
            out->refused = true;
            return;
        }
        switch (b.item) {
            case Item::Resume: out->action = Action::Resume; break;
            case Item::GameMenu: out->action = Action::GameMenu; break;
            case Item::Map: out->action = Action::Map; break;
            case Item::OpenPage:
                if (b.index < 0 || b.index >= static_cast<int>(pages_.size())) {
                    out->refused = true;
                    return;
                }
                added_ = b.index;
                Go(Page::Added);
                out->action = Action::OpenPage;
                out->page = b.index;
                break;
            case Item::Row:
                if (b.index < 0 || b.index >= static_cast<int>(content_.rows.size())) {
                    out->refused = true;
                    return;
                }
                out->action = Action::Row;
                out->page = added_;
                out->rowId = content_.rows[static_cast<size_t>(b.index)].id;
                break;
            case Item::Quit: Go(Page::ConfirmQuit); break;
            case Item::Yes: out->action = Action::Quit; break;
            case Item::Back:
                if (OnHidden()) {
                    out->action = Action::Close;
                    break;
                }
                Go(Page::Main);
                break;
            case Item::No: Go(Page::Main); break;
            default: break;
        }
    }

    std::vector<std::string> pages_;
    Page page_ = Page::Main;
    int added_ = -1;
    PageContent content_;
    bool armed_[2] = {false, false};
    bool aArmed_ = false, bArmed_ = false;
    bool stickArmed_ = false;
    int hover_[2] = {-1, -1};
    int focus_ = -1;
    std::string status_;
    std::string toast_;
    uint64_t toastUntil_ = 0;
};

// --- A page asked for from outside (ingamemenu::OpenPage) ------------------------------------
// The game's Gear tab sends the player to the Equipment page (GameInventory.h GearTab), a page's
// row links to another page. The ask waits until the panel may open (no game menu screen, no VR
// main menu, no controls guide); it is dropped after kPageAskMs.

inline constexpr uint64_t kPageAskMs = 5000;

enum class AskResult { None, Open, Dropped };

class PageAsk {
public:
    void Ask(const std::string& name, uint64_t now) {
        name_ = name;
        since_ = now;
        pending_ = !name.empty();
    }
    // `canOpen`: the panel may open (or is open). Open: `*name` is the page to show.
    AskResult Update(uint64_t now, bool canOpen, std::string* name) {
        if (!pending_) return AskResult::None;
        if (canOpen) {
            pending_ = false;
            if (name) *name = name_;
            return AskResult::Open;
        }
        if (now >= since_ && now - since_ >= kPageAskMs) {
            pending_ = false;
            if (name) *name = name_;
            return AskResult::Dropped;
        }
        return AskResult::None;
    }
    bool pending() const { return pending_; }

private:
    std::string name_;
    uint64_t since_ = 0;
    bool pending_ = false;
};

// Why a page's content is asked (ingamemenu::CurrentAsk, inside its PageFn): it opened, a row of
// it was clicked, or its refresh came round (AddPage's refreshMs). A page with views of its own
// goes back to its first view on Open.
enum class Ask { Open, Row, Refresh };

// --- A game menu screen up (bout 251) ---------------------------------------------------------
// The game's pause menu and its tabs (Skills, Gear, Map, Options...) as one state, from the game's
// own signs (its options pause count, its menu camera). Up at once; down once the signs have been
// gone kCloseMs (they flicker between tabs). Each change is an event for the log.

inline constexpr uint64_t kGameMenuCloseMs = 300;

enum class MenuEvent { None, Opened, Closed };

class GameMenuWatch {
public:
    MenuEvent Update(bool signs, uint64_t now) {
        if (signs) {
            goneSince_ = 0;
            if (!up_) {
                up_ = true;
                since_ = now;
                return MenuEvent::Opened;
            }
            return MenuEvent::None;
        }
        if (!up_) return MenuEvent::None;
        if (!goneSince_) goneSince_ = now ? now : 1;
        if (now >= goneSince_ && now - goneSince_ >= kGameMenuCloseMs) {
            up_ = false;
            goneSince_ = 0;
            return MenuEvent::Closed;
        }
        return MenuEvent::None;
    }
    bool up() const { return up_; }
    uint64_t since() const { return since_; }

private:
    bool up_ = false;
    uint64_t since_ = 0;
    uint64_t goneSince_ = 0;
};

// --- KeepPlayView (InGameMenuGame.h): the menu's pause while a page looks at the world ----------
// `paused`: the panel is up with the menu's pause on; `pageKeep`: the shown page's near stop (0
// none); `kept`: the most kept this opening (the caller's, reset at each open and close). Once a
// page kept the play view, the rest of the opening keeps it too: leaving the page never drops the
// game's time to 0 under the panel (its camera would stop there and the close would let go from
// a stopped game), and the close lets go from the near stop. Returns the near stop to ask (0: a
// full stop, or no pause).
inline float KeepFor(bool paused, float pageKeep, float* kept) {
    if (!paused) {
        *kept = 0.0f;
        return 0.0f;
    }
    if (pageKeep > *kept) *kept = pageKeep;
    return *kept;
}

}  // namespace tsv::ingamemenu
