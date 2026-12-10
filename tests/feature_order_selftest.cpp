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
//   build\bin\feature_order_selftest.exe [repo root]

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
        {"c.owner", "owner"},
        {"c.set", "set"},
        {"c.xrActive", "xr::Active()"},
        {"v.Dir()", "dir"},
        {"g_dir", "dir"},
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
            if (std::regex_search(rest, m, std::regex(R"(^\.([A-Za-z]+)\()"))) {
                out.push_back("feature::Table()." + m[1].str());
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

void TestHub(const std::string& root) {
    const std::string hub = ReadAll(root + "/src/game/CameraProbe.cpp");
    Check("hub: read", hub.size() > 100000);

    // Start(): every Install, in order (ordering that matters: enemydefend before fakeattack,
    // fakeattack before hitlog), then the table's own.
    Same("start: installs",
         Calls(Region(hub, "\nvoid Start(const std::wstring& moduleDir) {", "\nvoid Stop() {"), "Install", kSkip),
         {"infiniteresolve::Install", "noglints::Install", "smokeatpoint::Install", "chihomura::Install",
          "grasstouch::Install", "legends::Install", "mushin::InstallLayers", "movesolve::Install",
          "mushinloco::Install", "mushin::InstallStorm", "sunshine::Install", "syncstereo::Install",
          "upscale::Install", "groundray::Install", "roommove::Install", "realhit::Install",
          "damagepower::Install", "hitskill::Install", "gear::Install", "equipment::Install",
          "dismember::Install", "deathprobe::Install", "handinteract::Install", "ragdoll::Install",
          "enemyweapons::Install", "foreignweapon::Install", "blood::Install", "gash::Install",
          "headwear::Install", "enemydodge::Install", "enemydefend::Install", "enemyreaction::Install",
          "blockhit::Install", "arrows::Install", "fakeattack::Install", "hitlog::Install",
          "standoff::Install", "attackers::Install", "enemies::Install", "ghostclones::Install",
          "jutsu::Install", "sneak::InstallNotice"});

    // Stop(): the hand list of removals, in order, then the table's (reverse of its installs).
    Same("stop: removes",
         Calls(Region(hub, "\nvoid Stop() {", "\nbool TopUpGadget("), "", kSkip),
         {"autocal::Stop", "groundray::Remove", "roommove::Remove", "realhit::Remove", "deathprobe::Remove",
          "handinteract::Remove", "ragdoll::Remove", "foreignweapon::Remove", "enemyweapons::Remove",
          "enemydodge::Remove", "enemydefend::Remove", "enemyreaction::Remove", "blockhit::Remove",
          "hitlog::Remove", "chihomura::Remove", "grasstouch::Remove", "legends::Remove",
          "fakeattack::Remove", "standoff::Remove", "attackers::Remove", "enemies::Remove",
          "sneak::RemoveNotice", "infiniteresolve::Remove", "noglints::Remove", "jinbuffs::Remove",
          "systemicdump::Remove", "combatfxprobe::Remove", "feature::Table"});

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
    const size_t install = start.find("table.InstallAll(install)");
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

const std::vector<std::string> kRows = {
    "taskgate::TableRow",     "cutsceneskip::TableRow", "skipseek::TableRow",     "skipprobe::TableRow",
    "mainmenu::TableRow",     "occupation::TableRow",   "fortress::TableRow",     "overrun::TableRow",
    "gear::TableRow",         "battlefield::TableRow",  "worldlook::TableRow",    "sunshine::TableRow",
    "mushin::TableRow",       "legendsworld::TableRow", "chihomura::TableRow",    "grasstouch::TableRow",
    "fightblur::TableRow",    "challenge::TableRow",    "systemicdump::TableRow", "jinbuffs::TableRow",
    "storyprobe::TableRow",   "storystamp::TableRow",   "tutorials::TableRow",    "placejin::TableRow",
    "gamesound::TableRow",    "combatfxprobe::TableRow"};

void TestTable(const std::string& root) {
    const std::vector<std::string> rows = Rows(root);
    Check("table: read", !rows.empty());
    Same("table: rows", rows, kRows);
}

// Each row's class: the file it lives in (its namespace's FooGame.cpp).
std::string RowFile(const std::string& ns) {
    static const std::pair<const char*, const char*> kFiles[] = {
        {"taskgate", "TaskGraphGateGame"},   {"cutsceneskip", "CutsceneSkipGame"},
        {"skipseek", "SkipSeekProbe"},       {"skipprobe", "SkipProbeGame"},
        {"mainmenu", "MainMenuGame"},        {"occupation", "OccupationGame"},
        {"fortress", "FortressGame"},        {"overrun", "OverrunGame"},
        {"gear", "GearGame"},                {"battlefield", "BattlefieldDeadGame"},
        {"worldlook", "WorldLookGame"},      {"legendsworld", "LegendsWorldGame"},
        {"fightblur", "FightBlurGame"},      {"challenge", "ChallengeGame"},
        {"systemicdump", "SystemicDumpGame"}, {"jinbuffs", "JinBuffsGame"},
        {"storyprobe", "StoryProbeGame"},    {"storystamp", "StoryStampGame"},
        {"tutorials", "TutorialsGame"},      {"placejin", "PlaceJinGame"},
        {"gamesound", "GameSound"},          {"combatfxprobe", "CombatFxProbeGame"},
        {"sunshine", "SunshineGame"},        {"mushin", "Mushin"},
        {"chihomura", "ChiHomuraGame"},      {"grasstouch", "GrassTouchGame"},
    };
    for (const auto& [n, f] : kFiles) {
        if (ns == n) return std::string("/src/game/") + f + ".cpp";
    }
    return {};
}

// The calls one row's hook makes: the body of `hook` in the row's class (empty: no such hook).
std::vector<std::string> RowCalls(const std::string& root, const std::string& row, const std::string& hook) {
    const std::string ns = row.substr(0, row.find("::"));
    const std::string file = RowFile(ns);
    Check(("row: file of " + ns).c_str(), !file.empty());
    const std::string text = ReadAll(root + file);
    const size_t cls = text.find(": public feature::Feature {");
    Check(("row: class in " + file).c_str(), cls != std::string::npos);
    if (cls == std::string::npos) return {};
    const size_t end = text.find("\n};", cls);
    const std::string body = text.substr(cls, end - cls);
    const size_t at = body.find("void " + hook + "(");
    if (at == std::string::npos) return {};
    const size_t open = body.find('{', at);
    const size_t close = body.find("\n    }", open);
    return CallsWithArgs(body.substr(open, close - open), kSkip);
}

// The hub's calls with the table call expanded into its rows' calls, in table order.
std::vector<std::string> Effective(const std::string& root, const std::vector<std::string>& hubCalls,
                                   const std::string& hook) {
    static const std::pair<const char*, const char*> kHooks[] = {
        {"feature::Table().ReadSwitches", "ReadSwitch"}, {"feature::Table().Image", "OnImage"},
        {"feature::Table().BlendFirst", "OnBlendFirst"}, {"feature::Table().Blend", "OnBlend"},
    };
    std::vector<std::string> out;
    for (const std::string& c : hubCalls) {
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

void TestEffective(const std::string& root) {
    const std::string hub = ReadAll(root + "/src/game/CameraProbe.cpp");

    // The control thread: before P2, the hub's own lines (arguments as the hub wrote them,
    // normalised); the table's one row then (taskgraphgate) had no switch.
    Same("effective: switch reads",
         Effective(root, CallsWithArgs(Region(hub, "lastCalls = calls;", "cutscene_arms.txt"), kSkip), "ReadSwitch"),
         {"cutsceneskip::ReadSettings(dir)", "skipseek::ReadSwitch(dir)", "skipprobe::ReadSwitch(dir)",
          "seamless::ReadSwitch(dir)", "mainmenu::ReadSwitch(dir)", "occupation::ReadSwitch(dir)",
          "fortress::ReadSwitch(dir)", "overrun::ReadSwitch(dir)", "gear::ReadSwitch(dir)",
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
          "battlefield::NoteImage(gameplay, menu)", "worldlook::NoteImage(gameplay, cutscene, menu)",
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
}

}  // namespace

int main(int argc, char** argv) {
#ifdef TSUSHIMAVR_SOURCE_DIR
    const std::string root = argc > 1 ? argv[1] : TSUSHIMAVR_SOURCE_DIR;
#else
    const std::string root = argc > 1 ? argv[1] : ".";
#endif
    TestHub(root);
    TestTable(root);
    TestEffective(root);
    std::printf("feature_order_selftest: %d checks, %d failed\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
