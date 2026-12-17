// Offline checks for the D3D12 draw trace's records and summary
// (src/platform/DrawTraceFormat.h).
//
//   build\bin\draw_trace_selftest.exe

#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "platform/DrawTraceFormat.h"

using namespace tsv::drawtrace;

namespace tsv::drawtrace {
int VtableChecks();  // tests/draw_trace_vtable.cpp: compile-time checks against the SDK
}

namespace {

int g_checks = 0;
int g_failures = 0;

void Check(const char* name, bool ok) {
    ++g_checks;
    if (!ok) {
        ++g_failures;
        if (g_failures <= 20) {
            std::printf("FAIL %s\n", name);
        }
    }
}

bool Has(const std::string& text, const char* part) {
    return text.find(part) != std::string::npos;
}

struct Builder {
    std::vector<Record> records;
    uint64_t seq = 0;
    void Add(uint16_t kind, uint64_t list, uint32_t thread, uint64_t a0 = 0, uint64_t a1 = 0,
             uint64_t a2 = 0, uint64_t a3 = 0, uint64_t a4 = 0) {
        Record r;
        r.seq = seq++;
        r.list = list;
        r.kind = kind;
        r.thread = thread;
        r.a[0] = a0;
        r.a[1] = a1;
        r.a[2] = a2;
        r.a[3] = a3;
        r.a[4] = a4;
        records.push_back(r);
    }
};

void TestHeadTier() {
    Check("tier: 82452 is LOD1536", HeadTier(82452) == 1);
    Check("tier: 1596 is LOD1536", HeadTier(1596) == 1);
    Check("tier: 16488 is LOD2310", HeadTier(16488) == 2);
    Check("tier: 318 is LOD2310", HeadTier(318) == 2);
    Check("tier: 82451 is neither", HeadTier(82451) == 0);
    Check("tier: 0 is neither", HeadTier(0) == 0);
}

void TestPacking() {
    View v;
    v.width = 3840;
    v.height = 2160;
    v.arraySize = 6;
    v.format = 40;
    v.dimension = 4;
    v.samples = 1;
    const View back = UnpackView(PackView(v));
    Check("pack: width", back.width == 3840);
    Check("pack: height", back.height == 2160);
    Check("pack: array", back.arraySize == 6);
    Check("pack: format", back.format == 40);
    Check("pack: dimension", back.dimension == 4);
    Check("pack: samples", back.samples == 1);
    v.width = 100000;  // a buffer's width: clamped, not spilled into height
    const View clamped = UnpackView(PackView(v));
    Check("pack: width clamps", clamped.width == 0xFFFF && clamped.height == 2160);
    const uint64_t slice = PackSlice(3, 1, 2);
    Check("slice: first", SliceFirst(slice) == 3);
    Check("slice: count", SliceCount(slice) == 1);
    Check("slice: mip", SliceMip(slice) == 2);
}

void TestFormat() {
    Record r;
    r.seq = 7;
    r.list = 0xABC;
    r.thread = 12;
    r.kind = kDrawIndexed;
    r.a[0] = 82452;
    r.a[1] = 1;
    r.a[2] = 300;
    r.a[3] = static_cast<uint32_t>(-5);
    const std::string draw = FormatRecord(r);
    Check("format: draw count", Has(draw, "DRAWIDX n=82452"));
    Check("format: negative base vertex", Has(draw, "base=-5"));
    Check("format: head tag", Has(draw, "<HEAD1536?>"));
    r.a[0] = 999;
    Check("format: no tag", !Has(FormatRecord(r), "HEAD"));

    // Mesh slicing's stage 0 (slice.txt): root arguments and the marked enemy's draws.
    Record root;
    root.seq = 8;
    root.list = 0xABC;
    root.kind = kRootSignature;
    root.a[0] = 0x1234;
    Check("format: root signature", Has(FormatRecord(root), "ROOTSIG 0x1234"));
    root.kind = kRootArg;
    root.a[0] = kArgCbv;
    root.a[1] = 3;
    root.a[2] = 0xFF00;
    Check("format: root CBV", Has(FormatRecord(root), "ROOT[3] CBV 0xFF00"));
    root.a[0] = kArgTable;
    Check("format: root table", Has(FormatRecord(root), "ROOT[3] TABLE 0xFF00"));
    root.a[0] = kArgConstants;
    root.a[2] = 4;
    root.a[3] = 12;
    root.a[4] = 0xAB;
    Check("format: root constants", Has(FormatRecord(root), "ROOT[3] CONSTS n=12 at=4 first=0xAB"));
    root.kind = kSliceDraw;
    root.a[0] = 3;
    root.a[1] = 2;
    const std::string his = FormatRecord(root);
    Check("format: his draw by both", Has(his, "by his block's address") && Has(his, "by the thread tag") &&
                                          Has(his, "(param 2)"));
    root.a[0] = 2;
    Check("format: his draw by tag only", !Has(FormatRecord(root), "address"));

    r.kind = kTargets;
    r.a[0] = 2 | 0x100;
    r.a[1] = 0x5000;
    r.a[2] = 0x7000;
    View v;
    v.width = 2048;
    v.height = 2048;
    v.arraySize = 4;
    v.format = 40;
    r.a[3] = PackView(v);
    r.a[4] = PackSlice(2, 1, 0);
    const std::string om = FormatRecord(r);
    Check("format: targets", Has(om, "OM rtvs=2 single=1 dsv=0x5000"));
    Check("format: depth view", Has(om, "2048x2048 arr=4 fmt=40(D32_FLOAT)"));
    Check("format: slice", Has(om, "slice=2+1"));
    r.a[2] = 0;
    Check("format: unseen view", Has(FormatRecord(r), "view not seen"));
    r.a[1] = 0;
    Check("format: no depth", Has(FormatRecord(r), "dsv=0x0 none"));

    r.kind = kBeginEvent;
    const wchar_t name[] = L"ESM Closeup";
    r.a[0] = 0 | (static_cast<uint64_t>(sizeof(name)) << 32);
    std::memset(&r.a[1], 0, 32);
    std::memcpy(&r.a[1], name, sizeof(name) < 32 ? sizeof(name) : 32);
    Check("format: unicode event", Has(FormatRecord(r), "\"ESM Closeup\""));

    r.kind = kViewport;
    r.a[0] = 1;
    const float w = 1024.0f;
    uint32_t bits = 0;
    std::memcpy(&bits, &w, 4);
    r.a[1] = 0;
    r.a[2] = 0;
    r.a[3] = bits;
    r.a[4] = bits;
    Check("format: viewport", Has(FormatRecord(r), "0,0 1024x1024"));

    // Every kind, and garbage, formats without crashing.
    for (uint16_t k = 0; k < 40; ++k) {
        r.kind = k;
        r.a[0] = ~0ull;
        Check("format: any kind", !FormatRecord(r).empty());
    }
}

void TestSummary() {
    Builder b;
    View mainDepth;
    mainDepth.width = 1920;
    mainDepth.height = 1080;
    mainDepth.arraySize = 1;
    mainDepth.format = 40;
    View shadow;
    shadow.width = 2048;
    shadow.height = 2048;
    shadow.arraySize = 4;
    shadow.format = 55;

    b.Add(kPresent, 0, 1, 0);
    // List 1 on thread 2: the main view, with a head draw and an ordinary one.
    b.Add(kReset, 0x100, 2, 0xAAA);
    b.Add(kTargets, 0x100, 2, 1, 0x10, 0x9000, PackView(mainDepth), PackSlice(0, 1, 0));
    b.Add(kRtv, 0x100, 2, 0, 0x20, 0x9100, PackView(mainDepth), 0);
    b.Add(kIndexBuffer, 0x100, 2, 0xB0000, 4096, 42);
    b.Add(kDrawIndexed, 0x100, 2, 82452, 1, 0, 0, 0);
    b.Add(kDrawIndexed, 0x100, 2, 1234, 1, 0, 0, 0);
    b.Add(kClose, 0x100, 2);
    // List 2 on thread 3: two cascades of one shadow array, an indirect draw.
    b.Add(kReset, 0x200, 3, 0);
    b.Add(kTargets, 0x200, 3, 0, 0x30, 0x8000, PackView(shadow), PackSlice(0, 1, 0));
    b.Add(kDrawIndexed, 0x200, 3, 82452, 1, 0, 0, 0);
    b.Add(kTargets, 0x200, 3, 0, 0x31, 0x8000, PackView(shadow), PackSlice(1, 1, 0));
    b.Add(kDrawIndexed, 0x200, 3, 16488, 2, 0, 0, 0);
    b.Add(kIndirect, 0x200, 3, 0x5150, 256, 0x7777, 0, 0);
    b.Add(kClose, 0x200, 3);
    b.Add(kExecute, 0xF00, 1, 2, 0);
    b.Add(kExecuteList, 0x100, 1, 0xF00, 0);
    b.Add(kExecuteList, 0x200, 1, 0xF00, 1);
    b.Add(kPresent, 0, 1, 1);
    // Frame 1: a colour-only pass and an unseen depth view.
    b.Add(kReset, 0x100, 2, 0);
    b.Add(kTargets, 0x100, 2, 1, 0, 0, 0, 0);
    b.Add(kRtv, 0x100, 2, 0, 0x40, 0x6000, PackView(mainDepth), 0);
    b.Add(kDraw, 0x100, 2, 3, 1, 0, 0);
    b.Add(kTargets, 0x100, 2, 0, 0x55, 0, 0, 0);
    b.Add(kDrawIndexed, 0x100, 2, 6624, 1, 0, 0, 0);
    b.Add(kPresent, 0, 1, 2);

    const std::string s = Summarize(b.records);
    Check("summary: frame 0 totals",
          Has(s, "frame 0: records=17 draws=5 indexed=4 indirect=1 executes=1 lists=2 om=3 "
                 "head1536=2 head2310=1"));
    Check("summary: frame 1 totals", Has(s, "frame 1: records=6 draws=2 indexed=1 indirect=0"));
    Check("summary: two threads record", Has(s, "thread 2:") && Has(s, "thread 3:"));
    Check("summary: lists", Has(s, "lists recorded=2, executed=2"));
    Check("summary: main depth pass",
          Has(s, "pass depth=0x9000 slice=0+1 1920x1080 arr=1 fmt=40(D32_FLOAT) rtvs=1"));
    Check("summary: main pass draws",
          Has(s, "draws=2 indexed=2 indirect=0 inst=2 lists=1 threads=1 head1536=1 head2310=0 [82452 x1]"));
    Check("summary: cascade 0", Has(s, "pass depth=0x8000 slice=0+1 2048x2048 arr=4 fmt=55(D16_UNORM)"));
    Check("summary: cascade 1 apart",
          Has(s, "pass depth=0x8000 slice=1+1") && Has(s, "head2310=1 [16488 x1]"));
    Check("summary: indirect in cascade 1", Has(s, "draws=2 indexed=1 indirect=1"));
    Check("summary: colour-only pass", Has(s, "pass colour-only=0x6000"));
    Check("summary: unseen depth handle", Has(s, "pass depth-handle=0x55"));
    Check("summary: signature", Has(s, "sig 0x5150: calls=1 maxCount=256 argBuffers=1"));
    Check("summary: candidates", Has(s, "## head-count draws (4, first 4 shown)"));
    Check("summary: candidate keys",
          Has(s, "f0 t2 L=0x100 pass=0x9000/0 n=82452 start=0 base=0 inst=1 ib=0xB0000 size=4096 fmt=42"));
    Check("summary: candidate in frame 1", Has(s, "f1 t2 L=0x100 pass=0x55/0 n=6624"));
    // Passes in first-use order: main view first.
    Check("summary: order", s.find("pass depth=0x9000") < s.find("pass depth=0x8000"));

    const std::string capped = Summarize(b.records, 1);
    Check("summary: candidate cap", Has(capped, "(4, first 1 shown)"));
    Check("summary: empty", Has(Summarize({}), "frame 0: records=0"));
}

uint64_t FloatBitsOf(float f) {
    uint32_t b = 0;
    std::memcpy(&b, &f, 4);
    return b;
}

void TestBarrierFormat() {
    Record r;
    r.seq = 3;
    r.list = 0x100;
    r.thread = 1;
    r.kind = kBarrier;
    r.a[0] = PackBarrier(0, 0, 1, 4);
    r.a[1] = 0x9000;
    r.a[2] = kAllSubresources;
    r.a[3] = 0x10;
    r.a[4] = 0x20 | 0x80;
    const std::string t = FormatRecord(r);
    Check("barrier: text", Has(t, "BARRIER[1/4] res=0x9000 sub=all DEPTH_WRITE -> DEPTH_READ|PIXEL_SHADER_RESOURCE"));
    r.a[2] = 1;
    r.a[0] = PackBarrier(0, 1, 0, 1);
    Check("barrier: a subresource, split", Has(FormatRecord(r), "sub=1 ") && Has(FormatRecord(r), "BEGIN_ONLY"));
    r.a[0] = PackBarrier(1, 0, 0, 1);
    r.a[1] = 0x9000;
    r.a[2] = 0x9100;
    Check("barrier: aliasing", Has(FormatRecord(r), "ALIASING 0x9000 -> 0x9100"));
    r.a[0] = PackBarrier(2, 0, 0, 1);
    Check("barrier: uav", Has(FormatRecord(r), "UAV res=0x9000"));
    Check("states: common", StateText(0) == "COMMON");
    Check("states: generic read", StateText(0xAC3) == "GENERIC_READ");
    Check("states: unknown bits kept", Has(StateText(0x10 | 0x80000000u), "DEPTH_WRITE|0x80000000"));
    Check("layouts: names", LayoutText(4) == "DEPTH_STENCIL_WRITE" && LayoutText(0xFFFFFFFFu) == "UNDEFINED" &&
                                LayoutText(99) == "layout99");
    r.kind = kTextureBarrier;
    r.a[0] = PackBarrier(1, 0, 0, 2);
    r.a[1] = 0x9000;
    r.a[2] = 4 | (static_cast<uint64_t>(5) << 32);
    r.a[3] = 0x20 | (static_cast<uint64_t>(0x40) << 32);
    r.a[4] = PackTextureRange(0xFFFFFFFFu, 0, 2, 0);
    const std::string tex = FormatRecord(r);
    Check("texture barrier: text", Has(tex, "TEXBARRIER[0/2] res=0x9000 sub=-1 planes=0+2 DEPTH_STENCIL_WRITE -> DEPTH_STENCIL_READ"));
    r.kind = kDiscard;
    r.a[0] = 0x9000;
    r.a[1] = ~0ull;
    Check("discard: all", Has(FormatRecord(r), "DISCARD res=0x9000 all"));
    r.kind = kCopy;
    r.a[0] = 0x7000;
    r.a[1] = 0x9000;
    r.a[2] = 0 | (static_cast<uint64_t>(0) << 32);
    r.a[3] = 1;
    Check("copy: text", Has(FormatRecord(r), "COPYREGION dst=0x7000/0 src=0x9000/0"));
    r.kind = kClearDepth;
    r.a[0] = 0x55;
    r.a[1] = 0x9000;
    r.a[2] = 0;
    r.a[3] = 0;
    r.a[4] = PackClear(3, 0, static_cast<uint32_t>(FloatBitsOf(0.0f)));
    Check("clear: flags and depth", Has(FormatRecord(r), "flags=3 depth=0 stencil=0"));
    r.a[4] = PackClear(1, 7, static_cast<uint32_t>(FloatBitsOf(1.0f)));
    Check("clear: forward-Z value", Has(FormatRecord(r), "flags=1 depth=1 stencil=7"));
}

// Two frames of a main depth and a second one: the states its barriers leave at each present,
// in the order the lists are executed (not recorded), and what is flagged.
void TestDepthStates() {
    Builder b;
    View depth;
    depth.width = 2560;
    depth.height = 1440;
    depth.arraySize = 1;
    depth.format = 20;
    depth.samples = 1;
    const uint64_t kMain = 0x9000, kUi = 0x9500, kOther = 0x7777;
    b.Add(kPresent, 0, 1, 0);
    // List A: the main pass. Recorded first, executed second.
    b.Add(kReset, 0xA, 2, 0);
    b.Add(kBarrier, 0xA, 2, PackBarrier(0, 0, 0, 1), kMain, kAllSubresources, 0x20 | 0x80, 0x10);
    b.Add(kTargets, 0xA, 2, 1, 0x55, kMain, PackView(depth), PackSlice(0, 1, 0));
    b.Add(kClearDepth, 0xA, 2, 0x55, kMain, PackView(depth), PackSlice(0, 1, 0),
          PackClear(3, 0, static_cast<uint32_t>(FloatBitsOf(0.0f))));
    b.Add(kDraw, 0xA, 2, 3, 1, 0, 0);
    b.Add(kDraw, 0xA, 2, 3, 1, 0, 0);
    b.Add(kBarrier, 0xA, 2, PackBarrier(0, 0, 0, 2), kMain, kAllSubresources, 0x10, 0x20 | 0x80);
    b.Add(kBarrier, 0xA, 2, PackBarrier(0, 0, 1, 2), kOther, 0, 0x4, 0x80);  // not a depth target
    b.Add(kClose, 0xA, 2);
    // List B: before it, a copy out of the main depth and the UI's own depth.
    b.Add(kReset, 0xB, 3, 0);
    b.Add(kCopy, 0xB, 3, 0x6000, kMain, 0, 1);
    b.Add(kTargets, 0xB, 3, 1, 0x56, kUi, PackView(depth), PackSlice(0, 1, 0));
    b.Add(kClearDepth, 0xB, 3, 0x56, kUi, PackView(depth), PackSlice(0, 1, 0),
          PackClear(1, 0, static_cast<uint32_t>(FloatBitsOf(0.0f))));
    b.Add(kDraw, 0xB, 3, 6, 1, 0, 0);
    b.Add(kBarrier, 0xB, 3, PackBarrier(1, 0, 0, 1), kUi, kOther);
    b.Add(kDiscard, 0xB, 3, kUi, ~0ull);
    // An R32_FLOAT colour target (a linear depth of the game's?) with many draws.
    View r32 = depth;
    r32.format = 41;
    b.Add(kTargets, 0xB, 3, 1, 0, 0, 0, 0);
    b.Add(kRtv, 0xB, 3, 0, 0x57, 0x9600, PackView(r32), PackSlice(0, 1, 0));
    for (int i = 0; i < 5; ++i) b.Add(kDraw, 0xB, 3, 3, 1, 0, 0);
    b.Add(kBarrier, 0xB, 3, PackBarrier(0, 0, 0, 1), 0x9600, kAllSubresources, 0x4, 0x80);
    b.Add(kClose, 0xB, 3);
    b.Add(kExecute, 0xF0, 1, 2, 0);
    b.Add(kExecuteList, 0xA, 1, 0xF0, 0);
    b.Add(kExecuteList, 0xB, 1, 0xF0, 1);
    b.Add(kPresent, 0, 1, 1);
    // Frame 1: list A again, but its first barrier says the state was something else, and the
    // depth plane alone goes to COPY_SOURCE.
    b.Add(kReset, 0xA, 2, 0);
    b.Add(kBarrier, 0xA, 2, PackBarrier(0, 0, 0, 1), kMain, kAllSubresources, 0x0, 0x10);
    b.Add(kBarrier, 0xA, 2, PackBarrier(0, 0, 0, 1), kMain, 0, 0x10, 0x800);
    b.Add(kClose, 0xA, 2);
    b.Add(kExecuteList, 0xA, 1, 0xF0, 0);
    b.Add(kPresent, 0, 1, 2);

    const std::string s = DepthStates(b.records);
    Check("depth states: the main depth", Has(s, "depth 0x9000 2560x1440 arr=1 fmt=20(D32_FLOAT_S8X24_UINT) ms=1 | binds=1 draws=2 clears=1 (last flags=3 depth=0)"));
    Check("depth states: main is flagged", Has(s, "<MAIN VIEW? most draws>") &&
                                               s.find("<MAIN VIEW?") < s.find("depth 0x9500"));
    Check("depth states: transitions in order",
          Has(s, "f0 L=0xA TRANSITION sub=all DEPTH_READ|PIXEL_SHADER_RESOURCE -> DEPTH_WRITE\n") &&
              s.find("-> DEPTH_WRITE\n") < s.find("DEPTH_WRITE -> DEPTH_READ|PIXEL_SHADER_RESOURCE"));
    Check("depth states: state at present 1",
          Has(s, "----- present 1: all=DEPTH_READ|PIXEL_SHADER_RESOURCE"));
    Check("depth states: the copy out of it", Has(s, "COPYREGION to 0x6000"));
    Check("depth states: a mismatch is flagged", Has(s, "COMMON -> DEPTH_WRITE  (MISMATCH"));
    Check("depth states: a plane apart",
          Has(s, "----- present 2: sub0=COPY_SOURCE, all=DEPTH_WRITE"));
    Check("depth states: aliasing flagged", Has(s, "aliased=1 discards=1") &&
                                                Has(s, "ALIASING 0x9500 -> 0x7777"));
    Check("depth states: no state before a barrier", Has(s, "----- present 0: not known yet"));
    Check("depth states: other resources left out", !Has(s, "depth 0x7777"));
    Check("depth states: the UI's depth", Has(s, "depth 0x9500") && Has(s, "(last flags=1 depth=0)"));
    Check("depth states: in Summarize", Has(Summarize(b.records), "## depth targets: barriers"));
    Check("depth states: none", Has(DepthStates({}), "none seen"));
    Check("depth states: an R32_FLOAT colour target, not the main view",
          Has(s, "r32-colour 0x9600 2560x1440 arr=1 fmt=41(R32_FLOAT)") &&
              Has(s, "RENDER_TARGET -> PIXEL_SHADER_RESOURCE") &&
              s.find("<MAIN VIEW?") < s.find("depth 0x9500"));
    const std::string capped = DepthStates(b.records, 1);
    Check("depth states: capped, presents kept",
          Has(capped, " more\n") && Has(capped, "----- present 2"));
}


// The sun's shadow mask (named by a NOTE, game_fg.txt mask_probe=1): each eye's NOTE, its
// barriers in execution order with the queue, its UAV barriers, and its state at each present.
void TestMaskStates() {
    Builder b;
    const uint64_t kMask = 0x4400, kQueue = 0xF0, kCompute = 0xF1;
    b.Add(kPresent, 0, 1, 0);
    b.Add(kNote, 0, 5, 1, 0, kMask, 0, 77);  // the left eye's mask pass, recorded by the engine
    b.Add(kReset, 0xC, 2, 0);
    b.Add(kBarrier, 0xC, 2, PackBarrier(0, 0, 0, 1), kMask, kAllSubresources, 0x40, 0x8);
    b.Add(kBarrier, 0xC, 2, PackBarrier(2, 0, 0, 1), kMask);
    b.Add(kBarrier, 0xC, 2, PackBarrier(0, 0, 0, 1), kMask, kAllSubresources, 0x8, 0x40);
    b.Add(kClose, 0xC, 2);
    b.Add(kExecute, kCompute, 1, 1, 2);
    b.Add(kExecuteList, 0xC, 1, kCompute, 0);
    b.Add(kPresent, 0, 1, 1);
    b.Add(kNote, 0, 5, 1, 1, kMask, 0, 78);  // the right eye's, the same resource
    b.Add(kReset, 0xD, 2, 0);
    b.Add(kBarrier, 0xD, 2, PackBarrier(0, 0, 0, 1), kMask, kAllSubresources, 0x40, 0x8);
    b.Add(kBarrier, 0xD, 2, PackBarrier(1, 0, 0, 1), 0, kMask);
    b.Add(kClose, 0xD, 2);
    b.Add(kExecute, kQueue, 1, 1, 0);
    b.Add(kExecuteList, 0xD, 1, kQueue, 0);
    b.Add(kPresent, 0, 1, 2);

    const std::string s = DepthStates(b.records);
    Check("mask states: its row", Has(s, "shadow-mask 0x4400 (the sun's shadow mask: NOTEs left=1 right=1 "
                                         "not-a-pair=0) | mismatches=0 aliased=1 discards=0") &&
                                       Has(s, "uav-barriers=1"));
    Check("mask states: the left eye's NOTE", Has(s, "f0 NOTE the engine recorded the left eye's mask pass here (k=0 counter=77)"));
    Check("mask states: the right eye's NOTE", Has(s, "NOTE the engine recorded the right eye's mask pass here (k=0 counter=78)"));
    Check("mask states: the queue of each list",
          Has(s, "L=0xC q=0xF1(compute) TRANSITION sub=all NON_PIXEL_SHADER_RESOURCE -> UNORDERED_ACCESS") &&
              Has(s, "L=0xD q=0xF0(direct) TRANSITION"));
    Check("mask states: a UAV barrier", Has(s, "L=0xC q=0xF1(compute) UAV barrier"));
    Check("mask states: the state at the left eye's present",
          Has(s, "----- present 1: all=NON_PIXEL_SHADER_RESOURCE"));
    Check("mask states: the state at the right eye's present",
          Has(s, "----- present 2: all=UNORDERED_ACCESS"));
    Check("mask states: aliasing flagged", Has(s, "q=0xF0(direct) ALIASING 0x0 -> 0x4400"));
    Check("mask states: not a depth row", !Has(s, "depth 0x4400") && !Has(s, "<MAIN VIEW?"));
}
}  // namespace

int main() {
    Check("vtable: slots and numbers match the SDK", VtableChecks() == 1);
    TestBarrierFormat();
    TestDepthStates();
    TestMaskStates();
    TestHeadTier();
    TestPacking();
    TestFormat();
    TestSummary();
    std::printf("draw_trace: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
