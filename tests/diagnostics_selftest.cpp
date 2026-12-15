// Offline checks for what the crash handler writes (platform/CrashFormat.h), the launch
// progress and safe mode (core/LaunchProgress.h, launcher/LauncherCore.h), and the
// launcher's system check (launcher/SystemInfo.h) with the NVIDIA graphics profile.

#include <cstdio>
#include <cstring>
#include <cwchar>
#include <string>
#include <vector>

#include "core/LaunchProgress.h"
#include "launcher/LauncherCore.h"
#include "launcher/Preflight.h"
#include "launcher/SystemInfo.h"
#include "platform/CrashFormat.h"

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

using namespace tsv;

void TestProgress() {
    progress::Progress p;
    p.started = "2026-12-03 20:15:00";
    p.stage = progress::Stage::Session;
    p.safeMode = true;
    p.crashed = true;
    p.crash = "0xC0000005 (access violation) at nvwgf2umx.dll+0x1234\nsecond line";
    bool found = false;
    const progress::Progress back = progress::Parse(progress::Text(p), &found);
    Check("progress: found", found);
    Check("progress: stage", back.stage == progress::Stage::Session);
    Check("progress: safe mode", back.safeMode);
    Check("progress: crashed", back.crashed && !back.exited);
    Check("progress: started", back.started == p.started);
    Check("progress: crash is one line", back.crash.find('\n') == std::string::npos &&
                                             back.crash.find("nvwgf2umx.dll+0x1234") != std::string::npos);
    for (int i = 0; i <= static_cast<int>(progress::Stage::FirstGameFrame); ++i) {
        const auto stage = static_cast<progress::Stage>(i);
        Check("progress: stage names", progress::StageFrom(progress::StageName(stage)) == stage);
    }
    Check("progress: unknown stage", progress::StageFrom("warp") == progress::Stage::None);
    bool none = true;
    progress::Parse("# nothing\r\nrubbish\r\n", &none);
    Check("progress: no stage, not found", !none);
    const progress::Progress crlf = progress::Parse("stage=first_xr_frame\r\nexited=1\r\n");
    Check("progress: CRLF lines", crlf.stage == progress::Stage::FirstXrFrame && crlf.exited);
}

void TestSafeModeDecision() {
    using progress::Stage;
    const auto make = [](Stage stage, bool exited, bool crashed) {
        progress::Progress p;
        p.stage = stage;
        p.exited = exited;
        p.crashed = crashed;
        return p;
    };
    // The NVIDIA reports: the game vanished after the session began, or before the headset
    // images were made.
    Check("safe: crash before the first frame", progress::OfferSafeMode(make(Stage::Session, false, true), false));
    Check("safe: vanished with the headset found (log 1)",
          progress::OfferSafeMode(make(Stage::Headset, false, false), false));
    Check("safe: vanished in the session (log 2)", progress::OfferSafeMode(make(Stage::Session, false, false), false));
    Check("safe: crashed at the device", progress::OfferSafeMode(make(Stage::Device, false, true), false));
    Check("safe: crashed at start", progress::OfferSafeMode(make(Stage::Started, false, true), false));
    Check("safe: crashed but closed by its own reporter",
          progress::OfferSafeMode(make(Stage::Device, true, true), false));
    // Not a failed start.
    Check("safe: no headset, closed normally", !progress::OfferSafeMode(make(Stage::Device, true, false), false));
    Check("safe: no headset, the game ended its process",
          !progress::OfferSafeMode(make(Stage::Device, false, false), false));
    Check("safe: the headset found, closed normally",
          !progress::OfferSafeMode(make(Stage::Headset, true, false), false));
    Check("safe: Steam's first process", !progress::OfferSafeMode(make(Stage::Started, false, false), false));
    Check("safe: reached the headset, then crashed",
          !progress::OfferSafeMode(make(Stage::FirstXrFrame, false, true), false));
    Check("safe: game picture shown", !progress::OfferSafeMode(make(Stage::FirstGameFrame, false, false), false));
    Check("safe: flat", !progress::OfferSafeMode(make(Stage::Flat, false, false), false));
    Check("safe: never ran", !progress::OfferSafeMode(make(Stage::None, false, false), false));
    Check("safe: still running", !progress::OfferSafeMode(make(Stage::Session, false, false), true));
    Check("dred: after a failed start", progress::WantDred(make(Stage::Session, false, true)));
    Check("dred: not after a good one", !progress::WantDred(make(Stage::FirstGameFrame, true, false)));
}

// A tester's NVIDIA driver (617.42, RTX 5070 Ti, 2026-12-03) overflowed the stack of its shader
// compiler's thread while the mod made its pipelines. The mod now makes them after the
// headset shows the game, names the one it makes in the progress file, and the next start
// leaves that one out.
void TestCompilerCrash() {
    using progress::Stage;
    const auto make = [](Stage stage, const char* crash, const char* pipeline) {
        progress::Progress p;
        p.stage = stage;
        p.crashed = crash != nullptr;
        p.crash = crash ? crash : "";
        p.pipeline = pipeline ? pipeline : "";
        return p;
    };
    const char* const kTester = "0xC00000FD (stack overflow) at nvgpucomp64.dll+0x41F4E36";

    progress::Progress p = make(Stage::FirstGameFrame, kTester, "sparks");
    bool found = false;
    const progress::Progress back = progress::Parse(progress::Text(p), &found);
    Check("compiler: the pipeline is kept in the file", found && back.pipeline == "sparks");
    Check("compiler: none is no line", progress::Text(make(Stage::Session, nullptr, nullptr))
                                           .find("pipeline=") == std::string::npos);

    Check("compiler: the tester's crash is one", progress::DriverCompilerCrash(back));
    Check("compiler: in any case",
          progress::DriverCompilerCrash(make(Stage::Session, "0xC0000005 (access violation) at NVGPUCOMP64.DLL+0x10", nullptr)));
    Check("compiler: not another module",
          !progress::DriverCompilerCrash(make(Stage::Session, "0xC0000005 (access violation) at nvwgf2umx.dll+0x1234", nullptr)));
    Check("compiler: not without a crash", !progress::DriverCompilerCrash(make(Stage::Session, nullptr, "sparks")));

    for (const char* name : {"highlight", "sparks", "panel", "gadget_meshes", "hud", "calibration_panel", "vignette", "skip_ring",
                             "controller_overlay", "vr_menu"}) {
        const progress::CompilerCrashPlan plan =
            progress::PlanAfterCompilerCrash(make(Stage::FirstGameFrame, kTester, name));
        char label[96];
        std::snprintf(label, sizeof(label), "compiler: %s is left out from now on", name);
        Check(label, plan.crashed && plan.switchOff && std::string(plan.switchOff->name) == name &&
                         !plan.overlaysOffOnce);
        std::snprintf(label, sizeof(label), "compiler: %s has its no_..._pipeline.txt", name);
        Check(label, std::wstring(plan.switchOff->offFile) ==
                         L"no_" + std::wstring(name, name + std::strlen(name)) + L"_pipeline.txt");
    }
    // The window's copies for recordings have the headset's shaders: the same switch.
    for (const char* name : {"sparks", "gadget_meshes"}) {
        const std::string window = std::string("window_") + name;
        const progress::CompilerCrashPlan plan =
            progress::PlanAfterCompilerCrash(make(Stage::FirstGameFrame, kTester, window.c_str()));
        char label[96];
        std::snprintf(label, sizeof(label), "compiler: %s turns off %s", window.c_str(), name);
        Check(label, plan.crashed && plan.switchOff && std::string(plan.switchOff->name) == name &&
                         !plan.overlaysOffOnce);
    }
    Check("compiler: only a whole window_ prefix", !progress::FindOverlayPipeline("windowsparks") &&
                                                       !progress::FindOverlayPipeline("window_"));
    for (const char* name : {"xr_blit", "xr_blit_debug", ""}) {
        const progress::CompilerCrashPlan plan =
            progress::PlanAfterCompilerCrash(make(Stage::FirstXrFrame, kTester, name));
        char label[96];
        std::snprintf(label, sizeof(label), "compiler: making \"%s\", no overlays for one start", name);
        Check(label, plan.crashed && !plan.switchOff && plan.overlaysOffOnce);
    }
    const progress::CompilerCrashPlan none =
        progress::PlanAfterCompilerCrash(make(Stage::FirstGameFrame, "0xC0000005 (access violation) at game.exe+0x10", "sparks"));
    Check("compiler: another crash changes nothing", !none.crashed && !none.switchOff && !none.overlaysOffOnce);
    Check("compiler: the blit is not an overlay", !progress::FindOverlayPipeline("xr_blit"));

    // Safe mode: the mod leaves an overlay out by itself; for the rest the launcher offers it,
    // also after the headset showed the game (the pipelines are made then now).
    Check("compiler: no safe mode when an overlay is left out",
          !progress::OfferSafeMode(make(Stage::FirstGameFrame, kTester, "highlight"), false));
    Check("compiler: safe mode when it was the blit",
          progress::OfferSafeMode(make(Stage::FirstXrFrame, kTester, "xr_blit"), false));
    Check("compiler: safe mode when no pipeline was being made",
          progress::OfferSafeMode(make(Stage::FirstGameFrame, kTester, nullptr), false));
    Check("compiler: before the first frame, as before",
          progress::OfferSafeMode(make(Stage::Session, kTester, "sparks"), false));
    Check("compiler: not while the game runs",
          !progress::OfferSafeMode(make(Stage::FirstGameFrame, kTester, nullptr), true));
}

void TestCrashFormat() {
    Check("crash: access violation is fatal", crash::IsFatalCode(0xC0000005u));
    Check("crash: stack overflow is fatal", crash::IsFatalCode(0xC00000FDu));
    Check("crash: C++ exceptions are not", !crash::IsFatalCode(0xE06D7363u));
    Check("crash: guard pages are not", !crash::IsFatalCode(0x80000001u));
    Check("crash: single steps are not", !crash::IsFatalCode(0x80000004u));
    Check("crash: thread names are not", !crash::IsFatalCode(0x406D1388u));
    Check("crash: debug prints are not", !crash::IsFatalCode(0x40010006u));
    Check("crash: AVs wait for the filter (__try reads)", !crash::LogAtFirstChance(0xC0000005u));
    Check("crash: stack overflow at first chance", crash::LogAtFirstChance(0xC00000FDu));
    Check("crash: heap corruption at first chance", crash::LogAtFirstChance(0xC0000374u));

    Check("crash: base name", std::strcmp(crash::BaseName("C:\\Windows\\System32\\d3d12.dll"), "d3d12.dll") == 0);
    Check("crash: base name, slash", std::strcmp(crash::BaseName("a/b/c.asi"), "c.asi") == 0);
    Check("crash: base name, bare", std::strcmp(crash::BaseName("x.dll"), "x.dll") == 0);
    char where[128];
    crash::Where(where, sizeof(where), "C:\\Games\\tsushimavr.asi", 0x7FF600000000ull, 0x7FF600012345ull);
    Check("crash: module+offset", std::strcmp(where, "tsushimavr.asi+0x12345") == 0);
    crash::Where(where, sizeof(where), "", 0, 0xDEADull);
    Check("crash: outside any module", std::strcmp(where, "0xDEAD") == 0);
    crash::Where(where, sizeof(where), "m.dll", 0x2000, 0x1000);
    Check("crash: below the base", std::strcmp(where, "0x1000") == 0);
    char summary[256];
    crash::Summary(summary, sizeof(summary), 0xC0000005u, "nvwgf2umx.dll+0x10", true, 0, 0x28);
    Check("crash: summary", std::strcmp(summary, "0xC0000005 (access violation) at nvwgf2umx.dll+0x10, "
                                                 "reading 0x28") == 0);
    crash::Summary(summary, sizeof(summary), 0xC00000FDu, "a.dll+0x1", false, 0, 0);
    Check("crash: summary without an address", std::strcmp(summary, "0xC00000FD (stack overflow) at a.dll+0x1") == 0);
    char tiny[8];
    crash::Summary(tiny, sizeof(tiny), 0xC0000005u, "long.dll+0x1", true, 1, 0x1);
    Check("crash: summary fits a small buffer", std::strlen(tiny) == sizeof(tiny) - 1);

    Check("gpu: removed is lost", crash::IsDeviceLost(0x887A0005u));
    Check("gpu: hung is lost", crash::IsDeviceLost(0x887A0006u));
    Check("gpu: S_OK is not", !crash::IsDeviceLost(0));
    Check("gpu: occluded is not", !crash::IsDeviceLost(0x087A0001u));
    Check("gpu: names", std::strcmp(crash::ResultName(0x887A0006u), "DEVICE_HUNG") == 0);
    Check("gpu: breadcrumb names", std::strcmp(crash::BreadcrumbName(15), "ResourceBarrier") == 0 &&
                                       std::strcmp(crash::BreadcrumbName(8), "CopyTextureRegion") == 0 &&
                                       std::strcmp(crash::BreadcrumbName(-1), "op") == 0 &&
                                       std::strcmp(crash::BreadcrumbName(999), "op") == 0);

    // The headset preview copy: rows in a buffer start on 256-byte lines.
    Check("pitch: 2688 is already aligned", crash::AlignedPitch(2688, 4) == 10752);
    Check("pitch: 1832 is not", crash::AlignedPitch(1832, 4) == 7424);
    Check("pitch: always a multiple of 256", crash::AlignedPitch(2016, 4) % 256 == 0 &&
                                                 crash::AlignedPitch(2016, 4) >= 2016 * 4);
    Check("pitch: 1 pixel", crash::AlignedPitch(1, 4) == 256);
}

void TestSystemInfo() {
    using namespace sysinfo;
    Check("gpu: NVIDIA", VendorFromId(0x10DE) == Vendor::Nvidia);
    Check("gpu: AMD", VendorFromId(0x1002) == Vendor::Amd);
    Check("gpu: Intel", VendorFromId(0x8086) == Vendor::Intel);
    Check("gpu: Basic Render", VendorFromId(0x1414) == Vendor::Microsoft);
    Check("gpu: other", VendorFromId(0x1234) == Vendor::Unknown);

    const DriverVersion v = DriverVersionFrom((32ull << 48) | (0ull << 32) | (15ull << 16) | 6614ull);
    Check("driver: parts", v.part[0] == 32 && v.part[1] == 0 && v.part[2] == 15 && v.part[3] == 6614);
    Check("driver: text", DriverText(v) == L"32.0.15.6614");
    Check("driver: NVIDIA 566.14", NvidiaVersion(v) == L"566.14");
    Check("driver: NVIDIA 536.23", NvidiaVersion(DriverVersionFrom((31ull << 48) | (15ull << 16) | 3623ull)) == L"536.23");
    Check("driver: NVIDIA 576.02", NvidiaVersion(DriverVersionFrom((32ull << 48) | (15ull << 16) | 7602ull)) == L"576.02");

    std::vector<Gpu> gpus(3);
    gpus[0].vendorId = 0x8086;
    gpus[0].vramBytes = 128ull << 20;
    gpus[1].vendorId = 0x10DE;
    gpus[1].deviceId = 0x2C05;
    gpus[1].vramBytes = 16ull << 30;
    gpus[1].name = L"NVIDIA GeForce RTX 5070 Ti";
    gpus[1].driver = v;
    gpus[1].haveDriver = true;
    gpus[2].vendorId = 0x1414;
    gpus[2].vramBytes = 64ull << 30;  // never the main one, however much it says
    Check("gpu: the main one", MainGpu(gpus) == 1);
    std::vector<Gpu> listed = gpus;
    listed.push_back(gpus[1]);  // the same adapter again, as Virtual Desktop's display shows it
    const std::vector<Gpu> distinct = Distinct(listed);
    Check("gpu: one of each, no Basic Render", distinct.size() == 2 && distinct[0].vendorId == 0x8086 &&
                                                   distinct[1].vendorId == 0x10DE);
    Check("gpu: none", MainGpu({}) == -1);
    const std::wstring line = GpuLine(gpus[1]);
    Check("gpu: line", line.find(L"RTX 5070 Ti") != std::wstring::npos &&
                           line.find(L"10DE:2C05") != std::wstring::npos &&
                           line.find(L"16384 MB") != std::wstring::npos &&
                           line.find(L"(566.14)") != std::wstring::npos);

    const std::vector<Found> clashes =
        FindClashes({L"explorer.exe", L"RTSS.exe", L"RTSSHooksLoader64.exe", L"MSIAfterburner.exe",
                     L"Overwolf.exe", L"steam.exe"});
    Check("clash: three found", clashes.size() == 3);
    Check("clash: RivaTuner once", clashes.size() == 3 && clashes[0].name == L"RivaTuner Statistics Server");
    Check("clash: Afterburner", clashes.size() == 3 && clashes[1].name == L"MSI Afterburner");
    Check("clash: Overwolf only maybe", clashes.size() == 3 && clashes[2].clash == Clash::Maybe);
    Check("clash: must close", MustClose(clashes));
    const std::wstring warning = CloseWarning(clashes);
    Check("clash: the warning names both",
          warning.find(L"Close RivaTuner Statistics Server and MSI Afterburner") == 0 &&
              warning.find(L"they hook") != std::wstring::npos);
    Check("clash: one", CloseWarning(FindClashes({L"rtss.exe"})).find(L"it hooks") != std::wstring::npos);
    Check("clash: nothing to close", CloseWarning(FindClashes({L"overwolf.exe"})).empty() &&
                                         !MustClose(FindClashes({L"overwolf.exe"})));
    Check("clash: nothing", FindClashes({L"steam.exe"}).empty());
    for (const Known& known : KnownSoftware()) {
        Check("clash: table names are lower case", LowerName(known.exe) == known.exe);
    }

    Check("windows: 11", WindowsLine(10, 0, 26300, 1000, L"25H2") == L"Windows 11 25H2 (build 26300.1000, 10.0)");
    Check("windows: 10", WindowsLine(10, 0, 19045, 5011, L"") == L"Windows 10 (build 19045.5011, 10.0)");
}

uint32_t ValueOf(const launcher::Values& values, const wchar_t* name, uint32_t missing = 999) {
    for (const auto& [key, value] : values) {
        if (std::wcscmp(key, name) == 0) return value;
    }
    return missing;
}

void TestNvidiaProfile() {
    using namespace launcher;
    Profile p = VrProfile();
    p.frameGen = true;  // even if a flat choice leaked into it
    p.upscaler = 1;
    const Values nvidia = GraphicsValues(p, true, true);
    Check("nvidia: Reflex off", ValueOf(nvidia, L"ReflexMode") == 0);
    Check("nvidia: frame generation off", ValueOf(nvidia, L"FrameGen") == 0);
    Check("nvidia: DLSS frame generation off", ValueOf(nvidia, L"DLSSG") == 0);
    Check("amd: Reflex left alone", ValueOf(GraphicsValues(p, true, false), L"ReflexMode") == 999);
    Check("flat nvidia: Reflex left alone", ValueOf(GraphicsValues(p, false, true), L"ReflexMode") == 999);
    Check("flat nvidia: frame generation as chosen", ValueOf(GraphicsValues(p, false, true), L"DLSSG") == 1);
    // Every value written is one whose original is kept (and put back by the uninstaller).
    for (const auto& [key, value] : nvidia) {
        bool kept = false;
        for (const wchar_t* k : GraphicsKeys()) kept = kept || std::wcscmp(k, key) == 0;
        Check("nvidia: every value is kept first", kept);
    }
}

void TestSafeModeFiles() {
    using namespace launcher;
    const std::vector<std::wstring> aside = SafeModeAside();
    bool realHits = false, swordDraw = false;
    for (const std::wstring& f : aside) {
        realHits = realHits || f == L"real_hits.txt";
        swordDraw = swordDraw || f == L"no_sword_draw.txt";
    }
    Check("safe files: the extras", realHits && aside.size() > 10);
    Check("safe files: never a no_ file (they keep the core on)", !swordDraw);
    for (const std::wstring& f : aside) {
        Check("safe files: only On switches", f.rfind(L"no_", 0) != 0);
    }
    const std::vector<std::wstring> some = {L"real_hits.txt", L"sparks.txt", L"vr_bow.txt"};
    Check("safe files: the list round trip", SafeModeList(SafeModeText(some)) == some);
    const std::vector<std::wstring> taken =
        SafeModeList("real_hits.txt\r\n..\\..\\Windows\\win.ini\r\nno_sword_draw.txt\r\nsparks.txt  \r\n");
    Check("safe files: only known names are taken",
          taken.size() == 2 && taken[0] == L"real_hits.txt" && taken[1] == L"sparks.txt");
}

// What blocks Play, what only warns, and the OpenXR .json reading.
void TestPreflight() {
    using namespace preflight;
    const auto Run = [](const Input& in) { return preflight::Check(in); };
    Input good;
    good.gameFound = true;
    good.buildSupported = true;
    good.buildText = L"Supported";
    good.modInstalled = true;
    good.loader = L"d3d12.dll";
    good.vigemInstalled = good.vigemRunning = true;
    good.runtimeName = L"Virtual Desktop";
    good.runtimeJson = good.runtimeLibrary = true;
    good.folderWritable = true;
    const auto has = [](const std::vector<Item>& items, Level level, Fix fix) {
        for (const Item& i : items) {
            if (i.level == level && i.fix == fix) return true;
        }
        return false;
    };
    const auto warns = [](const std::vector<Item>& items) {
        int n = 0;
        for (const Item& i : items) n += i.level == Level::Warn;
        return n;
    };
    Check("pre: all there, nothing blocks", !Blocks(Run(good)) && warns(Run(good)) == 0);

    Input in = good;
    in.vigemInstalled = in.vigemRunning = false;
    Check("pre: no ViGEmBus neither blocks nor warns (2026-12-15: the game's own pad, no driver)",
          !Blocks(Run(in)) && warns(Run(in)) == 0 && !has(Run(in), Level::Block, Fix::GetViGEmBus) &&
              !has(Run(in), Level::Warn, Fix::GetViGEmBus));
    in = good;
    in.vigemRunning = false;
    Check("pre: ViGEmBus not running, not asked: nothing", !Blocks(Run(in)) && warns(Run(in)) == 0);
    in = good;
    in.vigemAsked = true;
    in.vigemInstalled = in.vigemRunning = false;
    Check("pre: vigem asked and ViGEmBus missing only warns, with its fix",
          !Blocks(Run(in)) && has(Run(in), Level::Warn, Fix::GetViGEmBus));
    in.vigemInstalled = true;
    Check("pre: vigem asked and ViGEmBus not running only warns", !Blocks(Run(in)) && warns(Run(in)) == 1);
    in.vigemRunning = true;
    Check("pre: vigem asked and ViGEmBus running: fine", !Blocks(Run(in)) && warns(Run(in)) == 0);
    in = good;
    in.runtimeName.clear();
    Check("pre: no OpenXR runtime blocks", has(Run(in), Level::Block, Fix::OpenXrHelp));
    in = good;
    in.runtimeLibrary = false;
    Check("pre: the runtime's dll missing blocks", has(Run(in), Level::Block, Fix::OpenXrHelp));
    in = good;
    in.runtimeJson = false;
    Check("pre: the runtime's json missing blocks", Blocks(Run(in)));
    in = good;
    in.vigemInstalled = in.vigemRunning = false;
    in.runtimeName.clear();
    in.flat = true;
    Check("pre: flat needs neither", !Blocks(Run(in)));
    in = good;
    in.buildSupported = false;
    in.loader.clear();
    in.folderWritable = false;
    in.modInstalled = false;
    in.proxies = {L"dxgi.dll (ReShade)"};
    Check("pre: the rest only warn", !Blocks(Run(in)) && warns(Run(in)) == 5);
    in = good;
    in.gameFrameGen = true;
    Check("pre: the game's frame generation warns in VR", !Blocks(Run(in)) && warns(Run(in)) == 1);
    in.gameFgPerEye = true;  // game-fg
    Check("pre: the game's frame generation per eye does not warn", !Blocks(Run(in)) && warns(Run(in)) == 0);
    in.gameFgPerEye = false;
    in.flat = true;
    Check("pre: but not flat", warns(Run(in)) == 0);
    in = good;
    in.gameFound = false;
    Check("pre: no game blocks, with Browse", has(Run(in), Level::Block, Fix::Browse));

    Check("json: library_path", LibraryPath(L"{\"runtime\": {\"library_path\": \".\\\\vdxr.dll\"}}") == L".\\vdxr.dll");
    Check("json: no key", LibraryPath(L"{\"runtime\": {}}").empty());
    Check("json: unclosed", LibraryPath(L"{\"library_path\": \"abc").empty());
    Check("lib: relative to the json",
          LibraryFile(L"C:\\VD\\OpenXR\\vd.json", L"vdxr.dll") == L"C:\\VD\\OpenXR\\vdxr.dll");
    Check("lib: absolute", LibraryFile(L"C:\\a\\b.json", L"D:\\x\\y.dll") == L"D:\\x\\y.dll");
    Check("lib: empty", LibraryFile(L"C:\\a\\b.json", L"").empty());
}

}  // namespace

// crash_dump.txt and the director listener (2026-12-10).
void TestCrashDump() {
    using namespace tsv::crash;
    Check("dump: no file is indirect", ParseDumpKind(nullptr) == DumpKind::Indirect &&
                                           ParseDumpKind("") == DumpKind::Indirect);
    Check("dump: words", ParseDumpKind("full\r\n") == DumpKind::Full && ParseDumpKind("Small") == DumpKind::Small &&
                             ParseDumpKind("indirect") == DumpKind::Indirect &&
                             ParseDumpKind("whatever") == DumpKind::Indirect);
    Check("dump: flags", DumpFlags(DumpKind::Small) == (0x1000u | 0x20u) &&
                             DumpFlags(DumpKind::Indirect) == (0x1000u | 0x20u | 0x40u | 0x1u) &&
                             (DumpFlags(DumpKind::Full) & 0x2u) != 0);
    char name[64];
    DumpName(name, sizeof(name), 2026, 12, 10, 18, 27, 6);
    Check("dump: a name that sorts by time", std::strcmp(name, "tsushimavr_crash_20261210_182706.dmp") == 0);
    Check("dump: the last 10 kept", DumpsToDelete(3) == 0 && DumpsToDelete(10) == 0 && DumpsToDelete(13) == 3);
    Check("listener: the director's walks", DirectorRegister(0xA49D23) == 1 && DirectorRegister(0xA4B5F8) == 2 &&
                                                DirectorRegister(0xA49D24) == 0 &&
                                                std::strcmp(DumpKindName(DumpKind::Indirect), "indirect") == 0);
}

int main() {
    TestCrashDump();
    TestPreflight();
    TestProgress();
    TestSafeModeDecision();
    TestCompilerCrash();
    TestCrashFormat();
    TestSystemInfo();
    TestNvidiaProfile();
    TestSafeModeFiles();
    std::printf("diagnostics: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
