// The golden order test (docs/FEATURE-BASE.md "Migration phases"): the hub's calls into the
// features, in today's order, read from src/game/CameraProbe.cpp. Every migration phase moves
// calls into the feature table (src/feature/Features.cpp) and must keep this order; a phase
// that moves a call updates its list here and the table's row together.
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

    // The control thread's switch block, in order, then the table's.
    Same("control: switch reads",
         Calls(Region(hub, "cutsceneskip::ReadSettings(g_dir);", "cutscene_arms.txt"), "", kSkip),
         {"cutsceneskip::ReadSettings", "skipseek::ReadSwitch", "skipprobe::ReadSwitch",
          "seamless::ReadSwitch", "mainmenu::ReadSwitch", "occupation::ReadSwitch", "fortress::ReadSwitch",
          "overrun::ReadSwitch", "gear::ReadSwitch", "systemicdump::ReadSwitch", "jinbuffs::ReadSwitch",
          "storyprobe::ReadSwitch", "storystamp::ReadSwitch", "tutorials::ReadSwitch",
          "placejin::ReadSwitch", "combatfxprobe::ReadSwitch", "feature::Table"});

    // OnSetPose: each image of the main view, in order, then the table's.
    Same("image: per-image calls",
         Calls(Region(hub, "    cutsceneskip::NoteImage(kind == CameraKind::Scripted", "g_lastView.store(view"), "",
               kSkip),
         {"cutsceneskip::NoteImage", "mainmenu::NoteImage", "seamless::NoteImage", "occupation::NoteImage",
          "fortress::NoteImage", "overrun::NoteImage", "battlefield::NoteImage", "worldlook::NoteImage",
          "legendsworld::NoteImage", "fightblur::NoteImage", "challenge::GameThreadStep",
          "systemicdump::NoteImage", "storyprobe::NoteImage", "storystamp::NoteImage", "tutorials::NoteImage",
          "placejin::NoteImage", "gamesound::Tick", "combatfxprobe::NoteImage", "feature::Table"});

    // OnSteadyBlend: the volume blend, in order, then the table's.
    Same("blend: calls",
         Calls(Region(hub, "\nvoid OnSteadyBlend(SafetyHookContext& ctx) {", "const bool inEyes"), "", kSkip),
         {"steady::LooksLikeSet", "fightblur::OnBlend", "xr::Active", "worldlook::Update", "sunshine::Tick",
          "mushin::ApplyWind", "mushin::ApplyStorm", "legendsworld::OnBlend", "chihomura::GameTick",
          "grasstouch::GameTick", "xr::Active", "feature::Table"});
}

void TestTable(const std::string& root) {
    // The table's rows, in order (src/feature/Features.cpp: its r.Add(&...) lines).
    const std::string table = ReadAll(root + "/src/feature/Features.cpp");
    Check("table: read", !table.empty());
    std::vector<std::string> rows;
    const std::regex add(R"(\br\.Add\(\s*&([A-Za-z0-9_:]+))");
    for (auto it = std::sregex_iterator(table.begin(), table.end(), add); it != std::sregex_iterator(); ++it) {
        rows.push_back((*it)[1].str());
    }
    Same("table: rows", rows, {"taskgate::TableRow"});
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
    std::printf("feature_order_selftest: %d checks, %d failed\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
