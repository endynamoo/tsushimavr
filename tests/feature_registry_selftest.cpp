// Offline checks for the feature base (src/feature/Feature.h, Registry.h): the table's order,
// `after` validation, install and reverse removal, hooks only for installed features, switch
// views, and health.
//   build\bin\feature_registry_selftest.exe

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "feature/Registry.h"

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

using namespace tsv::feature;

std::vector<std::string> g_calls;

class Probe : public Feature {
public:
    Probe(std::string name, bool installs = true, std::wstring file = L"")
        : name_(std::move(name)), installs_(installs), file_(std::move(file)) {}
    std::string_view Name() const override { return name_; }
    std::wstring_view Switch() const override { return file_; }
    bool Install(const InstallCtx& ctx) override {
        g_calls.push_back("install " + name_);
        base = ctx.base;
        return installs_;
    }
    void Remove() override { g_calls.push_back("remove " + name_); }
    void ReadSwitch(const SwitchView& v) override {
        g_calls.push_back("switch " + name_);
        on = v.On();
        loud = v.Has("loud");
        point = v.Point();
    }
    void OnImage(const ImageCtx& ctx) override {
        g_calls.push_back("image " + name_);
        lastGameplay = ctx.gameplay;
    }
    void OnBlendFirst(const BlendCtx&) override { g_calls.push_back("blendfirst " + name_); }
    void OnBlend(const BlendCtx&) override { g_calls.push_back("blend " + name_); }
    void OnBody(const BodyCtx& ctx) override {
        g_calls.push_back("body " + name_);
        lastJin = ctx.jin;
    }
    void OnXr(const XrCtx& ctx) override {
        g_calls.push_back("xr " + name_);
        if (ctx.out) ctx.out->cover = ctx.out->cover || ctx.projection;
    }
    FeatureHealth Health() const override {
        FeatureHealth h;
        h.active = on;
        h.lastError = installs_ ? "" : "bytes differ";
        return h;
    }

    uintptr_t base = 0, lastJin = 0;
    bool on = false, loud = false, lastGameplay = false;
    SwitchPoint point = SwitchPoint::AfterBlockEffects;

private:
    std::string name_;
    bool installs_;
    std::wstring file_;
};

// A feature with no overrides but its name: every default is safe.
class Bare : public Feature {
public:
    std::string_view Name() const override { return "bare"; }
};

void TestOrderAndAfter() {
    Probe a("a"), b("b"), c("c");
    Registry r;
    Check("add: a", r.Add(&a));
    Check("add: b after a", r.Add(&b, {{"a"}}));
    Check("add: c after a, b", r.Add(&c, {{"a", "b"}}));
    Check("add: duplicate refused", !r.Add(&a));
    Check("add: null refused", !r.Add(nullptr));
    Check("order: table order", r.OrderNames() == std::vector<std::string>{"a", "b", "c"});
    Check("after: valid", r.Validate().empty());

    Probe d("d"), e("e");
    Registry bad;
    bad.Add(&d, {{"e"}});      // e comes later
    bad.Add(&e, {{"ghost"}});  // not in the table
    const std::vector<std::string> errors = bad.Validate();
    Check("after: two errors", errors.size() == 2);
    Check("after: later named", errors.size() == 2 && errors[0].find("comes before") != std::string::npos);
    Check("after: unknown named", errors.size() == 2 && errors[1].find("not in the table") != std::string::npos);
}

void TestInstallRemove() {
    g_calls.clear();
    Probe a("a"), b("b", false), c("c");
    Registry r;
    r.Add(&a);
    r.Add(&b);
    r.Add(&c);
    InstallCtx ctx;
    ctx.base = 0x1000;
    Check("install: two of three", r.InstallAll(ctx) == 2);
    Check("install: base passed", a.base == 0x1000 && c.base == 0x1000);
    Check("install: again installs nothing new", r.InstallAll(ctx) == 0 /* b asked again, still no */);
    g_calls.clear();
    r.RemoveAll();
    Check("remove: reverse, installed only",
          g_calls == std::vector<std::string>{"remove c", "remove a"});
    g_calls.clear();
    r.RemoveAll();
    Check("remove: twice removes nothing", g_calls.empty());
}

// Install stages (P3): each InstallAll installs only its stage's rows, in table order; the
// removal is the reverse of the install order across the stages, not of the table's.
void TestStages() {
    g_calls.clear();
    Probe a("a"), b("b"), c("c", false), d("d");
    Registry r;
    r.Add(&a, {.stage = InstallStage::AfterSwordTimer});
    r.Add(&b);
    r.Add(&c, {.stage = InstallStage::AfterArrowCounts});
    r.Add(&d, {.after = {"b"}, .stage = InstallStage::AfterArrowCounts});
    Check("stages: valid", r.Validate().empty());
    std::vector<std::string> refused;
    InstallCtx ctx;
    Check("stages: before hooks: b", r.InstallAll(ctx, &refused) == 1 && refused.empty());
    r.Image({});
    Check("stages: a later row's hooks wait for its stage", g_calls == std::vector<std::string>{"install b", "image b"});
    ctx.stage = InstallStage::AfterArrowCounts;
    Check("stages: arrow counts: d (c says no)", r.InstallAll(ctx, &refused) == 1);
    Check("stages: the refusal is named", refused == std::vector<std::string>{"c"});
    ctx.stage = InstallStage::AfterSwordTimer;
    Check("stages: sword timer: a", r.InstallAll(ctx) == 1);
    g_calls.clear();
    r.RemoveAll();
    Check("stages: removed in reverse of install order",
          g_calls == std::vector<std::string>{"remove a", "remove d", "remove b"});
}

void TestHooks() {
    g_calls.clear();
    Probe a("a"), b("b", false), c("c");
    Bare bare;
    Registry r;
    r.Add(&a);
    r.Add(&b);
    r.Add(&c);
    r.Add(&bare);
    ImageCtx img;
    r.Image(img);
    Check("hooks: none before install", g_calls.empty());
    r.InstallAll({});
    g_calls.clear();
    img.gameplay = true;
    r.Image(img);
    r.BlendFirst({});
    r.Blend({});
    r.Xr({}, XrPoint::AfterViews);
    Check("hooks: installed only, in order",
          g_calls == std::vector<std::string>{"image a", "image c", "blendfirst a", "blendfirst c", "blend a",
                                              "blend c", "xr a", "xr c"});
    Check("hooks: the snapshot reaches the feature", a.lastGameplay && c.lastGameplay);
}

// Body points (P5): each Body call runs only its point's installed rows, in table order; a row
// with an install stage of its own runs at its point only once installed.
void TestBody() {
    g_calls.clear();
    Probe a("a"), b("b"), c("c", false), d("d");
    Registry r;
    r.Add(&a, {.body = BodyPoint::AfterDash});
    r.Add(&b, {.stage = InstallStage::AfterSwordTimer, .body = BodyPoint::AfterDash});
    r.Add(&c, {.body = BodyPoint::AfterGaze});
    r.Add(&d, {.body = BodyPoint::AfterGaze});
    Check("body: valid", r.Validate().empty());
    r.InstallAll({});
    BodyCtx ctx;
    ctx.jin = 0x5000;
    g_calls.clear();
    r.Body(ctx, BodyPoint::AfterJin);
    Check("body: a point with no rows runs none", g_calls.empty());
    r.Body(ctx, BodyPoint::AfterDash);
    Check("body: a later stage's row waits for its install", g_calls == std::vector<std::string>{"body a"});
    InstallCtx late;
    late.stage = InstallStage::AfterSwordTimer;
    r.InstallAll(late);
    g_calls.clear();
    r.Body(ctx, BodyPoint::AfterDash);
    r.Body(ctx, BodyPoint::AfterGaze);
    Check("body: each point's installed rows, in table order",
          g_calls == std::vector<std::string>{"body a", "body b", "body d"});
    Check("body: the snapshot reaches the feature", a.lastJin == 0x5000 && d.lastJin == 0x5000 && c.lastJin == 0);
}

// XR points (P6): each Xr call runs only its point's installed rows, in table order; a row of
// the XR thread's stage runs only once that stage is installed; a row's answer reaches the hub
// (and the next row) through the frame's out.
void TestXr() {
    g_calls.clear();
    Probe a("a"), b("b"), c("c");
    Registry r;
    r.Add(&a, {.stage = InstallStage::XrThread, .xr = XrPoint::AfterViews});
    r.Add(&b, {.stage = InstallStage::XrThread, .xr = XrPoint::AfterEndFrame});
    r.Add(&c, {.xr = XrPoint::AfterViews});
    r.InstallAll({});
    XrFrameOut out;
    XrCtx ctx;
    ctx.out = &out;
    ctx.projection = true;
    g_calls.clear();
    r.Xr(ctx, XrPoint::AfterViews);
    Check("xr: the XR stage's rows wait for their install", g_calls == std::vector<std::string>{"xr c"});
    InstallCtx xrStage;
    xrStage.stage = InstallStage::XrThread;
    r.InstallAll(xrStage);
    g_calls.clear();
    r.Xr(ctx, XrPoint::AfterViews);
    r.Xr(ctx, XrPoint::AfterEndFrame);
    Check("xr: each point's installed rows, in table order",
          g_calls == std::vector<std::string>{"xr a", "xr c", "xr b"});
    Check("xr: a row's answer reaches the hub", out.cover);
    XrFrameOut fresh;
    Check("xr: the out's defaults are seamless::Frame's", !fresh.cover && fresh.hud && !fresh.fadeBlack);
}

void TestSwitches() {
    namespace fs = std::filesystem;
    const fs::path dir = fs::temp_directory_path() / "tsv_feature_registry_selftest";
    fs::create_directories(dir);
    { std::ofstream(dir / "probe_a.txt") << "quiet loud\n"; }
    fs::remove(dir / "probe_c.txt");
    tsv::switches::SetRunForTest({});
    Probe a("a", true, L"probe_a.txt"), c("c", true, L"probe_c.txt"), n("n");
    Registry r;
    r.Add(&a);
    r.Add(&c);
    r.Add(&n);
    r.InstallAll({});
    std::wstring d = dir.wstring() + L"\\";
    r.ReadSwitches(d, SwitchPoint::AfterViewNear);
    Check("switch: present is on", a.on);
    Check("switch: word found", a.loud);
    Check("switch: absent is off", !c.on);
    Check("switch: no file name is off", !n.on);
    Check("switch: words", SwitchView::HasWord("a b  c\r\n", "c") && !SwitchView::HasWord("abc", "b"));

    // The control thread's points (P7): a row reads only at the points it names (P2's place when
    // it names none), in table order within a point, and its view says which point.
    Probe p1("p1"), p2("p2"), p3("p3");
    Registry rp;
    rp.Add(&p1, {.reads = {SwitchPoint::AfterHaptics, SwitchPoint::AfterNoKatana}});
    rp.Add(&p2);
    rp.Add(&p3, {.reads = {SwitchPoint::AfterHaptics}});
    g_calls.clear();
    rp.ReadSwitches(d, SwitchPoint::AfterHaptics);
    Check("switch points: none before the install", g_calls.empty());
    rp.InstallAll({});
    g_calls.clear();
    rp.ReadSwitches(d, SwitchPoint::AfterHaptics);
    Check("switch points: that point's rows, in table order",
          g_calls == std::vector<std::string>{"switch p1", "switch p3"});
    Check("switch points: the view says the point", p1.point == SwitchPoint::AfterHaptics);
    g_calls.clear();
    rp.ReadSwitches(d, SwitchPoint::AfterViewNear);
    Check("switch points: a row naming none reads at P2's place", g_calls == std::vector<std::string>{"switch p2"});
    g_calls.clear();
    rp.ReadSwitches(d, SwitchPoint::AfterNoKatana);
    Check("switch points: a row's second point", g_calls == std::vector<std::string>{"switch p1"} &&
                                                     p1.point == SwitchPoint::AfterNoKatana);

    const std::vector<Registry::HealthRow> h = r.Healths();
    Check("health: one row each", h.size() == 3);
    Check("health: installed and active", h.size() == 3 && h[0].health.installed && h[0].health.active);
    Check("health: inactive", h.size() == 3 && !h[1].health.active);

    Probe broken("broken", false);
    Registry r2;
    r2.Add(&broken);
    r2.InstallAll({});
    const std::vector<Registry::HealthRow> h2 = r2.Healths();
    Check("health: not installed, with its error",
          h2.size() == 1 && !h2[0].health.installed && h2[0].health.lastError == "bytes differ");
    fs::remove_all(dir);
}

}  // namespace

int main() {
    TestOrderAndAfter();
    TestInstallRemove();
    TestStages();
    TestHooks();
    TestBody();
    TestXr();
    TestSwitches();
    std::printf("feature_registry_selftest: %d checks, %d failed\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
