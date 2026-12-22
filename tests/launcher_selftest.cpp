// Offline checks for the launcher (src/launcher/LauncherCore.h) and the files that the mod
// and the launcher share (src/core/ModSwitches.h). With the source folder, it also checks
// that the mod reads every setting the launcher writes, and that the uninstall script
// removes each of them.

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <limits>
#include <set>
#include <string>

#include "core/LaunchProgress.h"
#include "core/ModSwitches.h"
#include "core/RunOverride.h"
#include "core/ShippedDefaults.h"
#include "game/HudHide.h"
#include "game/HudStyle.h"
#include "core/SwitchFiles.h"
#include "launcher/LauncherCore.h"
#include "launcher/LauncherArt.h"
#include "launcher/HeadsetPresets.h"
#include "launcher/ResolutionPicker.h"
#include "xr/FlatUi.h"
#include "xr/GameHud.h"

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
    // 9, 14 from the fights of 2026-12-02, and 7 of 2026-12-03 (enemies and VR swings, horse);
    // for the alpha the owner's five camera and stereo files, and not infinite_arrows.txt;
    // and standoffs.txt (challenge.txt since 2026-12-08) and blade_wipe.txt (on by default, the
    // owner's rule); prop_hits.txt (2026-12-04).
    // intro_horde.txt (2026-12-04, on by default: the owner's rule). tanto.txt (2026-12-04).
    // mushin.txt (2026-12-04, Mushin: on by default, the owner's rule). quiver_mesh.txt
    // (2026-12-06, on by default: the owner's rule). lunge.txt (2026-12-10, the attack lunge: on
    // by default, the owner's rule). raiken.txt (2026-12-11, Raiken: on by default, the owner's
    // rule). ibuki.txt (2026-12-11, Ibuki: the same). kanashibari.txt (2026-12-14, the secret
    // jutsu: the same). jutsu_loadout.txt (2026-12-14, the jutsu loadout: the same).
    // guard_stagger.txt (2026-12-17, guards that wear and break: the same). hit_react.txt and
    // shield_stop.txt (2026-12-17, the struck bone gives; solid shields: the same). blade_body.txt
    // (2026-12-17, solid enemies: the same).
    // skill_tree.txt (2026-12-17, the skill tree: the same).
    // voice_slow.txt (2026-12-14, the enemy voices in the slow motion: the same).
    // shield_sounds.txt (2026-12-17, a held shield's own sounds: the same).
    // urami.txt and sumigakure.txt (2026-12-17, the onryō's blade and ink smoke: the same).
    // gofu.txt and hitodama.txt (2026-12-17, the Spirit school's shield and heal: the same).
    // onibi.txt and tsukumo.txt (2026-12-17, the onryō's thrown arts: the same). ikazuchi.txt (2026-12-16,
    // the lightning jutsu: the same). enemy_react.txt (2026-12-18, one answer and one outcome a swing,
    // the enemies' soft parry: the same).
    Check("table: the tested settings", tested == 63);
    for (const wchar_t* file : {L"anchors.txt", L"open_hand.txt", L"fingers.txt", L"hand_touch.txt",
                                L"self_touch.txt", L"room_scale.txt", L"real_hits.txt",
                                L"physical_blocks.txt", L"stereo_on.txt"}) {
        Check("table: tested", Find(file) && Find(file)->tested);
    }
}

bool InList(const std::vector<const wchar_t*>& list, const wchar_t* file) {
    for (const wchar_t* f : list) {
        if (std::wcscmp(f, file) == 0) return true;
    }
    return false;
}

const DebugPreset* FindPreset(const wchar_t* name) {
    for (const DebugPreset& p : DebugPresets()) {
        if (std::wcscmp(p.name, name) == 0) return &p;
    }
    return nullptr;
}

// The Debug tab: diagnostics only, off by default, never tested, with presets.
void TestDebug() {
    std::set<std::wstring> files;
    int groups[static_cast<int>(DebugGroup::Count)] = {};
    for (const DebugSwitch& d : DebugSwitches()) {
        const std::wstring file = d.file;
        Check("debug: each file once", files.insert(file).second);
        Check("debug: a group", d.group != DebugGroup::Count && DebugGroupName(d.group)[0] != L'\0');
        Check("debug: says what it logs", d.what && std::wcslen(d.what) > 20);
        Check("debug: not a development switch", !InList(DevSwitches(), d.file));
        if (d.group != DebugGroup::Count) ++groups[static_cast<int>(d.group)];
        const Setting* s = Find(d.file);
        Check("debug: on the Debug tab", s && s->tab == Tab::Debug);
        Check("debug: a switch that turns on", s && s->kind == Kind::On && s->count == 0 && !s->content);
        Check("debug: never tested", s && !s->tested);
        Check("debug: never advanced (always shown)", s && !s->advanced);
        Check("debug: off by default", s && !Default(*s).on && !FileWanted(*s, Default(*s)));
        Check("debug: the label is what it logs", s && std::wcscmp(s->label, d.what) == 0);
    }
    for (int g = 0; g < static_cast<int>(DebugGroup::Count); ++g) {
        Check("debug: every group has a switch", groups[g] > 0);
    }
    for (const Setting& s : Settings()) {
        Check("debug: only diagnostics on the Debug tab", (s.tab == Tab::Debug) == (FindDebug(s.file) != nullptr));
        Check("debug: no development switch is a setting", !InList(DevSwitches(), s.file));
    }
    // What the bouts of 2026-12-03 used, and the new probes.
    for (const wchar_t* file : {L"pair_trace.txt", L"plan_probe.txt", L"wave_trace.txt", L"gadget_probe.txt",
                                L"hit_log.txt", L"melee_tags.txt", L"record_states.txt", L"rig_scan.txt",
                                L"enemy_scan.txt", L"draw_trace.txt", L"standoff_probe.txt", L"dred.txt",
                                L"combat_trace.txt", L"miss_mark.txt", L"sync_marks.txt", L"enemy_census.txt",
                                L"jin_states.txt"}) {
        Check("debug: listed", FindDebug(file) != nullptr);
    }
    Check("debug: a delay to try is not a diagnostic", !FindDebug(L"pose_latency.txt") &&
                                                           InList(DevSwitches(), L"pose_latency.txt"));
    // Mushin's gust of the game's wind (MushinWind.h): on without the file, so a development
    // switch (its words tune it, "off" turns it off), not a setting or a diagnostic.
    Check("dev: mushin_wind.txt", InList(DevSwitches(), L"mushin_wind.txt") &&
                                      !FindDebug(L"mushin_wind.txt") && !Find(L"mushin_wind.txt"));
    // The Eternal Sunshine switch (Sunshine.h): for testing and recording, a development switch.
    Check("dev: sunshine.txt", InList(DevSwitches(), L"sunshine.txt") &&
                                   !FindDebug(L"sunshine.txt") && !Find(L"sunshine.txt"));
    // Mushin's layers (MushinLayers.h): the defaults without the file, so a development switch.
    Check("dev: mushin_layers.txt", InList(DevSwitches(), L"mushin_layers.txt") &&
                                        !FindDebug(L"mushin_layers.txt") &&
                                        !Find(L"mushin_layers.txt"));
    // The presets.
    Check("presets: four", DebugPresets().size() == 4);
    for (const DebugPreset& p : DebugPresets()) {
        Check("presets: a name and what it is for", p.name[0] != L'\0' && p.what[0] != L'\0');
        std::set<std::wstring> in;
        for (const wchar_t* f : p.files) {
            Check("presets: only diagnostics", FindDebug(f) != nullptr);
            Check("presets: each file once", in.insert(f).second);
        }
        Check("presets: the video lines up with the log", p.files.empty() || PresetHas(p, L"sync_marks.txt"));
    }
    const DebugPreset* combat = FindPreset(L"Combat bout");
    const DebugPreset* ai = FindPreset(L"AI bout");
    const DebugPreset* body = FindPreset(L"Body bout");
    const DebugPreset* off = FindPreset(L"All debug off");
    Check("presets: the four by name", combat && ai && body && off);
    if (combat && ai && body && off) {
        for (const wchar_t* f : {L"hit_log.txt", L"melee_tags.txt", L"pair_trace.txt", L"plan_probe.txt",
                                 L"wave_trace.txt", L"combat_trace.txt"}) {
            Check("presets: a combat bout", PresetHas(*combat, f));
        }
        for (const wchar_t* f : {L"wave_trace.txt", L"pair_trace.txt", L"plan_probe.txt"}) {
            Check("presets: an AI bout", PresetHas(*ai, f));
        }
        for (const wchar_t* f : {L"record_states.txt", L"combat_trace.txt", L"jin_states.txt"}) {
            Check("presets: a body bout", PresetHas(*body, f));
        }
        Check("presets: all off is nothing", off->files.empty() && !PresetHas(*off, L"hit_log.txt"));
        Check("presets: a preset leaves out what it does not name", !PresetHas(*ai, L"hit_log.txt"));
    }
    // Safe mode sets the diagnostics aside too: a start that crashed may have been one of them.
    const std::vector<std::wstring> aside = SafeModeAside();
    bool hitLog = false;
    for (const std::wstring& f : aside) hitLog = hitLog || f == L"hit_log.txt";
    Check("debug: safe mode sets them aside", hitLog);
    // The tab.
    Check("debug: a tab of its own", std::wcscmp(TabName(Tab::Debug), L"Debug") == 0);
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
    const Setting& attackers = *Find(L"more_attackers.txt");
    Value tested = Default(attackers);
    tested.on = true;
    Check("files: one with tested numbers is made with them",
          attackers.tested && FileWanted(attackers, tested) && FileText(attackers, tested) == "11 8 0 1 11 3 8 4\narchers join\n");
    Check("files: and is on with any numbers", FromFile(attackers, true, "4 2\n").on);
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
    // The tested files are the defaults: as many as the table marks tested (40 for the alpha:
    // tanto.txt and Mushin; quiver_mesh.txt; lunge.txt).
    size_t testedCount = 0;
    for (const Setting& s : Settings()) testedCount += s.tested ? 1 : 0;
    Check("defaults: the tested files", wanted.size() == testedCount && testedCount == 63);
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

    // Auto calibration (docs/AUTO-CALIBRATION.md): the head anchor's three are measured.
    const Setting& boom = *Find(L"camera_boom.txt");
    Check("calibrated: the head anchor's three", boom.calibrated && Find(L"camera_eye.txt")->calibrated &&
                                                     Find(L"camera_up.txt")->calibrated);
    Check("calibrated: not the stereo's", !Find(L"stereo_ipd.txt")->calibrated &&
                                              !Find(L"stereo_toe.txt")->calibrated);
    {
        const Setting* more = Find(L"more_enemies.txt");
        Check("more_enemies.txt: the launcher has no numbers of its own (the mod owns them)",
              more && more->kind == Kind::On && !more->content);
    }
    const Setting& reach = *Find(L"reach.txt");
    Check("calibrated: no reach file by default", !FileWanted(reach, Default(reach)));
    const Value scaled = FromFile(reach, true, "0.92\n");
    Check("calibrated: the reach scale is read", scaled.numbers[0] == 0.92f && FileWanted(reach, scaled));
    Check("calibrated: a wild reach scale is the default", FromFile(reach, true, "3\n").numbers[0] == 1.0f);
    const Setting& gesture = *Find(L"auto_calibrate.txt");
    Check("calibrated: the gesture is off until tried", !gesture.tested && !Default(gesture).on);
    Check("calibrated: the launcher's request is a development switch", InList(DevSwitches(), kCalibrateFile));
    // Comfort's choices (turn_mode.txt, comfort_vignette.txt): no file is the first, each other
    // is its line, and a file with something else is kept as it is.
    const Setting* turn = Find(L"turn_mode.txt");
    const Setting* vignette = Find(L"comfort_vignette.txt");
    const Setting* fade = Find(L"snap_fade.txt");
    Check("comfort: the three settings", turn && vignette && fade);
    if (!turn || !vignette || !fade) return;
    Check("comfort: on the Movement tab", turn->tab == Tab::Movement && vignette->tab == Tab::Movement &&
                                              fade->tab == Tab::Movement);
    Check("comfort: choices", turn->kind == Kind::Choice && turn->choices && turn->choices->size() >= 3 &&
                                  vignette->kind == Kind::Choice && vignette->choices &&
                                  vignette->choices->size() == 4 && fade->kind == Kind::On);
    Check("comfort: off by default, with no file",
          Default(*turn).choice == 0 && !FileWanted(*turn, Default(*turn)) && Default(*vignette).choice == 0 &&
              !FileWanted(*vignette, Default(*vignette)) && !Default(*fade).on && !turn->tested &&
              !vignette->tested && !fade->tested);
    Check("comfort: the first choice has no file", !(*turn->choices)[0].text && !(*vignette->choices)[0].text);
    Check("comfort: no file is the first", FromFile(*turn, false, "").choice == 0);
    for (const Setting* s : {turn, vignette}) {
        for (size_t i = 1; i < s->choices->size(); ++i) {
            Value v = Default(*s);
            v.choice = static_cast<int>(i);
            const std::string text = FileText(*s, v);
            Check("comfort: each choice has its line", FileWanted(*s, v) && !text.empty() && text.back() == '\n');
            Check("comfort: and is read back", FromFile(*s, true, text).choice == static_cast<int>(i));
            Check("comfort: a label", (*s->choices)[i].label[0] != L'\0');
        }
    }
    Check("comfort: read in any case and spacing", FromFile(*turn, true, "  SNAP   45\r\n").choice == 2 &&
                                                       FromFile(*vignette, true, "High").choice == 3);
    const Value own = FromFile(*turn, true, "snap 40 fade\n");
    Check("comfort: another line is the player's own", own.choice == -1 && own.own == "snap 40 fade\n");
    Check("comfort: and is kept as it is", FileWanted(*turn, own) && FileText(*turn, own) == "snap 40 fade\n");
    Check("comfort: the choice key", ChoiceKey(" Snap\t30 \n") == "snap 30" && ChoiceKey("") == "");
    Check("comfort: not set aside in safe mode (not an On switch)", [&] {
        for (const std::wstring& f : SafeModeAside()) {
            if (f == L"turn_mode.txt" || f == L"comfort_vignette.txt") return false;
        }
        return true;
    }());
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

// The owner (2026-12-14): "I just get the same Very High preset each time." What a Play writes,
// value by value (PlanGraphics): the newest pick wins.
const PlannedValue* Planned(const std::vector<PlannedValue>& plan, const wchar_t* key) {
    for (const PlannedValue& p : plan) {
        if (std::wcscmp(p.key, key) == 0) return &p;
    }
    return nullptr;
}

void TestGraphicsPlan() {
    // The game's registry as the owner set it in the game at 09:58 (AO 0, fog 0, SSR 0).
    Values inGame;
    for (const wchar_t* key : GraphicsKeys()) inGame.push_back({key, 1});
    SetValue(&inGame, L"AmbientOcclusionQuality", 0);
    SetValue(&inGame, L"VolumetricFogQuality", 0);
    SetValue(&inGame, L"ScreenSpaceReflections", 0);
    SetValue(&inGame, L"ShadowQuality", 1);
    SetValue(&inGame, L"Fullscreen", 1);
    SetValue(&inGame, L"FrameGen", 1);

    GraphicsInputs in;
    in.profile = PresetProfile(Preset::Recommended);
    in.current = inGame;
    in.vrAa = VrAa::FsrNative;
    // The first Play (nothing recorded): the launcher's pick, Very High.
    auto plan = PlanGraphics(in);
    Check("plan: the first Play writes the pick (Very High shadows)",
          Planned(plan, L"ShadowQuality")->value == 3 && Planned(plan, L"ShadowQuality")->Write() &&
              Planned(plan, L"ShadowQuality")->source == GraphicsSource::Profile);
    Check("plan: VR needs Window and no frame generation, whatever the pick",
          Planned(plan, L"Fullscreen")->value == 0 && Planned(plan, L"FrameGen")->value == 0 &&
              Planned(plan, L"FrameGen")->source == GraphicsSource::VrNeeds);
    Check("plan: the VR upscaling (FSR native AA) over the profile's",
          Planned(plan, L"AA")->value == 5 && Planned(plan, L"UpscaleMethod")->value == 0 &&
              Planned(plan, L"AA")->source == GraphicsSource::VrUpscaling);
    Check("plan: only what the game has is written",
          [&] {
              GraphicsInputs few = in;
              few.current = {{L"ShadowQuality", 1}};
              const auto p = PlanGraphics(few);
              return Planned(p, L"ShadowQuality")->Write() && !Planned(p, L"TextureQuality")->Write() &&
                     !Planned(p, L"TextureQuality")->present;
          }());

    // What that Play left; then the player lowers AO and fog in the game's menu.
    Values left;
    for (const PlannedValue& p : plan) left.push_back({p.key, p.value});
    Values changed = left;
    SetValue(&changed, L"AmbientOcclusionQuality", 0);
    SetValue(&changed, L"VolumetricFogQuality", 0);
    GraphicsInputs next = in;
    next.current = changed;
    next.lastWritten = left;
    next.lastProfile = GraphicsSignature(in.profile, false);
    plan = PlanGraphics(next);
    Check("plan: the same pick keeps what was changed in the game (AO 0, fog 0)",
          Planned(plan, L"AmbientOcclusionQuality")->value == 0 && Planned(plan, L"VolumetricFogQuality")->value == 0 &&
              !Planned(plan, L"AmbientOcclusionQuality")->Write() &&
              Planned(plan, L"AmbientOcclusionQuality")->source == GraphicsSource::SetInGame);
    Check("plan: and the rest of the pick stays", Planned(plan, L"ShadowQuality")->value == 3 &&
                                                      !Planned(plan, L"ShadowQuality")->Write());
    // The game's own change to a VR need does not stand.
    SetValue(&next.current, L"FrameGen", 1);
    Check("plan: a VR need set in the game is set back", Planned(PlanGraphics(next), L"FrameGen")->value == 0);
    // A new pick in the launcher (Performance): it wins everywhere.
    next.profile = PresetProfile(Preset::Performance);
    plan = PlanGraphics(next);
    Check("plan: a new pick (Performance) wins over the game's changes",
          Planned(plan, L"ShadowQuality")->value == 2 && Planned(plan, L"VolumetricFogQuality")->value == 1 &&
              Planned(plan, L"AmbientOcclusionQuality")->value == kAoHbaoPlus &&
              Planned(plan, L"ShadowQuality")->source == GraphicsSource::Profile);
    Check("plan: Performance is a 1920 x 1080 window", Planned(plan, L"WindowWidth")->value == 1920);
    // The window fitted to the monitor is the same pick (pick, not profile, is compared).
    next.profile = PresetProfile(Preset::Recommended);
    next.profile.width = 2440;
    next.pick = GraphicsSignature(PresetProfile(Preset::Recommended), false);
    Check("plan: a window fitted to the monitor is still the same pick",
          Planned(PlanGraphics(next), L"AmbientOcclusionQuality")->value == 0);
    next.force = true;
    Check("plan: forced (Default), the pick wins", Planned(PlanGraphics(next), L"AmbientOcclusionQuality")->value == kAoHbaoPlus);
    // No SSAO in VR (owner, 2026-12-15): SSAO or SSAO+ set in the game becomes HBAO+; XeGTAO, HBAO+, none stay.
    for (uint32_t ao : {0u, 1u, 2u, 3u, 4u}) {
        GraphicsInputs g = next;
        g.force = false;
        g.pick.clear();
        g.profile = PresetProfile(Preset::Recommended);
        g.lastProfile = GraphicsSignature(g.profile, false);
        SetValue(&g.current, L"AmbientOcclusionQuality", ao);
        const auto p = PlanGraphics(g);
        const uint32_t want = AoIsSsao(ao) ? kAoHbaoPlus : ao;
        Check("plan: VR never keeps SSAO (HBAO+, XeGTAO or none)",
              Planned(p, L"AmbientOcclusionQuality")->value == want &&
                  (!AoIsSsao(ao) || Planned(p, L"AmbientOcclusionQuality")->source == GraphicsSource::VrNeeds));
        GraphicsInputs keepQ;
        keepQ.profile = VrProfile();
        keepQ.profile.quality = Quality::Keep;
        keepQ.current = g.current;
        const auto k = PlanGraphics(keepQ);
        Check("plan: Quality Keep in VR still turns SSAO into HBAO+",
              AoIsSsao(ao) ? (Planned(k, L"AmbientOcclusionQuality") && Planned(k, L"AmbientOcclusionQuality")->value == kAoHbaoPlus)
                           : Planned(k, L"AmbientOcclusionQuality") == nullptr);
    }

    // Keep my graphics in VR: the game's values as they are now (not the stale first snapshot).
    GraphicsInputs own;
    own.profile = VrProfile();
    own.profile.own = true;
    own.current = inGame;
    own.originals = left;  // a Very High snapshot, as the owner's original.* nearly is
    own.vrAa = VrAa::FsrNative;
    plan = PlanGraphics(own);
    Check("plan: Keep my graphics in VR keeps the game's values, not the old snapshot",
          Planned(plan, L"AmbientOcclusionQuality")->value == 0 && Planned(plan, L"ShadowQuality")->value == 1 &&
              !Planned(plan, L"ShadowQuality")->Write() &&
              Planned(plan, L"ShadowQuality")->source == GraphicsSource::KeptAsSet);
    Check("plan: Keep my graphics in VR still gets Window, no frame generation, the VR upscaling",
          Planned(plan, L"Fullscreen")->value == 0 && Planned(plan, L"FrameGen")->value == 0 &&
              Planned(plan, L"AA")->value == 5 && Planned(plan, L"DynamicResolutionTargetFPS")->value == 0);
    // Flat, Keep my graphics: the values from before the mod.
    own.flat = true;
    own.vrAa = VrAa::Keep;
    plan = PlanGraphics(own);
    Check("plan: Keep my graphics flat puts back the values from before the mod",
          Planned(plan, L"ShadowQuality")->value == 3 && Planned(plan, L"ShadowQuality")->source == GraphicsSource::Original &&
              Planned(plan, L"Fullscreen")->value == 0);
    Check("plan: flat sets no VR needs", Planned(plan, L"DynamicResolutionTargetFPS")->source == GraphicsSource::Original);
    // Quality Keep: the quality values are not touched at all.
    GraphicsInputs keep;
    keep.profile = VrProfile();
    keep.profile.quality = Quality::Keep;
    keep.current = inGame;
    plan = PlanGraphics(keep);
    Check("plan: Quality Keep leaves the game's quality", Planned(plan, L"ShadowQuality") == nullptr &&
                                                             Planned(plan, L"AmbientOcclusionQuality") == nullptr);
    // SMAA in VR keeps an AA that is off.
    keep.vrAa = VrAa::Smaa;
    keep.profile.aa = 0;
    Check("plan: SMAA keeps AA off", Planned(PlanGraphics(keep), L"AA")->value == 0);
    // The log line names the source and whether it was written.
    const PlannedValue shown{L"ShadowQuality", 3, GraphicsSource::Profile, true, 0};
    Check("plan: the log line", PlannedLine(shown) == "ShadowQuality 3 (the launcher's pick), written, was 0");
    Check("plan: signatures differ by mode", GraphicsSignature(VrProfile(), false) != GraphicsSignature(VrProfile(), true));
    Check("plan: unknown names are not taken", GraphicsKeyOf(L"Monitor") == nullptr &&
                                                  GraphicsKeyOf(L"AA") != nullptr);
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
    Check("graphics: Window, never Borderless or Fullscreen",
          ValueOf(vr, L"Fullscreen") == 0 && ValueOf(vr, L"ExclusiveFullscreen") == 0 &&
              ValueOf(vr, L"WindowMaximized") == 0 && ValueOf(vr, L"FullscreenWidth") == 999);
    Check("graphics: a 2560 x 1440 window", ValueOf(vr, L"WindowWidth") == 2560 &&
                                                ValueOf(vr, L"WindowHeight") == 1440);
    Check("graphics: SMAA (not temporal), no upscaling", ValueOf(vr, L"AA") == 1 && ValueOf(vr, L"UpscaleMethod") == 0);
    Check("graphics: Very High", ValueOf(vr, L"ShadowQuality") == 3 && ValueOf(vr, L"HairQuality") == 4 &&
                                     ValueOf(vr, L"ScreenSpaceReflections") == 3 &&
                                     ValueOf(vr, L"AmbientOcclusionQuality") == kAoHbaoPlus);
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
    // game-fg: the game's frame generation in VR where the mod runs it per eye; DLSS's never.
    const Values perEye = GraphicsValues(p, true, false, VrAa::FsrNative, true);
    // 2026-12-15 (owner): in VR the game's own menu picks frame generation: FrameGen is not written.
    Check("graphics: game-fg, FrameGen left to the game's menu in VR", ValueOf(perEye, L"FrameGen") == 999 &&
                                                                              ValueOf(perEye, L"DLSSG") == 0 &&
                                                                              ValueOf(perEye, L"VSync") == 0);
    Profile unticked = p;
    unticked.frameGen = false;
    Check("graphics: game-fg, unticked does not write it either", ValueOf(GraphicsValues(unticked, true, false, VrAa::FsrNative, true),
                                                           L"FrameGen") == 999);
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
    p.display = Display::Exclusive;  // an old profile line: still Window
    Check("graphics: an old Fullscreen profile is Window", ValueOf(GraphicsValues(p, false), L"ExclusiveFullscreen") == 0 &&
                                                               ValueOf(GraphicsValues(p, true), L"Fullscreen") == 0);
    p.display = Display::Borderless;
    Check("graphics: an old Borderless profile is Window", ValueOf(GraphicsValues(p, true), L"Fullscreen") == 0);
    Check("graphics: the display's one label", std::wstring(kDisplayLabel) == L"Window (VR draws its own view)");
    // The player's own settings in VR: kept, but Window.
    Values own = {{L"Fullscreen", 1}, {L"ExclusiveFullscreen", 1}, {L"WindowWidth", 1920}};
    WindowForVr(&own);
    Check("graphics: own settings in VR are Window", ValueOf(own, L"Fullscreen") == 0 &&
                                                         ValueOf(own, L"ExclusiveFullscreen") == 0 &&
                                                         ValueOf(own, L"WindowMaximized") == 0 &&
                                                         ValueOf(own, L"WindowWidth") == 1920);
    // The window inside the work area (a 2560 x 1440 monitor less a 40 px task bar, a 16 x 39 frame).
    const auto fit = WindowFit(2560, 1440, 2560, 1400, 16, 39);
    Check("graphics: a 1440p window on a 1440p monitor fits", fit.first <= 2544 && fit.second <= 1361 &&
                                                                fit.first % 8 == 0 && fit.second % 8 == 0 &&
                                                                fit.first >= 2400);
    Check("graphics: a window that fits is kept", WindowFit(1920, 1080, 2560, 1400, 16, 39) ==
                                                      std::make_pair(1920u, 1080u));
    Check("graphics: no work area, kept", WindowFit(2560, 1440, 0, 0, 16, 39) == std::make_pair(2560u, 1440u));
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
    Check("profile: an old Borderless line reads back as Window",
          ProfileFrom(L"0 0 2560 1440 0 3 1 1 0 0 1", FlatProfile()).display == Display::Windowed &&
              VrProfile().display == Display::Windowed);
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
    Check("preset: performance is lighter, 1080p, nothing temporal",
          PresetProfile(Preset::Performance).quality == Quality::Lighter &&
              PresetProfile(Preset::Performance).upscaler == 0 && PresetProfile(Preset::Performance).width == 1920);
    Check("preset: quality is 4K, nothing temporal",
          PresetProfile(Preset::Quality).width == 3840 && PresetProfile(Preset::Quality).upscaler == 0);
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
    Check("status: five checks (no Visual C++ runtime: it is static)", ok.size() == 5);
    bool allOk = true;
    for (const auto& c : ok) allOk &= c.level == Level::Ok && c.fix == Fix::None && !c.detail.empty();
    Check("status: all fine", allOk);
    Check("status: ready in VR", Blockers(ok, false) == 0 && Summary(ok, false) == L"Ready for VR");
    Check("status: ready flat", Summary(ok, true) == L"Ready, flat");
    Check("status: the runtime by name", ok.back().detail.find(L"Virtual Desktop") != std::wstring::npos);

    Facts f = AllThere();
    f.gameFound = false;
    const auto none = Checks(f);
    Check("status: no game is one check", none.size() == 1 && none[0].fix == Fix::Browse);
    Check("status: no game stops flat too", Blockers(none, true) == 1 && Summary(none, true) == L"Find the game");

    // ViGEmBus is legacy (2026-12-15): never needed; a note with its download only when
    // vr_input.txt asks for the virtual pad.
    f = AllThere();
    f.vigem = false;
    const auto noBus = Checks(f);
    Check("status: no ViGEmBus is fine for VR", Blockers(noBus, false) == 0 && !FindCheck(noBus, L"ViGEmBus") &&
                                                    FindCheck(noBus, L"Controllers") &&
                                                    FindCheck(noBus, L"Controllers")->level == Level::Ok);
    f.vigemAsked = true;
    const auto asked = Checks(f);
    Check("status: vigem asked, ViGEmBus missing: a note with a download, not a blocker",
          Blockers(asked, false) == 0 && FindCheck(asked, L"ViGEmBus") &&
              FindCheck(asked, L"ViGEmBus")->level == Level::Note &&
              FindCheck(asked, L"ViGEmBus")->fix == Fix::GetVigem && !FindCheck(asked, L"ViGEmBus")->needed);
    f.vigem = true;
    Check("status: vigem asked and installed", FindCheck(Checks(f), L"ViGEmBus") &&
                                                   FindCheck(Checks(f), L"ViGEmBus")->level == Level::Ok);

    f = AllThere();
    f.runtimes = 0;
    f.vcRuntime = false;
    const auto two = Checks(f);
    Check("status: no runtime check", !FindCheck(two, L"Visual C++"));
    Check("status: one to fix for VR", Blockers(two, false) == 1 &&
                                           Summary(two, false) == L"1 to fix");
    Check("status: but flat is fine", Blockers(two, true) == 0 && Summary(two, true) == L"Ready, flat");

    f = AllThere();
    f.mod = false;
    f.loader.clear();
    f.runtimes = 0;
    const auto install = Checks(f);
    Check("status: no mod points to the guide", FindCheck(install, L"Mod")->fix == Fix::InstallGuide);
    Check("status: nor loader", FindCheck(install, L"Loader")->fix == Fix::InstallGuide);
    Check("status: no runtime is a problem", FindCheck(install, L"Headset")->level == Level::Problem);
    Check("status: three to fix", Summary(install, false) == L"3 to fix");

    f = AllThere();
    f.build = Build::Other;
    const auto other = Checks(f);
    Check("status: another version stops VR", Blockers(other, false) == 1 && Blockers(other, true) == 0);
    Check("status: and names the supported one",
          other[0].detail.find(L"v1053.9.0623.1807") != std::wstring::npos);
    Check("status: one thing", Summary(other, false) == L"1 to fix");

    f = AllThere();
    f.build = Build::Checking;
    f.running = true;
    const auto wait = Checks(f);
    Check("status: still checking", Summary(wait, false) == L"Checking...");
    Check("status: the running game is a note", wait.back().level == Level::Note && Blockers(wait, false) == 0);

    // A release the launcher can install: the missing mod and loader point to Install, and the
    // update check has its own row (never one that stops VR).
    f = AllThere();
    f.mod = false;
    f.loader.clear();
    f.updateShown = true;
    f.updateText = L"Not installed. The latest release is v0.1.0-alpha-rc1.";
    f.updateFix = Fix::Install;
    const auto fresh = Checks(f);
    Check("status: no mod points to Install", FindCheck(fresh, L"Mod")->fix == Fix::Install &&
                                                  FindCheck(fresh, L"Loader")->fix == Fix::Install);
    Check("status: the release row", FindCheck(fresh, L"Release") && !FindCheck(fresh, L"Release")->needed &&
                                         FindCheck(fresh, L"Release")->fix == Fix::Install);
    Check("status: two to fix", Blockers(fresh, false) == 2);
    f = AllThere();
    f.updateShown = true;
    f.updateText = L"Update available";
    f.updateFix = Fix::Update;
    const auto update = Checks(f);
    Check("status: an update does not stop Play", Blockers(update, false) == 0 && FindCheck(update, L"Release")->fix == Fix::Update);
    Check("status: no row without a check", !FindCheck(ok, L"Release"));

    // The home screen: one line and one fix.
    const HomeStatus ready = Home(ok, false);
    Check("home: ready", ready.level == Level::Ok && ready.line == L"Ready for VR" && ready.fix == Fix::None);
    const HomeStatus first = Home(fresh, false);
    Check("home: the first problem with its fix", first.level == Level::Problem && first.fix == Fix::Install &&
                                                      first.line.find(L"Mod") == 0 &&
                                                      first.line.find(L"1 more") != std::wstring::npos);
    Check("home: flat ignores what VR needs", Home(two, true).level == Level::Ok && Home(two, true).line == L"Ready, flat");
    Check("home: no game", Home(none, true).fix == Fix::Browse);
    Check("home: checking", Home(wait, false).level == Level::Waiting);
    Check("home: one problem, no count", Home(two, false).line.find(L"more") == std::wstring::npos &&
                                             Home(two, false).line.find(L"Headset") == 0);

    for (Fix fix : {Fix::Browse, Fix::OpenFolder, Fix::GetVigem, Fix::GetVcRuntime, Fix::InstallGuide, Fix::Install,
                    Fix::Update}) {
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
    f.runtimes = 0;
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
    Check("report: the problem", has(L"PROBLEM  Headset: No OpenXR runtime"));
    Check("report: the files", has(L"setting files: real_hits.txt room_scale.txt"));
    Check("report: the log", has(L"[12:00] hello"));
    Check("report: no system lines unless given", !has(L"system:") && !has(L"before play:"));
    ReportInput empty;
    const std::wstring e = Report(empty);
    Check("report: a development build with no log",
          e.find(L"development build") != std::wstring::npos && e.find(L"no log yet") != std::wstring::npos &&
              e.find(L"setting files: none") != std::wstring::npos);

    // The System page's lines are in the one report: before Play with marks, then this PC.
    in.beforePlay = {{Level::Problem, L"", L"ViGEmBus is installed but not running"},
                     {Level::Note, L"", L"Also in the game folder: dxgi.dll (ReShade)"}};
    in.system = {{Level::Ok, L"Graphics card", L"AMD Radeon RX 9070 XT"},
                 {Level::Note, L"Last start", L"2026-12-03 21:00, did not close normally"}};
    const std::wstring s = Report(in);
    const auto at = [&](const wchar_t* part) { return s.find(part); };
    Check("report: before play", at(L"before play:\r\n  PROBLEM  ViGEmBus is installed but not running") !=
                                     std::wstring::npos &&
                                     at(L"  note  Also in the game folder: dxgi.dll") != std::wstring::npos);
    Check("report: the system", at(L"system:\r\n  Graphics card: AMD Radeon RX 9070 XT\r\n") != std::wstring::npos &&
                                    at(L"  Last start: 2026-12-03 21:00") != std::wstring::npos);
    Check("report: in order", at(L"checks:") < at(L"before play:") && at(L"before play:") < at(L"system:") &&
                                  at(L"system:") < at(L"setting files:") && at(L"setting files:") < at(L"[12:00] hello"));
}

// The version under the name.
// The ink look's pictures and strokes (LauncherArt.h, the owner 2026-12-18: the launcher in the VR
// menu's art style).
void TestLauncherArt() {
    namespace la = tsv::launcherart;
    Check("art: pictures baked", la::data::kPictureCount >= 20);
    std::set<std::string> names;
    for (const la::data::Picture& p : la::data::kPictures) {
        std::vector<uint8_t> bytes;
        Check("art: each picture decodes exactly", la::Bytes(p, &bytes) && bytes.size() == static_cast<size_t>(p.w) * p.h);
        Check("art: a name once", names.insert(p.name).second);
        size_t inked = 0;
        for (uint8_t b : bytes) inked += b != 0;
        Check("art: something painted", inked > bytes.size() / 200);
    }
    // Every name the launcher asks for is a picture.
    for (int page : {1, 2, 3, 4, 7}) {
        const la::Header h = la::HeaderOf(page);
        Check("art: a header's painting", la::Has(h.painting) && la::Find(h.painting)->kind == la::data::Kind::Header);
        Check("art: a header's seal and title", h.seal && *h.seal && h.title && *h.title);
        Check("art: a page's icon", la::Has(la::PageIcon(page)));
    }
    Check("art: no header for home", !*la::HeaderOf(0).title);
    for (int c = 0; c < 5; ++c) Check("art: a tab's icon", la::Has(la::TabIcon(c)));
    Check("art: the home paintings", la::Has(la::kHomeLeft) && la::Has(la::kHomeRight));
    for (const char* icon : {"resume", "controls", "settings", "previous", "learn", "reset", "equip", "map", "tales",
                             "satchel", "guide", "dummy", "drop", "more", "reigan", "quit", "charm", "game", "done"}) {
        Check("art: a button's icon", la::Has(icon) && la::Find(icon)->kind == la::data::Kind::Icon);
    }
    Check("art: unknown names", !la::Has("") && !la::Has("no such picture") && la::Render("nope", 10, 10, {}, {}).Empty());
    // A picture at a size: its shape kept, premultiplied (no channel over its alpha).
    const la::Image icon = la::Render("katana", 40, 30, la::kPaper, la::kVermilion);
    Check("art: fitted", icon.w == 30 && icon.h == 30 && icon.px.size() == 900u);
    const la::Image wide = la::Render("head_controls", 400, 400, la::kPaper, la::kVermilion);
    Check("art: a wide one keeps its shape", wide.w == 400 && wide.h == 64);
    bool premultiplied = true, any = false;
    for (const la::Image* im : {&icon, &wide}) {
        for (uint32_t v : im->px) {
            const uint32_t a = v >> 24;
            premultiplied = premultiplied && ((v >> 16) & 255) <= a && ((v >> 8) & 255) <= a && (v & 255) <= a;
            any = any || a > 200;
        }
    }
    Check("art: premultiplied", premultiplied);
    Check("art: solid ink somewhere", any);
    const la::Image big = la::Render("controls", 192, 192, la::kPaper, la::kVermilion);
    Check("art: grown past its bake", big.w == 192 && big.h == 192);
    // A button's stroke: solid in its middle, nothing at its very ends, the lit one redder.
    const la::Image plain = la::Stroke(200, 40, la::State::Plain, 1.0f), lit = la::Stroke(200, 40, la::State::Lit, 1.0f);
    const uint32_t middle = plain.px[20 * 200 + 100], litMiddle = lit.px[20 * 200 + 100];
    Check("art: a stroke's middle is solid", (middle >> 24) > 200 && (litMiddle >> 24) > 200);
    Check("art: a stroke's start is soft", (plain.px[20 * 200 + 0] >> 24) < (middle >> 24));
    Check("art: a stroke's end is frayed", (plain.px[20 * 200 + 199] >> 24) < 40);
    Check("art: lit is redder", ((litMiddle >> 16) & 255) > ((middle >> 16) & 255));
    Check("art: a stroke at 175%", la::Stroke(350, 70, la::State::Grey, 1.75f).px.size() == 350u * 70u);
    Check("art: no stroke of nothing", la::Stroke(0, 10, la::State::Plain, 1.0f).Empty());
    // The gold rule: pressed at its start, faded at its end.
    const la::Image rule = la::Rule(300, 5);
    Check("art: the rule", rule.w == 300 && rule.h == 5 && (rule.px[2 * 300 + 30] >> 24) > (rule.px[2 * 300 + 299] >> 24));
}

void TestVersionLine() {
    const std::string sha = "4f29bcb11edaa0ba4273bb43781b7e4b6a3fba2e";
    Check("version: a release candidate", VersionLine("v0.1.0-alpha-rc1", sha, "0.1.0") == L"Alpha 0.1.0 RC1  ·  build 4f29bcb");
    Check("version: an alpha", VersionLine("v0.2.0-alpha", sha, "0.1.0") == L"Alpha 0.2.0  ·  build 4f29bcb");
    Check("version: a beta", VersionLine("v1.0.0-beta.2", sha, "0.1.0") == L"Beta 1.0.0  ·  build 4f29bcb");
    Check("version: no tag: the build's own", VersionLine("", "8d99c4e", "0.1.0") == L"Alpha 0.1.0  ·  build 8d99c4e");
    Check("version: nothing known", VersionLine("", "", "0.1.0") == L"Alpha 0.1.0  ·  build dev");
    // From 0.3 on it is the beta (2026-12-18: the v0.3.x tags say no "beta").
    Check("version: 0.3 is the beta", VersionLine("v0.3.6", sha, "0.1.0") == L"Beta 0.3.6  ·  build 4f29bcb");
    Check("version: a named 0.3", VersionLine("v0.3.3-ryogan", sha, "0.1.0") == L"Beta 0.3.3  ·  build 4f29bcb");
    Check("version: a 0.3 build's own", VersionLine("", "8d99c4e", "0.3.6") == L"Beta 0.3.6  ·  build 8d99c4e");
    Check("version: 0.2 stays the alpha", VersionLine("v0.2.36", sha, "0.1.0") == L"Alpha 0.2.36  ·  build 4f29bcb");
    Check("version: a tag that is not a version", VersionLine("dev-20261203-faf12e0", "faf12e0", "0.1.0") ==
                                                      L"Alpha 0.1.0  ·  build faf12e0");
    Check("version: no parentheses", VersionLine("v0.1.0-alpha-rc1", sha, "0.1.0").find(L'(') == std::wstring::npos);
}

// The Headset list: plain names of the supported runtimes, no paths, no "Windows default".
void TestHeadsets() {
    const std::wstring vd = L"C:\\Program Files\\Virtual Desktop Streamer\\OpenXR\\virtualdesktop-openxr.json";
    const std::wstring steam = L"C:\\Program Files (x86)\\Steam\\steamapps\\common\\SteamVR\\steamxr_win64.json";
    const std::wstring meta = L"C:\\Program Files\\Oculus\\Support\\oculus-runtime\\oculus_openxr_64.json";
    const std::wstring pimax = L"C:\\Program Files\\Pimax\\Runtime\\pimax-openxr.json";
    const auto list = HeadsetList({steam, pimax, vd, meta}, vd);
    Check("headsets: the supported ones, in order", list.size() == 3 && list[0].name == L"Virtual Desktop" &&
                                                        list[1].name == L"SteamVR" && list[2].name == L"Meta Quest Link");
    bool plain = true;
    for (const HeadsetEntry& e : list) {
        plain = plain && e.name.find(L'\\') == std::wstring::npos && e.name.find(L"Windows") == std::wstring::npos &&
                e.name.find(L'(') == std::wstring::npos;
    }
    Check("headsets: plain names", plain);
    Check("headsets: Windows' active is shown first by default", HeadsetPick(list, L"", vd) == 0);
    Check("headsets: the player's choice", HeadsetPick(list, steam, vd) == 1);
    Check("headsets: a choice that is gone falls back to Windows'", HeadsetPick(list, L"C:\\gone.json", vd) == 0);
    Check("headsets: Windows' own needs no file", HeadsetRuntime(list, 0, vd).empty());
    Check("headsets: another is written", HeadsetRuntime(list, 1, vd) == steam && HeadsetRuntime(list, 2, vd) == meta);
    Check("headsets: out of range", HeadsetRuntime(list, -1, vd).empty() && HeadsetRuntime(list, 9, vd).empty());
    const auto other = HeadsetList({steam, pimax}, pimax);
    Check("headsets: an unsupported active one is still named", other.size() == 2 && other[1].name == L"Pimax" &&
                                                                    HeadsetPick(other, L"", pimax) == 1);
    Check("headsets: none", HeadsetList({}, L"").empty() && HeadsetPick({}, L"", L"") == -1);
    const auto twice = HeadsetList({steam, L"D:\\SteamVR\\steamxr_win64.json"}, L"D:\\SteamVR\\steamxr_win64.json");
    Check("headsets: one entry a name, Windows' path", twice.size() == 1 && twice[0].path == L"D:\\SteamVR\\steamxr_win64.json");
}

// Skip launcher: plays after a good start only, and opens the launcher for anything the
// player must see.
void TestSkip() {
    namespace progress = tsv::progress;
    Check("skip: the stage numbers", kStageFlat == static_cast<int>(progress::Stage::Flat) &&
                                         kStageFirstXrFrame == static_cast<int>(progress::Stage::FirstXrFrame));
    SkipInput in;
    in.enabled = true;
    in.gameFound = true;
    in.lastFound = true;
    in.lastStage = static_cast<int>(progress::Stage::FirstGameFrame);
    in.checks = Checks(AllThere());
    Check("skip: a good last start plays", DecideSkip(in) == SkipWhy::Skip && SkipText(SkipWhy::Skip).empty());
    SkipInput x = in;
    x.enabled = false;
    Check("skip: off", DecideSkip(x) == SkipWhy::Off && SkipText(SkipWhy::Off).empty());
    x = in;
    x.shift = true;
    Check("skip: Shift opens the launcher", DecideSkip(x) == SkipWhy::Shift);
    x = in;
    x.gameFound = false;
    Check("skip: no game", DecideSkip(x) == SkipWhy::NoGame);
    x = in;
    x.gameRunning = true;
    Check("skip: already running", DecideSkip(x) == SkipWhy::Running);
    x = in;
    x.stereoFailed = true;
    Check("skip: native stereo failed at the last start", DecideSkip(x) == SkipWhy::StereoFailed &&
                                                            !SkipText(SkipWhy::StereoFailed).empty());
    {
        tsv::syncstereo::Failure f;
        Check("stereo failure: none: no box", !ShowStereoFailure(f) && StereoFailureLine(f) == L"No failure on record");
        f.there = true;
        f.when = "2026-12-09 14:31:35";
        f.reason = "the pairs stopped for 30 s in play";
        Check("stereo failure: shown once", ShowStereoFailure(f));
        Check("stereo failure: the box says why and asks", StereoFailureBox(f).find(L"the pairs stopped") != std::wstring::npos &&
                                                             StereoFailureBox(f).find(L"To turn Native stereo off") != std::wstring::npos &&
                                                             StereoFailureBox(f).find(L"was closed") != std::wstring::npos);
        f.seen = true;
        Check("stereo failure: seen: no box, still on the System page",
              !ShowStereoFailure(f) && StereoFailureLine(f).find(L"(the game closed)") != std::wstring::npos);
    }
    x = in;
    x.lastFound = false;
    Check("skip: no start yet", DecideSkip(x) == SkipWhy::NoGoodStart);
    x = in;
    x.lastStage = static_cast<int>(progress::Stage::Session);
    Check("skip: a start that never reached the headset", DecideSkip(x) == SkipWhy::NoGoodStart);
    x = in;
    x.lastFailed = true;
    Check("skip: a failed start opens (safe mode)", DecideSkip(x) == SkipWhy::LastFailed);
    x = in;
    x.lastSafeMode = true;
    Check("skip: after safe mode", DecideSkip(x) == SkipWhy::SafeMode);
    x = in;
    x.checking = true;
    Check("skip: waits for the checks", DecideSkip(x) == SkipWhy::Wait && SkipText(SkipWhy::Wait).empty());
    x = in;
    x.offeredTag = L"v0.1.1";
    Check("skip: a new release is shown once", DecideSkip(x) == SkipWhy::Update);
    x.seenTag = L"v0.1.1";
    Check("skip: then it plays", DecideSkip(x) == SkipWhy::Skip);
    x = in;
    Facts f = AllThere();
    f.runtimes = 0;
    x.checks = Checks(f);
    Check("skip: something stops VR", DecideSkip(x) == SkipWhy::Blocked);
    x.flat = true;
    Check("skip: flat does not need what VR needs", DecideSkip(x) == SkipWhy::Skip);
    x.lastStage = static_cast<int>(progress::Stage::Flat);
    Check("skip: a flat start counts for flat", DecideSkip(x) == SkipWhy::Skip);
    x.flat = false;
    x.checks = Checks(AllThere());
    Check("skip: a flat start does not count for VR", DecideSkip(x) == SkipWhy::NoGoodStart);
    // The safe mode launcher: --safe or Shift; the first argument is the exe's own path.
    Check("start: normal", !StartModeFrom({L"TsushimaVR.exe"}, false).safe &&
                               SafeModeLine(StartModeFrom({L"TsushimaVR.exe"}, false)).empty());
    Check("start: --safe", StartModeFrom({L"TsushimaVR.exe", L"--safe"}, false).safe &&
                               !StartModeFrom({L"TsushimaVR.exe", L"--safe"}, false).shift);
    Check("start: /safe", StartModeFrom({L"TsushimaVR.exe", L"--page", L"1", L"/safe"}, false).safe);
    Check("start: Shift", StartModeFrom({L"TsushimaVR.exe"}, true).safe && StartModeFrom({L"TsushimaVR.exe"}, true).shift);
    Check("start: the exe's own path is not an argument", !StartModeFrom({L"--safe"}, false).safe);
    Check("start: not --safer", !StartModeFrom({L"x", L"--safer"}, false).safe);
    Check("start: says so", !SafeModeLine(StartModeFrom({L"x", L"--safe"}, false)).empty() &&
                                SafeModeLine(StartModeFrom({L"x"}, true)).find(L"Shift") != std::wstring::npos);
    {
        // In the safe mode launcher Skip launcher is off before the decision.
        SkipInput s = in;
        s.enabled = false;
        Check("start: safe never skips", DecideSkip(s) == SkipWhy::Off);
    }
    for (SkipWhy why : {SkipWhy::Shift, SkipWhy::NoGame, SkipWhy::Running, SkipWhy::NoGoodStart, SkipWhy::LastFailed,
                        SkipWhy::SafeMode, SkipWhy::Update, SkipWhy::Blocked}) {
        Check("skip: says why", !SkipText(why).empty());
    }
}

// The side bar: players see Controls, Graphics, System and Help; the Developer box (or
// launcher_dev.txt) adds Mod, the read-only list of the mod's switch files. Debug and Comfort
// are gone (2026-12-10: the launcher edits no mod setting). --page N keeps its old numbers.
void TestPages() {
    for (int i = 0; i < static_cast<int>(Page::Count); ++i) {
        const Page p = static_cast<Page>(i);
        Check("pages: a name", PageName(p)[0] != L'\0');
        const bool gone = p == Page::Debug || p == Page::Comfort;
        Check("pages: dev sees every page but Debug and Comfort", PageShown(p, true) == !gone);
        Check("pages: players see all but Mod, Debug and Comfort", PageShown(p, false) == (!gone && p != Page::Mod));
    }
    Check("pages: not Count", !PageShown(Page::Count, true) && !PageShown(Page::Count, false));
    Check("tree: Help and Mod are System's", SystemChild(Page::Help) && SystemChild(Page::Mod) &&
                                                 !SystemChild(Page::System));
    Check("tree: children hidden under Controls", !NavShown(Page::Mod, Page::Controls) &&
                                                     NavShown(Page::Graphics, Page::Controls));
    Check("tree: children shown in System and in each other", NavShown(Page::Help, Page::System) &&
                                                                 NavShown(Page::Mod, Page::Help));
    Check("pages: the old numbers", static_cast<int>(Page::Play) == 0 && static_cast<int>(Page::Graphics) == 1 &&
                                        static_cast<int>(Page::Mod) == 2 && static_cast<int>(Page::Help) == 3 &&
                                        static_cast<int>(Page::Controls) == 7);
    Check("pages: --page for players", OpenPage(0, false) == Page::Play && OpenPage(1, false) == Page::Graphics &&
                                           OpenPage(2, false) == Page::Play && OpenPage(3, false) == Page::Help &&
                                           OpenPage(4, false) == Page::System && OpenPage(5, false) == Page::Play &&
                                           OpenPage(6, false) == Page::Play && OpenPage(7, false) == Page::Controls);
    Check("pages: --page for dev", OpenPage(2, true) == Page::Mod && OpenPage(5, true) == Page::Play &&
                                       OpenPage(6, true) == Page::Play && OpenPage(4, true) == Page::System);
    Check("pages: --page out of range", OpenPage(-1, true) == Page::Play && OpenPage(8, true) == Page::Play &&
                                            OpenPage(99, false) == Page::Play);
    Check("pages: Play is home", !InSettings(Page::Play) && InSettings(Page::Graphics) && !InSettings(Page::Count));
    Check("settings: players' sections",
          SettingsPages(false) == std::vector<Page>{Page::Controls, Page::Graphics, Page::System, Page::Help});
    Check("settings: Developer adds Mod, last",
          SettingsPages(true) == std::vector<Page>{Page::Controls, Page::Graphics, Page::System, Page::Help, Page::Mod});
    // Every Debug row of Settings() has its switch (docs/MOD-SETTINGS.md and docs/DEBUG-TOOLS.md).
    for (const Setting& s : Settings()) {
        if (s.tab == Tab::Debug) Check("debug: a group for each row", FindDebug(s.file) != nullptr);
    }
}

std::string ReadAll(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
}

// The owner (2026-12-10): "The launcher should not have any access to any of the mod settings."
// That day an installed launcher of 2026-12-06 wrote "16 8 4" over more_enemies.txt at every Play.
// The rule, in the header (LauncherMayWrite) and in the launcher's source.
void TestNoModWrites(const char* root) {
    // Every switch file is the mod's, and the launcher may write none of them, nor one set aside.
    // But the player's picks (PlayerPickFiles): resolution.txt, from the Graphics page's
    // experimental Headset and Scale, and thumb_rest.txt, from the Controls page's Thumb rest pick
    // (the owner, 2026-12-12).
    // 2026-12-14 (the owner): the VR Frame generation box (fsr_framegen.txt) and the VR upscaling
    // pick (vr_aa.txt) on the Graphics page too.
    // game-fg: the VR Frame gen box is the game's own FrameGen now, so fsr_framegen.txt left the list.
    // 2026-12-18: the Blood pick under Play (blood.txt) too.
    Check("no writes: five player's picks, resolution, thumb_rest, native_stereo, vr_aa, blood",
          PlayerPickFiles().size() == 5 && LowerName(PlayerPickFiles()[0].file) == L"resolution.txt" &&
              LowerName(PlayerPickFiles()[4].file) == L"blood.txt" && LauncherMayWrite(L"C:\\Game\\blood.txt") &&
              !LauncherMayWrite(L"C:\\Game\\blood.txt.off") &&
              LowerName(PlayerPickFiles()[1].file) == L"thumb_rest.txt" &&
              LowerName(PlayerPickFiles()[2].file) == L"native_stereo.txt" &&
              LowerName(PlayerPickFiles()[3].file) == L"vr_aa.txt" &&
              LauncherMayWrite(L"C:\\Game\\resolution.txt") && LauncherMayWrite(L"C:\\Game\\RESOLUTION.TXT") &&
              LauncherMayWrite(L"C:\\Game\\thumb_rest.txt") && LauncherMayWrite(L"C:\\Game\\native_stereo.txt") &&
              !LauncherMayWrite(L"C:\\Game\\fsr_framegen.txt") && !LauncherMayWrite(L"C:\\Game\\game_fg.txt") &&
              LauncherMayWrite(L"C:\\Game\\vr_aa.txt"));
    Check("no writes: not fsr_framegen.txt or vr_aa.txt set aside",
          !LauncherMayWrite(L"C:\\Game\\fsr_framegen.txt.off") && !LauncherMayWrite(L"C:\\Game\\vr_aa.txt.off"));
    // The Graphics page (the owner, 2026-12-14): Headset and Scale first with what they do; the
    // FSR 4 recommendation; the VR upscaling pick reads each choice back, FSR recommended and the
    // other vendors marked not per eye yet; the VR Frame generation box only with native stereo
    // and an FSR.
    Check("graphics: the Headset and Scale intro", std::wstring(kHeadsetScaleIntro).find(L"how many pixels each eye renders") != std::wstring::npos &&
                                                       std::wstring(kHeadsetScaleIntro).find(L"100%") != std::wstring::npos);
    Check("graphics: FSR 4 recommended", std::wstring(kUpscaleRecommendation).rfind(L"Recommended: FSR 4 (tested).", 0) == 0 &&
                                             std::wstring(kUpscaleRecommendation).find(L"DLSS and XeSS per eye") != std::wstring::npos &&
                                             std::wstring(kUpscaleRecommendation).find(L"\U0001F9EA") != std::wstring::npos);
    Check("vr upscaling: no file is Automatic", VrAaIndex(false, "dlss\n") == 0);
    for (size_t i = 0; i < VrAaChoices().size(); ++i) {
        const char* text = VrAaChoices()[i].text;
        Check("vr upscaling: each choice reads back", VrAaIndex(text != nullptr, text ? text : "") == static_cast<int>(i));
    }
    {
        const auto label = [](VrAa aa) { return std::wstring(VrAaChoices()[static_cast<size_t>(aa)].label); };
        Check("vr upscaling: Automatic recommended, FSR tested", label(VrAa::Keep).find(L"recommended") != std::wstring::npos &&
                                                                    label(VrAa::Fsr).find(L"tested") != std::wstring::npos &&
                                                                    label(VrAa::FsrNative).find(L"tested") != std::wstring::npos);
        bool marked = true;
        for (VrAa aa : {VrAa::Dlss, VrAa::Dlaa, VrAa::Xess, VrAa::XessNative}) {
            marked = marked && label(aa).find(L"per eye") != std::wstring::npos &&
                     label(aa).find(L"\U0001F9EA") == 0 && label(aa).find(L"untested") != std::wstring::npos;
        }
        Check("vr upscaling: other vendors per eye, marked untested", marked);
    }
    Check("vr frame gen: native stereo and an FSR", FsrFrameGenAvailable(true, VrAa::FsrNative) &&
                                                        FsrFrameGenAvailable(true, VrAa::Fsr) &&
                                                        !FsrFrameGenAvailable(false, VrAa::FsrNative) &&
                                                        !FsrFrameGenAvailable(true, VrAa::Smaa) &&
                                                        !FsrFrameGenAvailable(true, VrAa::Dlss));
    Check("vr frame gen: the automatic choice with native stereo allows it",
          FsrFrameGenAvailable(true, ChooseVrAa(true, true, GpuKind::Amd, false).aa));
    Check("vr frame gen: the test tube, the game's per eye", std::wstring(kFrameGenVrLabel).find(L"\U0001F9EA") == 0 &&
                                                                 std::wstring(kFrameGenVrLabel).find(L"the game's, per eye") != std::wstring::npos &&
                                                                 std::wstring(kFrameGenVrTip).find(L"never lowered") != std::wstring::npos);
    Check("no writes: not native_stereo.txt set aside", !LauncherMayWrite(L"C:\\Game\\native_stereo.txt.off"));
    // The Native stereo pick (Graphics, 2026-12-12): marked experimental, with the SMAA note, and
    // each choice reads back as itself.
    Check("native stereo: no file is Off", NativeStereoIndex(false, "on\n") == 0);
    for (size_t i = 0; i < NativeStereoChoices().size(); ++i) {
        const char* text = NativeStereoChoices()[i].text;
        Check("native stereo: each choice reads back",
              NativeStereoIndex(text != nullptr, text ? text : "") == static_cast<int>(i));
    }
    Check("native stereo: off or another word is Off", NativeStereoIndex(true, "off\n") == 0 &&
                                                          NativeStereoIndex(true, "maybe\n") == 0);
    // The owner's headset-tested word set (2026-12-14, "bake it in") in both "On" picks;
    // shadow_probe (diagnostics) and fog_composite (not headset-tested) not in it.
    for (size_t i = 1; i < NativeStereoChoices().size(); ++i) {
        const std::string text(NativeStereoChoices()[i].text);
        bool all = true;
        for (const char* word : {"own_streams=1\n", "own_light=1\n", "sky_query=1\n", "eye_frustum=0\n",
                                 "occlusion_own=1\n", "present_key=frame\n", "pace=pair\n", "fog_history=1\n",
                                 "fog_rays=1\n", "own_proxy=1\n", "history_eyes=1\n", "lod_eye=right\n",
                                 "noise_hold=1\n", "occlusion_off=0\n", "history_cut=none\n", "fade_keep=1\n",
                                 "tile_left=0\n", "ss_shadows=0\n"}) {
            all = all && text.find(word) != std::string::npos;
        }
        Check("native stereo: the tested word set", all && text.find("shadow_probe") == std::string::npos &&
                                                        text.find("fog_composite") == std::string::npos);
    }
    Check("native stereo: on, and on fallback", std::string(NativeStereoChoices()[1].text).rfind("on\n", 0) == 0 &&
                                                    std::string(NativeStereoChoices()[2].text).rfind("on fallback\n", 0) == 0);
    Check("native stereo: the test tube and the SMAA note",
          std::wstring(kNativeStereoLabel).find(L"\U0001F9EA") == 0 &&
              std::wstring(kNativeStereoNote).find(L"Experimental") == 0 &&
              std::wstring(kNativeStereoNote).find(L"SMAA") != std::wstring::npos &&
              std::wstring(kNativeStereoNote).find(L"FSR per eye is its default") != std::wstring::npos);
    Check("utf8: a surrogate pair is one four-byte character", Utf8Of(L"\U0001F9EA x") == "\xF0\x9F\xA7\xAA x");
    Check("no writes: not thumb_rest.txt set aside", !LauncherMayWrite(L"C:\\Game\\thumb_rest.txt.off"));
    // The Thumb rest pick reads the file as the mod does (ThumbSense.h ParsePick), and its
    // choices write what the mod reads back.
    Check("thumb rest: no file is Yes", ThumbRestIndex(false, "no\n") == 0);
    Check("thumb rest: two choices, no Auto", ThumbRestChoices().size() == 2 &&
                                                  std::wstring(ThumbRestChoices()[0].label) == L"Yes");
    Check("thumb rest: an old auto reads as Yes", ThumbRestIndex(true, "auto\n") == 0);
    // "Check Thumb Rest Settings" under Play: only on a mismatch with the last run's report.
    Check("thumb warning: Yes on Touch: none", !ThumbRestWarning(false, "", "thumb_rest_controller=rest\n"));
    Check("thumb warning: Yes on Sense: shown", ThumbRestWarning(true, "yes\n", "guide_seen=1\nthumb_rest_controller=no_rest\n"));
    Check("thumb warning: No on Touch: shown", ThumbRestWarning(true, "no\n", "thumb_rest_controller=rest\n"));
    Check("thumb warning: No on Sense: none", !ThumbRestWarning(true, "no\n", "thumb_rest_controller=no_rest\n"));
    Check("thumb warning: no report yet: none", !ThumbRestWarning(true, "no\n", "") && !ThumbRestWarning(false, "", ""));
    for (size_t i = 0; i < ThumbRestChoices().size(); ++i) {
        const char* text = ThumbRestChoices()[i].text;
        Check("thumb rest: each choice reads back", ThumbRestIndex(text != nullptr, text ? text : "") == static_cast<int>(i));
    }
    Check("thumb rest: another word is Yes", ThumbRestIndex(true, "maybe\n") == 0);
    // The Blood pick (2026-12-18): Normal (no file), Max, None, one word each; each reads back, and
    // writing one keeps the file's other words.
    Check("blood: three one-word choices", BloodChoices().size() == 3 &&
                                               std::wstring(BloodChoices()[0].label) == L"Normal" &&
                                               BloodChoices()[0].text == nullptr &&
                                               std::wstring(BloodChoices()[1].label) == L"Max" &&
                                               std::wstring(BloodChoices()[2].label) == L"None" &&
                                               std::wstring(kBloodLabel) == L"Blood");
    Check("blood: no file is Normal", BloodIndex(false, "none\n") == 0 && BloodIndex(true, "") == 0);
    for (size_t i = 0; i < BloodChoices().size(); ++i) {
        const char* text = BloodChoices()[i].text;
        Check("blood: each choice reads back", BloodIndex(text != nullptr, text ? text : "") == static_cast<int>(i));
        Check("blood: each choice's file text", BloodFileText(false, "", static_cast<int>(i)) == (text ? text : ""));
        const std::string kept = BloodFileText(true, "max\nkatana 3\n", static_cast<int>(i));
        Check("blood: the other words kept", BloodIndex(true, kept) == static_cast<int>(i) &&
                                                 kept.find("katana 3\n") != std::string::npos);
    }
    Check("blood: bloodless reads as None", BloodIndex(true, "bloodless\n") == 2);
    Check("blood: the tip says what None keeps", std::wstring(kBloodTip).find(L"dismemberment still work") != std::wstring::npos);
    Check("no writes: not resolution.txt set aside", !LauncherMayWrite(L"C:\\Game\\resolution.txt.off"));
    for (const Setting& s : Settings()) {
        Check("no writes: a setting is a mod switch", IsModSwitch(s.file));
        bool pick = false;
        for (const LauncherFile& f : PlayerPickFiles()) pick = pick || LowerName(f.file) == LowerName(s.file);
        if (pick) continue;
        Check("no writes: never a setting's file", !LauncherMayWrite(std::wstring(L"C:\\Game\\") + s.file));
        Check("no writes: nor one set aside", !LauncherMayWrite(std::wstring(L"C:\\Game\\") + s.file + L".off"));
    }
    {
        const auto come = [](const char* known, const char* launcher) { return tsv::shipped::TextToCome(std::string(known), std::string(launcher), "slice.txt"); };
        Check("shipped: a switch read before the defaults are written has its text on the first start", come("", "") && std::string(come("", "")) == "kill\n");
        Check("shipped: one offered before and taken away stays away", !come("slice.txt\n", "") && !come("", "known=a.txt,slice.txt"));
    }
    for (const tsv::shipped::Default& d : tsv::shipped::All()) {
        Check("no writes: never a shipped default", !LauncherMayWrite(std::wstring(L"C:/Game/") + d.file));
    }
    // Development switches too, but the launcher's own command and record that the list names
    // (calibrate_now.txt, native_stereo_failed.txt: LauncherFiles).
    for (const wchar_t* dev : DevSwitches()) {
        bool own = false;
        for (const LauncherFile& f : LauncherFiles()) own = own || LowerName(f.file) == LowerName(dev);
        Check("no writes: never a development switch", own || !LauncherMayWrite(dev));
    }
    Check("no writes: any case", !LauncherMayWrite(L"C:\\Game\\MORE_ENEMIES.TXT"));
    Check("no writes: more_enemies.txt above all", !LauncherMayWrite(L"D:\\x\\more_enemies.txt"));
    Check("no writes: save.txt is the mod's (a shipped default)", !LauncherMayWrite(L"C:\\Game\\save.txt"));
    // What the launcher does write is its own, and none of it is a switch.
    for (const LauncherFile& f : LauncherFiles()) {
        Check("no writes: the launcher's own files", LauncherMayWrite(f.file));
        bool setting = false;
        for (const Setting& s : Settings()) setting = setting || LowerName(s.file) == LowerName(f.file);
        for (const tsv::shipped::Default& d : tsv::shipped::All()) setting = setting || LowerName(d.file) == LowerName(f.file);
        Check("no writes: none of the launcher's files is a setting or a shipped default", !setting);
        Check("no writes: each says why", f.why && f.why[0] != '\0');
    }
    Check("no writes: the launcher's file", LauncherMayWrite(L"C:\\Game\\tsushimavr_launcher.ini"));
    Check("no writes: a download is fine", LauncherMayWrite(L"C:\\Temp\\TsushimaVR-dev.zip"));
    // The developer's list: what a file says, read only.
    const Setting* more = nullptr;
    const Setting* noHighlight = nullptr;
    const Setting* upscale = nullptr;
    for (const Setting& s : Settings()) {
        if (std::wcscmp(s.file, L"more_enemies.txt") == 0) more = &s;
        if (std::wcscmp(s.file, L"no_highlight.txt") == 0) noHighlight = &s;
        if (std::wcscmp(s.file, L"upscale.txt") == 0) upscale = &s;
    }
    Check("list: an On switch", more && SwitchState(*more, true, "16 8 4\nperson 0\n") == L"on" &&
                                    SwitchState(*more, false, "") == L"off");
    Check("list: an Off switch", noHighlight && SwitchState(*noHighlight, true, "") == L"off" &&
                                     SwitchState(*noHighlight, false, "") == L"on");
    Check("list: a choice", upscale && SwitchState(*upscale, false, "") == L"default" &&
                                SwitchState(*upscale, true, "Sharpen 0.6\r\n") == L"set: sharpen 0.6");

    // docs/MOD-SETTINGS.md is the table's text (launcher_selftest --write-mod-settings <file>).
    namespace fs = std::filesystem;
    const std::string doc = ModSettingsDoc();
    for (const Setting& s : Settings()) {
        Check("doc: every switch", doc.find("`" + tsv::shipped::Narrow(s.file) + "`") != std::string::npos);
    }
    std::string committed = ReadAll(fs::path(root) / "docs" / "MOD-SETTINGS.md");
    committed.erase(std::remove(committed.begin(), committed.end(), '\r'), committed.end());
    if (committed != doc) std::printf("  docs/MOD-SETTINGS.md is out of date: launcher_selftest --write-mod-settings docs/MOD-SETTINGS.md\n");
    Check("doc: docs/MOD-SETTINGS.md is up to date", committed == doc);

    // The launcher's source: every write and removal goes through the guard, and nothing is left
    // of the code that wrote the settings at Save and Play (Settings() loops with SaveText,
    // FirstStart, OfferNewDefaults, the run-only boxes, safe mode's renames).
    const std::string launcher = ReadAll(fs::path(root) / "src" / "launcher" / "Launcher.cpp");
    Check("source: Launcher.cpp found", launcher.size() > 50000);
    const auto count = [&](const std::string& what) {
        size_t n = 0;
        for (size_t at = launcher.find(what); at != std::string::npos; at = launcher.find(what, at + 1)) ++n;
        return n;
    };
    for (const char* gone : {"SaveText(", "NewDefaults(", "FirstStart(", "g_runLines", "ResetSettings(",
                             "WithAutoLoad(", "PickResolution(", "CollectSettings("}) {
        if (count(gone)) std::printf("  Launcher.cpp still has %s\n", gone);
        Check("source: no code that wrote the mod's settings", count(gone) == 0);
    }
    const size_t writeText = launcher.find("bool WriteText(const std::wstring& path");
    const size_t remove = launcher.find("bool Remove(const std::wstring& path");
    Check("source: WriteText is guarded", writeText != std::string::npos &&
                                              launcher.find("LauncherMayWrite(path)", writeText) < writeText + 200);
    Check("source: Remove is guarded",
          remove != std::string::npos && launcher.find("LauncherMayWrite(path)", remove) < remove + 200);
    // Raw writes: WriteText's own, and --write-tested-settings (a scratch folder, never a game folder).
    Check("source: two raw file writes", count("std::ofstream") == 2);
    Check("source: the scratch-only check refuses a game folder", launcher.find("if (Exists(dir + kGameExe)) return 1;") != std::string::npos);
    // The one rename: putting back what a launcher before 2026-12-10 set aside in safe mode.
    Check("source: one rename, the old safe mode's put back", count("MoveFileExW(") == 1 &&
                                                                  launcher.find("MoveFileExW((path + L\".off\")") != std::string::npos);
    // Save and Play write no Settings() file: no loop over Settings() writes anything.
    for (size_t at = launcher.find("for (const Setting& s : Settings())"); at != std::string::npos;
         at = launcher.find("for (const Setting& s : Settings())", at + 1)) {
        const std::string body = launcher.substr(at, 240);
        const bool writes = body.find("WriteText(") != std::string::npos || body.find("Remove(") != std::string::npos;
        Check("source: a loop over Settings() writes nothing", !writes);
    }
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
    // Read by code that is on another branch until it is merged: the combat arbiter's trace.
    const std::set<std::string> pending = {"combat_trace.txt"};
    for (const Setting& s : Settings()) {
        const std::string file = Narrow(s.file);
        // A wide name, or a narrow one (WaveTrace.cpp builds its path with char).
        bool read = source.find("L\"" + file + "\"") != std::string::npos ||
                    source.find(" \"" + file + "\"") != std::string::npos ||
                    source.find("(\"" + file + "\"") != std::string::npos;
        const bool removed = uninstall.find("'" + file + "'") != std::string::npos;
        if (!read && pending.count(file)) {
            std::printf("  note: %s is read on another branch (not merged yet)\n", file.c_str());
            read = true;
        }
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
    // Every switch file the mod reads, the launcher's or not, wide or narrow, so that an
    // uninstall leaves none, and so that each is a setting, a diagnostic (the Debug tab) or a
    // development switch: a new switch has to be put in one of the three lists.
    std::set<std::string> known = {Narrow(tsv::modswitch::kFlatFile), Narrow(tsv::modswitch::kRuntimeFile),
                                   "safe_mode.txt", "tsushimavr_progress.txt",
                                   "tsushimavr_state.txt",   // the mod's own state (game/VrMenu.h guide_seen)
                                   "fortress_changes.txt",  // fortress.txt reoccupy's record (Fortress.h)
                                   "overrun_state.txt",     // overrun.txt's saves overrun and villager kinds (Overrun.h)
                                   "tsushimavr_shipped.txt",  // the mod's shipped switches offered (ShippedDefaults.h)
                                   "tsushimavr_migrated.txt",  // the switch files migrated to today's defaults (SwitchMigrate.h)
                                   "launcher_run.txt",        // the launcher's choices for one run (RunOverride.h)
                                   "save.txt",  // Your save, on Home (LauncherCore.h kSaveFile, game/ModSave.h)
                                   "tsushimavr_headset.txt"};  // the headset's eyes (HeadsetResolutionGame.cpp)
    for (const Setting& s : Settings()) known.insert(Narrow(s.file));
    for (const wchar_t* f : DevSwitches()) known.insert(Narrow(f));
    // As safe_mode.txt: the mod writes these itself after a crash in the driver's shader
    // compiler (core/LaunchProgress.h), and a player may write one by hand.
    for (const tsv::progress::OverlayPipeline& p : tsv::progress::kOverlayPipelines) {
        known.insert(Narrow(p.offFile));
    }
    std::set<std::string> found;
    for (size_t at = source.find('"'); at != std::string::npos; at = source.find('"', at + 1)) {
        size_t end = at + 1;
        while (end < source.size() && ((source[end] >= 'a' && source[end] <= 'z') ||
                                       (source[end] >= '0' && source[end] <= '9') || source[end] == '_')) {
            ++end;
        }
        if (end == at + 1 || source.compare(end, 5, ".txt\"") != 0) continue;
        const std::string file = source.substr(at + 1, end + 4 - (at + 1));
        if (!found.insert(file).second) continue;
        if (uninstall.find("'" + file + "'") == std::string::npos) {
            std::printf("  a switch the uninstall script leaves: %s\n", file.c_str());
            Check("source: the uninstall script removes every switch", false);
        }
        if (!known.count(file)) {
            std::printf("  a switch in no list (a setting, Debug, or DevSwitches in LauncherCore.h): %s\n",
                        file.c_str());
            Check("source: every switch is a setting, a diagnostic or a development switch", false);
        }
    }
    Check("source: switches found", found.size() > 100);
    Check("source: the mod reads skip_splash.txt", found.count("skip_splash.txt") == 1);
    Check("source: the uninstall script removes skip_splash.txt",
          uninstall.find("'skip_splash.txt'") != std::string::npos);
    Check("source: the mod reads kage_kubi.txt", found.count("kage_kubi.txt") == 1);
    Check("source: the uninstall script removes kage_kubi.txt",
          uninstall.find("'kage_kubi.txt'") != std::string::npos);
    // The frozen tutorial's buttons (FreezePrompt.h) have no switch file: nothing to ship or remove.
    const std::string freeze = ReadAll(fs::path(root) / "src" / "xr" / "FreezePrompt.h");
    Check("source: FreezePrompt.h found", !freeze.empty());
    Check("source: FreezePrompt has no switch file", freeze.find(".txt\"") == std::string::npos);
    // And every development switch is one the mod reads (a stale name is taken out).
    for (const wchar_t* f : DevSwitches()) {
        if (!found.count(Narrow(f))) std::printf("  a development switch the mod does not read: %s\n", Narrow(f).c_str());
        Check("source: development switches are read", found.count(Narrow(f)) == 1);
    }
}

}  // namespace

// Settings new to a folder get their defaults once (2026-12-04: an older build's folder
// never got the features added since).
// What a player's install turns on is never a probe (the owner, 2026-12-04: "users don't need
// debug probes"): no tested setting is on the Debug page or a development switch.
void TestNoProbesShipped() {
    for (const Setting& s : Settings()) {
        if (!s.tested) continue;
        Check("ship: no tested setting on the Debug page", s.tab != Tab::Debug);
        for (const wchar_t* dev : DevSwitches()) {
            Check("ship: no tested setting is a development switch", std::wcscmp(s.file, dev) != 0);
        }
        const std::wstring name = s.file;
        Check("ship: nothing named probe, trace or scan is on by default",
              name.find(L"probe") == std::wstring::npos && name.find(L"trace") == std::wstring::npos &&
                  name.find(L"scan") == std::wstring::npos);
    }
    // The switch files of 2026-12-04 are development knobs: the mod is on without them
    // (ViewNear.h, SteadyRender.h, Sneak.h), so a player's install never has one. Each is a
    // development switch, never a setting or a diagnostic, so the launcher never writes it.
    for (const wchar_t* knob : {L"view_near.txt", L"cutscene_dof.txt", L"sneak.txt", L"head_view.txt"}) {
        bool dev = false;
        for (const wchar_t* d : DevSwitches()) dev = dev || std::wcscmp(d, knob) == 0;
        Check("ship: today's knobs are development switches", dev);
        Check("ship: today's knobs are not diagnostics", FindDebug(knob) == nullptr);
        for (const Setting& s : Settings()) {
            Check("ship: today's knobs are not settings", std::wcscmp(s.file, knob) != 0);
        }
    }
    // hud.txt's keys for the prompts in the world (prompts, fight_clean, fight_radius,
    // prompts_ease: WorldUi.h) are on without the file: it is not in the tested settings, the
    // launcher makes it empty, and no tested setting's text carries those keys.
    const Setting* hud = nullptr;
    for (const Setting& s : Settings()) {
        if (std::wcscmp(s.file, L"hud.txt") == 0) hud = &s;
    }
    Check("ship: hud.txt is a setting", hud != nullptr);
    Check("ship: hud.txt is not in the tested settings", hud && !hud->tested && hud->content == nullptr);
    for (const Setting& s : Settings()) {
        if (!s.tested || !s.content) continue;
        Check("ship: no tested text has the prompts' keys",
              std::strstr(s.content, "prompts") == nullptr && std::strstr(s.content, "fight_") == nullptr);
    }
}

// Straight to the title (skip_splash.txt, game/SplashSkipGame.cpp): on with no file, so a
// player's install never needs one and the launcher never writes it. "off" in it, by hand,
// plays the boot movie again. A development switch, never a setting or a diagnostic.
void TestSplashSkip() {
    bool dev = false;
    for (const wchar_t* d : DevSwitches()) dev = dev || std::wcscmp(d, L"skip_splash.txt") == 0;
    Check("splash: skip_splash.txt is a development switch", dev);
    // Kage-Kubi (kage_kubi.txt, game/KageKubiGame.cpp): on with no file, the same kind of switch.
    bool kage = false;
    for (const wchar_t* d : DevSwitches()) kage = kage || std::wcscmp(d, L"kage_kubi.txt") == 0;
    Check("kage-kubi: kage_kubi.txt is a development switch", kage);
    Check("kage-kubi: not a diagnostic", FindDebug(L"kage_kubi.txt") == nullptr);
    for (const Setting& s : Settings()) {
        Check("kage-kubi: not a setting", std::wcscmp(s.file, L"kage_kubi.txt") != 0);
    }
    Check("splash: not a diagnostic", FindDebug(L"skip_splash.txt") == nullptr);
    for (const Setting& s : Settings()) {
        Check("splash: not a setting", std::wcscmp(s.file, L"skip_splash.txt") != 0);
    }
}

// The title's background in the Legends red (title_background.txt,
// game/TitleBackgroundGame.cpp): legends with no file, so a player's install never needs one
// and the launcher never writes it; "game" in it, by hand, keeps the game's background. A
// development switch, never a setting or a diagnostic. Its pipeline's off file is the mod's
// own, as the other overlays' (core/LaunchProgress.h).
void TestTitleBackground() {
    bool dev = false;
    for (const wchar_t* d : DevSwitches()) dev = dev || std::wcscmp(d, L"title_background.txt") == 0;
    Check("title background: title_background.txt is a development switch", dev);
    Check("title background: not a diagnostic", FindDebug(L"title_background.txt") == nullptr);
    for (const Setting& s : Settings()) {
        Check("title background: not a setting", std::wcscmp(s.file, L"title_background.txt") != 0);
    }
    bool pipeline = false;
    for (const tsv::progress::OverlayPipeline& p : tsv::progress::kOverlayPipelines) {
        pipeline = pipeline || (std::string(p.name) == "title_grade" &&
                                std::wcscmp(p.offFile, L"no_title_grade_pipeline.txt") == 0);
    }
    Check("title background: its pipeline can be left out like the other overlays", pipeline);
}

// Legends' real scene behind the title (title_scene.txt, game/TitleSceneGame.cpp): off with no
// file and only for a live test, so the launcher never writes it. A development switch, never
// a setting or a diagnostic.
void TestTitleScene() {
    bool dev = false;
    for (const wchar_t* d : DevSwitches()) dev = dev || std::wcscmp(d, L"title_scene.txt") == 0;
    Check("title scene: title_scene.txt is a development switch", dev);
    Check("title scene: not a diagnostic", FindDebug(L"title_scene.txt") == nullptr);
    for (const Setting& s : Settings()) {
        Check("title scene: not a setting", std::wcscmp(s.file, L"title_scene.txt") != 0);
    }
}

// The mod's own defaults (core/ShippedDefaults.h) and the launcher's one-run choices
// (core/RunOverride.h), 2026-12-09: the launcher never overwrites the mod.
void TestShipped() {
    namespace sh = tsv::shipped;
    namespace ro = tsv::runoverride;
    std::set<std::string> names;
    for (const sh::Default& d : sh::All()) {
        const std::string name = sh::Narrow(d.file);
        Check("shipped: each once", names.insert(name).second);
        Check("shipped: never an off switch", name.rfind("no_", 0) != 0);
        // save.txt: Home's Your save, not a Mod settings row (LauncherCore.h kSaveFile).
        bool listed = InList(DevSwitches(), d.file) || FindDebug(d.file) != nullptr ||
                      std::wcscmp(d.file, kSaveFile) == 0;
        for (const Setting& s : Settings()) {
            if (std::wcscmp(s.file, d.file) == 0) {
                listed = true;
                Check("shipped: a setting shipped is an On or Choice switch",
                      s.kind == Kind::On || s.kind == Kind::Choice);
            }
        }
        if (!listed) std::printf("  shipped but in no list: %s\n", name.c_str());
        Check("shipped: a setting, a diagnostic or a development switch", listed);
        for (const char* probe : {"sound_probe", "death_probe", "hud_trace", "eye_tag", "systemic_dump",
                                  "recording", "pad_cmd", "reach.txt", "turn_mode", "launcher_dev"}) {
            Check("shipped: no diagnostic, command or player's own", name.find(probe) == std::string::npos);
        }
    }
    Check("shipped: the owner's switches", names.size() > 50 && names.count("fortress.txt") &&
                                                names.count("more_enemies.txt") && names.count("ghost_host.txt"));
    for (const sh::Default& d : sh::All()) {
        if (sh::Narrow(d.file) == "more_enemies.txt") {
            Check("shipped: more_enemies.txt is the tested triple, the spawner on (person on again 2026-12-18)",
                  std::string(d.text) == "48 24 12 size 3 garrison 3\n");
        }
        if (sh::Narrow(d.file) == "fortress.txt") {
            Check("shipped: the fortress is retaken (being built: on)",
                  std::string(d.text).find("reoccupy") != std::string::npos);
        }
    }
    const auto none = [](size_t) { return false; };
    Check("shipped: a new folder gets them all", sh::ToWrite("", "", none).size() == sh::All().size());
    Check("shipped: a file there is the player's",
          sh::ToWrite("", "", [](size_t i) { return i == 0; }).size() == sh::All().size() - 1);
    Check("shipped: once offered, a removed file stays removed",
          sh::ToWrite("anchors.txt\nfortress.txt\n", "", none).size() == sh::All().size() - 2);
    Check("shipped: what the launcher offered stays as the player left it",
          sh::ToWrite("", "known=anchors.txt,real_hits.txt", none).size() == sh::All().size() - 2);
    Check("shipped: the launcher's known= line",
          sh::LauncherKnown("game=C:\\x\nknown=a.txt,b.txt\nflat=0\n") == "known=a.txt,b.txt");
    const std::string known = sh::KnownText("");
    Check("shipped: the record lists them all", sh::ToWrite(known, "", none).empty());
    Check("shipped: the record keeps what it had", sh::KnownText("old.txt").rfind("old.txt\n", 0) == 0 &&
                                                      sh::KnownText(known) == known);

    const std::vector<ro::Line> lines = ro::Parse("# note\nmore_enemies.txt off\r\nfoo.txt maybe\nbar.txt on # x\n");
    Check("run: two lines", lines.size() == 2);
    Check("run: off", ro::Find(lines, "more_enemies.txt") == ro::Say::Off);
    Check("run: on", ro::Find(lines, "bar.txt") == ro::Say::On);
    Check("run: other words are nothing", ro::Find(lines, "foo.txt") == ro::Say::None);
    Check("run: the last line wins",
          ro::Find(ro::Parse("a.txt on\na.txt off\n"), "a.txt") == ro::Say::Off);
    Check("run: written and read back", ro::Find(ro::Parse(ro::Text(lines)), "bar.txt") == ro::Say::On &&
                                            ro::Parse(ro::Text(lines)).size() == 2);
    // The launcher no longer writes the tested defaults (2026-12-10): every setting whose
    // default needs a file must be one the mod ships itself, or a new player would lose it.
    for (const Setting& s : Settings()) {
        if (s.tab == Tab::Debug || !FileWanted(s, Default(s))) continue;
        bool shipped = false;
        for (const sh::Default& d : sh::All()) shipped = shipped || std::wcscmp(d.file, s.file) == 0;
        if (!shipped) std::printf("  tested default the mod does not ship: %ls\n", s.file);
        Check("defaults: a tested default is shipped by the mod (the launcher writes none)", shipped);
    }
}

// The mod's one switch reader (core/SwitchFiles.h), 2026-12-09: the run's override first,
// then the mod's own file.
void TestSwitchFiles() {
    namespace fs = std::filesystem;
    namespace sw = tsv::switches;
    namespace ro = tsv::runoverride;
    const fs::path folder = fs::temp_directory_path() / ("tsv_switch_selftest_" + std::to_string(std::rand()));
    fs::create_directories(folder);
    const std::wstring dir = folder.wstring() + L"\\";
    const auto write = [&](const wchar_t* name, const std::string& text) {
        std::ofstream(dir + name, std::ios::binary) << text;
    };
    write(L"launcher_run.txt", "# test\nhas_off.txt off\nnone_on.txt on\n");
    write(L"has_off.txt", "1 2\r\n");
    write(L"has.txt", "3 4\r\n");
    const std::vector<ro::Line>& run = sw::Load(dir);
    Check("switch: launcher_run.txt read", run.size() == 2 && sw::Run().fromFile);
    Check("switch: launcher_run.txt taken away", !fs::exists(folder / "launcher_run.txt"));
    Check("switch: read once", sw::Load(dir).size() == 2);
    Check("switch: run off beats the file", !sw::SwitchOn(dir, L"has_off.txt"));
    Check("switch: run off: no text", sw::SwitchText(dir, L"has_off.txt").empty());
    Check("switch: run on with no file", sw::SwitchOn(dir, L"none_on.txt"));
    bool on = false;
    Check("switch: run on with no file: empty text, on",
          sw::SwitchText(dir, L"none_on.txt", &on).empty() && on);
    Check("switch: no override: the file", sw::SwitchOn(dir, L"has.txt") && sw::SwitchText(dir, L"has.txt") == "3 4\r\n");
    Check("switch: no override, no file", !sw::SwitchOn(dir, L"missing.txt"));
    Check("switch: a whole path", !sw::SwitchOnAt(dir + L"has_off.txt") && sw::SwitchOnAt(dir + L"none_on.txt") &&
                                      sw::SwitchTextAt(dir + L"has.txt") == "3 4\r\n");
    {
        sw::Stream off(dir, L"has_off.txt");
        Check("switch: stream off is false", !off);
        sw::Stream empty(dir, L"none_on.txt");
        Check("switch: stream on with no file is true and empty", static_cast<bool>(empty) && empty.str().empty());
        sw::Stream textMode(dir, L"has.txt");
        Check("switch: stream text mode drops \\r", std::string(std::istreambuf_iterator<char>(textMode), {}) == "3 4\n");
        sw::Stream binary(dir + L"has.txt", std::ios::binary);
        Check("switch: stream binary keeps \\r", std::string(std::istreambuf_iterator<char>(binary), {}) == "3 4\r\n");
        float a = 0.0f, b = 0.0f;
        sw::Stream numbers(dir, L"has.txt");
        Check("switch: stream numbers", (numbers >> a >> b) && a == 3.0f && b == 4.0f);
        Check("switch: stream of no file is false", !sw::Stream(dir, L"missing.txt"));
    }
    sw::SetRunForTest({{"has.txt", ro::Say::Off}, {"missing.txt", ro::Say::On}});
    Check("switch: the seam", !sw::SwitchOn(dir, L"has.txt") && sw::SwitchOn(dir, L"missing.txt") &&
                                  sw::SwitchOn(dir, L"has_off.txt"));
    sw::SetRunForTest({});
    Check("switch: no run: the files", sw::SwitchOn(dir, L"has.txt") && !sw::SwitchOn(dir, L"none_on.txt"));
    std::error_code ec;
    fs::remove_all(folder, ec);
}

// The VR anti-aliasing's automatic choice and the headset's preview (docs/UPSCALE.md,
// docs/HEADSET-RESOLUTION.md).
void TestGuardAndHeadset() {
    // The GPU from DXGI's vendor id and name.
    Check("vr aa: AMD", GpuKindOf(0x1002, L"AMD Radeon RX 9070 XT") == GpuKind::Amd);
    Check("vr aa: NVIDIA RTX and not", GpuKindOf(0x10DE, L"NVIDIA GeForce RTX 4080") == GpuKind::NvidiaRtx &&
                                         GpuKindOf(0x10DE, L"NVIDIA GeForce GTX 1080 Ti") == GpuKind::NvidiaOther);
    Check("vr aa: Intel Arc and not", GpuKindOf(0x8086, L"Intel(R) Arc(TM) B580 Graphics") == GpuKind::IntelArc &&
                                        GpuKindOf(0x8086, L"Intel(R) UHD Graphics 770") == GpuKind::IntelOther);
    Check("vr aa: others", GpuKindOf(0x1414, L"Microsoft Basic Render Driver") == GpuKind::Other);

    // native_stereo.txt's words, as the mod reads them.
    Check("vr aa: native stereo on", NativeStereoOn("on\n") && NativeStereoOn("# both eyes\nON\neyes=1\n") &&
                                         NativeStereoOn("sync=on") && NativeStereoOn("sync on\r\n") &&
                                         NativeStereoOn("on fallback\n") && NativeStereoOn("sync on fallback") &&
                                         NativeStereoOn("on quit\n"));
    Check("vr aa: native stereo not on with other second words",
          !NativeStereoOn("on fallbacks\n") && !NativeStereoOn("on fallback extra\n") && !NativeStereoOn("probe fallback\n"));
    {
        // The Picture tab's choice writes what the mod reads.
        const Setting* native = nullptr;
        for (const Setting& setting : Settings()) {
            if (std::wstring(setting.file) == L"native_stereo.txt") native = &setting;
        }
        Check("native stereo: a choice on the Picture tab", native && native->kind == Kind::Choice &&
                                                               native->tab == Tab::Picture && native->choices &&
                                                               native->choices->size() == 3 &&
                                                               !(*native->choices)[0].text &&
                                                               NativeStereoOn((*native->choices)[1].text) &&
                                                               NativeStereoOn((*native->choices)[2].text));
    }
    Check("vr aa: native stereo not on", !NativeStereoOn("") && !NativeStereoOn("probe\n") &&
                                             !NativeStereoOn("on\noff\n") && !NativeStereoOn("# on\n") &&
                                             !NativeStereoOn("depth_state=1\n") && !NativeStereoOn("eyes=on\n"));

    // The rule: native stereo -> the game's FSR native AA with FSR per eye (2026-12-14, the owner:
    // "looks great"); alternating eyes -> SMAA (the game keeps one history for both eyes).
    const auto pick = [](bool native, bool pairs, GpuKind gpu, bool high = false) {
        return ChooseVrAa(native, pairs, gpu, high).aa;
    };
    // By the card (2026-12-16): RTX DLAA with DLSS per eye, Arc XeAA with XeSS per eye (both 🧪),
    // the rest FSR per eye; a per-eye path the last run said failed falls back to FSR per eye.
    // 2026-12-16 (owner): Automatic keeps every card on FSR per eye until a tester confirms DLSS/XeSS per eye.
    Check("vr aa: by the card is off (FSR until confirmed)", !kAutoDlssPerEye && !kAutoXessPerEye);
    Check("vr aa: NVIDIA RTX and Intel Arc stay on FSR per eye", pick(true, false, GpuKind::NvidiaRtx) == VrAa::FsrNative &&
                                                                    pick(true, false, GpuKind::IntelArc) == VrAa::FsrNative);
    PerEyeFailures failed;
    failed.xess = true;
    Check("vr aa: a manual pick is over a failure",
          ChooseVrAa(true, false, GpuKind::IntelArc, false, VrAa::Xess, false, failed).aa == VrAa::Xess);
    {
        const PerEyeFailures none = PerEyeFailedInLog("upscale: xess: 10 s: ...\n");
        const PerEyeFailures both = PerEyeFailedInLog("x\nupscale: PER-EYE FAILED: xess (y)\nupscale: PER-EYE FAILED: dlss (z)\n");
        Check("vr aa: failures read from the log", !none.xess && !none.dlss && both.xess && both.dlss);
    }
    Check("vr aa: per-eye kinds", PerEyeKindOf(VrAa::Dlaa) == PerEyeKind::Dlss && PerEyeKindOf(VrAa::Dlss) == PerEyeKind::Dlss &&
                                      PerEyeKindOf(VrAa::XessNative) == PerEyeKind::Xess &&
                                      PerEyeKindOf(VrAa::Xess) == PerEyeKind::Xess &&
                                      PerEyeKindOf(VrAa::FsrNative) == PerEyeKind::Fsr &&
                                      PerEyeKindOf(VrAa::Smaa) == PerEyeKind::None);
    Check("vr aa: xess_native and xeaa", ParseVrAa("xess_native\n") == VrAa::XessNative && ParseVrAa("XeAA") == VrAa::XessNative);
    {
        Values v = {{L"AA", 1}, {L"UpscaleMethod", 2}};
        ApplyVrAa(VrAa::XessNative, &v);
        Check("vr aa: XeAA alone", ValueOf(v, L"AA") == 6 && ValueOf(v, L"UpscaleMethod") == 0);
    }
    // upscale.txt follows the card's per-eye upscaler.
    Check("upscale: native stereo writes the card's per eye",
          NativeUpscaleText(true, PerEyeKind::Dlss, "sharpen 0.6\n") == "dlss per_eye sharpen 0.3\n" &&
              NativeUpscaleText(true, PerEyeKind::Xess, "fsr per_eye sharpen 0.5\n") == "xess per_eye sharpen 0.5\n" &&
              NativeUpscaleText(true, PerEyeKind::Fsr, "dlss per_eye sharpen 0.4\n") == "fsr per_eye sharpen 0.4\n" &&
              NativeUpscaleText(true, PerEyeKind::Dlss, "dlss per_eye sharpen 0.4\n").empty() &&
              NativeUpscaleText(true, PerEyeKind::None, "dlss per_eye sharpen 0.4\n").empty() &&
              NativeUpscaleText(false, PerEyeKind::None, "xess per_eye sharpen 0.3\n") == "sharpen 0.6\n" &&
              NativeUpscaleText(true, PerEyeKind::Xess, "fsr per_eye sharpen 0.8 game_sharpen 0\n") ==
                  "xess per_eye sharpen 0.8\n");
    Check("upscale: per-eye kind of the file", UpscalePerEyeKind("xess per_eye\n") == PerEyeKind::Xess &&
                                                   UpscalePerEyeKind("dlss per_eye sharpen 0.3") == PerEyeKind::Dlss &&
                                                   UpscalePerEyeKind("dlss sharpen 0.3") == PerEyeKind::None &&
                                                   !UpscalePerEye("dlss per_eye"));
    {
        const std::wstring rtx = VrAaNote(ChooseVrAa(true, false, GpuKind::NvidiaRtx, false, VrAa::Dlaa), true, false, GpuKind::NvidiaRtx);
        Check("vr aa: the note for DLSS per eye", rtx.find(L"DLAA") != std::wstring::npos &&
                                                      rtx.find(L"viewport 1") != std::wstring::npos &&
                                                      rtx.find(L"\U0001F9EA") != std::wstring::npos);
        const std::wstring arc = VrAaNote(ChooseVrAa(true, false, GpuKind::IntelArc, false, VrAa::XessNative), true, false, GpuKind::IntelArc);
        Check("vr aa: the note for XeSS per eye", arc.find(L"XeAA") != std::wstring::npos &&
                                                      arc.find(L"own XeSS history") != std::wstring::npos);
        PerEyeFailures f;
        f.dlss = true;
        const std::wstring back = VrAaNote(ChooseVrAa(true, false, GpuKind::NvidiaRtx, false, VrAa::Keep, false, f), true,
                                           false, GpuKind::NvidiaRtx, false, f);
        Check("vr aa: the note says DLSS per eye failed", back.find(L"FSR native AA") != std::wstring::npos &&
                                                              back.find(L"DLSS per eye failed") != std::wstring::npos);
    }
    for (GpuKind gpu : {GpuKind::Amd, GpuKind::NvidiaOther, GpuKind::IntelOther, GpuKind::Other}) {
        Check("vr aa: native stereo is FSR (per eye) on any GPU", pick(true, false, gpu) == VrAa::FsrNative &&
                                                                     pick(true, true, gpu) == VrAa::FsrNative &&
                                                                     pick(true, false, gpu, true) == VrAa::FsrNative &&
                                                                     !ChooseVrAa(true, false, gpu, false).forced);
    }
    for (GpuKind gpu : {GpuKind::Amd, GpuKind::NvidiaRtx, GpuKind::IntelArc, GpuKind::Other}) {
        Check("vr aa: alternating eyes are SMAA on any GPU", pick(false, true, gpu) == VrAa::Smaa &&
                                                                 pick(false, true, gpu, true) == VrAa::Smaa);
        Check("vr aa: mono keeps the profile's", pick(false, false, gpu) == VrAa::Keep);
    }
    const VrAaPick forced = ChooseVrAa(false, true, GpuKind::Amd, false, VrAa::Dlss);
    Check("vr aa: vr_aa.txt is over the rule", forced.aa == VrAa::Dlss && forced.forced &&
                                                   ChooseVrAa(true, false, GpuKind::NvidiaRtx, false, VrAa::Smaa).aa == VrAa::Smaa);
    Check("vr aa: vr_aa.txt's words", ParseVrAa("fsr\n") == VrAa::Fsr && ParseVrAa("DLSS") == VrAa::Dlss &&
                                          ParseVrAa("dlaa") == VrAa::Dlaa && ParseVrAa("xess") == VrAa::Xess && ParseVrAa("fsr_native") == VrAa::FsrNative &&
                                          ParseVrAa("smaa") == VrAa::Smaa && ParseVrAa("auto") == VrAa::Keep &&
                                          ParseVrAa("") == VrAa::Keep && ParseVrAa("fsr1") == VrAa::Keep);
    // FSR per eye (upscale.txt `fsr per_eye`): native stereo gets the game's FSR on any GPU.
    Check("vr aa: upscale.txt per eye", UpscalePerEye("fsr per_eye sharpen 0.3\n") && UpscalePerEye("fsr per_eye") &&
                                            !UpscalePerEye("fsr sharpen 0.3\n") && !UpscalePerEye("") &&
                                            !UpscalePerEye("sharpen 0.6\n") && !UpscalePerEye("per_eye"));
    for (GpuKind gpu : {GpuKind::Amd, GpuKind::NvidiaOther, GpuKind::IntelOther, GpuKind::Other}) {
        Check("vr aa: native stereo with FSR per eye is FSR",
              ChooseVrAa(true, false, gpu, false, VrAa::Keep, true).aa == VrAa::FsrNative &&
                  ChooseVrAa(true, true, gpu, true, VrAa::Keep, true).aa == VrAa::FsrNative);
        Check("vr aa: FSR per eye needs native stereo", ChooseVrAa(false, true, gpu, false, VrAa::Keep, true).aa == VrAa::Smaa &&
                                                            ChooseVrAa(false, false, gpu, false, VrAa::Keep, true).aa == VrAa::Keep);
    }
    Check("vr aa: vr_aa.txt is over FSR per eye", ChooseVrAa(true, false, GpuKind::Amd, false, VrAa::Smaa, true).aa == VrAa::Smaa);
    {
        const std::wstring note = VrAaNote(ChooseVrAa(true, false, GpuKind::Amd, false, VrAa::Keep, true), true, false,
                                           GpuKind::Amd, true);
        Check("vr aa: the note for FSR per eye", note.find(L"FSR per eye") != std::wstring::npos &&
                                                     note.find(L"FSR 4") != std::wstring::npos);
        // vr_aa.txt over FSR per eye (2026-12-14: the game folder kept `smaa` as the stopgap):
        // the note says what blocks it, and an FSR forced by vr_aa.txt is still per eye.
        const VrAaPick smaa = ChooseVrAa(true, false, GpuKind::Amd, false, VrAa::Smaa, true);
        const std::wstring blocked = VrAaNote(smaa, true, false, GpuKind::Amd, true);
        Check("vr aa: vr_aa.txt smaa blocks FSR per eye, and the note says so",
              smaa.forced && blocked.find(L"needs FSR") != std::wstring::npos &&
                  blocked.find(L"Automatic") != std::wstring::npos);
        for (const VrAa fsr : {VrAa::Fsr, VrAa::FsrNative}) {
            const VrAaPick pick = ChooseVrAa(true, false, GpuKind::Amd, false, fsr, true);
            const std::wstring forcedNote = VrAaNote(pick, true, false, GpuKind::Amd, true);
            Check("vr aa: an FSR from vr_aa.txt is still per eye",
                  pick.aa == fsr && forcedNote.find(L"each eye its own FSR history") != std::wstring::npos &&
                      forcedNote.find(L"VR upscaling pick") != std::wstring::npos);
        }
        Check("vr aa: without per eye, vr_aa.txt's note as before",
              VrAaNote(smaa, true, false, GpuKind::Amd, false) == L"VR anti-aliasing: SMAA, no upscaler (VR upscaling pick).");
        // The launcher's native stereo pick (the current word set) with FSR per eye: the game's FSR.
        const std::string onText(NativeStereoChoices()[2].text);
        Check("vr aa: the launcher's native stereo pick with FSR per eye gives the game's FSR",
              NativeStereoOn(onText) && onText.find("history_eyes=1") != std::string::npos &&
                  ChooseVrAa(NativeStereoOn(onText), true, GpuKind::Amd, true, VrAa::Keep,
                             UpscalePerEye(UpscaleChoices().back().text)).aa == VrAa::FsrNative);
    }
    // upscale.txt follows native stereo (NativeUpscaleText): FSR per eye with it, the player's FSR
    // sharpening kept, 0.3 otherwise; back to the shipped `sharpen 0.6` without it; else unchanged.
    Check("upscale: native stereo writes FSR per eye",
          NativeUpscaleText(true, true, "sharpen 0.6\n") == "fsr per_eye sharpen 0.3\n" &&
              NativeUpscaleText(true, true, "") == "fsr per_eye sharpen 0.3\n" &&
              NativeUpscaleText(true, true, "fsr sharpen 0.8\n") == "fsr per_eye sharpen 0.8\n" &&
              NativeUpscaleText(true, true, "fsr per_eye sharpen 0.5\n").empty() &&
              UpscalePerEye(NativeUpscaleText(true, true, "off\n")));
    Check("upscale: native stereo keeps the player's game_sharpen",
          NativeUpscaleText(true, true, "fsr sharpen 0.8 game_sharpen 0\n") ==
                  "fsr per_eye sharpen 0.8 game_sharpen 0\n" &&
              NativeUpscaleText(true, true, "fsr per_eye game_sharpen 0\n").empty());
    Check("upscale: native stereo with vr_aa.txt smaa leaves it",
          NativeUpscaleText(true, false, "sharpen 0.6\n").empty());
    Check("upscale: alternate eyes as before",
          NativeUpscaleText(false, false, "sharpen 0.6\n").empty() &&
              NativeUpscaleText(false, true, "fsr sharpen 0.3\n").empty() &&
              NativeUpscaleText(false, false, "fsr per_eye sharpen 0.3\n") == "sharpen 0.6\n" &&
              ShippedText(L"upscale.txt") == std::string("sharpen 0.6\n"));
    Check("stereo profile: the tested set is the default",
          ShippedText(L"stereo_profile.txt") ==
              std::string("grass 1\nflowers 1\nfar 1\nbushes 1.5\nshadows 1\nnear 1\nlod 3\n"));
    Check("vr aa: high pixels", HighPixels("eye\n", 1440) && HighPixels("", 2160) && !HighPixels("match\n", 1440) &&
                                    !HighPixels("", 1440));

    // The game's values (GhostOfTsushima.exe's name tables: AA Off, SMAA, SMAAT2x, TAA, DLAA, FSR,
    // XeAA; upscalers None, DLSS, FSR, XeSS; qualities ... Balanced, Quality = 3 ...).
    Profile p = VrProfile();
    p.aa = 5;  // FSR native AA
    p.upscaler = 2;
    const Values smaa = GraphicsValues(p, true, false, VrAa::Smaa);
    Check("vr aa: SMAA and no upscaler", ValueOf(smaa, L"AA") == 1 && ValueOf(smaa, L"UpscaleMethod") == 0);
    const Values keep = GraphicsValues(p, true, false, VrAa::Keep);
    Check("vr aa: Keep is the profile's", ValueOf(keep, L"AA") == 5 && ValueOf(keep, L"UpscaleMethod") == 2);
    Check("vr aa: flat is never changed", ValueOf(GraphicsValues(p, false, false, VrAa::Smaa), L"AA") == 5);
    p.aa = 1;
    p.upscaler = 0;
    p.upscale = 0;
    const Values fsr = GraphicsValues(p, true, false, VrAa::Fsr);
    Check("vr aa: FSR at Quality with FSR's AA", ValueOf(fsr, L"UpscaleMethod") == 2 &&
                                                     ValueOf(fsr, L"UpscaleQuality") == 3 && ValueOf(fsr, L"AA") == 5);
    const Values dlss = GraphicsValues(p, true, true, VrAa::Dlss);
    Check("vr aa: DLSS at Quality", ValueOf(dlss, L"UpscaleMethod") == 1 && ValueOf(dlss, L"UpscaleQuality") == 3 &&
                                        ValueOf(dlss, L"AA") == 4 && ValueOf(dlss, L"DLSSG") == 0);
    const Values dlaa = GraphicsValues(p, true, true, VrAa::Dlaa);
    Check("vr aa: DLAA alone", ValueOf(dlaa, L"UpscaleMethod") == 0 && ValueOf(dlaa, L"AA") == 4);
    const Values xess = GraphicsValues(p, true, false, VrAa::Xess);
    Check("vr aa: XeSS at Quality with XeAA", ValueOf(xess, L"UpscaleMethod") == 3 &&
                                                  ValueOf(xess, L"UpscaleQuality") == 3 && ValueOf(xess, L"AA") == 6);
    p.aa = 0;
    Check("vr aa: SMAA keeps AA off off", ValueOf(GraphicsValues(p, true, false, VrAa::Smaa), L"AA") == 0);
    Values own = {{L"AA", 3}, {L"VSync", 1}};
    ApplyVrAa(VrAa::Smaa, &own);
    Values ownFg = {{L"FrameGen", 1}, {L"DLSSG", 1}, {L"VSync", 1}};
    FrameGenOffForVr(&ownFg);
    Check("own in VR: frame generation off, the rest kept", ValueOf(ownFg, L"FrameGen") == 0 &&
                                                                ValueOf(ownFg, L"DLSSG") == 0 &&
                                                                ValueOf(ownFg, L"VSync") == 1);
    Values ownKept = {{L"FrameGen", 1}, {L"DLSSG", 1}};
    FrameGenForVr(&ownKept, true);  // game-fg
    Check("own in VR: game-fg keeps FSR frame generation, never DLSS's", ValueOf(ownKept, L"FrameGen") == 1 &&
                                                                         ValueOf(ownKept, L"DLSSG") == 0);
    Values ownNone = {{L"AA", 1}};
    FrameGenOffForVr(&ownNone);
    Check("own in VR: frame generation off when not kept", ValueOf(ownNone, L"FrameGen") == 0 && ownNone.size() == 3);
    Check("vr aa: the player's own values too", ValueOf(own, L"AA") == 1 && ValueOf(own, L"UpscaleMethod") == 0 &&
                                                    ValueOf(own, L"VSync") == 1);
    Check("vr aa: the names' order is the game's", std::wcscmp(kAntiAliasing[4], L"DLAA") == 0 &&
                                                       std::wcscmp(kAntiAliasing[6], L"XeAA") == 0 &&
                                                       std::wcscmp(kUpscalers[1], L"DLSS") == 0 &&
                                                       std::wcscmp(kUpscalers[3], L"XeSS") == 0 &&
                                                       std::wcscmp(kUpscaleQualities[3], L"Quality") == 0);

    // The Graphics page's line says what and why.
    const std::wstring amd = VrAaNote(ChooseVrAa(true, false, GpuKind::Amd, false), true, false, GpuKind::Amd);
    Check("vr aa: the note for native stereo", amd.find(L"FSR native AA") != std::wstring::npos &&
                                                   amd.find(L"native stereo is on") != std::wstring::npos &&
                                                   amd.find(L"own FSR history") != std::wstring::npos &&
                                                   amd.find(L"FSR 4") != std::wstring::npos);
    const std::wstring aer = VrAaNote(ChooseVrAa(false, true, GpuKind::Amd, false), false, true, GpuKind::Amd);
    Check("vr aa: the note for SMAA", aer.find(L"SMAA") != std::wstring::npos &&
                                          aer.find(L"alternate") != std::wstring::npos);
    Check("vr aa: the note for the override", VrAaNote(forced, false, true, GpuKind::Amd).find(L"VR upscaling pick") !=
                                                  std::wstring::npos);
    const Setting* vrAa = Find(L"vr_aa.txt");
    Check("vr aa: a Picture choice, automatic by default",
          vrAa && vrAa->tab == Tab::Picture && vrAa->kind == Kind::Choice && vrAa->choices &&
              (*vrAa->choices)[0].text == nullptr);
    if (vrAa && vrAa->choices) {
        for (size_t i = 1; i < vrAa->choices->size(); ++i) {
            Check("vr aa: each choice is understood", ParseVrAa((*vrAa->choices)[i].text) != VrAa::Keep);
        }
    }

    const Setting* res = Find(L"resolution.txt");
    Check("resolution: a Picture choice, off by default", res && res->tab == Tab::Picture && res->kind == Kind::Choice &&
                                                              res->choices && (*res->choices)[0].text == nullptr);
    if (res && res->choices) {
        for (size_t i = 1; i < res->choices->size(); ++i) {
            const tsv::headsetres::Settings parsed = tsv::headsetres::Parse((*res->choices)[i].text);
            Check("resolution: each choice is understood and on",
                  parsed.understood && parsed.mode != tsv::headsetres::Mode::Off);
        }
    }
    const Setting* up = Find(L"upscale.txt");
    bool fsr1 = false;
    for (const Choice& c : *up->choices) fsr1 = fsr1 || (c.text && std::string(c.text).find("fsr1") != std::string::npos);
    Check("upscale: FSR 1 is cut (2026-12-09)", !fsr1);

    tsv::headsetres::Known none;
    const auto names = HeadsetNames(none);
    Check("headset: the table without a found one", names.size() == tsv::headsetres::kHeadsetCount);
    tsv::headsetres::Known quest = tsv::headsetres::ParseKnown(
        "eye 2688 2880\nfov -1.375 0.840 0.966 -1.428\nfov -0.840 1.375 0.966 -1.428\nsystem Meta Quest 3\n");
    const auto found = HeadsetNames(quest);
    Check("headset: the found one first", found.size() == tsv::headsetres::kHeadsetCount + 1 &&
                                              found[0].find(L"Meta Quest 3") != std::wstring::npos &&
                                              found[0].find(L"2688 x 2880") != std::wstring::npos);
    const std::wstring off = HeadsetPreview(quest, 0, "", 2560, 1440);
    std::printf("  preview: %s\n", std::string(off.begin(), off.end()).c_str());
    Check("headset: the preview says the share now and with match",
          off.find(L"fills 4") != std::wstring::npos && off.find(L" x 1960: 5") != std::wstring::npos);
    const std::wstring scaled = HeadsetPreview(quest, 0, "scale 50\n", 2560, 1440);
    Check("headset: and with the Picture tab's choice", scaled.find(L"Picture tab: draws") != std::wstring::npos &&
                                                           scaled.find(L"50%") != std::wstring::npos);
    const std::wstring table = HeadsetPreview(none, 1, "match", 2560, 1440);  // Meta Quest 3
    Check("headset: a table headset's panel", table.find(L"2064 x 2208") != std::wstring::npos &&
                                                 table.find(L"draws") != std::wstring::npos);
    Check("headset: nothing past the table", HeadsetPreview(none, 99, "", 2560, 1440).find(L"Start once") == 0);
}

// The Graphics page's experimental Headset and Scale (HeadsetPresets.h, the owner 2026-12-12):
// the presets' panels, the scale's steps and sizes, and resolution.txt written and read back.
void TestHeadsetPick() {
    using namespace tsv::launcher::headsetpick;
    namespace hr = tsv::headsetres;
    Check("pick: Auto first, eleven headsets", kPresetCount == 12 && kPresets[kAuto].table == -1 &&
                                                   std::string(kPresets[kAuto].key) == "auto");
    // Each preset's panel, from the makers' published specs (render/HeadsetResolution.h's sources).
    const struct {
        const char* key;
        uint32_t w, h;
    } panels[] = {{"quest2", 1832, 1920}, {"quest3", 2064, 2208},   {"quest3s", 1832, 1920},
                  {"questpro", 1800, 1920}, {"psvr2", 2000, 2040},  {"index", 1440, 1600},
                  {"pico4", 2160, 2160},  {"crystallight", 2880, 2880}, {"beyond2", 2560, 2560},
                  {"reverbg2", 2160, 2160}, {"vivepro2", 2448, 2448}};
    for (const auto& p : panels) {
        const int i = PresetIndex(p.key);
        Check("pick: each preset is in the list", i > 0);
        if (i <= 0) continue;
        const hr::Headset& h = hr::kHeadsets[kPresets[i].table];
        Check("pick: each preset's panel", h.panelW == p.w && h.panelH == p.h);
        Pick native{i, 100};
        const hr::Size s = PerEyeSize(native, 2688, 2880);
        Check("pick: 100% is the panel (to 8)", s.width == hr::Align(p.w) && s.height == hr::Align(p.h));
        wchar_t size[32];
        std::swprintf(size, 32, L"(%u x %u)", p.w, p.h);
        Check("pick: the label names the panel", std::wstring(kPresets[i].label).find(size) != std::wstring::npos);
    }
    for (int i = 0; i < kPresetCount; ++i) {
        for (int j = i + 1; j < kPresetCount; ++j) {
            Check("pick: keys differ", std::string(kPresets[i].key) != kPresets[j].key);
        }
    }
    // The Scale: 50% to 200% in 10% steps, 100% the default.
    Check("pick: sixteen steps", kScaleCount == 16 && ScalePercent(0) == 50 && ScalePercent(15) == 200);
    Check("pick: steps of 10", ScalePercent(5) == 100 && ScaleIndex(100) == 5 && ScaleIndex(110) == 6);
    Check("pick: not a step", ScaleIndex(105) == -1 && ScaleIndex(40) == -1 && ScaleIndex(210) == -1);
    Check("pick: the default", Pick{}.Default() && Pick{}.preset == kAuto && Pick{}.percent == 100);
    // The sizes: the panel (or Auto's eye size) times the scale per side, rounded to 8.
    const int psvr2 = PresetIndex("psvr2");
    const hr::Size p110 = PerEyeSize({psvr2, 110}, 2688, 2880);
    Check("pick: PSVR2 at 110% (2200 x 2244 to 8)", p110.width == 2200 && p110.height == 2248);
    const hr::Size p50 = PerEyeSize({psvr2, 50}, 0, 0);
    Check("pick: PSVR2 at 50% (no eye needed)", p50.width == 1000 && p50.height == 1024);
    const hr::Size crystal200 = PerEyeSize({PresetIndex("crystallight"), 200}, 2688, 2880);
    Check("pick: the biggest is in the mod's range", crystal200.width == 5760 && crystal200.height == 5760 &&
                                                         crystal200.width <= hr::kMaxSide);
    // Auto: the headset's own eye size (the owner's Quest 3 over Virtual Desktop: 2688 x 2880),
    // never the old 16:9 2560 x 1440.
    const hr::Size auto100 = PerEyeSize({kAuto, 100}, 2688, 2880);
    const hr::Size auto150 = PerEyeSize({kAuto, 150}, 2688, 2880);
    Check("pick: Auto is the headset's eye size", auto100.width == 2688 && auto100.height == 2880);
    Check("pick: Auto at 150%", auto150.width == 4032 && auto150.height == 4320);
    Check("pick: Auto before the eye is known", !PerEyeSize({kAuto, 100}, 0, 0).Valid());
    for (int i = 0; i < kPresetCount; ++i) {
        uint32_t last = 0;
        for (int k = 0; k < kScaleCount; ++k) {
            const hr::Size s = PerEyeSize({i, ScalePercent(k)}, 2688, 2880);
            Check("pick: sizes grow with the scale, multiples of 8, in range",
                  s.Valid() && s.width > last && s.width % 8 == 0 && s.height % 8 == 0 &&
                      s.width <= hr::kMaxSide && s.height <= hr::kMaxSide);
            last = s.width;
        }
    }
    // The readout, live.
    const std::wstring shown = Readout({psvr2, 110}, 2688, 2880);
    std::printf("  readout: %ls\n", shown.c_str());
    Check("pick: readout per eye", shown.find(L"2200 x 2248 per eye") == 0 && shown.find(L"0.64x") != std::wstring::npos);
    Check("pick: readout of Auto", Readout({}, 2688, 2880).find(L"2688 x 2880 per eye: the headset's own") == 0);
    Check("pick: readout of Auto before a start", Readout({}, 0, 0).find(L"after one start") != std::wstring::npos);
    // The file: Auto `eye` (the mod's word for the runtime's own eye size), `eye <pct>` with a
    // Scale, a preset `size <w> <h>`; with the launcher's comment.
    const std::string autoFile = FileText({});
    std::printf("  auto file:\n%s", autoFile.c_str());
    const hr::Settings autoParsed = hr::Parse(autoFile);
    Check("pick: Auto writes eye", autoParsed.understood && autoParsed.mode == hr::Mode::Eye &&
                                       autoParsed.percent == 100.0f);
    const hr::Settings auto120 = hr::Parse(FileText({kAuto, 120}));
    Check("pick: Auto at 120% writes eye 120", auto120.understood && auto120.mode == hr::Mode::Eye &&
                                                   auto120.percent == 120.0f);
    hr::Eye quest;
    quest.width = 2688;
    quest.height = 2880;
    const hr::Target autoGiven = hr::TargetSize(auto120, quest, hr::Cover{}, 2560, 1440);
    Check("pick: the mod gives the eye size times the scale",
          autoGiven.size.width == 3224 && autoGiven.size.height == 3456 &&
              autoGiven.size.width == PerEyeSize({kAuto, 120}, 2688, 2880).width &&
              autoGiven.size.height == PerEyeSize({kAuto, 120}, 2688, 2880).height);
    const std::string file = FileText({psvr2, 110});
    std::printf("  file:\n%s", file.c_str());
    const hr::Settings parsed = hr::Parse(file);
    Check("pick: the mod reads the size", parsed.understood && parsed.mode == hr::Mode::Size &&
                                              parsed.width == 2200 && parsed.height == 2248);
    const hr::Target given = hr::TargetSize(parsed, hr::Eye{}, hr::Cover{}, 2560, 1440);
    Check("pick: and gives the game that size", given.size.width == 2200 && given.size.height == 2248);
    for (const std::string& f : {file, autoFile}) {
        Check("pick: the comment has no on/off words",
              f.find(" on ") == std::string::npos && f.find(" off") == std::string::npos &&
                  f.find("enable") == std::string::npos && f.find("disable") == std::string::npos);
    }
    // Read back.
    const Read none = ReadFile(false, "");
    Check("pick: no file is Auto, written at Play", none.pick.Default() && none.missing && !none.other && !none.stale);
    const Read old = ReadFile(true, "off\n");
    Check("pick: an old off is shown as the file's own", old.other && old.words == "off" && !old.missing);
    Check("pick: an empty file too", ReadFile(true, " ").other);
    Check("pick: a plain eye is Auto", ReadFile(true, "eye\n").pick.Default() && !ReadFile(true, "eye\n").other);
    Check("pick: eye 130 is Auto at 130%", ReadFile(true, "eye 130\n").pick.percent == 130 &&
                                               ReadFile(true, "eye 130\n").pick.preset == kAuto);
    Check("pick: eye 105 is the file's own", ReadFile(true, "eye 105\n").other &&
                                                 ReadFile(true, "eye 105\n").words == "eye 105");
    for (int i = 0; i < kPresetCount; ++i) {
        for (int k = 0; k < kScaleCount; ++k) {
            const Pick p{i, ScalePercent(k)};
            const Read r = ReadFile(true, FileText(p));
            Check("pick: round trip", !r.other && !r.stale && r.pick.preset == i && r.pick.percent == p.percent);
        }
    }
    // Quest 2 and 3S share a panel: the comment tells them apart.
    const Read q3s = ReadFile(true, FileText({PresetIndex("quest3s"), 80}));
    Check("pick: Quest 3S not read as Quest 2", q3s.pick.preset == PresetIndex("quest3s"));
    // A file by hand, or a pick whose size was edited: shown as the file's own.
    const Read hand = ReadFile(true, "match\n");
    Check("pick: a file by hand", hand.other && hand.words == "match");
    const Read edited = ReadFile(true, "# launcher-pick psvr2 110\nsize 1234 1000\n");
    Check("pick: an edited preset size is the file's own", edited.other && edited.words == "size 1234 1000");
    Check("pick: not understood", ReadFile(true, "huge\n").other);
    // An older launcher's Auto at a scale (`size` from 16:9): the pick stands, written again as eye.
    const Read moved = ReadFile(true, "# launcher-pick auto 120\nsize 3072 1728\n");
    Check("pick: an old Auto size is stale", moved.stale && !moved.other && moved.pick.preset == kAuto &&
                                                 moved.pick.percent == 120);
    Check("pick: the note", std::wstring(Note()).rfind(L"Experimental.", 0) == 0);
}

// The Graphics page's Resolution list (ResolutionPicker.h): each headset's sizes from the table,
// in its eye's shape, rounded to 8, and resolution.txt's words back to the same entry.
void TestResolutionPicker() {
    using namespace tsv::headsetres;
    const Known none;
    // No headset found: the table, then "Other headset".
    for (int i = 0; i < kHeadsetCount; ++i) {
        const Headset& h = kHeadsets[i];
        int steps = 0;
        while (steps < kMaxSteps && h.steps[steps]) ++steps;
        Check("picker: each headset has 5 or more steps, 100% among them", steps >= 5 && [&] {
            for (int k = 0; k < steps; ++k) if (h.steps[k] == 100) return true;
            return false;
        }());
        const auto list = ResolutionEntries(none, i, 2560, 1440);
        Check("picker: Desktop, Match and each step", static_cast<int>(list.size()) == 2 + steps);
        Check("picker: Desktop 16:9 is off at the game's size",
              list[0].words == "off" && list[0].width == 2560 && list[0].height == 1440);
        Check("picker: Match keeps the cost (within 2%)",
              list[1].words == "match" &&
                  std::fabs(static_cast<double>(list[1].width) * list[1].height / (2560.0 * 1440.0) - 1.0) < 0.02);
        for (size_t k = 1; k < list.size(); ++k) {
            const ResolutionEntry& e = list[k];
            Check("picker: sizes even, multiples of 8 (as the mod draws)",
                  e.width % 8 == 0 && e.height % 8 == 0 && e.width % 2 == 0 && e.height % 2 == 0);
            const double aspect = static_cast<double>(e.width) / e.height;
            Check("picker: the panel's shape kept (within 1%)", std::fabs(aspect / h.Aspect() - 1.0) < 0.01);
            Check("picker: sizes in the mod's range", e.width >= kMinSide && e.height >= kMinSide &&
                                                          e.width <= kMaxSide && e.height <= kMaxSide);
            if (k >= 2) {
                char words[48];
                std::snprintf(words, sizeof(words), "size %u %u", e.width, e.height);
                Check("picker: a step writes size <w> <h>", e.words == words);
                Check("picker: steps grow", e.width > list[k - 1].width || k == 2);
            }
        }
        // Round trip: each entry's words, written to the file, select it again.
        for (size_t k = 0; k < list.size(); ++k) {
            Check("picker: round trip", FindResolutionEntry(list, ResolutionFileText("", list[k].words)) ==
                                            static_cast<int>(k));
        }
    }
    const auto quest3 = ResolutionEntries(none, 1, 2560, 1440);
    Check("picker: Quest 3 100% is its panel", quest3.back().words == "size 2064 2208" &&
                                                   quest3.back().label.find(L"2064 x 2208") != std::wstring::npos);
    Check("picker: Quest 3 50%", quest3[2].words == "size 1032 1104");
    Check("picker: the cost and fps in the label", quest3[0].label.find(L"1.00x the pixels, ~100% fps") != std::wstring::npos);

    // The headset found at the last start (the owner's Quest 3 on 2026-12-09): its live eye and
    // fields, as `scale` would draw, written exactly; plus the runtime's eye size.
    Known found = ParseKnown("eye 2688 2880\nfov -1.3713 0.8379 0.9654 -1.4284\nfov -0.8379 1.3713 0.9654 -1.4284\n"
                             "system Meta Quest 3\n");
    Check("picker: found headset read", found.Valid());
    const auto live = ResolutionEntries(found, 0, 2560, 1440);
    Check("picker: found: Desktop, Match, 5 steps, eye", live.size() == 8 && live.back().words == "eye" &&
                                                            live.back().width == 2688 && live.back().height == 2880);
    Check("picker: found: Match 1880 x 1960", live[1].width == 1880 && live[1].height == 1960);
    {
        tsv::headsetres::Settings full;
        full.mode = Mode::Scale;
        full.percent = 100.0f;
        const Target t = TargetSize(full, found.eyes[0], CoverOf(found.eyes[0], found.eyes[1]), 2560, 1440);
        Check("picker: found: 100% is what scale 100 draws", live[6].width == t.size.width &&
                                                                 live[6].height == t.size.height);
    }
    // The table's picks come after the found one; "Other headset" last.
    Check("picker: found: table picks shift by one", ResolutionEntries(found, 2, 2560, 1440)[6].words == "size 2064 2208");

    // Unknown headsets: one the table does not know (its live eye, the default steps), and
    // "Other headset" (never started: `scale` words, sized at the start).
    Known alvr = ParseKnown("eye 2000 2100\nsystem ALVR\n");
    const auto unknown = ResolutionEntries(alvr, 0, 2560, 1440);
    Check("picker: unknown found: default steps and eye", unknown.size() == 8 && unknown[6].words == "size 2000 2104");
    const auto other = ResolutionEntries(none, kHeadsetCount, 2560, 1440);
    Check("picker: Other headset: scale words", other.size() == 8 && other[4].words == "scale 75" &&
                                                    other[4].width == 0 && other.back().words == "eye");
    Check("picker: Other headset: no cost until the start", other[4].label.find(L"at the start") != std::wstring::npos);
    Check("picker: Other headset: scale 75 selects it", FindResolutionEntry(other, "scale 75\n") == 4);
    Check("picker: names: Other headset", OtherHeadsetName()[0] == L'O');
    // Bout 246: the game drew 16:9 into the corner of an eye-shaped swapchain; until the mod's
    // fix lands, every eye-shaped entry says EXPERIMENTAL and Desktop 16:9 does not.
    Check("picker: Desktop 16:9 not experimental", quest3[0].label.find(L"EXPERIMENTAL") == std::wstring::npos);
    bool tagged = true;
    for (const auto* list : {&quest3, &live, &other}) {
        for (size_t k = 1; k < list->size(); ++k) tagged = tagged && (*list)[k].label.rfind(L"EXPERIMENTAL ", 0) == 0;
    }
    Check("picker: eye-shaped entries say EXPERIMENTAL", tagged);

    // The file: other words kept, one setting line, and text not in the list shows as the file's own.
    const std::string kept = ResolutionFileText("# my note\nmatch  # was match\n\nscale 50\n", "size 1032 1104");
    Check("picker: file keeps the player's comments", kept == "# my note\nsize 1032 1104  # was match\n\n");
    Check("picker: file read back", FindResolutionEntry(quest3, kept) == 2);
    Check("picker: file with only comments gets the line", ResolutionFileText("# note\r\n", "eye") == "# note\neye\n");
    Check("picker: a size not in the list", FindResolutionEntry(quest3, "size 1234 1000") == -1);
    Check("picker: text not understood", FindResolutionEntry(quest3, "huge") == -1);
    Check("picker: no file is Desktop 16:9", FindResolutionEntry(quest3, "") == 0);
    Check("picker: words of a size", ResolutionWords(Parse("SIZE 1032 1104")) == "size 1032 1104");
}

// Your save on Home (save.txt, game/ModSave.h): each choice's text reads back as itself, no
// file is carry, and the folder is the mod's but for the original save.
// game_hud.txt (xr/GameHud.h, 2026-12-11): a Picture choice, on with no file (today's HUD),
// each choice's text read by the mod as its mode.
void TestGameHud() {
    const Setting* g = nullptr;
    for (const Setting& s : Settings()) {
        if (std::wcscmp(s.file, L"game_hud.txt") == 0) g = &s;
    }
    Check("game hud: a Picture choice", g && g->tab == Tab::Picture && g->kind == Kind::Choice &&
                                            g->choices && g->choices->size() == 4);
    if (!g || !g->choices || g->choices->size() != 4) return;
    const auto& c = *g->choices;
    Check("game hud: health only with no file (2026-12-16)", !c[0].text && !FileWanted(*g, Default(*g)) &&
                                                                 tsv::gamehud::Parse("").mode == tsv::gamehud::Mode::Health);
    Check("game hud: not tested yet", !g->tested);
    Check("game hud: on", c[1].text && tsv::gamehud::Parse(c[1].text).mode == tsv::gamehud::Mode::On);
    Check("game hud: minimal", c[2].text && tsv::gamehud::Parse(c[2].text).mode == tsv::gamehud::Mode::Minimal);
    Check("game hud: off", c[3].text && tsv::gamehud::Parse(c[3].text).mode == tsv::gamehud::Mode::Off);
    // hud_hide.txt (game/HudHide.h): hidden with no file; Shown is the file's `off`.
    const Setting* h = Find(L"hud_hide.txt");
    Check("hud hide: a Picture choice, hidden with no file", h && h->tab == Tab::Picture && h->kind == Kind::Choice &&
                                                                h->choices && h->choices->size() == 2 &&
                                                                !(*h->choices)[0].text && !h->tested);
    if (h && h->choices && h->choices->size() == 2) {
        const tsv::hudhide::Settings shown = tsv::hudhide::Parse((*h->choices)[1].text);
        Check("hud hide: Shown hides nothing and holds nothing back",
              shown.Count() == 0 && shown.holdRtMs == 0 && shown.holdRbMs == 0 && shown.unknown.empty());
        Check("hud hide: no file hides the defaults", tsv::hudhide::Parse("").Count() == 8);
    }
    // hud_style.txt (game/HudStyle.h): the game's own with no file; each choice understood.
    const Setting* st = Find(L"hud_style.txt");
    Check("hud style: a Picture choice, the game's own with no file",
          st && st->tab == Tab::Picture && st->kind == Kind::Choice && st->choices && st->choices->size() == 3 &&
              !(*st->choices)[0].text && !st->tested);
    if (st && st->choices && st->choices->size() == 3) {
        const tsv::hudstyle::Settings arrow = tsv::hudstyle::Parse((*st->choices)[1].text);
        const tsv::hudstyle::Settings minimal = tsv::hudstyle::Parse((*st->choices)[2].text);
        Check("hud style: the arrow warnings' choice", arrow.arrow == 0 && arrow.style == tsv::hudstyle::kOwn &&
                                                           arrow.unknown.empty());
        Check("hud style: the minimal choice", minimal.style == tsv::hudstyle::kMinimal && minimal.unknown.empty());
    }
}

// flat_ui.txt (xr/FlatUi.h, 2026-12-11): a Picture choice, auto with no file, each choice's text
// read by the mod as its mode.
void TestFlatUi() {
    const Setting* g = nullptr;
    for (const Setting& s : Settings()) {
        if (std::wcscmp(s.file, L"flat_ui.txt") == 0) g = &s;
    }
    Check("flat ui: a Picture choice", g && g->tab == Tab::Picture && g->kind == Kind::Choice &&
                                           g->choices && g->choices->size() == 3);
    if (!g || !g->choices || g->choices->size() != 3) return;
    const auto& c = *g->choices;
    Check("flat ui: auto with no file", !c[0].text && !FileWanted(*g, Default(*g)));
    Check("flat ui: not tested yet", !g->tested);
    Check("flat ui: always", c[1].text && tsv::flatui::Parse(c[1].text).mode == tsv::flatui::Mode::Always);
    Check("flat ui: never", c[2].text && tsv::flatui::Parse(c[2].text).mode == tsv::flatui::Mode::Never);
}

void TestSaveChoice() {
    const auto& choices = SaveChoices();
    Check("save: three choices", choices.size() == 3);
    for (size_t i = 0; i < choices.size(); ++i) {
        Check("save: each choice reads back", SaveChoiceIndex(true, choices[i].text) == static_cast<int>(i));
        Check("save: each choice has a file text", choices[i].text && *choices[i].text);
    }
    Check("save: no file is carry", SaveChoiceIndex(false, "") == 0);
    Check("save: an empty file is carry", SaveChoiceIndex(true, "") == 0);
    Check("save: original", SaveChoiceIndex(true, "Original\r\n") == 2);
    Check("save: fresh", SaveChoiceIndex(true, "mod fresh\n") == 1);
    const std::wstring game = L"C:\\Games\\GoT\\", docs = L"D:\\Docs\\Ghost of Tsushima DIRECTOR'S CUT\\";
    Check("save: carry's folder", SaveFolderFor(0, game, docs) == L"C:\\Games\\GoT\\TsushimaVR Save\\");
    Check("save: fresh's folder", SaveFolderFor(1, game, docs) == L"C:\\Games\\GoT\\TsushimaVR Save\\");
    Check("save: the original's folder", SaveFolderFor(2, game, docs) == docs);
    Check("save: not a Mod settings row", Find(kSaveFile) == nullptr);
}

int main(int argc, char** argv) {
    // launcher_selftest --write-mod-settings <file>: docs/MOD-SETTINGS.md from the table.
    if (argc == 3 && std::strcmp(argv[1], "--write-mod-settings") == 0) {
        std::ofstream out(argv[2], std::ios::binary | std::ios::trunc);
        out << ModSettingsDoc();
        std::printf("launcher: wrote %s\n", argv[2]);
        return out ? 0 : 1;
    }
    TestShipped();
    TestSwitchFiles();
    TestSaveChoice();
    TestGameHud();
    TestFlatUi();
    TestGuardAndHeadset();
    TestTable();
    TestDebug();
    TestFiles();
    TestProblems();
    TestSteam();
    TestRuntimes();
    TestGraphics();
    TestGraphicsPlan();
    TestProfiles();
    TestPresets();
    TestStatus();
    TestDiagnostics();
    TestPages();
    TestSkip();
    TestHeadsets();
    TestResolutionPicker();
    TestHeadsetPick();
    TestVersionLine();
    TestLauncherArt();
    TestNoProbesShipped();
    TestSplashSkip();
    TestTitleBackground();
    TestTitleScene();
#ifdef TSUSHIMAVR_SOURCE_DIR
    TestSource(argc > 1 ? argv[1] : TSUSHIMAVR_SOURCE_DIR);
    TestNoModWrites(argc > 1 ? argv[1] : TSUSHIMAVR_SOURCE_DIR);
#else
    if (argc > 1) TestSource(argv[1]);
    if (argc > 1) TestNoModWrites(argv[1]);
#endif
    std::printf("launcher: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
