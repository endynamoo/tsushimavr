// Offline checks for the D3D12 draw trace's records and summary
// (src/platform/DrawTraceFormat.h).
//
//   build\bin\draw_trace_selftest.exe

#include <cstdio>
#include <string>
#include <vector>

#include "platform/DrawTraceFormat.h"

using namespace tsv::drawtrace;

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

}  // namespace

int main() {
    TestHeadTier();
    TestPacking();
    TestFormat();
    TestSummary();
    std::printf("draw_trace: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
