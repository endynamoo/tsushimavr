// Offline checks for the launcher (src/launcher/LauncherCore.h) and the files that the mod
// and the launcher share (src/core/ModSwitches.h). With the source folder, it also checks
// that the mod reads every setting the launcher writes, and that the uninstall script
// removes each of them.

#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <limits>
#include <set>
#include <string>

#include "core/ModSwitches.h"
#include "launcher/LauncherCore.h"

using namespace tsv::launcher;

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

constexpr float kNan = std::numeric_limits<float>::quiet_NaN();

const Setting* Find(const wchar_t* file) {
    for (const Setting& s : Settings()) {
        if (std::wcscmp(s.file, file) == 0) return &s;
    }
    return nullptr;
}

uint32_t ValueOf(const Values& values, const wchar_t* name, uint32_t missing = 999) {
    for (const auto& [key, value] : values) {
        if (std::wcscmp(key, name) == 0) return value;
    }
    return missing;
}

void TestTable() {
    std::set<std::wstring> files;
    for (const Setting& s : Settings()) {
        const std::wstring file = s.file;
        Check("table: each file once", files.insert(file).second);
        Check("table: a .txt file", file.size() > 4 && file.substr(file.size() - 4) == L".txt");
        Check("table: no_ files turn things off", (file.rfind(L"no_", 0) == 0) == (s.kind == Kind::Off));
        Check("table: a tab", s.tab != Tab::Count && TabName(s.tab)[0] != L'\0');
        Check("table: a label", s.label && s.label[0] != L'\0');
        Check("table: only switches that turn on are tested", !s.tested || s.kind == Kind::On);
        if (s.kind == Kind::Numbers) {
            Check("table: one or two numbers", s.count == 1 || s.count == 2);
            Check("table: the defaults are allowed", Problem(s, s.def).empty());
            for (int i = 0; i < s.count; ++i) {
                Check("table: a range", s.low[i] < s.high[i]);
            }
        } else {
            Check("table: no numbers for a switch", s.count == 0);
        }
    }
    Check("table: not the launcher's own files", !files.count(tsv::modswitch::kFlatFile) &&
                                                     !files.count(tsv::modswitch::kRuntimeFile));
    int tested = 0;
    for (const Setting& s : Settings()) tested += s.tested ? 1 : 0;
    Check("table: the tested settings", tested == 9);
    for (const wchar_t* file : {L"anchors.txt", L"open_hand.txt", L"fingers.txt", L"hand_touch.txt",
                                L"self_touch.txt", L"room_scale.txt", L"real_hits.txt",
                                L"physical_blocks.txt", L"stereo_on.txt"}) {
        Check("table: tested", Find(file) && Find(file)->tested);
    }
}

void TestFiles() {
    const Setting& on = *Find(L"real_hits.txt");
    const Setting& off = *Find(L"no_highlight.txt");
    const Setting& pull = *Find(L"force_pull_speed.txt");
    const Setting& curve = *Find(L"sword_curve.txt");
    Check("files: an On switch is off without its file", !FromFile(on, false, "").on);
    Check("files: and on with it, even empty", FromFile(on, true, "").on);
    Check("files: an Off switch is on without its file", FromFile(off, false, "").on);
    Check("files: and off with it", !FromFile(off, true, "").on);
    Check("files: On wants a file when on", FileWanted(on, FromFile(on, true, "")) &&
                                                !FileWanted(on, FromFile(on, false, "")));
    Check("files: Off wants one when off", FileWanted(off, FromFile(off, true, "")) &&
                                               !FileWanted(off, FromFile(off, false, "")));
    Check("files: a switch's file is empty", FileText(on, Default(on)).empty());
    // What Default shows, and what a fresh install has: exactly the tested settings.
    const Setting& realistic = *Find(L"realistic_grab.txt");
    Check("defaults: a tested On switch is on, with its file", Default(on).on && FileWanted(on, Default(on)));
    Check("defaults: an untested On switch is off", !Default(realistic).on && !FileWanted(realistic, Default(realistic)));
    Check("defaults: an Off switch is on", Default(off).on && !FileWanted(off, Default(off)));
    std::set<std::wstring> wanted;
    for (const Setting& s : Settings()) {
        if (FileWanted(s, Default(s))) wanted.insert(s.file);
        Check("defaults: a file only for a tested switch", FileWanted(s, Default(s)) == s.tested);
        Check("defaults: read back from their files",
              FromFile(s, FileWanted(s, Default(s)), FileText(s, Default(s))).on == Default(s).on);
    }
    Check("defaults: the nine tested files",
          wanted == std::set<std::wstring>{L"anchors.txt", L"open_hand.txt", L"fingers.txt", L"hand_touch.txt",
                                           L"self_touch.txt", L"room_scale.txt", L"real_hits.txt",
                                           L"physical_blocks.txt", L"stereo_on.txt"});
    Check("defaults: no file means the mod's own off, not the default",
          !FromFile(on, false, "").on && Default(on).on);

    Check("files: a number", FromFile(pull, true, "450").numbers[0] == 450.0f);
    Check("files: no file is the default", FromFile(pull, false, "450").numbers[0] == 290.0f);
    Check("files: no number is the default", FromFile(pull, true, "fast").numbers[0] == 290.0f);
    Check("files: too much is the default", FromFile(pull, true, "1000.5").numbers[0] == 290.0f);
    Check("files: the ends are allowed", FromFile(pull, true, "20").numbers[0] == 20.0f &&
                                             FromFile(pull, true, "1000").numbers[0] == 1000.0f);
    Check("files: the default needs no file", !FileWanted(pull, Default(pull)));
    Value v = Default(pull);
    v.numbers[0] = 412.5f;
    Check("files: another does", FileWanted(pull, v) && FileText(pull, v) == "412.5\n");
    Check("files: and is read back", FromFile(pull, true, FileText(pull, v)).numbers[0] == 412.5f);

    const Value two = FromFile(curve, true, "-800 30\r\n");
    Check("files: two numbers", two.numbers[0] == -800.0f && two.numbers[1] == 30.0f);
    Check("files: two are written", FileText(curve, two) == "-800 30\n");
    const Value one = FromFile(curve, true, "0");
    Check("files: the second is the default", one.numbers[0] == 0.0f && one.numbers[1] == 16.0f);
    Value second = Default(curve);
    second.numbers[1] = 20.0f;
    Check("files: a second that is not the default", FileWanted(curve, second));
}

void TestProblems() {
    const Setting& pull = *Find(L"force_pull_speed.txt");
    const Setting& curve = *Find(L"sword_curve.txt");
    const Setting& lift = *Find(L"elbow_lift.txt");
    const float fine[2] = {290.0f, 0.0f}, low[2] = {19.9f, 0.0f}, nan[2] = {kNan, 0.0f};
    Check("problem: none", Problem(pull, fine).empty());
    Check("problem: too low", !Problem(pull, low).empty());
    Check("problem: not a number", !Problem(pull, nan).empty());
    const float straight[2] = {0.0f, 16.0f}, bent[2] = {-150.0f, 16.0f}, tight[2] = {149.0f, 16.0f},
                small[2] = {-1.0f, 16.0f};
    Check("problem: straight", Problem(curve, straight).empty());
    Check("problem: 150 the other way", Problem(curve, bent).empty());
    Check("problem: not 149", !Problem(curve, tight).empty());
    Check("problem: nor -1", !Problem(curve, small).empty());
    const float apart[2] = {25.0f, 30.0f}, close[2] = {25.0f, 29.9f}, back[2] = {80.0f, 25.0f};
    Check("problem: 5 apart", Problem(lift, apart).empty());
    Check("problem: not 4.9 apart", !Problem(lift, close).empty());
    Check("problem: not the wrong way round", !Problem(lift, back).empty());
}

void TestSteam() {
    const std::string folders =
        "\"libraryfolders\"\n{\n\t\"0\"\n\t{\n\t\t\"path\"\t\t\"C:\\\\Program Files (x86)\\\\Steam\"\n"
        "\t\t\"apps\"\n\t\t{\n\t\t\t\"228980\"\t\t\"123\"\n\t\t}\n\t}\n\t\"1\"\n\t{\n"
        "\t\t\"path\"\t\t\"D:\\\\Games\\\\SteamLibrary\"\n\t}\n}\n";
    const auto paths = VdfValues(folders, "path");
    Check("steam: both libraries", paths.size() == 2);
    Check("steam: the first", paths.size() == 2 && paths[0] == "C:\\Program Files (x86)\\Steam");
    Check("steam: the second", paths.size() == 2 && paths[1] == "D:\\Games\\SteamLibrary");
    Check("steam: a section is not a value", VdfValues(folders, "apps").empty());
    const std::string manifest =
        "\"AppState\"\n{\n\t\"appid\"\t\t\"2215430\"\n"
        "\t\"installdir\"\t\t\"Ghost of Tsushima DIRECTOR'S CUT\"\n}\n";
    const auto dirs = VdfValues(manifest, "installdir");
    Check("steam: the game's folder", dirs.size() == 1 && dirs[0] == "Ghost of Tsushima DIRECTOR'S CUT");
    Check("steam: no such key", VdfValues(manifest, "nothing").empty());
    Check("steam: an unfinished value", VdfValues("\"path\" \"C:\\\\x", "path").empty());
    Check("steam: nothing", VdfValues("", "path").empty());
}

void TestRuntimes() {
    Check("runtime: Virtual Desktop",
          RuntimeName(L"C:\\Program Files\\Virtual Desktop Streamer\\OpenXR\\virtualdesktop-openxr.json") ==
              L"Virtual Desktop");
    Check("runtime: SteamVR",
          RuntimeName(L"C:\\Program Files (x86)\\Steam\\steamapps\\common\\SteamVR\\steamxr_win64.json") ==
              L"SteamVR");
    Check("runtime: Meta",
          RuntimeName(L"C:\\Program Files\\Oculus\\Support\\oculus-runtime\\oculus_openxr_64.json") ==
              L"Meta Quest Link");
    Check("runtime: Windows Mixed Reality",
          RuntimeName(L"C:\\WINDOWS\\system32\\MixedRealityRuntime.json") == L"Windows Mixed Reality");
    Check("runtime: another is its file", RuntimeName(L"D:\\xr\\mine.json") == L"mine.json");

    using tsv::modswitch::RuntimePath;
    Check("runtime file: a path", RuntimePath("C:\\a b\\x.json\n") == "C:\\a b\\x.json");
    Check("runtime file: a mark, quotes and spaces",
          RuntimePath("\xEF\xBB\xBF  \"C:\\x.JSON\" \r\nmore") == "C:\\x.JSON");
    Check("runtime file: not a manifest", RuntimePath("C:\\x.dll").empty());
    Check("runtime file: empty", RuntimePath("").empty() && RuntimePath("\r\n").empty());
    Check("runtime file: only the ending", RuntimePath(".json").empty());
}

void TestGraphics() {
    const auto& keys = GraphicsKeys();
    const auto known = [&](const Values& values) {
        for (const auto& [name, value] : values) {
            bool found = false;
            for (const wchar_t* key : keys) found |= std::wcscmp(key, name) == 0;
            if (!found) return false;
        }
        return true;
    };
    // The VR profile is tools/vr_graphics.ps1, which was tested.
    const Values vr = GraphicsValues(VrProfile(), true);
    Check("graphics: every value is kept first", known(vr));
    Check("graphics: borderless", ValueOf(vr, L"Fullscreen") == 1 && ValueOf(vr, L"ExclusiveFullscreen") == 0);
    Check("graphics: 2560 x 1440", ValueOf(vr, L"FullscreenWidth") == 2560 &&
                                       ValueOf(vr, L"FullscreenHeight") == 1440);
    Check("graphics: FSR native AA, no upscaling", ValueOf(vr, L"AA") == 5 && ValueOf(vr, L"UpscaleMethod") == 0);
    Check("graphics: Very High", ValueOf(vr, L"ShadowQuality") == 3 && ValueOf(vr, L"HairQuality") == 4 &&
                                     ValueOf(vr, L"ScreenSpaceReflections") == 3 &&
                                     ValueOf(vr, L"AmbientOcclusionQuality") == 2);
    Check("graphics: lens effects off", ValueOf(vr, L"DOFQuality") == 0 && ValueOf(vr, L"LensFlares") == 0 &&
                                            ValueOf(vr, L"MotionBlurScale") == 0);
    Check("graphics: no dynamic resolution in VR", ValueOf(vr, L"DynamicResolutionTargetFPS") == 0);

    Profile p = VrProfile();
    p.vsync = p.frameGen = true;
    p.upscaler = 1;
    const Values forced = GraphicsValues(p, true);
    Check("graphics: no V-Sync or frame generation in VR", ValueOf(forced, L"VSync") == 0 &&
                                                               ValueOf(forced, L"FrameGen") == 0 &&
                                                               ValueOf(forced, L"DLSSG") == 0);
    const Values flat = GraphicsValues(p, false);
    Check("graphics: but flat, they can be on", ValueOf(flat, L"VSync") == 1 && ValueOf(flat, L"FrameGen") == 1 &&
                                                    ValueOf(flat, L"DLSSG") == 1);
    Check("graphics: dynamic resolution is left alone flat",
          ValueOf(flat, L"DynamicResolutionTargetFPS") == 999);
    p.upscaler = 2;
    Check("graphics: DLSS frame generation only with DLSS", ValueOf(GraphicsValues(p, false), L"DLSSG") == 0);

    p = VrProfile();
    p.quality = Quality::Keep;
    p.lensOff = false;
    const Values keep = GraphicsValues(p, true);
    Check("graphics: the game's own quality is left", ValueOf(keep, L"TextureQuality") == 999 &&
                                                          ValueOf(keep, L"DOFQuality") == 999);
    p.quality = Quality::Lighter;
    const Values light = GraphicsValues(p, true);
    Check("graphics: lighter, as -Stereo", ValueOf(light, L"ShadowQuality") == 2 &&
                                              ValueOf(light, L"VolumetricFogQuality") == 1 &&
                                              ValueOf(light, L"ScreenSpaceReflections") == 1 &&
                                              ValueOf(light, L"ParticleLighting") == 1 &&
                                              ValueOf(light, L"TextureQuality") == 3);
    p.display = Display::Windowed;
    p.width = 1920;
    p.height = 1080;
    const Values window = GraphicsValues(p, false);
    Check("graphics: a window", known(window) && ValueOf(window, L"Fullscreen") == 0 &&
                                    ValueOf(window, L"WindowWidth") == 1920 &&
                                    ValueOf(window, L"UserWindowHeight") == 1080 &&
                                    ValueOf(window, L"FullscreenWidth") == 999);
    p.display = Display::Exclusive;
    Check("graphics: exclusive", ValueOf(GraphicsValues(p, false), L"ExclusiveFullscreen") == 1);
    Check("graphics: names for every value", sizeof(kUpscalers) / sizeof(*kUpscalers) == 4 &&
                                                 sizeof(kUpscaleQualities) / sizeof(*kUpscaleQualities) == 5 &&
                                                 sizeof(kAntiAliasing) / sizeof(*kAntiAliasing) == 7);
}

bool Same(const Profile& a, const Profile& b) {
    return ProfileText(a) == ProfileText(b);
}

void TestProfiles() {
    Profile p;
    p.own = true;
    p.display = Display::Windowed;
    p.width = 3840;
    p.height = 2160;
    p.upscaler = 3;
    p.upscale = 4;
    p.aa = 6;
    p.quality = Quality::Lighter;
    p.vsync = p.frameGen = true;
    p.lensOff = false;
    const Profile back = ProfileFrom(ProfileText(p), VrProfile());
    Check("profile: read back", Same(back, p) && back.own && back.display == Display::Windowed &&
                                    back.width == 3840 && back.upscale == 4 && back.vsync && !back.lensOff);
    Check("profile: the defaults read back", Same(ProfileFrom(ProfileText(VrProfile()), FlatProfile()), VrProfile()));
    Check("profile: flat is the player's own", FlatProfile().own && !VrProfile().own);
    const Profile fallback = FlatProfile();
    for (const wchar_t* bad : {L"", L"1 0 2560", L"0 3 2560 1440 0 3 5 1 0 0 1",
                               L"0 0 100 1440 0 3 5 1 0 0 1", L"0 0 2560 100 0 3 5 1 0 0 1",
                               L"0 0 20000 1440 0 3 5 1 0 0 1", L"0 0 2560 20000 0 3 5 1 0 0 1",
L"0 0 2560 1440 4 3 5 1 0 0 1",
                               L"0 0 2560 1440 0 5 5 1 0 0 1", L"0 0 2560 1440 0 3 7 1 0 0 1",
                               L"0 0 2560 1440 0 3 5 3 0 0 1", L"2 0 2560 1440 0 3 5 1 0 0 1",
                               L"0 0 2560 1440 0 3 5 1 0 0 2", L"a 0 2560 1440 0 3 5 1 0 0 1"}) {
        Check("profile: a bad line is the fallback", Same(ProfileFrom(bad, fallback), fallback));
    }
}

void TestPresets() {
    for (int t = 0; t < static_cast<int>(Tab::Count); ++t) {
        Check("pages: a hint for each", TabHint(static_cast<Tab>(t))[0] != L'\0');
    }
    std::set<std::wstring> lines;
    for (int i = 0; i < static_cast<int>(Preset::Count); ++i) {
        const Preset p = static_cast<Preset>(i);
        const PresetInfo info = PresetText(p);
        Check("preset: a name and a line", info.name[0] != L'\0' && info.line[0] != L'\0');
        Check("preset: each different", lines.insert(ProfileText(PresetProfile(p))).second ||
                                            p == Preset::Custom || p == Preset::Flat);
        const Profile profile = PresetProfile(p);
        Check("preset: a valid line", Same(ProfileFrom(ProfileText(profile), FlatProfile()), profile));
        Check("preset: VR graphics, not the player's own", !profile.own);
        const Values vr = GraphicsValues(profile, true);
        Check("preset: no V-Sync or frame generation in VR",
              ValueOf(vr, L"VSync") == 0 && ValueOf(vr, L"FrameGen") == 0 &&
                  ValueOf(vr, L"DynamicResolutionTargetFPS") == 0);
        Check("preset: lens effects off", ValueOf(vr, L"DOFQuality") == 0);
    }
    Check("preset: recommended is the tested profile",
          Same(PresetProfile(Preset::Recommended), VrProfile()) && PresetText(Preset::Recommended).tested);
    Check("preset: the others are not tested yet",
          !PresetText(Preset::Performance).tested && !PresetText(Preset::Quality).tested);
    Check("preset: performance is lighter and upscaled",
          PresetProfile(Preset::Performance).quality == Quality::Lighter &&
              PresetProfile(Preset::Performance).upscaler == 2);
    Check("preset: quality is 4K, upscaled",
          PresetProfile(Preset::Quality).width == 3840 && PresetProfile(Preset::Quality).upscaler == 2);
    for (Preset p : {Preset::Recommended, Preset::Performance, Preset::Quality}) {
        Check("match: each VR card finds itself", MatchPreset(PresetProfile(p), false) == p);
        Check("match: flat is flat whatever the VR graphics", MatchPreset(PresetProfile(p), true) == Preset::Flat);
    }
    Profile mine = VrProfile();
    mine.width = 1920;
    mine.height = 1080;
    Check("match: another resolution is custom", MatchPreset(mine, false) == Preset::Custom);
    mine = VrProfile();
    mine.lensOff = false;
    Check("match: lens effects on is custom", MatchPreset(mine, false) == Preset::Custom);
}

Facts AllThere() {
    Facts f;
    f.gameFound = true;
    f.build = Build::Supported;
    f.buildLabel = L"v1053.9.0623.1807";
    f.mod = true;
    f.loader = L"d3d12.dll";
    f.vigem = true;
    f.vcRuntime = true;
    f.runtimes = 2;
    f.activeRuntime = L"Virtual Desktop";
    return f;
}

const StatusCheck* FindCheck(const std::vector<StatusCheck>& checks, const wchar_t* what) {
    for (const auto& c : checks) {
        if (std::wcscmp(c.what, what) == 0) return &c;
    }
    return nullptr;
}

void TestStatus() {
    const auto ok = Checks(AllThere());
    Check("status: six checks", ok.size() == 6);
    bool allOk = true;
    for (const auto& c : ok) allOk &= c.level == Level::Ok && c.fix == Fix::None && !c.detail.empty();
    Check("status: all fine", allOk);
    Check("status: ready in VR", Blockers(ok, false) == 0 && Summary(ok, false) == L"Ready to play in VR.");
    Check("status: ready flat", Summary(ok, true) == L"Ready to play flat.");
    Check("status: the runtime by name", ok.back().detail.find(L"Virtual Desktop") != std::wstring::npos);

    Facts f = AllThere();
    f.gameFound = false;
    const auto none = Checks(f);
    Check("status: no game is one check", none.size() == 1 && none[0].fix == Fix::Browse);
    Check("status: no game stops flat too", Blockers(none, true) == 1 && Summary(none, true) == L"Find the game first.");

    f = AllThere();
    f.vigem = false;
    f.vcRuntime = false;
    const auto two = Checks(f);
    Check("status: ViGEmBus has a download", FindCheck(two, L"ViGEmBus") &&
                                                 FindCheck(two, L"ViGEmBus")->fix == Fix::GetVigem);
    Check("status: so does the runtime", FindCheck(two, L"Visual C++") &&
                                             FindCheck(two, L"Visual C++")->fix == Fix::GetVcRuntime);
    Check("status: two to fix for VR", Blockers(two, false) == 2 &&
                                           Summary(two, false) == L"2 things to fix before playing in VR.");
    Check("status: but flat is fine", Blockers(two, true) == 0 && Summary(two, true) == L"Ready to play flat.");

    f = AllThere();
    f.mod = false;
    f.loader.clear();
    f.runtimes = 0;
    const auto install = Checks(f);
    Check("status: no mod points to the guide", FindCheck(install, L"The mod")->fix == Fix::InstallGuide);
    Check("status: nor loader", FindCheck(install, L"ASI loader")->fix == Fix::InstallGuide);
    Check("status: no runtime is a problem", FindCheck(install, L"Headset")->level == Level::Problem);
    Check("status: three to fix", Summary(install, false) == L"3 things to fix before playing in VR.");

    f = AllThere();
    f.build = Build::Other;
    const auto other = Checks(f);
    Check("status: another version stops VR", Blockers(other, false) == 1 && Blockers(other, true) == 0);
    Check("status: and names the supported one",
          other[0].detail.find(L"v1053.9.0623.1807") != std::wstring::npos);
    Check("status: one thing", Summary(other, false) == L"1 thing to fix before playing in VR.");

    f = AllThere();
    f.build = Build::Checking;
    f.running = true;
    const auto wait = Checks(f);
    Check("status: still checking", Summary(wait, false) == L"Checking...");
    Check("status: the running game is a note", wait.back().level == Level::Note && Blockers(wait, false) == 0);

    for (Fix fix : {Fix::Browse, Fix::OpenFolder, Fix::GetVigem, Fix::GetVcRuntime, Fix::InstallGuide}) {
        Check("fix: a label", FixLabel(fix)[0] != L'\0');
    }
    Check("fix: downloads are https", std::wcsncmp(FixUrl(Fix::GetVigem), L"https://", 8) == 0 &&
                                          std::wcsncmp(FixUrl(Fix::GetVcRuntime), L"https://", 8) == 0);
    Check("fix: no page for the others", FixUrl(Fix::Browse)[0] == L'\0' && FixUrl(Fix::None)[0] == L'\0');
}

void TestDiagnostics() {
    Check("log: the last two", LastLines("a\nb\nc\n", 2) == "b\nc");
    Check("log: CRLF", LastLines("a\r\nb\r\nc\r\n", 1) == "c");
    Check("log: fewer than asked", LastLines("a\nb", 5) == "a\nb");
    Check("log: nothing", LastLines("", 3).empty() && LastLines("\n\n", 3).empty());
    const std::string manifest =
        "\xEF\xBB\xBFTsushimaVR dev release\r\ncommit: 33cbe63a1b2c\r\nsubject: x\r\n";
    Check("release: the commit", ReleaseCommit(manifest) == "33cbe63a1b2c");
    Check("release: none", ReleaseCommit("").empty() && ReleaseCommit("subject: commit: abcdef12\n").empty());
    Check("release: too short", ReleaseCommit("commit: abc\n").empty());

    ReportInput in;
    in.release = L"33cbe63";
    Facts f = AllThere();
    f.vigem = false;
    in.checks = Checks(f);
    in.runtime = L"C:\\vd\\virtualdesktop-openxr.json";
    in.vr = PresetProfile(Preset::Performance);
    in.files = {L"real_hits.txt", L"room_scale.txt"};
    in.logTail = L"[12:00] hello";
    const std::wstring r = Report(in);
    const auto has = [&](const wchar_t* part) { return r.find(part) != std::wstring::npos; };
    Check("report: the release", has(L"release: 33cbe63"));
    Check("report: the mode", has(L"mode: VR"));
    Check("report: the runtime", has(L"virtualdesktop-openxr.json"));
    Check("report: the preset", has(L"VR graphics: Performance ("));
    Check("report: the problem", has(L"PROBLEM  ViGEmBus: Missing"));
    Check("report: the files", has(L"setting files: real_hits.txt room_scale.txt"));
    Check("report: the log", has(L"[12:00] hello"));
    ReportInput empty;
    const std::wstring e = Report(empty);
    Check("report: a development build with no log",
          e.find(L"development build") != std::wstring::npos && e.find(L"no log yet") != std::wstring::npos &&
              e.find(L"setting files: none") != std::wstring::npos);
}

std::string ReadAll(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
}

std::string Narrow(const std::wstring& text) {
    std::string out;  // the names are ASCII
    for (const wchar_t c : text) out += static_cast<char>(c);
    return out;
}

// The mod reads every file that the launcher writes, and the uninstall script removes it.
void TestSource(const char* root) {
    namespace fs = std::filesystem;
    std::string source;
    for (const auto& entry : fs::recursive_directory_iterator(fs::path(root) / "src")) {
        const std::string name = entry.path().filename().string();
        if (entry.is_regular_file() && name != "LauncherCore.h" &&
            (entry.path().extension() == ".cpp" || entry.path().extension() == ".h")) {
            source += ReadAll(entry.path());
        }
    }
    const std::string uninstall = ReadAll(fs::path(root) / "tools" / "uninstall.ps1");
    Check("source: found", source.size() > 100000 && !uninstall.empty());
    for (const Setting& s : Settings()) {
        const std::string file = Narrow(s.file);
        const bool read = source.find("L\"" + file + "\"") != std::string::npos;
        const bool removed = uninstall.find("'" + file + "'") != std::string::npos;
        if (!read) std::printf("  not read by the mod: %s\n", file.c_str());
        if (!removed) std::printf("  not removed by the uninstall script: %s\n", file.c_str());
        Check("source: the mod reads it", read);
        Check("source: the uninstall script removes it", removed);
    }
    for (const wchar_t* own : {tsv::modswitch::kFlatFile, tsv::modswitch::kRuntimeFile}) {
        Check("source: the uninstall script removes the launcher's files",
              uninstall.find("'" + Narrow(own) + "'") != std::string::npos);
    }
    Check("source: and its own", uninstall.find("'tsushimavr_launcher.ini'") != std::string::npos &&
                                     uninstall.find("'TsushimaVR.exe'") != std::string::npos &&
                                     uninstall.find("'tsushimavr.asi'") != std::string::npos);
    Check("source: it puts the kept settings back", uninstall.find("^original\\.") != std::string::npos);
}

}  // namespace

int main(int argc, char** argv) {
    TestTable();
    TestFiles();
    TestProblems();
    TestSteam();
    TestRuntimes();
    TestGraphics();
    TestProfiles();
    TestPresets();
    TestStatus();
    TestDiagnostics();
#ifdef TSUSHIMAVR_SOURCE_DIR
    TestSource(argc > 1 ? argv[1] : TSUSHIMAVR_SOURCE_DIR);
#else
    if (argc > 1) TestSource(argv[1]);
#endif
    std::printf("launcher: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
