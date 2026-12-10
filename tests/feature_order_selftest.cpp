// The golden order test (docs/FEATURE-BASE.md "Migration phases"): the hub's calls into the
// features, in today's order, read from src/game/CameraProbe.cpp. Every migration phase moves
// calls into the feature table (src/feature/Features.cpp) and must keep this order; a phase
// that moves a call updates its list here and the table's row together.
//
// P2 moved the switch reads and per-image calls of 21 features into table rows. The hub now
// makes one table call in each place; TestEffective expands that call into the rows' own calls
// (read from each row's class in its FooGame.cpp, with their arguments) and checks the result
// is the hub's sequence from before P2, call for call and argument for argument:
//
//   control thread, before (hub):  cutsceneskip::ReadSettings, skipseek, skipprobe, seamless,
//     mainmenu, occupation, fortress, overrun, gear, systemicdump, jinbuffs, storyprobe,
//     storystamp, tutorials, placejin, combatfxprobe ::ReadSwitch(g_dir), then the table
//     (taskgraphgate: no switch).
//   control thread, after: feature::Table().ReadSwitches(g_dir), whose rows make those calls.
//
//   per image, before (hub):  cutsceneskip, mainmenu, seamless, occupation, fortress, overrun,
//     battlefield, worldlook, legendsworld, fightblur ::NoteImage, challenge::GameThreadStep,
//     systemicdump, storyprobe, storystamp, tutorials, placejin ::NoteImage, gamesound::Tick,
//     combatfxprobe::NoteImage, then the table (taskgraphgate: no image hook).
//   per image, after: feature::Table().Image(image), whose rows make those calls.
//
// The one row with two features, seamless+mainmenu, is why: their switches are read seamless
// first and their images run the menu first, so no single table position for two rows keeps both.
//
// P4 moved OnSteadyBlend's feature calls into rows. Before (hub), with the hub's own two calls
// between, which stay:
//     fightblur::OnBlend(owner, set, cutscene, xr::Active()), SteadyDiagnose, FoliageBlend,
//     worldlook::Update(cutscene), sunshine::Tick, mushin::ApplyWind(set), mushin::ApplyStorm(set),
//     legendsworld::OnBlend(set, cutscene), chihomura::GameTick, grasstouch::GameTick, then the
//     table (no row had a blend hook).
//   after: feature::Table().BlendFirst(blend) (fightblur's OnBlendFirst), SteadyDiagnose,
//     FoliageBlend, feature::Table().Blend(blend), whose rows make the rest in that order.
//
// P5 moved OnSetPose's combat and body steps into rows. Before (hub), with the hub's own body
// code between, which stays:
//     seamless::GameTick(jin, onFoot), DashGround, hitlog::Sample(jin), hitlog::WatchTags(),
//     hitlog::AimScan(jin), arbiter::Update(), realhit::Update(jin, ignore, twoHands),
//     ThrowReleasedGadgets, dismember::Step(GetTickCount64()), gash::Step(),
//     deathprobe::Step(jin), ragdoll::Step(jin, ignore), enemyweapons::Step(jin),
//     foreignweapon::Step(jin), blockhit::LogSparks(), FollowSteps, nativespine::GazeHeading,
//     enemies::HordeTick(centre + 12, gaze, bodyHero), legends::Tick(jin, bodyHero)
//     (`jin` is `jinKnown ? jin : 0` throughout).
//   after: feature::Table().Body(body, point) at four points (AfterJin, AfterDash,
//     AfterGadgets, AfterGaze) between the hub's own calls; each expands into the OnBody calls
//     of that point's rows, in table order.
//
// P6 moved the XR thread's feature calls (src/xr/HeadTracking.cpp ThreadMain, the second hub)
// into rows. Before (hub), with the hub's own frame code between, which stays:
//     seamless::XrTick(showVr && !diagnosticView, g_actionsReady && BoolState(...),
//     vignette::Ready()), fade::FullBlack() (only when the boot's black is not on),
//     MakeBlackCover, RenderTestPattern, the layers (debugpanellayer::Layer,
//     mainmenuxr::InGameLayers, mainmenuxr::Layers), xrEndFrame, StarveTick,
//     debugpanellayer::Update(panelFrame).
//   after: feature::Table().Xr(xrFrame, point) at two points (AfterViews, AfterEndFrame); each
//     expands into the OnXr calls of that point's rows, in table order.
//   build\bin\feature_order_selftest.exe [repo root]

#include <algorithm>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <regex>
#include <string>
#include <vector>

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

std::string ReadAll(const std::string& path) {
    std::ifstream f(path, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(f), {});
}

// The text from `from` to `to` (both found in order after `after`); empty if not found.
std::string Region(const std::string& s, const std::string& from, const std::string& to) {
    const size_t a = s.find(from);
    if (a == std::string::npos) return {};
    const size_t b = s.find(to, a + from.size());
    if (b == std::string::npos) return {};
    return s.substr(a, b - a);
}

// Every `ns::Name(` call in `text` (comments dropped), as "ns::Name"; `only`: a prefix of the
// name to keep (empty: all), `skip`: namespaces to leave out.
std::vector<std::string> Calls(const std::string& text, const std::string& only,
                               const std::vector<std::string>& skip) {
    std::string code;
    {
        std::regex comment("//[^\n]*");
        code = std::regex_replace(text, comment, "");
    }
    std::vector<std::string> out;
    const std::regex call(R"(\b([a-z_][A-Za-z0-9_]*)::([A-Za-z_][A-Za-z0-9_]*)\s*\()");
    for (auto it = std::sregex_iterator(code.begin(), code.end(), call); it != std::sregex_iterator(); ++it) {
        const std::string ns = (*it)[1].str(), fn = (*it)[2].str();
        bool skipped = false;
        for (const std::string& s : skip) skipped = skipped || ns == s;
        if (skipped) continue;
        if (!only.empty() && fn.rfind(only, 0) != 0) continue;
        out.push_back(ns + "::" + fn);
    }
    return out;
}

// As Calls, but "ns::Name(args)" with the arguments as written (spaces collapsed), and the
// hub's old argument expressions and the rows' context fields both normalised to the same words
// (gameplay, menu, cutscene, dir), so before and after compare directly.
std::string Normalise(std::string args) {
    static const std::pair<const char*, const char*> kWords[] = {
        {"kind == CameraKind::Scripted && site != kMenuReturn", "cutscene"},
        {"kind == CameraKind::Scripted && site == kMenuReturn", "menu"},
        {"kind == CameraKind::Player", "gameplay"},
        {"c.cutscene", "cutscene"},
        {"c.gameplay", "gameplay"},
        {"c.menu", "menu"},
        {"reinterpret_cast<uintptr_t>(base)", "base"},
        {"c.base", "base"},
        {"c.dir", "dir"},
        {"c.owner", "owner"},
        {"c.set", "set"},
        {"c.xrActive", "xr::Active()"},
        {"v.Dir()", "dir"},
        {"g_dir", "dir"},
        // The body block (P5): the hub's old arguments and the BodyCtx fields.
        {"jinKnown ? jin : 0", "jin"},
        {"HeroRiding() == 0 && !HeroAirborne()", "onFoot"},
        {"(g_leftOnHilt.load(std::memory_order_relaxed) && g_leftToHilt.load(std::memory_order_relaxed) <= "
         "kBothHandsCm) || g_twoHandShare[0].load(std::memory_order_relaxed) >= 1.0f || "
         "g_twoHandShare[1].load(std::memory_order_relaxed) >= 1.0f",
         "twoHands"},
        {"GetTickCount64()", "tick"},
        {"centre + 12", "eye"},
        {"c.jin", "jin"},
        {"c.ignore", "ignore"},
        {"c.onFoot", "onFoot"},
        {"c.twoHands", "twoHands"},
        {"c.tickMs", "tick"},
        {"c.bodyHero", "bodyHero"},
        {"c.eye", "eye"},
        {"c.gaze", "gaze"},
        // The XR frame (P6): the hub's old arguments and the XrCtx fields.
        {"showVr && !diagnosticView", "projection"},
        {"g_actionsReady && BoolState(g_bAction, g_handPaths[1])", "bDown"},
        {"vignette::Ready()", "canFade"},
        {"c.projection", "projection"},
        {"c.bDown", "bDown"},
        {"c.canFade", "canFade"},
    };
    std::string flat;
    for (char ch : args) {
        const bool blank = ch == ' ' || ch == '\n' || ch == '\r' || ch == '\t';
        if (blank && (flat.empty() || flat.back() == ' ')) continue;
        flat += blank ? ' ' : ch;
    }
    while (!flat.empty() && flat.back() == ' ') flat.pop_back();
    for (const auto& [from, to] : kWords) {
        for (size_t at = flat.find(from); at != std::string::npos; at = flat.find(from, at)) {
            flat.replace(at, std::string(from).size(), to);
            at += std::string(to).size();
        }
    }
    return flat;
}

std::vector<std::string> CallsWithArgs(const std::string& text, const std::vector<std::string>& skip) {
    const std::string code = std::regex_replace(text, std::regex("//[^\n]*"), "");
    std::vector<std::string> out;
    const std::regex call(R"(\b([a-z_][A-Za-z0-9_]*)::([A-Za-z_][A-Za-z0-9_]*)\s*\()");
    for (auto it = std::sregex_iterator(code.begin(), code.end(), call); it != std::sregex_iterator(); ++it) {
        const std::string ns = (*it)[1].str(), fn = (*it)[2].str();
        bool skipped = false;
        for (const std::string& k : skip) skipped = skipped || ns == k;
        if (skipped) continue;
        const size_t open = static_cast<size_t>(it->position(0) + it->length(0));
        size_t close = open;
        for (int depth = 1; close < code.size() && depth > 0; ++close) {
            depth += code[close] == '(' ? 1 : code[close] == ')' ? -1 : 0;
        }
        out.push_back(ns + "::" + fn + "(" + Normalise(code.substr(open, close - open - 1)) + ")");
    }
    return out;
}

// As CallsWithArgs, and also: the hub's own unqualified calls named in `bare` ("Name(args)"),
// and each table call as "feature::Table().Method" (Effective expands it into the rows' calls
// of that method's hook).
std::vector<std::string> Tokens(const std::string& text, const std::vector<std::string>& skip,
                                const std::vector<std::string>& bare = {}) {
    const std::string code = std::regex_replace(text, std::regex("//[^\n]*"), "");
    std::vector<std::string> out;
    const std::regex call(R"(\b(?:([a-z_][A-Za-z0-9_]*)::)?([A-Za-z_][A-Za-z0-9_]*)\s*\()");
    for (auto it = std::sregex_iterator(code.begin(), code.end(), call); it != std::sregex_iterator(); ++it) {
        const std::string ns = (*it)[1].str(), fn = (*it)[2].str();
        if (ns.empty()) {
            bool listed = false;
            for (const std::string& b : bare) listed = listed || fn == b;
            if (!listed) continue;
        }
        bool skipped = false;
        for (const std::string& k : skip) skipped = skipped || ns == k;
        if (skipped) continue;
        const size_t open = static_cast<size_t>(it->position(0) + it->length(0));
        size_t close = open;
        for (int depth = 1; close < code.size() && depth > 0; ++close) {
            depth += code[close] == '(' ? 1 : code[close] == ')' ? -1 : 0;
        }
        const std::string name = ns.empty() ? fn : ns + "::" + fn;
        if (name == "feature::Table") {
            std::smatch m;
            const std::string rest = code.substr(close, 64);
            if (std::regex_search(rest, m, std::regex(R"(^\.([A-Za-z]+)\(([^)]*)\))"))) {
                std::string token = "feature::Table()." + m[1].str();
                // The body's calls name their point (P5): "feature::Table().Body:AfterJin".
                std::smatch p;
                const std::string args = m[2].str();
                if (std::regex_search(args, p, std::regex(R"(BodyPoint::(\w+))"))) token += ":" + p[1].str();
                // And the XR frame's (P6): "feature::Table().Xr:AfterViews".
                if (std::regex_search(args, p, std::regex(R"(XrPoint::(\w+))"))) token += ":" + p[1].str();
                out.push_back(token);
                continue;
            }
        }
        out.push_back(name + "(" + Normalise(code.substr(open, close - open - 1)) + ")");
    }
    return out;
}

void Same(const char* name, const std::vector<std::string>& got, const std::vector<std::string>& want) {
    const bool ok = got == want;
    Check(name, ok);
    if (ok) return;
    std::printf("  %s: got %zu, want %zu\n", name, got.size(), want.size());
    for (size_t i = 0; i < got.size() || i < want.size(); ++i) {
        const char* g = i < got.size() ? got[i].c_str() : "-";
        const char* w = i < want.size() ? want[i].c_str() : "-";
        std::printf("  %c %2zu %-36s %s\n", (i < got.size() && i < want.size() && got[i] == want[i]) ? ' ' : '!',
                    i, g, w);
    }
}

const std::vector<std::string> kSkip = {"std", "safetyhook", "switches", "shipped", "runoverride"};
// Start() keeps the hub's own hooks (safetyhook::create_mid) in its sequence: the table's
// installs must stay at the same points among them.
const std::vector<std::string> kStartSkip = {"std", "switches", "shipped", "runoverride"};

// OnSetPose's body block (P5): from Jin's read to the horse's steer, the hub's own calls named
// here kept in the sequence between the steps.
const char* const kBodyFrom = "const bool jinKnown = ReadJin(";
const char* const kBodyTo = "const uint64_t horseTick";
const std::vector<std::string> kBodyBare = {"DashGround", "ThrowReleasedGadgets", "FollowSteps"};

// The XR thread's frame (HeadTracking.cpp ThreadMain, P6): from the pair's log to the first
// frame's mark, the hub's own calls named here kept in the sequence between the rows' points.
const char* const kXrFrom = "Log(\"xr: showing %s\"";
const char* const kXrTo = "static bool firstFrame = false;";
const std::vector<std::string> kXrBare = {"MakeBlackCover", "RenderTestPattern", "xrEndFrame", "StarveTick"};

void TestXrHub(const std::string& root) {
    const std::string hub = ReadAll(root + "/src/xr/HeadTracking.cpp");
    Check("xr hub: read", hub.size() > 100000);
    const std::string frame = Region(hub, kXrFrom, kXrTo);
    Check("xr hub: frame found", !frame.empty());
    // Since P6: two table calls among the hub's own frame code (TestEffective expands them).
    Same("xr: calls", Tokens(frame, kSkip, kXrBare),
         {"vignette::Ready()", "feature::Table().Xr:AfterViews", "MakeBlackCover()",
          "RenderTestPattern(drawViews, viewCount)", "debugpanellayer::Layer(g_space, head, orientation, &panelQuad)",
          "mainmenuxr::InGameLayers(g_space, inGameLayers, std::min<uint32_t>(g_maxLayers - 1 - panelRoom, 3u))",
          "mainmenuxr::Layers(views, g_space, FloorHeightMetres(), cover ? BlackCoverLayer(&coverQuad) : nullptr, "
          "menuLayers, std::min<uint32_t>(g_maxLayers, mainmenuxr::kMostLayers))",
          "xrEndFrame(g_session, &endInfo)", "StarveTick(loopStart, acquired.why, projection)",
          "feature::Table().Xr:AfterEndFrame"});
    // The frame's snapshot gives the rows what the hub passed them: XrTick's three arguments
    // before the first point, the panel's frame after xrEndFrame and the loop's timing, before
    // the second; the fade asked only when the boot's black is not on, as `!boot.cover &&
    // FullBlack()` did.
    const std::string flat = Normalise(std::regex_replace(frame, std::regex("//[^\n]*"), ""));
    auto at = [&](const std::string& t) { return flat.find(t); };
    const size_t npos = std::string::npos;
    const size_t p1 = at("feature::Table().Xr(xrFrame, feature::XrPoint::AfterViews);"),
                 p2 = at("feature::Table().Xr(xrFrame, feature::XrPoint::AfterEndFrame);"),
                 end = at("xrEndFrame("), starve = at("StarveTick(");
    Check("xr: two points found", p1 != npos && p2 != npos);
    // (Normalised: the hub's old argument expressions read as the fields' words.)
    for (const char* w : {"xrFrame.out = &boot;", "xrFrame.projection = projection;", "xrFrame.bDown = bDown;",
                          "xrFrame.canFade = canFade;"}) {
        Check((std::string("xr: before its point: ") + w).c_str(), at(w) != npos && at(w) < p1);
    }
    for (const char* w : {"xrFrame.rendered = rendered && XR_SUCCEEDED(endResult);",
                          "xrFrame.pair = projection && ShowingPair();",
                          "xrFrame.reprojected = g_reproject;",
                          "xrFrame.displayPeriodNs = static_cast<uint64_t>(frameState.predictedDisplayPeriod);",
                          "xrFrame.eyeWidth = g_swapchainWidth;", "xrFrame.eyeHeight = g_swapchainHeight;"}) {
        Check((std::string("xr: after the end frame, before its point: ") + w).c_str(),
              at(w) != npos && at(w) > end && at(w) > starve && at(w) < p2);
    }
    const std::regex write(R"(\bxrFrame\.\w+ =)");
    Check("xr: the snapshot's ten fields, each written once",
          std::distance(std::sregex_iterator(flat.begin(), flat.end(), write), std::sregex_iterator()) == 10);
    Check("xr: the fade's cover as before", at("const bool fadeCover = !boot.cover && boot.fadeBlack;") != npos &&
                                                at("const bool fadeCover") > p1);
    Check("xr: the boot's answers are the out's", at("feature::XrFrameOut boot;") != npos);
    // The rows: the fade only when the boot's black is off; the panel's frame field for field.
    const std::string fadeRow = ReadAll(root + "/src/xr/Fade.cpp");
    Check("xr: the fade row asks only without the boot's black",
          fadeRow.find("if (!c.out->cover) c.out->fadeBlack = fade::FullBlack();") != npos);
    const std::string bootRow = ReadAll(root + "/src/game/SeamlessBootGame.cpp");
    Check("xr: the boot row hands back its black and HUD",
          bootRow.find("c.out->cover = boot.cover;") != npos && bootRow.find("c.out->hud = boot.hud;") != npos);
    const std::string panelRow = ReadAll(root + "/src/xr/DebugPanelLayer.cpp");
    for (const char* f : {"rendered", "pair", "reprojected", "displayPeriodNs", "eyeWidth", "eyeHeight"}) {
        Check((std::string("xr: the panel row's frame: ") + f).c_str(),
              panelRow.find(std::string("panelFrame.") + f + " = c." + f + ";") != npos);
    }
    // The XR rows are installed before the XR thread starts, in xr::Start.
    const std::string start = Region(hub, "\nvoid Start() {", "\nvoid Stop() {");
    const size_t install = start.find("install.stage = feature::InstallStage::XrThread;");
    const size_t installAll = start.find("feature::Table().InstallAll(install, &refused);");
    Check("xr: rows installed before the XR thread",
          install != npos && installAll != npos && install < installAll &&
              installAll < start.find("g_thread = std::thread(ThreadMain);"));
    // The rest of the XR thread calls the table nowhere else.
    size_t calls = 0;
    for (size_t i = hub.find("feature::Table().Xr("); i != npos; i = hub.find("feature::Table().Xr(", i + 1)) ++calls;
    Check("xr: the table's XR calls are the two points", calls == 2);
}

void TestHub(const std::string& root) {
    const std::string hub = ReadAll(root + "/src/game/CameraProbe.cpp");
    Check("hub: read", hub.size() > 100000);

    // Start(): since P3, no feature's Install of its own: five table calls, one at each point of
    // the hub's own hooks where installs were (TestEffective expands them).
    std::vector<std::string> stages;
    for (const std::string& t : Tokens(Region(hub, "\nvoid Start(const std::wstring& moduleDir) {", "\nvoid Stop() {"),
                                       kStartSkip, {"CountPath", "InstallTable"})) {
        if (t.rfind("InstallTable(", 0) == 0) stages.push_back(t);
    }
    Same("start: table installs", stages,
         {"InstallTable(base, feature::InstallStage::BeforeHooks)",
          "InstallTable(base, feature::InstallStage::AfterArrowCounts)",
          "InstallTable(base, feature::InstallStage::AfterGadgetCounts)",
          "InstallTable(base, feature::InstallStage::AfterBlendHook)",
          "InstallTable(base, feature::InstallStage::AfterSwordTimer)"});
    Same("start: no install of the hub's own",
         Calls(Region(hub, "\nvoid Start(const std::wstring& moduleDir) {", "\nvoid Stop() {"), "Install", kSkip), {});

    // Stop(): since P3, the table removes everything (the reverse of its installs).
    Same("stop: removes",
         Tokens(Region(hub, "\nvoid Stop() {", "\nbool TopUpGadget("), kSkip),
         {"autocal::Stop()", "feature::Table().RemoveAll"});

    // The control thread's switch block: since P2, one table call (its rows: TestEffective).
    Same("control: switch reads",
         Calls(Region(hub, "lastCalls = calls;", "cutscene_arms.txt"), "", kSkip), {"feature::Table"});

    // OnSetPose: each image of the main view: since P2, one table call (TestEffective).
    Same("image: per-image calls",
         Calls(Region(hub, "return;  // shadow, reflection and tool views stay untouched", "g_lastView.store(view"),
               "", kSkip),
         {"feature::Table"});
    // The image's snapshot gives the rows the three answers the hub passed before.
    const std::string image = Region(hub, "feature::ImageCtx image;", "feature::Table().Image(image);");
    Check("image: view", image.find("image.view = kind == CameraKind::Player ? feature::View::Player\r\n"
                                    "                     : site == kMenuReturn      ? feature::View::Menu\r\n"
                                    "                                                : feature::View::Scripted;") !=
                                 std::string::npos ||
                             image.find("image.view = kind == CameraKind::Player ? feature::View::Player\n"
                                        "                     : site == kMenuReturn      ? feature::View::Menu\n"
                                        "                                                : feature::View::Scripted;") !=
                                 std::string::npos);
    Check("image: gameplay", image.find("image.gameplay = image.view == feature::View::Player;") != std::string::npos);
    Check("image: menu", image.find("image.menu = image.view == feature::View::Menu;") != std::string::npos);
    Check("image: cutscene", image.find("image.cutscene = image.view == feature::View::Scripted;") != std::string::npos);
    // The table is installed before the SetPose hook goes in, so its rows run from the first image
    // (the calls they carry did), and before the control thread starts.
    const std::string start = Region(hub, "\nvoid Start(const std::wstring& moduleDir) {", "\nvoid Stop() {");
    const size_t install = start.find("InstallTable(base, feature::InstallStage::BeforeHooks);");
    Check("start: table installed before the SetPose hook",
          install != std::string::npos && install < start.find("create_mid(base + kSetPose, &OnSetPose)"));
    Check("start: table installed before the control thread",
          install != std::string::npos && install < start.find("std::thread(ControlThread)"));

    // OnSteadyBlend: since P4, two table calls around the hub's own (TestEffective).
    Same("blend: calls",
         Tokens(Region(hub, "\nvoid OnSteadyBlend(SafetyHookContext& ctx) {", "const bool inEyes"), kSkip,
                {"SteadyDiagnose", "FoliageBlend"}),
         {"steady::LooksLikeSet(set)", "xr::Active()", "feature::Table().BlendFirst",
          "SteadyDiagnose(owner, set, cutscene)", "FoliageBlend(set)", "feature::Table().Blend"});
    // The blend's snapshot gives the rows what the hub passed them before.
    const std::string blend = Region(hub, "feature::BlendCtx blend;", "feature::Table().BlendFirst(blend);");
    Check("blend: owner", blend.find("blend.owner = owner;") != std::string::npos);
    Check("blend: set", blend.find("blend.set = set;") != std::string::npos);
    Check("blend: cutscene", blend.find("blend.cutscene = cutscene;") != std::string::npos);
    Check("blend: xr", blend.find("blend.xrActive = xr::Active();") != std::string::npos);

    // OnSetPose's body block: since P5, four table calls among the hub's own body code
    // (TestEffective expands them).
    const std::string bodyText = Region(hub, kBodyFrom, kBodyTo);
    Same("body: calls", Tokens(bodyText, kSkip, kBodyBare),
         {"feature::Table().Body:AfterJin", "DashGround(jinKnown ? ignore : 0)", "feature::Table().Body:AfterDash",
          "ThrowReleasedGadgets(jin)", "feature::Table().Body:AfterGadgets",
          "FollowSteps(bodyHero, lean, centre, head, facing - origin.yaw, now, roomSeen)",
          "nativespine::GazeHeading(centre)", "feature::Table().Body:AfterGaze"});
    // The body's snapshot gives the rows what the hub passed them, each value set before the
    // point that first uses it, and read where the hub read it before: onFoot just before the
    // first point, twoHands after DashGround, the tick after ThrowReleasedGadgets, the eye and
    // gaze after the gaze heading.
    const std::string flat = Normalise(std::regex_replace(bodyText, std::regex("//[^\n]*"), ""));
    auto at = [&](const std::string& t) { return flat.find(t); };
    const size_t jinRead = at("body.jin = jin;"), ignoreRead = at("body.ignore = ignore;"),
                 heroRead = at("body.bodyHero = bodyHero;"), footRead = at("body.onFoot = onFoot;"),
                 handsRead = at("body.twoHands = twoHands;"), tickRead = at("body.tickMs = tick;"),
                 eyeRead = at("body.eye = eye;"), gazeRead = at("body.gaze = gaze;");
    const size_t p1 = at("feature::Table().Body(body, feature::BodyPoint::AfterJin);"),
                 dash = at("DashGround("),
                 p2 = at("feature::Table().Body(body, feature::BodyPoint::AfterDash);"),
                 gadgets = at("ThrowReleasedGadgets("),
                 p3 = at("feature::Table().Body(body, feature::BodyPoint::AfterGadgets);"),
                 gazeHeading = at("nativespine::GazeHeading(centre)"),
                 p4 = at("feature::Table().Body(body, feature::BodyPoint::AfterGaze);");
    const size_t npos = std::string::npos;
    Check("body: four points found", p1 != npos && p2 != npos && p3 != npos && p4 != npos);
    Check("body: jin, ignore, bodyHero before the first point",
          jinRead < p1 && ignoreRead < p1 && heroRead < p1);
    Check("body: onFoot just before the first point", footRead < p1 && footRead > heroRead);
    Check("body: twoHands after DashGround, before its point", dash < handsRead && handsRead < p2);
    Check("body: the tick after ThrowReleasedGadgets, before its point", gadgets < tickRead && tickRead < p3);
    Check("body: eye and gaze after the gaze heading, before their point",
          gazeHeading < eyeRead && gazeHeading < gazeRead && eyeRead < p4 && gazeRead < p4);
    const std::regex write(R"(\bbody\.\w+ =)");
    Check("body: the snapshot's eight fields, each written once",
          std::distance(std::sregex_iterator(flat.begin(), flat.end(), write), std::sregex_iterator()) == 8);
}

// The table's rows, in order (src/feature/Features.cpp: its r.Add(&...) lines).
std::vector<std::string> Rows(const std::string& root) {
    const std::string table = ReadAll(root + "/src/feature/Features.cpp");
    std::vector<std::string> rows;
    const std::regex add(R"(\br\.Add\(\s*&([A-Za-z0-9_:]+))");
    for (auto it = std::sregex_iterator(table.begin(), table.end(), add); it != std::sregex_iterator(); ++it) {
        rows.push_back((*it)[1].str());
    }
    return rows;
}

// Start()'s points, in order (src/feature/Feature.h InstallStage); a row's is in its r.Add line
// (`.stage = X`, X an InstallStage or one of Build's `constexpr InstallStage k... =` names for
// one), BeforeHooks when it names none.
const std::vector<std::string> kStages = {"BeforeHooks", "AfterArrowCounts", "AfterGadgetCounts", "AfterBlendHook",
                                          "AfterSwordTimer", "XrThread"};

std::vector<std::pair<std::string, std::string>> RowStages(const std::string& root) {
    const std::string table = ReadAll(root + "/src/feature/Features.cpp");
    std::vector<std::pair<std::string, std::string>> aliases;
    const std::regex alias(R"(constexpr InstallStage (\w+) = InstallStage::(\w+);)");
    for (auto it = std::sregex_iterator(table.begin(), table.end(), alias); it != std::sregex_iterator(); ++it) {
        aliases.emplace_back((*it)[1].str(), (*it)[2].str());
    }
    std::vector<std::pair<std::string, std::string>> rows;
    const std::regex add(R"(\br\.Add\(\s*&([A-Za-z0-9_:]+)\(\)([^;]*);)");
    for (auto it = std::sregex_iterator(table.begin(), table.end(), add); it != std::sregex_iterator(); ++it) {
        std::smatch m;
        const std::string rest = (*it)[2].str();
        std::string stage = "BeforeHooks";
        if (std::regex_search(rest, m, std::regex(R"(\.stage = (?:InstallStage::)?(\w+))"))) {
            stage = m[1].str();
            for (const auto& [k, v] : aliases) {
                if (stage == k) stage = v;
            }
        }
        rows.emplace_back((*it)[1].str(), stage);
    }
    return rows;
}

// The rows in the order Registry::InstallAll installs them over Start()'s five calls: by
// stage, then table order.
std::vector<std::string> InstallOrder(const std::string& root) {
    const auto rows = RowStages(root);
    std::vector<std::string> out;
    for (const std::string& stage : kStages) {
        for (const auto& [row, s] : rows) {
            if (s == stage) out.push_back(row);
        }
    }
    return out;
}

// OnSetPose's body points, in order (src/feature/Feature.h BodyPoint); a row's is in its r.Add
// line (`.body = X`, X a BodyPoint or one of Build's `constexpr BodyPoint k... =` names for one),
// AfterJin when it names none (only rows with an OnBody run there).
const std::vector<std::string> kBodyPoints = {"AfterJin", "AfterDash", "AfterGadgets", "AfterGaze"};

std::vector<std::pair<std::string, std::string>> RowBodies(const std::string& root) {
    const std::string table = ReadAll(root + "/src/feature/Features.cpp");
    std::vector<std::pair<std::string, std::string>> aliases;
    const std::regex alias(R"(constexpr BodyPoint (\w+) = BodyPoint::(\w+);)");
    for (auto it = std::sregex_iterator(table.begin(), table.end(), alias); it != std::sregex_iterator(); ++it) {
        aliases.emplace_back((*it)[1].str(), (*it)[2].str());
    }
    std::vector<std::pair<std::string, std::string>> rows;
    const std::regex add(R"(\br\.Add\(\s*&([A-Za-z0-9_:]+)\(\)([^;]*);)");
    for (auto it = std::sregex_iterator(table.begin(), table.end(), add); it != std::sregex_iterator(); ++it) {
        std::smatch m;
        const std::string rest = (*it)[2].str();
        std::string point = "AfterJin";
        if (std::regex_search(rest, m, std::regex(R"(\.body = (?:BodyPoint::)?(\w+))"))) {
            point = m[1].str();
            for (const auto& [k, v] : aliases) {
                if (point == k) point = v;
            }
        }
        rows.emplace_back((*it)[1].str(), point);
    }
    return rows;
}

// The XR frame's points, in order (src/feature/Feature.h XrPoint); a row's is in its r.Add line
// (`.xr = X`, X an XrPoint or one of Build's `constexpr XrPoint k... =` names for one),
// AfterViews when it names none (only rows with an OnXr run there).
const std::vector<std::string> kXrPoints = {"AfterViews", "AfterEndFrame"};

std::vector<std::pair<std::string, std::string>> RowXrs(const std::string& root) {
    const std::string table = ReadAll(root + "/src/feature/Features.cpp");
    std::vector<std::pair<std::string, std::string>> aliases;
    const std::regex alias(R"(constexpr XrPoint (\w+) = XrPoint::(\w+);)");
    for (auto it = std::sregex_iterator(table.begin(), table.end(), alias); it != std::sregex_iterator(); ++it) {
        aliases.emplace_back((*it)[1].str(), (*it)[2].str());
    }
    std::vector<std::pair<std::string, std::string>> rows;
    const std::regex add(R"(\br\.Add\(\s*&([A-Za-z0-9_:]+)\(\)([^;]*);)");
    for (auto it = std::sregex_iterator(table.begin(), table.end(), add); it != std::sregex_iterator(); ++it) {
        std::smatch m;
        const std::string rest = (*it)[2].str();
        std::string point = "AfterViews";
        if (std::regex_search(rest, m, std::regex(R"(\.xr = (?:XrPoint::)?(\w+))"))) {
            point = m[1].str();
            for (const auto& [k, v] : aliases) {
                if (point == k) point = v;
            }
        }
        rows.emplace_back((*it)[1].str(), point);
    }
    return rows;
}

const std::vector<std::string> kRows = {
    "taskgate::TableRow", "cutsceneskip::TableRow", "skipseek::TableRow", "skipprobe::TableRow",
    "mainmenu::TableRow", "occupation::TableRow", "fortress::TableRow", "overrun::TableRow",
    "territory::TableRow", "battlefield::TableRow", "worldlook::TableRow", "mushin::LayersRow", "movesolve::TableRow",
    "mushinloco::TableRow", "mushin::StormRow", "sunshine::TableRow", "mushin::TableRow",
    "syncstereo::TableRow", "upscale::TableRow", "legendsworld::TableRow", "smokeatpoint::TableRow",
    "chihomura::TableRow", "grasstouch::TableRow", "fightblur::TableRow",
    "challenge::TableRow", "infiniteresolve::TableRow", "noglints::TableRow", "groundray::TableRow",
    "roommove::TableRow", "hitlog::SampleRow", "arbiter::TableRow", "realhit::TableRow", "damagepower::TableRow", "hitskill::TableRow", "gear::TableRow",
    "equipment::TableRow", "dismember::TableRow", "gash::WipeRow", "deathprobe::TableRow", "handinteract::TableRow",
    "ragdoll::TableRow", "enemyweapons::TableRow", "foreignweapon::TableRow", "blood::TableRow",
    "gash::TableRow", "headwear::TableRow", "enemydodge::TableRow", "enemydefend::TableRow",
    "enemyreaction::TableRow", "blockhit::TableRow", "arrows::TableRow", "fakeattack::TableRow",
    "hitlog::TableRow", "standoff::TableRow", "attackers::TableRow", "enemies::TableRow", "legends::TableRow",
    "ghostclones::TableRow", "jutsu::TableRow", "sneak::TableRow", "systemicdump::TableRow",
    "jinbuffs::TableRow", "storyprobe::TableRow", "storystamp::TableRow", "tutorials::TableRow",
    "placejin::TableRow", "gamesound::TableRow", "combatfxprobe::TableRow",
    "seamless::XrRow", "fade::TableRow", "xr::debugpanellayer::TableRow"};

void TestTable(const std::string& root) {
    const std::vector<std::string> rows = Rows(root);
    Check("table: read", !rows.empty());
    Same("table: rows", rows, kRows);
    // Every stage a row names is one of Feature.h's, in Feature.h's order.
    const std::string feature = ReadAll(root + "/src/feature/Feature.h");
    size_t at = feature.find("enum class InstallStage");
    for (const std::string& s : kStages) {
        const size_t next = feature.find(" " + s + ",", at == std::string::npos ? 0 : at);
        Check(("stage: " + s + " in Feature.h, in order").c_str(), at != std::string::npos && next != std::string::npos);
        at = next;
    }
    for (const auto& [row, s] : RowStages(root)) {
        bool known = false;
        for (const std::string& k : kStages) known = known || s == k;
        Check(("stage of " + row).c_str(), known);
    }
    // Every body point a row names is one of Feature.h's, in Feature.h's order (P5).
    at = feature.find("enum class BodyPoint");
    for (const std::string& s : kBodyPoints) {
        const size_t next = feature.find(" " + s + ",", at == std::string::npos ? 0 : at);
        Check(("body point: " + s + " in Feature.h, in order").c_str(), at != std::string::npos && next != std::string::npos);
        at = next;
    }
    for (const auto& [row, s] : RowBodies(root)) {
        bool known = false;
        for (const std::string& k : kBodyPoints) known = known || s == k;
        Check(("body point of " + row).c_str(), known);
    }
    // Every XR point a row names is one of Feature.h's, in Feature.h's order (P6).
    at = feature.find("enum class XrPoint");
    for (const std::string& s : kXrPoints) {
        const size_t next = feature.find(" " + s + ",", at == std::string::npos ? 0 : at);
        Check(("xr point: " + s + " in Feature.h, in order").c_str(), at != std::string::npos && next != std::string::npos);
        at = next;
    }
    for (const auto& [row, s] : RowXrs(root)) {
        bool known = false;
        for (const std::string& k : kXrPoints) known = known || s == k;
        Check(("xr point of " + row).c_str(), known);
    }
}

// Each row's class: the file it lives in (its feature's FooGame.cpp), by the row's accessor.
std::string RowFile(const std::string& row) {
    static const std::pair<const char*, const char*> kFiles[] = {
        {"taskgate::TableRow", "game/TaskGraphGateGame"},
        {"cutsceneskip::TableRow", "game/CutsceneSkipGame"},
        {"skipseek::TableRow", "game/SkipSeekProbe"},
        {"skipprobe::TableRow", "game/SkipProbeGame"},
        {"mainmenu::TableRow", "game/MainMenuGame"},
        {"occupation::TableRow", "game/OccupationGame"},
        {"fortress::TableRow", "game/FortressGame"},
        {"overrun::TableRow", "game/OverrunGame"},
        {"territory::TableRow", "game/TerritoryGame"},
        {"battlefield::TableRow", "game/BattlefieldDeadGame"},
        {"worldlook::TableRow", "game/WorldLookGame"},
        {"mushin::LayersRow", "game/MushinLayers"},
        {"movesolve::TableRow", "game/MoveSolveGame"},
        {"mushinloco::TableRow", "game/MushinLocoGame"},
        {"mushin::StormRow", "game/MushinStormGame"},
        {"sunshine::TableRow", "game/SunshineGame"},
        {"mushin::TableRow", "game/Mushin"},
        {"syncstereo::TableRow", "game/SyncStereoGame"},
        {"upscale::TableRow", "render/UpscaleGame"},
        {"legendsworld::TableRow", "game/LegendsWorldGame"},
        {"smokeatpoint::TableRow", "game/SmokeAtPointGame"},
        {"chihomura::TableRow", "game/ChiHomuraGame"},
        {"grasstouch::TableRow", "game/GrassTouchGame"},
        {"legends::TableRow", "game/LegendsEnemiesGame"},
        {"fightblur::TableRow", "game/FightBlurGame"},
        {"challenge::TableRow", "game/ChallengeGame"},
        {"infiniteresolve::TableRow", "game/InfiniteResolveGame"},
        {"noglints::TableRow", "game/NoGlintsGame"},
        {"groundray::TableRow", "game/GroundRay"},
        {"roommove::TableRow", "game/RoomMove"},
        {"hitlog::SampleRow", "game/HitLog#SampleRowFeature"},
        {"arbiter::TableRow", "game/CombatArbiter"},
        {"realhit::TableRow", "game/RealHit"},
        {"damagepower::TableRow", "game/DamagePowerGame"},
        {"hitskill::TableRow", "game/HitsToKillGame"},
        {"gear::TableRow", "game/GearGame"},
        {"equipment::TableRow", "game/EquipmentGame"},
        {"dismember::TableRow", "game/DismemberGame"},
        {"deathprobe::TableRow", "game/DeathProbeGame"},
        {"handinteract::TableRow", "game/HandInteractGame"},
        {"ragdoll::TableRow", "game/RagdollGame"},
        {"enemyweapons::TableRow", "game/EnemyWeaponProbeGame"},
        {"foreignweapon::TableRow", "game/ForeignWeaponGame"},
        {"blood::TableRow", "game/BloodGame"},
        {"gash::TableRow", "game/GashGame#TableRowFeature"},
        {"gash::WipeRow", "game/GashGame#WipeRowFeature"},
        {"headwear::TableRow", "game/HeadwearGame"},
        {"enemydodge::TableRow", "game/EnemyDodge"},
        {"enemydefend::TableRow", "game/EnemyDefend"},
        {"enemyreaction::TableRow", "game/EnemyReactionGame"},
        {"blockhit::TableRow", "game/BlockHit"},
        {"arrows::TableRow", "game/ArrowDeflect"},
        {"fakeattack::TableRow", "game/FakeAttack"},
        {"hitlog::TableRow", "game/HitLog#TableRowFeature"},
        {"standoff::TableRow", "game/StandoffProbe"},
        {"attackers::TableRow", "game/MoreAttackers"},
        {"enemies::TableRow", "game/MoreEnemies"},
        {"ghostclones::TableRow", "game/GhostClones"},
        {"jutsu::TableRow", "game/JutsuGame"},
        {"sneak::TableRow", "game/SneakNotice"},
        {"systemicdump::TableRow", "game/SystemicDumpGame"},
        {"jinbuffs::TableRow", "game/JinBuffsGame"},
        {"storyprobe::TableRow", "game/StoryProbeGame"},
        {"storystamp::TableRow", "game/StoryStampGame"},
        {"tutorials::TableRow", "game/TutorialsGame"},
        {"placejin::TableRow", "game/PlaceJinGame"},
        {"gamesound::TableRow", "game/GameSound"},
        {"combatfxprobe::TableRow", "game/CombatFxProbeGame"},
        {"seamless::XrRow", "game/SeamlessBootGame"},
        {"fade::TableRow", "xr/Fade"},
        {"xr::debugpanellayer::TableRow", "xr/DebugPanelLayer"},
    };
    for (const auto& [n, f] : kFiles) {
        if (row != n) continue;
        // "file#Class": a file with more than one row's class (P5), and the row's own.
        const std::string entry = f;
        const size_t hash = entry.find('#');
        if (hash == std::string::npos) return "/src/" + entry + ".cpp";
        return "/src/" + entry.substr(0, hash) + ".cpp#" + entry.substr(hash + 1);
    }
    return {};
}

// The calls one row's hook makes: the body of `hook` in the row's class (empty: no such hook).
std::vector<std::string> RowCalls(const std::string& root, const std::string& row, const std::string& hook) {
    const std::string entry = RowFile(row);
    Check(("row: file of " + row).c_str(), !entry.empty());
    const size_t hash = entry.find('#');
    const std::string file = entry.substr(0, hash);
    const std::string text = ReadAll(root + file);
    // The row's class: the file's only one, or the one named after '#'.
    const std::string named = hash == std::string::npos
                                  ? std::string()
                                  : "class " + entry.substr(hash + 1) + " final : public feature::Feature {";
    const size_t cls = named.empty() ? text.find(": public feature::Feature {") : text.find(named);
    Check(("row: class in " + entry).c_str(), cls != std::string::npos);
    if (cls == std::string::npos) return {};
    if (named.empty()) {
        Check(("row: one class in " + file).c_str(),
              text.find(": public feature::Feature {", cls + 1) == std::string::npos);
    }
    const size_t end = text.find("\n};", cls);
    const std::string body = text.substr(cls, end - cls);
    size_t at = body.find("void " + hook + "(");
    if (at == std::string::npos) at = body.find("bool " + hook + "(");
    if (at == std::string::npos) return {};
    const size_t open = body.find('{', at);
    const size_t close = body.find("\n    }", open);
    return CallsWithArgs(body.substr(open, close - open), kSkip);
}

// The hub's calls with each table call expanded into its rows' calls: a hook in table order,
// Start()'s InstallTable(base, stage) as that stage's rows' Install in table order, and
// RemoveAll as every row's Remove in the reverse of the install order.
std::vector<std::string> Effective(const std::string& root, const std::vector<std::string>& hubCalls,
                                   const std::string& hook) {
    static const std::pair<const char*, const char*> kHooks[] = {
        {"feature::Table().ReadSwitches", "ReadSwitch"}, {"feature::Table().Image", "OnImage"},
        {"feature::Table().BlendFirst", "OnBlendFirst"}, {"feature::Table().Blend", "OnBlend"},
    };
    std::vector<std::string> out;
    for (const std::string& c : hubCalls) {
        if (c.rfind("InstallTable(", 0) == 0) {
            const std::string stage = c.substr(c.rfind("::") + 2, c.size() - c.rfind("::") - 3);
            for (const auto& [row, s] : RowStages(root)) {
                if (s != stage) continue;
                for (const std::string& r : RowCalls(root, row, "Install")) out.push_back(r);
            }
            continue;
        }
        if (c == "feature::Table().RemoveAll") {
            const std::vector<std::string> order = InstallOrder(root);
            for (auto it = order.rbegin(); it != order.rend(); ++it) {
                for (const std::string& r : RowCalls(root, *it, "Remove")) out.push_back(r);
            }
            continue;
        }
        if (c.rfind("feature::Table().Xr:", 0) == 0) {
            const std::string point = c.substr(std::string("feature::Table().Xr:").size());
            for (const auto& [row, p] : RowXrs(root)) {
                if (p != point) continue;
                for (const std::string& r : RowCalls(root, row, "OnXr")) out.push_back(r);
            }
            continue;
        }
        if (c.rfind("feature::Table().Body:", 0) == 0) {
            const std::string point = c.substr(std::string("feature::Table().Body:").size());
            for (const auto& [row, p] : RowBodies(root)) {
                if (p != point) continue;
                for (const std::string& r : RowCalls(root, row, "OnBody")) out.push_back(r);
            }
            continue;
        }
        if (c.rfind("feature::Table(", 0) != 0) {
            out.push_back(c);
            continue;
        }
        std::string runs = hook;
        for (const auto& [method, h] : kHooks) {
            if (c == method) runs = h;
        }
        for (const std::string& row : Rows(root)) {
            for (const std::string& r : RowCalls(root, row, runs)) out.push_back(r);
        }
    }
    return out;
}

// Start() before P3: every namespaced call (the hub's own hooks with their sites, the features'
// installs with their arguments) and CountPath, in order, read from the pre-P3 hub.
const std::vector<std::string> kStartBefore = {
    "safetyhook::create_mid(base + kSetPose, &OnSetPose)",
    "safetyhook::create_mid(base + kSetFov, &OnSetFov)",
    "safetyhook::create_mid(base + kRebuildProjection, &OnRebuildProjection)",
    "safetyhook::create_mid(base + kModelPoseDone, &OnModelPoseDone)",
    "safetyhook::create_mid(base + kArrowTurn, &OnArrowTurn)",
    "safetyhook::create_mid(base + kArrowLaunch, &OnArrowLaunch)",
    "xr::SetBowLaunchWatched(static_cast<bool>(g_arrowLaunchHook))",
    "safetyhook::create_mid(base + kAmmoLaunch, &OnAmmoLaunch)",
    "safetyhook::create_mid(base + infinitearrows::kCountHook, &OnArrowCount)",
    "safetyhook::create_mid(base + infinitearrows::kSpilledHook, &OnArrowSpilled)",
    "infiniteresolve::Install(base)",
    "noglints::Install(base)",
    "CountPath()",
    "smokeatpoint::Install(base)",
    "chihomura::Install(base)",
    "grasstouch::Install(base)",
    "legends::Install(base)",
    "safetyhook::create_mid(base + grass::kTileOffset, &OnGrassTiles)",
    "safetyhook::create_mid(base + grass::kDrawOffset, &OnGrassDraw)",
    "safetyhook::create_mid(base + steady::kBlendDoneOffset, &OnSteadyBlend)",
    "mushin::InstallLayers(base)",
    "movesolve::Install(base)",
    "mushinloco::Install(base)",
    "mushin::InstallStorm(base)",
    "sunshine::Install(base)",
    "syncstereo::Install(base, dir)",
    "upscale::Install(base, dir)",
    "safetyhook::create_mid(base + viewnear::kSetNearOffset, &OnSetNear)",
    "safetyhook::create_mid(base + nativedraw::kTimerOffset, &OnSwordTimer)",
    "groundray::Install(base)",
    "roommove::Install(base)",
    "realhit::Install(base)",
    "damagepower::Install(base)",
    "hitskill::Install(base)",
    "gear::Install(base)",
    "equipment::Install(base, dir)",
    "dismember::Install(base)",
    "deathprobe::Install(base, dir)",
    "handinteract::Install(base)",
    "ragdoll::Install(base)",
    "enemyweapons::Install(base)",
    "foreignweapon::Install(base)",
    "blood::Install(base)",
    "gash::Install(base)",
    "headwear::Install(base)",
    "enemydodge::Install(base)",
    "enemydefend::Install(base)",
    "enemyreaction::Install(base)",
    "blockhit::Install(base)",
    "arrows::Install(base)",
    "fakeattack::Install(base, switches::SwitchOn(dir, L\"fake_attack.txt\") || switches::SwitchOn(dir, L\"plan_probe.txt\") || switches::SwitchOn(dir, L\"fake_guard.txt\"))",
    "hitlog::Install(base)",
    "standoff::Install(base, switches::SwitchOn(dir, L\"standoff_probe.txt\"))",
    "attackers::Install(base)",
    "enemies::Install(base)",
    "ghostclones::Install(base)",
    "jutsu::Install(base)",
    "sneak::InstallNotice(base)",
    "safetyhook::create_mid(base + kBuilderEntry, &OnBuilderEntry)",
    "safetyhook::create_mid(base + kBuilderReturn, &OnBuilderReturn)",
    "safetyhook::create_mid(base + 0xAB412E, &OnRenderCamera)",
    "autocal::Start(moduleDir)",
};

// Stop() before P3: the hand list, in order (then the table's RemoveAll, whose rows then had no
// Remove).
const std::vector<std::string> kStopBefore = {
    "autocal::Stop()",
    "groundray::Remove()",
    "roommove::Remove()",
    "realhit::Remove()",
    "deathprobe::Remove()",
    "handinteract::Remove()",
    "ragdoll::Remove()",
    "foreignweapon::Remove()",
    "enemyweapons::Remove()",
    "enemydodge::Remove()",
    "enemydefend::Remove()",
    "enemyreaction::Remove()",
    "blockhit::Remove()",
    "hitlog::Remove()",
    "chihomura::Remove()",
    "grasstouch::Remove()",
    "legends::Remove()",
    "fakeattack::Remove()",
    "standoff::Remove()",
    "attackers::Remove()",
    "enemies::Remove()",
    "sneak::RemoveNotice()",
    "infiniteresolve::Remove()",
    "noglints::Remove()",
    "jinbuffs::Remove()",
    "systemicdump::Remove()",
    "combatfxprobe::Remove()",
};

// Stop() since P3: the reverse of the install order (by stage, then table order). The same 26
// removals; their order changed from the old list, which was roughly the install order itself.
// Why that is safe, pair by pair: docs/FEATURE-BASE.md "As built (P3)".
const std::vector<std::string> kStopAfter = {
    "autocal::Stop()",
    "sneak::RemoveNotice()",
    "enemies::Remove()",
    "attackers::Remove()",
    "standoff::Remove()",
    "hitlog::Remove()",
    "fakeattack::Remove()",
    "blockhit::Remove()",
    "enemyreaction::Remove()",
    "enemydefend::Remove()",
    "enemydodge::Remove()",
    "foreignweapon::Remove()",
    "enemyweapons::Remove()",
    "ragdoll::Remove()",
    "handinteract::Remove()",
    "deathprobe::Remove()",
    "realhit::Remove()",
    "roommove::Remove()",
    "groundray::Remove()",
    "legends::Remove()",
    "grasstouch::Remove()",
    "chihomura::Remove()",
    "noglints::Remove()",
    "infiniteresolve::Remove()",
    "combatfxprobe::Remove()",
    "jinbuffs::Remove()",
    "systemicdump::Remove()",
};

// OnSetPose's body block before P5: the hub's sequence, from Jin's read to the horse's steer, the
// hub's own body code (DashGround, ThrowReleasedGadgets, FollowSteps, the gaze heading) included.
const std::vector<std::string> kBodyBefore = {
    "seamless::GameTick(jin, onFoot)",
    "DashGround(jinKnown ? ignore : 0)",
    "hitlog::Sample(jin)",
    "hitlog::WatchTags()",
    "hitlog::AimScan(jin)",
    "arbiter::Update()",
    "realhit::Update(jin, ignore, twoHands)",
    "ThrowReleasedGadgets(jin)",
    "dismember::Step(tick)",
    "gash::Step()",
    "deathprobe::Step(jin)",
    "ragdoll::Step(jin, ignore)",
    "enemyweapons::Step(jin)",
    "foreignweapon::Step(jin)",
    "blockhit::LogSparks()",
    "FollowSteps(bodyHero, lean, centre, head, facing - origin.yaw, now, roomSeen)",
    "nativespine::GazeHeading(centre)",
    "enemies::HordeTick(eye, gaze, bodyHero)",
    "legends::Tick(jin, bodyHero)",
};

// The XR thread's frame before P6: the hub's sequence, from the pair's log to the first frame's
// mark, the hub's own frame code included (`vignette::` is the hub's read, checked in TestXrHub).
const std::vector<std::string> kXrBefore = {
    "seamless::XrTick(projection, bDown, canFade)",
    "fade::FullBlack()",
    "MakeBlackCover()",
    "RenderTestPattern(drawViews, viewCount)",
    "debugpanellayer::Layer(g_space, head, orientation, &panelQuad)",
    "mainmenuxr::InGameLayers(g_space, inGameLayers, std::min<uint32_t>(g_maxLayers - 1 - panelRoom, 3u))",
    "mainmenuxr::Layers(views, g_space, FloorHeightMetres(), cover ? BlackCoverLayer(&coverQuad) : nullptr, "
    "menuLayers, std::min<uint32_t>(g_maxLayers, mainmenuxr::kMostLayers))",
    "xrEndFrame(g_session, &endInfo)",
    "StarveTick(loopStart, acquired.why, projection)",
    "debugpanellayer::Update(panelFrame)",
};

void TestEffective(const std::string& root) {
    const std::string hub = ReadAll(root + "/src/game/CameraProbe.cpp");

    // The XR frame: before P6, the hub's own lines (XrTick's arguments as the hub wrote them,
    // normalised to the XrCtx fields' words); after, the two points expanded into their rows'
    // OnXr calls.
    std::vector<std::string> xrSkip = kSkip;
    xrSkip.push_back("vignette");
    Same("effective: xr frame calls",
         Effective(root, Tokens(Region(ReadAll(root + "/src/xr/HeadTracking.cpp"), kXrFrom, kXrTo), xrSkip, kXrBare),
                   "OnXr"),
         kXrBefore);

    // The body block: before P5, the hub's own lines (arguments as the hub wrote them,
    // normalised: `jinKnown ? jin : 0` as jin, the riding test as onFoot, the hands' test as
    // twoHands, GetTickCount64() as tick, `centre + 12` as eye); after, the four points expanded
    // into their rows' OnBody calls with the BodyCtx fields under the same words.
    Same("effective: body calls",
         Effective(root, Tokens(Region(hub, kBodyFrom, kBodyTo), kSkip, kBodyBare), "OnBody"), kBodyBefore);

    // The control thread: before P2, the hub's own lines (arguments as the hub wrote them,
    // normalised); the table's one row then (taskgraphgate) had no switch.
    Same("effective: switch reads",
         Effective(root, CallsWithArgs(Region(hub, "lastCalls = calls;", "cutscene_arms.txt"), kSkip), "ReadSwitch"),
         {"cutsceneskip::ReadSettings(dir)", "skipseek::ReadSwitch(dir)", "skipprobe::ReadSwitch(dir)",
          "seamless::ReadSwitch(dir)", "mainmenu::ReadSwitch(dir)", "occupation::ReadSwitch(dir)",
          "fortress::ReadSwitch(dir)", "overrun::ReadSwitch(dir)", "territory::ReadSwitch(dir)", "gear::ReadSwitch(dir)",
          "systemicdump::ReadSwitch(dir)", "jinbuffs::ReadSwitch(dir)", "storyprobe::ReadSwitch(dir)",
          "storystamp::ReadSwitch(dir)", "tutorials::ReadSwitch(dir)", "placejin::ReadSwitch(dir)",
          "combatfxprobe::ReadSwitch(dir)"});

    // Each image: before P2, the hub's own lines, with `kind == CameraKind::Player` as gameplay,
    // `Scripted && site == kMenuReturn` as menu and `Scripted && site != kMenuReturn` as
    // cutscene; the table's one row then had no image hook.
    Same("effective: per-image calls",
         Effective(root,
                   CallsWithArgs(Region(hub, "return;  // shadow, reflection and tool views stay untouched",
                                        "g_lastView.store(view"),
                                 kSkip),
                   "OnImage"),
         {"cutsceneskip::NoteImage(cutscene, gameplay, menu)", "mainmenu::NoteImage(gameplay, menu)",
          "seamless::NoteImage(gameplay, cutscene, menu)", "occupation::NoteImage(gameplay, menu)",
          "fortress::NoteImage(gameplay, menu)", "overrun::NoteImage(gameplay, menu)",
          "territory::NoteImage(gameplay, menu)", "battlefield::NoteImage(gameplay, menu)", "worldlook::NoteImage(gameplay, cutscene, menu)",
          "legendsworld::NoteImage(gameplay, menu)", "fightblur::NoteImage(gameplay, menu)",
          "challenge::GameThreadStep()", "systemicdump::NoteImage(gameplay, menu)", "storyprobe::NoteImage()",
          "storystamp::NoteImage()", "tutorials::NoteImage()", "placejin::NoteImage(gameplay)", "gamesound::Tick()",
          "combatfxprobe::NoteImage(gameplay)"});

    // The blend: before P4, the hub's own lines in order, with its own two calls between (they
    // stay); the table's call after them had no blend row. `xr::Active()` and `steady::` are the
    // hub's reads, checked in TestHub, so they are left out here.
    std::vector<std::string> blendSkip = kSkip;
    blendSkip.push_back("xr");
    blendSkip.push_back("steady");
    Same("effective: blend calls",
         Effective(root,
                   Tokens(Region(hub, "\nvoid OnSteadyBlend(SafetyHookContext& ctx) {", "const bool inEyes"),
                          blendSkip, {"SteadyDiagnose", "FoliageBlend"}),
                   "OnBlend"),
         {"fightblur::OnBlend(owner, set, cutscene, xr::Active())", "SteadyDiagnose(owner, set, cutscene)",
          "FoliageBlend(set)", "worldlook::Update(cutscene)", "sunshine::Tick()", "mushin::ApplyWind(set)",
          "mushin::ApplyStorm(set)", "legendsworld::OnBlend(set, cutscene)", "chihomura::GameTick()",
          "grasstouch::GameTick()"});

    // Start(): the five table calls, each expanded into its stage's rows' Install calls in table
    // order, give back the pre-P3 sequence exactly: every install with its arguments, at the same
    // place among the hub's own hooks (safetyhook::create_mid with its site) and CountPath.
    Same("effective: start",
         Effective(root,
                   Tokens(Region(hub, "\nvoid Start(const std::wstring& moduleDir) {", "\nvoid Stop() {"), kStartSkip,
                          {"CountPath", "InstallTable"}),
                   "Install"),
         kStartBefore);

    // Stop(): RemoveAll, expanded into the rows' Remove calls in the reverse of the install
    // order. The same set of removals as the old hand list (none added, none lost); the order is
    // the reverse of the installs, pinned here (kStopAfter).
    const std::vector<std::string> removes =
        Effective(root, Tokens(Region(hub, "\nvoid Stop() {", "\nbool TopUpGadget("), kSkip), "Remove");
    Same("effective: stop", removes, kStopAfter);
    std::vector<std::string> got = removes, old = kStopBefore;
    std::sort(got.begin(), got.end());
    std::sort(old.begin(), old.end());
    Same("effective: stop removes what it removed before, no more, no less", got, old);
}

}  // namespace

int main(int argc, char** argv) {
#ifdef TSUSHIMAVR_SOURCE_DIR
    const std::string root = argc > 1 ? argv[1] : TSUSHIMAVR_SOURCE_DIR;
#else
    const std::string root = argc > 1 ? argv[1] : ".";
#endif
    TestHub(root);
    TestXrHub(root);
    TestTable(root);
    TestEffective(root);
    std::printf("feature_order_selftest: %d checks, %d failed\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
