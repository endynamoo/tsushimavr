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
// P7 moved the control thread's reads on behalf of features (foo::SetX(switches::SwitchOn(...)),
// foo::SetFile(exists, text), and the like) into their rows' ReadSwitch, at 24 new points
// (Feature.h SwitchPoint) among the hub's own reads. TestControl reads the whole ControlThread:
// every switch file named and every call into a feature with a row, in order, with each
// ReadSwitches(g_dir, point) expanded into that point's rows' reads; it is the P6 tree's sequence
// (kControlBefore), and the same binary passes that check on the P6 tree. Who reads what at each
// point is pinned too (kControlWho).
//   build\bin\feature_order_selftest.exe [repo root] [print-control]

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
            const std::string rest = code.substr(close, 128);
            if (std::regex_search(rest, m, std::regex(R"(^\.([A-Za-z]+)\(([^)]*)\))"))) {
                std::string token = "feature::Table()." + m[1].str();
                // The body's calls name their point (P5): "feature::Table().Body:AfterJin".
                std::smatch p;
                const std::string args = m[2].str();
                if (std::regex_search(args, p, std::regex(R"(BodyPoint::(\w+))"))) token += ":" + p[1].str();
                // And the XR frame's (P6): "feature::Table().Xr:AfterViews".
                if (std::regex_search(args, p, std::regex(R"(XrPoint::(\w+))"))) token += ":" + p[1].str();
                // And the control thread's (P7): "feature::Table().ReadSwitches:AfterViewNear".
                if (std::regex_search(args, p, std::regex(R"(SwitchPoint::(\w+))"))) token += ":" + p[1].str();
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

// `game`: the memory gate (core/GameWrite.h): the hub's world generation (game::NoteWorld), not a feature.
const std::vector<std::string> kSkip = {"std", "safetyhook", "switches", "shipped", "runoverride", "game"};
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
          "RenderTestPattern(drawViews, viewCount)", "debugpanellayer::Layer(g_space, head, orientation, &panelQuad)", "debugpanellayer::BannerLayer(g_space, head, orientation, &bannerQuad)",
          "mainmenuxr::InGameLayers(g_space, inGameLayers, std::min<uint32_t>(g_maxLayers - 1 - panelRoom, 3u))",
          "mainmenuxr::Layers(views, g_space, FloorHeightMetres(), cover ? BlackCoverLayer(&coverQuad) : nullptr, "
          "menuLayers, std::min<uint32_t>(g_maxLayers, mainmenuxr::kMostLayers))",
          // The loading circle over the mod's black (xr/FadeSpinner.h, 2026-12-14): last, on top.
          "fade::Now()", "seamless::FadeNow()",
          "fadespinnerlayer::Frame(g_session, g_device, g_queue, g_swapchainFormat, g_exeDir, loadingBlack, "
          "&spinnerQuad)",
          // hud.txt snapshot (xr/HudSnapshot.h, 2026-12-16): the frame's views and layers.
          "hudsnap::Layers(g_queue, g_space, views, XR_SUCCEEDED(locate) ? viewCount : 0u, endInfo.layers, "
          "endInfo.layerCount, hudlayer::Chain())",
          "hudlayer::Chain()",
          "xrEndFrame(g_session, &endInfo)", "StarveTick(loopStart, acquired.why, projection)",
          // xr_capture.txt (xr/XrCapture.h, 2026-12-18): the frame's layers into the recording.
          "xrcapture::Compose(g_space, views, XR_SUCCEEDED(locate) ? viewCount : 0u, "
          "frameState.predictedDisplayTime, endInfo.layers, endInfo.layerCount)",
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
    "mainmenu::TableRow", "occupation::TableRow", "fortress::TableRow", "raids::TableRow", "overrun::TableRow",
    "territory::TableRow", "fortressreact::TableRow", "quests::TableRow", "battlefield::TableRow", "spawnzones::TableRow", "worldlook::TableRow", "mushin::LayersRow", "movesolve::TableRow",
    "mushinloco::TableRow", "mushin::StormRow", "sunshine::TableRow", "mushin::TableRow",
    "syncstereo::TableRow", "stereoprofile::TableRow", "upscale::TableRow", "legendsworld::TableRow", "smokeatpoint::TableRow",
    "chihomura::TableRow", "grasstouch::TableRow", "raiken::TableRow", "ibuki::TableRow", "fightblur::TableRow",
    "challenge::TableRow", "infiniteresolve::TableRow", "noglints::TableRow", "groundray::TableRow",
    "roommove::TableRow", "hitlog::SampleRow", "arbiter::TableRow", "realhit::TableRow", "damagepower::TableRow", "hitskill::TableRow", "gear::TableRow",
    "equipment::TableRow", "dismember::TableRow", "gash::WipeRow", "deathprobe::TableRow", "handinteract::TableRow", "walkup::TableRow",
    "ragdoll::TableRow", "hitreact::TableRow", "enemyweapons::TableRow", "foreignweapon::TableRow", "blood::TableRow",
    "gash::TableRow", "headwear::TableRow", "enemydodge::TableRow", "dodgewindow::TableRow", "enemydefend::TableRow",
    "enemyreaction::TableRow", "blockhit::TableRow", "arrows::TableRow", "fakeattack::TableRow",
    "hitlog::TableRow", "standoff::TableRow", "attackers::TableRow", "enemies::TableRow", "legends::TableRow",
    "ghostclones::TableRow", "jutsu::TableRow", "sneak::TableRow", "systemicdump::TableRow",
    "jinbuffs::TableRow", "bigjump::TableRow", "wartable::TableRow", "gameinv::TableRow", "storyprobe::TableRow", "storystamp::TableRow", "tutorials::TableRow",
    "placejin::TableRow", "spirit::TableRow", "gamesound::TableRow", "combatfxprobe::TableRow", "itembanner::TableRow", "attacklunge::TableRow",
    "appearance::TableRow", "creator::TableRow", "spiritcreator::TableRow", "reinforce::TableRow", "villages::TableRow", "villagescapture::TableRow", "craftbank::TableRow", "followerprobe::TableRow", "corpseprobe::TableRow", "campaign::TableRow", "economy::TableRow", "dialogue::TableRow",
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
        {"raids::TableRow", "game/RaidsGame"},
        {"overrun::TableRow", "game/OverrunGame"},
        {"territory::TableRow", "game/TerritoryGame"},
        {"fortressreact::TableRow", "game/FortressReactGame"},
        {"quests::TableRow", "game/QuestsGame"},
        {"battlefield::TableRow", "game/BattlefieldDeadGame"},
        {"spawnzones::TableRow", "game/SpawnZonesGame"},
        {"worldlook::TableRow", "game/WorldLookGame"},
        {"mushin::LayersRow", "game/MushinLayers"},
        {"movesolve::TableRow", "game/MoveSolveGame"},
        {"mushinloco::TableRow", "game/MushinLocoGame"},
        {"mushin::StormRow", "game/MushinStormGame"},
        {"sunshine::TableRow", "game/SunshineGame"},
        {"mushin::TableRow", "game/Mushin"},
        {"syncstereo::TableRow", "game/SyncStereoGame"},
        {"stereoprofile::TableRow", "game/StereoProfileGame"},
        {"upscale::TableRow", "render/UpscaleGame"},
        {"legendsworld::TableRow", "game/LegendsWorldGame"},
        {"smokeatpoint::TableRow", "game/SmokeAtPointGame"},
        {"chihomura::TableRow", "game/ChiHomuraGame"},
        {"grasstouch::TableRow", "game/GrassTouchGame"},
        {"raiken::TableRow", "game/RaikenGame"},
        {"ibuki::TableRow", "game/IbukiGame"},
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
        {"walkup::TableRow", "game/WalkupGame"},
        {"ragdoll::TableRow", "game/RagdollGame"},
        {"hitreact::TableRow", "game/HitReactGame"},
        {"enemyweapons::TableRow", "game/EnemyWeaponProbeGame"},
        {"foreignweapon::TableRow", "game/ForeignWeaponGame"},
        {"blood::TableRow", "game/BloodGame"},
        {"gash::TableRow", "game/GashGame#TableRowFeature"},
        {"gash::WipeRow", "game/GashGame#WipeRowFeature"},
        {"headwear::TableRow", "game/HeadwearGame"},
        {"enemydodge::TableRow", "game/EnemyDodge"},
        {"dodgewindow::TableRow", "game/DodgeWindowGame"},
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
        {"bigjump::TableRow", "game/BigJumpGame"},
        {"wartable::TableRow", "game/WarTableGame"},
        {"gameinv::TableRow", "game/GameInventoryGame"},
        {"storyprobe::TableRow", "game/StoryProbeGame"},
        {"storystamp::TableRow", "game/StoryStampGame"},
        {"tutorials::TableRow", "game/TutorialsGame"},
        {"placejin::TableRow", "game/PlaceJinGame"},
        {"spirit::TableRow", "game/SpiritGame"},
        {"gamesound::TableRow", "game/GameSound"},
        {"combatfxprobe::TableRow", "game/CombatFxProbeGame"},
        {"itembanner::TableRow", "game/ItemBannerGame"},
        {"attacklunge::TableRow", "game/LungeGame"},
        {"appearance::TableRow", "game/AppearanceGame"},
        {"creator::TableRow", "game/SamuraiCreatorGame"},
        {"spiritcreator::TableRow", "game/SpiritCreatorGame"},
        {"reinforce::TableRow", "game/ReinforceGame"},
        {"villages::TableRow", "game/VillagesGame"},
        {"villagescapture::TableRow", "game/VillagesCaptureGame"},
        {"craftbank::TableRow", "game/CraftBank"},
        {"followerprobe::TableRow", "game/FollowerProbe"},
        {"corpseprobe::TableRow", "game/CorpseProbeGame"},
        {"campaign::TableRow", "game/CampaignGame"},
        {"economy::TableRow", "game/EconomyGame"},
        {"dialogue::TableRow", "game/DialogueGame"},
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

// The control thread's switch points (P7), in order (src/feature/Feature.h SwitchPoint): where
// the hub calls feature::Table().ReadSwitches(g_dir, point). AfterViewNear is P2's place, and
// the point of every row that names none.
const std::vector<std::string> kSwitchPoints = {
    "AfterBlockEffects", "AfterHaptics",   "AfterPhysicalBlocks", "AfterGuardBreak", "AfterCombatPace",
    "AfterArrowAssist",  "AfterReactions", "AfterFakeAttack",     "AfterHandToHand", "AfterTanto",
    "AfterChallenge",    "AfterMushin",    "AfterFightBlur",      "AfterMushinLayers", "AfterKageKubi",
    "AfterIai",          "AfterMushinLock", "AfterHorde",         "AfterFirstPersonCameras",
    "AfterPoleParry",    "AfterTantoImpale", "AfterInfiniteArrows", "AfterArrowDeflect",
    "AfterNoKatana",     "AfterViewNear"};

// "feature::Table().ReadSwitches:X" -> X; with no point (before P7), P2's.
std::string SwitchPointOf(const std::string& token) {
    const size_t colon = token.rfind(':');
    if (token.rfind("feature::Table().ReadSwitches:", 0) != 0 || colon == std::string::npos) return "AfterViewNear";
    return token.substr(colon + 1);
}

// Each row's switch points, from its r.Add line (`.reads = {A, B}`, the names bare or as
// SwitchPoint::A); AfterViewNear when it names none.
std::vector<std::pair<std::string, std::vector<std::string>>> RowReads(const std::string& root) {
    const std::string table = ReadAll(root + "/src/feature/Features.cpp");
    std::vector<std::pair<std::string, std::vector<std::string>>> rows;
    const std::regex add(R"(\br\.Add\(\s*&([A-Za-z0-9_:]+)\(\)([^;]*);)");
    for (auto it = std::sregex_iterator(table.begin(), table.end(), add); it != std::sregex_iterator(); ++it) {
        std::smatch m;
        const std::string rest = (*it)[2].str();
        std::vector<std::string> points;
        if (std::regex_search(rest, m, std::regex(R"(\.reads = \{([^}]*)\})"))) {
            const std::string list = m[1].str();
            const std::regex name(R"((?:SwitchPoint::)?(\w+))");
            for (auto n = std::sregex_iterator(list.begin(), list.end(), name); n != std::sregex_iterator(); ++n) {
                points.push_back((*n)[1].str());
            }
        }
        if (points.empty()) points.push_back("AfterViewNear");
        rows.emplace_back((*it)[1].str(), points);
    }
    return rows;
}

// The text of one row's ReadSwitch at `point`: the `case feature::SwitchPoint::<point>:`
// section when the row reads at more than one point (P7), else the whole body.
std::string RowSwitchSection(const std::string& root, const std::string& row, const std::string& point) {
    const std::string entry = RowFile(row);
    Check(("row: file of " + row).c_str(), !entry.empty());
    const size_t hash = entry.find('#');
    const std::string text = ReadAll(root + entry.substr(0, hash));
    const std::string named = hash == std::string::npos
                                  ? std::string()
                                  : "class " + entry.substr(hash + 1) + " final : public feature::Feature {";
    const size_t cls = named.empty() ? text.find(": public feature::Feature {") : text.find(named);
    if (cls == std::string::npos) return {};
    const std::string body = text.substr(cls, text.find("\n};", cls) - cls);
    const size_t at = body.find("void ReadSwitch(");
    if (at == std::string::npos) return {};
    const size_t open = body.find('{', at);
    const std::string fn = body.substr(open, body.find("\n    }", open) - open);
    const std::string label = "case feature::SwitchPoint::";
    if (fn.find(label) == std::string::npos) return fn;
    const size_t from = fn.find(label + point + ":");
    Check(("row: " + row + " reads at " + point).c_str(), from != std::string::npos);
    if (from == std::string::npos) return {};
    const size_t start = from + label.size() + point.size() + 1;
    size_t end = fn.find(label, start);
    end = std::min(end, fn.find("default:", start));
    return fn.substr(start, end == std::string::npos ? std::string::npos : end - start);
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
        if (c.rfind("feature::Table().ReadSwitches", 0) == 0) {
            const std::string point = SwitchPointOf(c);
            for (const auto& [row, points] : RowReads(root)) {
                if (std::find(points.begin(), points.end(), point) == points.end()) continue;
                for (const std::string& r : CallsWithArgs(RowSwitchSection(root, row, point), kSkip)) out.push_back(r);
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
    "migrate::Apply(dir, date, jutsu::SignLineFits)",  // switch files brought up to today's defaults (SwitchMigrate.h, 2026-12-15)
    "migrate::LogLine(r)",
    "spawnzones::Install(base, dir)",  // zones.txt (SpawnZonesGame.cpp, 2026-12-14): its state-6 hooks
    "craftbank::Install(base)", "gear::SetForgeBank(bank)" /* 2026-12-28: the craft bank is proven */, "followerprobe::Install(base)",  // the macro loop's two probes (docs/MACRO-PROBES.md)
    "corpseprobe::Install(base)",  // corpse_probe.txt (docs/CORPSE-LIFETIME.md): checks the game's bytes, hooks nothing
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
    "walkup::Install(base)", "bamboocut::Install(base)",
    "ragdoll::Install(base)",
    "hitreact::Install(base)",
    "body::Install(base)",
    "enemyweapons::Install(base)",
    "foreignweapon::Install(base)",
    "blood::Install(base)",
    "gash::Install(base)",
    "headwear::Install(base)",
    "enemydodge::Install(base)",
    "dodgewindow::Install(base)",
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
    "spirit::Install(base)",
    "safetyhook::create_mid(base + kBuilderEntry, &OnBuilderEntry)",
    "safetyhook::create_mid(base + kBuilderReturn, &OnBuilderReturn)",
    "safetyhook::create_mid(base + 0xAB412E, &OnRenderCamera)",
    "frametime::Start()" /* 2026-12-28, docs/FRAME-TIME.md */, "autocal::Start(moduleDir)",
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
    "walkup::Remove()", "bamboocut::Remove()",
    "ragdoll::Remove()",
    "body::Remove()",
    "hitreact::Remove()",
    "foreignweapon::Remove()",
    "enemyweapons::Remove()",
    "enemydodge::Remove()",
    "dodgewindow::Remove()",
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
    "corpseprobe::Remove()",  // corpse_probe.txt (docs/CORPSE-LIFETIME.md): lets go of the bodies it follows
    "spirit::Remove()",
};

// Stop() since P3: the reverse of the install order (by stage, then table order). The same 26
// removals; their order changed from the old list, which was roughly the install order itself.
// Why that is safe, pair by pair: docs/FEATURE-BASE.md "As built (P3)".
const std::vector<std::string> kStopAfter = {
    "autocal::Stop()",
    "spirit::Remove()",
    "sneak::RemoveNotice()",
    "enemies::Remove()",
    "attackers::Remove()",
    "standoff::Remove()",
    "hitlog::Remove()",
    "fakeattack::Remove()",
    "blockhit::Remove()",
    "enemyreaction::Remove()",
    "enemydefend::Remove()",
    "dodgewindow::Remove()",
    "enemydodge::Remove()",
    "foreignweapon::Remove()",
    "enemyweapons::Remove()",
    "body::Remove()",
    "hitreact::Remove()",
    "ragdoll::Remove()",
    "walkup::Remove()", "bamboocut::Remove()",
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
    "corpseprobe::Remove()",  // corpse_probe.txt (docs/CORPSE-LIFETIME.md): lets go of the bodies it follows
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
    "gash::SelfStep(jin)", "deathprobe::Step(jin)",
    "ragdoll::Step(jin, ignore)",
    "hitreact::Step(jin)",
    "body::Step(jin)",
    "enemyweapons::Step(jin)",
    "foreignweapon::Step(jin)",
    "blockhit::LogSparks()",
    "FollowSteps(bodyHero, lean, centre, head, facing - origin.yaw, now, roomSeen)",
    "nativespine::GazeHeading(centre)",
    // Resolve shown in real time (ResolveHud.h, 2026-12-10): a row of its own, after the gaze.
    "infiniteresolve::SyncHud(jin)",
    "enemies::HordeTick(eye, gaze, bodyHero)",
    "legends::Tick(jin, bodyHero)",
    "spirit::Step(b.jin)",
    // The spirit creator's stage B (DeadSamuraiGame.h, 2026-12-18): Jin's feet and the gaze, after the gaze.
    "deadsamurai::OnBody(c)",
};

// The XR thread's frame before P6: the hub's sequence, from the pair's log to the first frame's
// mark, the hub's own frame code included (`vignette::` is the hub's read, checked in TestXrHub).
const std::vector<std::string> kXrBefore = {
    "seamless::XrTick(projection, bDown, canFade)",
    "fade::FullBlack()",
    "MakeBlackCover()",
    "RenderTestPattern(drawViews, viewCount)",
    "debugpanellayer::Layer(g_space, head, orientation, &panelQuad)",
    // The item banner's quad (item_banner.txt, 2026-12-10): the hub's, after the panel's.
    "debugpanellayer::BannerLayer(g_space, head, orientation, &bannerQuad)",
    "mainmenuxr::InGameLayers(g_space, inGameLayers, std::min<uint32_t>(g_maxLayers - 1 - panelRoom, 3u))",
    "mainmenuxr::Layers(views, g_space, FloorHeightMetres(), cover ? BlackCoverLayer(&coverQuad) : nullptr, "
    "menuLayers, std::min<uint32_t>(g_maxLayers, mainmenuxr::kMostLayers))",
    // The loading circle over the mod's black (xr/FadeSpinner.h, 2026-12-14): last, on top.
    "fade::Now()",
    "seamless::FadeNow()",
    "fadespinnerlayer::Frame(g_session, g_device, g_queue, g_swapchainFormat, g_exeDir, loadingBlack, &spinnerQuad)",
    // hud.txt snapshot (xr/HudSnapshot.h, 2026-12-16): the frame's views and layers.
    "hudsnap::Layers(g_queue, g_space, views, XR_SUCCEEDED(locate) ? viewCount : 0u, endInfo.layers, "
    "endInfo.layerCount, hudlayer::Chain())",
    "hudlayer::Chain()",
    "xrEndFrame(g_session, &endInfo)",
    "StarveTick(loopStart, acquired.why, projection)",
    // xr_capture.txt (xr/XrCapture.h, 2026-12-18): the frame's layers into the recording.
    "xrcapture::Compose(g_space, views, XR_SUCCEEDED(locate) ? viewCount : 0u, frameState.predictedDisplayTime, "
    "endInfo.layers, endInfo.layerCount)",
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
         Effective(root, Tokens(Region(hub, "lastCalls = calls;", "cutscene_arms.txt"), kSkip), "ReadSwitch"),
         {"cutsceneskip::ReadSettings(dir)", "skipseek::ReadSwitch(dir)", "skipprobe::ReadSwitch(dir)",
          "seamless::ReadSwitch(dir)", "mainmenu::ReadSwitch(dir)", "occupation::ReadSwitch(dir)",
          "fortress::ReadSwitch(dir)", "raids::ReadSwitch(dir)", "overrun::ReadSwitch(dir)", "territory::ReadSwitch(dir)",
          "fortressreact::ReadSwitch(dir)", "quests::ReadSwitch(dir)", "spawnzones::ReadSwitch(dir)", "gear::ReadSwitch(dir)", "bamboocut::DescribeFall(next.fall, falls, sizeof(falls))", "systemicdump::ReadSwitch(dir)", "jinbuffs::ReadSwitch(dir)", "bigjump::ReadSwitch(dir)", "wartable::ReadSwitch(dir)", "gameinv::ReadSwitch(dir)",
          "storyprobe::ReadSwitch(dir)",
          "storystamp::ReadSwitch(dir)", "tutorials::ReadSwitch(dir)", "placejin::ReadSwitch(dir)", "spirit::ReadSwitch(dir)",
          "combatfxprobe::ReadSwitch(dir)", "itembanner::ReadSwitch(dir)", "attacklunge::ReadSwitch(dir)",
          "appearance::ReadSwitch(dir)", "creator::ReadSwitch(dir)", "spiritcreator::ReadSwitch(dir)", "reinforce::ReadSwitch(dir)", "villages::ReadSwitch(dir)", "villagescapture::ReadSwitch(dir)", "craftbank::ReadSwitch(dir)", "followerprobe::ReadSwitch(dir)", "corpseprobe::ReadSwitch(dir)", "campaign::ReadSwitch(dir)", "economy::ReadSwitch(dir)", "dialogue::ReadSwitch(dir)"});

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
          "fortress::NoteImage(gameplay, menu)", "raids::NoteImage(gameplay, menu)",
          "overrun::NoteImage(gameplay, menu)", "territory::NoteImage(gameplay, menu)",
          "fortressreact::NoteImage(gameplay, menu)", "quests::NoteImage(gameplay, menu)", "battlefield::NoteImage(gameplay, menu)", "worldlook::NoteImage(gameplay, cutscene, menu)",
          "legendsworld::NoteImage(gameplay, menu)", "fightblur::NoteImage(gameplay, menu)",
          "challenge::GameThreadStep(gameplay)", "rescue::OnImage(ctx)", "systemicdump::NoteImage(gameplay, menu)", "bigjump::NoteImage(jin, gameplay)", "gameinv::OnImage(ctx)", "storyprobe::NoteImage()",
          "storystamp::NoteImage()", "tutorials::NoteImage()", "placejin::NoteImage(gameplay)", "spirit::NoteImage(c)", "gamesound::Tick()",
          "combatfxprobe::NoteImage(gameplay)", "reinforce::NoteImage(gameplay, menu)", "villagescapture::NoteImage(gameplay, menu)", "craftbank::NoteImage(gameplay, menu)", "followerprobe::NoteImage(gameplay, menu)", "corpseprobe::NoteImage()", "campaign::NoteImage(gameplay, menu)", "economy::NoteImage(gameplay, menu)", "dialogue::NoteImage(gameplay, menu)"});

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
          "grasstouch::GameTick()", "genjutsu::OnBlend(set, cutscene)", "kanashibari::OnBlend(set, cutscene)",
          "spirit::GameTick()"});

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

// The old hub read two pairs of files in a loop, `for (const bool x : {false, true})`, with
// `(x ? L"a" : L"b")` and `if (x) {...} else {...}` (death_probe/death_anims, and ragdoll and
// enemy_weapons): unrolled into their run order, so the reads compare one by one.
std::string Unroll(std::string code) {
    const std::regex loop(R"(for \(const bool (\w+) : \{false, true\}\) \{)");
    std::smatch m;
    while (std::regex_search(code, m, loop)) {
        const size_t open = static_cast<size_t>(m.position(0) + m.length(0));
        size_t close = open;
        for (int depth = 1; close < code.size() && depth > 0; ++close) {
            depth += code[close] == '{' ? 1 : code[close] == '}' ? -1 : 0;
        }
        const std::string body = code.substr(open, close - 1 - open), name = m[1].str();
        std::string unrolled;
        for (const bool value : {false, true}) {
            std::string b = std::regex_replace(
                body, std::regex("\\(\\s*" + name + R"(\s*\?\s*(L"[^"]*")\s*:\s*(L"[^"]*")\s*\))"), value ? "$1" : "$2");
            b = std::regex_replace(b, std::regex("if \\(" + name + R"(\) \{([^{}]*)\} else \{([^{}]*)\})"),
                                   value ? "$1" : "$2");
            unrolled += "{" + b + "}";
        }
        code = code.substr(0, static_cast<size_t>(m.position(0))) + unrolled + code.substr(close);
    }
    return code;
}

// The control thread (P7): what it reads and who gets it. Every switch file it names (L"x.txt",
// as "x.txt") and every call into a feature that has a row ("ns::Fn(args)", normalised), in the
// order written; each feature::Table().ReadSwitches(g_dir, point) is expanded into the reads of
// that point's rows, in table order (their `case feature::SwitchPoint::<point>:` sections).
// `who`, if given, gets "<point> <row> <token>" for each file a row reads and each call it makes.
std::vector<std::string> ControlReads(const std::string& root, const std::string& text,
                                      std::vector<std::string>* who = nullptr, const std::string& point = {},
                                      const std::string& row = {}) {
    std::vector<std::string> features;
    for (const std::string& r : Rows(root)) {
        const std::string ns = r.substr(0, r.rfind("::"));
        features.push_back(ns.substr(ns.rfind(':') == std::string::npos ? 0 : ns.rfind(':') + 1));
    }
    const std::string code = Unroll(std::regex_replace(text, std::regex("//[^\n]*"), ""));
    std::vector<std::string> out;
    const std::regex token(
        R"(L"([A-Za-z0-9_]+\.txt)\"|\bfeature::Table\(\)\.ReadSwitches\(([^)]*)\)|\b([a-z_][A-Za-z0-9_]*)::([A-Za-z_][A-Za-z0-9_]*)\s*\()");
    for (auto it = std::sregex_iterator(code.begin(), code.end(), token); it != std::sregex_iterator(); ++it) {
        if ((*it)[1].matched) {
            out.push_back((*it)[1].str());
            if (who && !row.empty()) who->push_back(point + " " + row + " " + (*it)[1].str());
            continue;
        }
        if ((*it)[2].matched) {
            std::smatch p;
            const std::string args = (*it)[2].str();
            const std::string at =
                std::regex_search(args, p, std::regex(R"(SwitchPoint::(\w+))")) ? p[1].str() : "AfterViewNear";
            for (const auto& [r, points] : RowReads(root)) {
                if (std::find(points.begin(), points.end(), at) == points.end()) continue;
                for (const std::string& t : ControlReads(root, RowSwitchSection(root, r, at), who, at, r)) {
                    out.push_back(t);
                }
            }
            continue;
        }
        const std::string ns = (*it)[3].str();
        if (std::find(features.begin(), features.end(), ns) == features.end()) continue;
        const size_t open = static_cast<size_t>(it->position(0) + it->length(0));
        size_t close = open;
        for (int depth = 1; close < code.size() && depth > 0; ++close) {
            depth += code[close] == '(' ? 1 : code[close] == ')' ? -1 : 0;
        }
        std::string args = Normalise(code.substr(open, close - open - 1));
        // A row keeps the game's base from its Install (the hub's g_mainImageBase).
        for (const char* from : {"g_mainImageBase", "base_"}) {
            for (size_t a = args.find(from); a != std::string::npos; a = args.find(from, a)) {
                args.replace(a, std::string(from).size(), "base");
                a += 4;
            }
        }
        out.push_back(ns + "::" + (*it)[4].str() + "(" + args + ")");
        if (who && !row.empty()) who->push_back(point + " " + row + " " + out.back());
    }
    return out;
}

// The control thread before P7 (P6's tree): its switch files and the calls into features with a
// row, in order, the P2 table call expanded (its rows' calls). `print-control` prints it.
const std::vector<std::string> kControlBefore = {
    "camera_target.txt", "camera_yaw.txt", "camera_pitch.txt", "camera_up.txt", "camera_reset.txt",
    "stereo_toe.txt", "stereo_ipd.txt", "cutscene_hold.txt", "camera_boom.txt", "first_person.txt",
    "camera_eye.txt", "steady_render.txt", "no_steady_render.txt", "steady_render.txt", "enemies::HordeBigBattle()",
    "grass_detail.txt", "foliage.txt", "weapon_finder.txt", "sword_curve.txt", "sword_weight.txt",
    "no_block_effects.txt",
    // sparks.txt's words (2026-12-10, render/SparkLook.h): the same file, read for its text too.
    "sparks.txt", "blockhit::SetContactSparks(sparksOn)",
    "blockhit::SetSparksLook(sparks::ParseLook(sparksText))",
    // A held shield's own sounds (2026-12-17, game/ShieldSound.h), read with the sparks.
    "shield_sounds.txt",
    "eye_tag.txt", "controller_overlay.txt", "window_sparks.txt", "bow_bend.txt", "no_gadget_meshes.txt",
    "no_highlight.txt", "no_sword_turn.txt", "force_pull_speed.txt", "auto_center.txt", "ride_camera.txt",
    "shadow_distance.txt", "perf_meter.txt", "camera_legacy.txt", "eye_sphere_hide.txt", "eye_anchor.txt", "sneak.txt",
    "sneak::Parse(text)", "sneak::SetNotice(settings.notice, settings.noticeStand, settings.noticeRun)", "sneak::SetSneak(settings)", "sneak::SetRunCrouch(settings.runCrouch)",
    "lean_body.txt", "anchor_bubble.txt", "back_slot.txt", "collar.txt", "body_cull.txt", "eye_offset.txt", "anchors.txt",
    "no_rein_anchors.txt", "no_reins_follow_hands.txt", "rein_bisect.txt", "open_hand.txt", "fingers.txt",
    "no_touch_haptics.txt", "haptics.txt", "physical_blocks.txt",
    // physical_blocks.txt's words (2026-12-11, game/ParriesOnly.h): the same file, read for its text too.
    "blockhit::SetOn(blocksOn)", "blockhit::SetParriesOnly(blade::ParseParriesOnly(blocksText))", "blockhit::SetMagnet(magblock::Parse(blocksText))", "enemy_guards.txt", "realhit::SetGuards(guardsOn, guardsText)",
    "finishers.txt", "realhit::SetFinishers(finishersOn)", "realhit::SetTwoHand(katanafinish::Parse(finishersText))", "realhit::SetFinisherShare(finishershare::ParseShare(finishersText))" /* 2026-12-28: finishers.txt share */,
    "realhit::SetMoveFeel(!switches::SwitchOn(dir, L\"finisher_old_feel.txt\"))", "finisher_old_feel.txt",
    "realhit::SetGuardBreak(switches::SwitchOn(dir, L\"guard_break.txt\"))", "guard_break.txt",
    "guard_stagger.txt", "realhit::SetGuardStagger(staggerOn, staggerText)",
    "shield_stop.txt",
    "blade_body.txt",
    "roommove::SetPace(switches::SwitchOn(dir, L\"combat_pace.txt\"))", "combat_pace.txt",
    "realhit::SetDamageByHit(switches::SwitchOn(dir, L\"damage_by_hit.txt\"))", "damage_by_hit.txt",
    "damage_power.txt", "damagepower::SetFile(exists, text)", "damage.txt", "hitskill::SetFile(exists, text)",
    "dismember.txt", "dismember::SetFile(exists, text)", "death_probe.txt", "deathprobe::SetFile(exists, text)",
    "death_anims.txt", "deathprobe::SetAnimsFile(exists, text)", "ragdoll.txt", "ragdoll::SetFile(exists, text)", "slice.txt",
    "corpse_hits.txt", "ragdoll::SetHitsFile(exists, text)",
    "hit_react.txt", "hitreact::SetFile(exists, text)",
    "enemy_weapons.txt", "enemyweapons::SetFile(exists, text)", "blood.txt", "blood::SetFile(exists, text)",
    "gash.txt", "gash::SetFile(exists, text)", "headwear::Poll(dir)", "no_arrow_assist.txt",
    "realhit::SetHeavySwings(!switches::SwitchOn(dir, L\"no_heavy_swing.txt\"))", "no_heavy_swing.txt",
    "realhit::SetProps(switches::SwitchOn(dir, L\"prop_hits.txt\"))", "prop_hits.txt",
    "realhit::SetAnimals(switches::SwitchOn(dir, L\"animal_hits.txt\"))", "animal_hits.txt", "hit_tag.txt",
    "realhit::SetExtraTag(tag)", "guard_react.txt", "realhit::SetGuardReact(react != 0)", "hit_kind.txt",
    "realhit::SetHitKind(kind)", "enemy_dodge.txt",
    "enemydodge::Set(on, chance, cooldown, ruleType, sidestep != 0, brutepress::ParseShares(text))",
    // enemy_react.txt (EnemyAIReact.h, 2026-12-18): read in enemydodge's row, after enemy_dodge.txt.
    "enemy_react.txt", "enemy_defend.txt",
    "enemydefend::Set(enemydefend::Parse(text, static_cast<bool>(file)))",
    "enemydefend::Parse(text, static_cast<bool>(file))", "enemy_block_anim.txt", "kage_kill_anim.txt",
    "enemyreaction::SetSwitches(enemyreaction::ParseBlock(blockText, static_cast<bool>(block)), enemyreaction::ParseKill(killText, static_cast<bool>(kill)))",
    "enemyreaction::ParseBlock(blockText, static_cast<bool>(block))",
    "enemyreaction::ParseKill(killText, static_cast<bool>(kill))",
    "realhit::SetAimTarget(switches::SwitchOn(dir, L\"aim_target.txt\"))", "aim_target.txt",
    "realhit::SetPairReact(switches::SwitchOn(dir, L\"pair_react.txt\"))", "pair_react.txt",
    "realhit::SetSoloReact(switches::SwitchOn(dir, L\"react_solo.txt\"))", "react_solo.txt",
    "realhit::SetBrowse(switches::SwitchOn(dir, L\"react_browse.txt\"))", "react_browse.txt",
    "fakeattack::SetOn(switches::SwitchOn(dir, L\"fake_attack.txt\"))", "fake_attack.txt",
    "fakeattack::SetProbe(switches::SwitchOn(dir, L\"plan_probe.txt\"))", "plan_probe.txt",
    "fakeattack::SetGuard(switches::SwitchOn(dir, L\"fake_guard.txt\"))", "fake_guard.txt",
    "fakeattack::SetEvents(switches::SwitchOn(dir, L\"fake_events.txt\"))", "fake_events.txt",
    "arbiter::SetTrace(switches::SwitchOn(dir, L\"combat_trace.txt\"))", "combat_trace.txt",
    "standoff::SetOn(switches::SwitchOn(dir, L\"standoff_probe.txt\"))", "standoff_probe.txt", "blade_wipe.txt",
    "scabbard.txt", "hand_to_hand.txt", "parry_kick.txt", "realhit::SetParryKick(next)", "tanto.txt",
    "dual_wield.txt", "grab_prefer.txt", "grab_system.txt", "tanto_probe.txt", "challenge.txt",
    "challenge::SetSettings(exists, text)", "standoffs.txt", "mushin.txt", "mushin::SetSettings(exists, text)",
    "mushin::SetStormSettings(exists, text)", "sunshine.txt", "sunshine::SetSettings(exists, text)",
    "legends_world.txt", "legendsworld::SetSettings(exists, text)", "combat_fx.txt", "no_combat_fx.txt",
    "fightblur::SetSettings(combatfx::Parse(exists, text, noFx))", "mushin_wind.txt",
    "mushin::SetWindSettings(exists, text)", "mushin_layers.txt", "mushin::SetLayers(exists, text)",
    "movesolve::SetProbe(switches::SwitchOn(dir, L\"movement_probe.txt\"), dir)", "movement_probe.txt",
    "kage_kubi.txt", "ghost_host.txt", "iai.txt", "chi_homura.txt",
    "chihomura::SetSettings(exists, text)", "grass_touch.txt", "grasstouch::SetSettings(exists, text)", "raiken.txt", "ibuki.txt",
    "legends_enemies.txt", "legends::SetSettings(exists, text)", "oni.txt", "challenge::EverStarted()",
    "enemies::HordeBigBattle()", "mushin::SetUnlocked(true)",
    "mushin::SetGuardCut(!switches::SwitchOn(dir, L\"no_guard_cut.txt\"))", "no_guard_cut.txt",
    "real_hits.txt", "realhit::SetOn(on)",
    "realhit::SetBlockCooldown(blockcooldown::Parse(text))", "more_attackers.txt",
    "attackers::Set(on, attackers::Parse(text.c_str()))", "attackers::Parse(text.c_str())", "more_enemies.txt",
    "enemies::Set(on, enemies::ParseFile(on ? text.c_str() : \"\"))",
    "enemies::ParseFile(on ? text.c_str() : \"\")", "intro_horde.txt",
    "enemies::SetHorde(on, horde::Parse(text.c_str()))", "parry_timing.txt",
    "blockhit::SetParryLeads(lead[0], lead[1], lead[2])", "first_person_cameras.txt", "parry_swing.txt",
    "blockhit::SetParrySwing(in[0], in[1])", "pole_parry.txt",
    "blockhit::SetPoleParry(blade::ParsePoleParry(text))", "dodge_counter.txt",
    "realhit::SetDodgeCounter(dodgecounter::Parse(text))", "tanto_impale.txt",
    "realhit::SetTantoImpale(tantoimpale::Parse(exists, text))", "recoil.txt", "recoil.txt",
    "blockhit::SetRecoil(on, strength, settle)", "hitlog::WatchBlocks(on)", "bow_nock.txt", "vr_bow.txt",
    "vr_bow.txt", "bow_grips.txt", "bow_grips.txt", "map_scroll.txt", "map_scroll.txt", "quiver_mesh.txt",
    "quiver_mesh.txt", "torso_gadgets.txt", "torso_gadgets.txt", "kunai_pose.txt", "kunai_pose.txt", "multi_hold.txt", "multi_hold.txt", "gadget_probe.txt", "infinite_arrows.txt",
    "infinite_resolve.txt", "infiniteresolve::SetFile(exists, text)", "infiniteresolve::TopUp(base)",
    "no_glints.txt", "attack_tell.txt", "noglints::SetFiles(glintsExists, glints, tellExists, tell)",
    "arrow_deflect.txt", "arrow_deflect.txt", "arrows::Set(arrows::Parse(exists, numbers, count))",
    "arrows::Parse(exists, numbers, count)", "blockhit::SetGameParry(switches::SwitchOn(dir, L\"game_parry.txt\"))",
    "game_parry.txt", "hitlog::SetOn(switches::SwitchOn(dir, L\"hit_log.txt\"))", "hit_log.txt",
    "hitlog::SetPairTrace(switches::SwitchOn(dir, L\"pair_trace.txt\"))", "pair_trace.txt",
    "hitlog::SetStateLog(switches::SwitchOn(dir, L\"melee_tags.txt\"))", "melee_tags.txt",
    "hitlog::SetRecording(switches::SwitchOn(dir, L\"record_states.txt\"))", "record_states.txt", "self_touch.txt",
    "hand_touch.txt", "no_sword_body.txt", "no_weapon_pull.txt", "no_throw_release.txt", "no_weapon_grip.txt",
    "no_katana.txt", "equipment::ReadSwitch(dir)", "no_two_hand.txt", "second_grip.txt", "no_weapon_collide.txt",
    "no_sheathe_guard.txt", "physical_sword.txt", "blade_layers.txt", "no_room_steps.txt", "room_scale.txt",
    "room_scale.txt", "roommove::SetStrict(roomMode.strict)", "no_saddle_lead.txt", "no_mount_lead_zero.txt",
    "recenter.txt", "pose_test.txt", "no_body_follow.txt", "neck_offset.txt", "no_leg_follow.txt",
    "no_horse_hold.txt", "no_pair_hold.txt", "no_walk_turn.txt", "no_horse_back.txt", "no_sword_hold.txt",
    "no_sword_draw.txt", "no_ground_rays.txt", "no_blade_stick.txt", "weapon_physics.txt", "realistic_grab.txt",
    "dismount_draw.txt", "horse_sword.txt", "ride_steer.txt", "horse_gaze_steer.txt", "no_horse_straight.txt",
    "no_horse_turn.txt", "riding_hide.txt", "no_thatch_hide.txt", "no_thatch_hop.txt", "no_roll_release.txt",
    "no_move_view.txt", "no_climb_release.txt", "no_riding_upright.txt", "no_square.txt", "no_reach_buffer.txt",
    "no_upright.txt", "no_body_turn.txt", "body_test.txt", "no_jin_arms.txt", "forearm_twist.txt", "elbow_lift.txt", "hand_offset.txt",
    "reach.txt", "stereo_on.txt", "no_cutscene_pov.txt", "cutscene_pov.txt", "cutscene_dof.txt", "view_near.txt",
    "cutsceneskip::ReadSettings(dir)", "skipseek::ReadSwitch(dir)", "skipprobe::ReadSwitch(dir)",
    "seamless::ReadSwitch(dir)", "mainmenu::ReadSwitch(dir)", "occupation::ReadSwitch(dir)",
    "fortress::ReadSwitch(dir)", "raids::ReadSwitch(dir)", "overrun::ReadSwitch(dir)", "territory::ReadSwitch(dir)",
    "fortressreact::ReadSwitch(dir)",
    "quests::ReadSwitch(dir)",
    "spawnzones::ReadSwitch(dir)",
    "stereo_profile.txt",  // stereoprofile::TableRow (native stereo's profile, 2026-12-14)
    "gear::ReadSwitch(dir)", "systemicdump::ReadSwitch(dir)", "jinbuffs::ReadSwitch(dir)", "bigjump::ReadSwitch(dir)", "wartable::ReadSwitch(dir)", "gameinv::ReadSwitch(dir)",
    "storyprobe::ReadSwitch(dir)",
    "storystamp::ReadSwitch(dir)", "tutorials::ReadSwitch(dir)", "placejin::ReadSwitch(dir)", "spirit::ReadSwitch(dir)",
    "combatfxprobe::ReadSwitch(dir)", "itembanner::ReadSwitch(dir)", "attacklunge::ReadSwitch(dir)", "appearance::ReadSwitch(dir)", "creator::ReadSwitch(dir)", "spiritcreator::ReadSwitch(dir)", "reinforce::ReadSwitch(dir)", "villages::ReadSwitch(dir)", "villagescapture::ReadSwitch(dir)", "craftbank::ReadSwitch(dir)", "followerprobe::ReadSwitch(dir)", "corpseprobe::ReadSwitch(dir)", "campaign::ReadSwitch(dir)", "economy::ReadSwitch(dir)", "dialogue::ReadSwitch(dir)", "cutscene_arms.txt", "show_head.txt", "no_view_fill.txt", "pose_latency.txt",
};

// Since P7: each point's rows and the files they read there (P2's rows read their own files
// inside their features' ReadSwitch; their calls are named).
const std::vector<std::string> kControlWho = {
    "AfterBlockEffects blockhit::TableRow: sparks.txt shield_sounds.txt",
    "AfterHaptics blockhit::TableRow: physical_blocks.txt",
    "AfterPhysicalBlocks realhit::TableRow: enemy_guards.txt finishers.txt finisher_old_feel.txt guard_break.txt guard_stagger.txt shield_stop.txt blade_body.txt",
    "AfterGuardBreak roommove::TableRow: combat_pace.txt",
    "AfterCombatPace realhit::TableRow: damage_by_hit.txt",
    "AfterCombatPace damagepower::TableRow: damage_power.txt",
    "AfterCombatPace hitskill::TableRow: damage.txt",
    "AfterCombatPace dismember::TableRow: dismember.txt",
    "AfterCombatPace deathprobe::TableRow: death_probe.txt death_anims.txt",
    "AfterCombatPace ragdoll::TableRow: ragdoll.txt slice.txt corpse_hits.txt",
    "AfterCombatPace hitreact::TableRow: hit_react.txt",
    "AfterCombatPace enemyweapons::TableRow: enemy_weapons.txt",
    "AfterCombatPace blood::TableRow: blood.txt",
    "AfterCombatPace gash::TableRow: gash.txt",
    "AfterCombatPace headwear::TableRow: headwear::Poll(dir)",
    "AfterArrowAssist realhit::TableRow: no_heavy_swing.txt prop_hits.txt animal_hits.txt hit_tag.txt guard_react.txt hit_kind.txt",
    "AfterArrowAssist enemydodge::TableRow: enemy_dodge.txt enemy_react.txt",
    "AfterArrowAssist enemydefend::TableRow: enemy_defend.txt",
    "AfterArrowAssist enemyreaction::TableRow: enemy_block_anim.txt kage_kill_anim.txt",
    "AfterReactions realhit::TableRow: aim_target.txt pair_react.txt react_solo.txt react_browse.txt",
    "AfterReactions fakeattack::TableRow: fake_attack.txt plan_probe.txt fake_guard.txt fake_events.txt",
    "AfterFakeAttack arbiter::TableRow: combat_trace.txt",
    "AfterFakeAttack standoff::TableRow: standoff_probe.txt",
    "AfterHandToHand realhit::TableRow: parry_kick.txt",
    "AfterTanto challenge::TableRow: challenge.txt standoffs.txt",
    "AfterChallenge mushin::TableRow: mushin.txt",
    "AfterMushin sunshine::TableRow: sunshine.txt",
    "AfterMushin legendsworld::TableRow: legends_world.txt",
    "AfterMushin fightblur::TableRow: combat_fx.txt no_combat_fx.txt",
    "AfterFightBlur mushin::TableRow: mushin_wind.txt mushin_layers.txt",
    "AfterMushinLayers movesolve::TableRow: movement_probe.txt",
    "AfterKageKubi realhit::TableRow: ghost_host.txt",
    "AfterIai chihomura::TableRow: chi_homura.txt",
    "AfterIai grasstouch::TableRow: grass_touch.txt",
    "AfterIai raiken::TableRow: raiken.txt",
    "AfterIai ibuki::TableRow: ibuki.txt",
    "AfterIai legends::TableRow: legends_enemies.txt",
    "AfterMushinLock mushin::TableRow: no_guard_cut.txt",
    "AfterMushinLock realhit::TableRow: real_hits.txt",
    "AfterMushinLock attackers::TableRow: more_attackers.txt",
    "AfterMushinLock enemies::TableRow: more_enemies.txt intro_horde.txt",
    "AfterHorde blockhit::TableRow: parry_timing.txt",
    "AfterFirstPersonCameras blockhit::TableRow: parry_swing.txt pole_parry.txt",
    "AfterPoleParry realhit::TableRow: dodge_counter.txt tanto_impale.txt",
    "AfterTantoImpale blockhit::TableRow: recoil.txt recoil.txt",
    "AfterInfiniteArrows infiniteresolve::TableRow: infinite_resolve.txt",
    "AfterInfiniteArrows noglints::TableRow: no_glints.txt attack_tell.txt",
    "AfterInfiniteArrows arrows::TableRow: arrow_deflect.txt arrow_deflect.txt",
    "AfterArrowDeflect blockhit::TableRow: game_parry.txt",
    "AfterArrowDeflect hitlog::TableRow: hit_log.txt pair_trace.txt melee_tags.txt record_states.txt",
    "AfterNoKatana equipment::TableRow: equipment::ReadSwitch(dir)",
    "AfterViewNear cutsceneskip::TableRow: cutsceneskip::ReadSettings(dir)",
    "AfterViewNear skipseek::TableRow: skipseek::ReadSwitch(dir)",
    "AfterViewNear skipprobe::TableRow: skipprobe::ReadSwitch(dir)",
    "AfterViewNear mainmenu::TableRow: seamless::ReadSwitch(dir) mainmenu::ReadSwitch(dir)",
    "AfterViewNear occupation::TableRow: occupation::ReadSwitch(dir)",
    "AfterViewNear fortress::TableRow: fortress::ReadSwitch(dir)",
    "AfterViewNear raids::TableRow: raids::ReadSwitch(dir)",
    "AfterViewNear overrun::TableRow: overrun::ReadSwitch(dir)",
    "AfterViewNear territory::TableRow: territory::ReadSwitch(dir)",
    "AfterViewNear fortressreact::TableRow: fortressreact::ReadSwitch(dir)",
    "AfterViewNear quests::TableRow: quests::ReadSwitch(dir)",
    "AfterViewNear spawnzones::TableRow: spawnzones::ReadSwitch(dir)",
    "AfterViewNear stereoprofile::TableRow: stereo_profile.txt",
    "AfterViewNear gear::TableRow: gear::ReadSwitch(dir)",
    "AfterViewNear systemicdump::TableRow: systemicdump::ReadSwitch(dir)",
    "AfterViewNear jinbuffs::TableRow: jinbuffs::ReadSwitch(dir)",
    "AfterViewNear bigjump::TableRow: bigjump::ReadSwitch(dir)",
    "AfterViewNear wartable::TableRow: wartable::ReadSwitch(dir)",
    "AfterViewNear gameinv::TableRow: gameinv::ReadSwitch(dir)",
    "AfterViewNear storyprobe::TableRow: storyprobe::ReadSwitch(dir)",
    "AfterViewNear storystamp::TableRow: storystamp::ReadSwitch(dir)",
    "AfterViewNear tutorials::TableRow: tutorials::ReadSwitch(dir)",
    "AfterViewNear placejin::TableRow: placejin::ReadSwitch(dir)",
    "AfterViewNear spirit::TableRow: spirit::ReadSwitch(dir)",
    "AfterViewNear combatfxprobe::TableRow: combatfxprobe::ReadSwitch(dir)",
    "AfterViewNear itembanner::TableRow: itembanner::ReadSwitch(dir)",
    "AfterViewNear attacklunge::TableRow: attacklunge::ReadSwitch(dir)",
    "AfterViewNear appearance::TableRow: appearance::ReadSwitch(dir)",
    "AfterViewNear creator::TableRow: creator::ReadSwitch(dir)",
    "AfterViewNear spiritcreator::TableRow: spiritcreator::ReadSwitch(dir)",
    "AfterViewNear reinforce::TableRow: reinforce::ReadSwitch(dir)",
    "AfterViewNear villages::TableRow: villages::ReadSwitch(dir)",
    "AfterViewNear villagescapture::TableRow: villagescapture::ReadSwitch(dir)",
    "AfterViewNear craftbank::TableRow: craftbank::ReadSwitch(dir)",
    "AfterViewNear followerprobe::TableRow: followerprobe::ReadSwitch(dir)",
    "AfterViewNear corpseprobe::TableRow: corpseprobe::ReadSwitch(dir)",
    "AfterViewNear campaign::TableRow: campaign::ReadSwitch(dir)",
    "AfterViewNear economy::TableRow: economy::ReadSwitch(dir)",
    "AfterViewNear dialogue::TableRow: dialogue::ReadSwitch(dir)",
};

void TestControl(const std::string& root, bool print) {
    const std::string hub = ReadAll(root + "/src/game/CameraProbe.cpp");
    const std::string thread = Region(hub, "\nvoid ControlThread() {", "\n}");
    Check("control: thread found", thread.size() > 50000);
    std::vector<std::string> who;
    const std::vector<std::string> reads = ControlReads(root, thread, &who);
    if (print) {
        for (const std::string& r : reads) {
            std::string q;
            for (char ch : r) q += ch == '"' || ch == '\\' ? std::string("\\") + ch : std::string(1, ch);
            std::printf("    \"%s\",\n", q.c_str());
        }

    }
    // The same files, read in the same order, each by the same call with the same arguments, as
    // before P7: the moved reads now come from the rows' ReadSwitch at their points.
    Same("effective: control thread reads", reads, kControlBefore);

    // Since P7: the hub's switch points, in Feature.h's order, each called once.
    std::vector<std::string> points;
    for (const std::string& t : Tokens(thread, kSkip)) {
        if (t.rfind("feature::Table().ReadSwitches", 0) == 0) points.push_back(SwitchPointOf(t));
    }
    Same("control: the table's switch points", points, kSwitchPoints);
    // Every switch point is one of Feature.h's, in Feature.h's order, and every point a row
    // names is one of them.
    const std::string feature = ReadAll(root + "/src/feature/Feature.h");
    size_t at = feature.find("enum class SwitchPoint");
    for (const std::string& s : kSwitchPoints) {
        const size_t next = feature.find(" " + s + ",", at == std::string::npos ? 0 : at);
        Check(("switch point: " + s + " in Feature.h, in order").c_str(),
              at != std::string::npos && next != std::string::npos);
        at = next;
    }
    for (const auto& [row, ps] : RowReads(root)) {
        for (const std::string& s : ps) {
            Check(("switch point of " + row).c_str(),
                  std::find(kSwitchPoints.begin(), kSwitchPoints.end(), s) != kSwitchPoints.end());
        }
    }
    // Who reads what at each point: "<point> <row>: <its files>" (or, with none named here, the
    // calls that read them), in the run order.
    std::vector<std::string> byRow;
    std::string last;
    for (const std::string& w : who) {
        const size_t a = w.find(' '), b = w.find(' ', a + 1);
        const std::string key = w.substr(0, b), token = w.substr(b + 1);
        const bool file = token.size() > 4 && token.compare(token.size() - 4, 4, ".txt") == 0;
        if (key != last) {
            byRow.push_back(key + ":");
            last = key;
        }
        if (file) byRow.back() += " " + token;
    }
    for (std::string& r : byRow) {
        if (r.back() != ':') continue;
        const std::string key = r.substr(0, r.size() - 1) + " ";
        for (const std::string& w : who) {
            if (w.rfind(key, 0) == 0) r += " " + w.substr(key.size());
        }
    }
    if (print) {
        for (const std::string& r : byRow) std::printf("who: %s\n", r.c_str());
    }
    Same("control: who reads what at each point", byRow, kControlWho);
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
    TestControl(root, argc > 2 && std::string(argv[2]) == "print-control");
    std::printf("feature_order_selftest: %d checks, %d failed\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
