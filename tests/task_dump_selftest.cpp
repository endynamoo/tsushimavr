// Offline checks for the task dump (src/game/TaskDumpFormat.h): when it dumps, and the
// file's format that tools/task_diff.py reads.
#include <cstdio>
#include <set>
#include <string>

#include "game/TaskDumpFormat.h"

using namespace tsv::taskdump;

namespace {
int g_failed = 0, g_passed = 0;
void Check(const char* what, bool ok) {
    if (ok) {
        ++g_passed;
    } else {
        ++g_failed;
        std::printf("FAIL: %s\n", what);
    }
}

TaskSnap Make(int slot, int16_t index, int state) {
    TaskSnap t;
    t.slot = slot;
    t.address = 0x20000000000ull + slot * 0x100;
    t.readable = kTaskBytes;
    for (uint32_t i = 0; i < kTaskBytes; ++i) t.bytes[i] = static_cast<uint8_t>(i ^ slot);
    std::memcpy(t.bytes + 8, &index, 2);
    const int16_t parent = -1, from = 3, to = 7;
    std::memcpy(t.bytes + 0x34, &parent, 2);
    std::memcpy(t.bytes + 0x36, &from, 2);
    std::memcpy(t.bytes + 0x38, &to, 2);
    t.stateReadable = kStateBytes;
    // Upper bits set: only the low 4 count, signed.
    const uint32_t word = 0xABCDEF0u | (static_cast<uint32_t>(state) & 0xF);
    std::memcpy(t.state + kStateField, &word, 4);
    return t;
}
}  // namespace

int main() {
    // --- The trigger ---
    {
        Trigger tr;
        Check("trigger: not ready, no dump", tr.Update(0, 1, 0x1000, 10) == nullptr);
        Check("trigger: ready but not settled", tr.Update(100, 2, 0x1000, 10) == nullptr);
        Check("trigger: still settling", tr.Update(100 + kSettleMs - 1, 2, 0x1000, 10) == nullptr);
        const char* why = tr.Update(100 + kSettleMs, 2, 0x1000, 10);
        Check("trigger: a load's dump once settled", why && std::string(why).find("load") != std::string::npos);
        Check("trigger: only once", tr.Update(100 + kSettleMs + 50, 2, 0x1000, 10) == nullptr);
        tr.fileDue = true;
        why = tr.Update(100 + kSettleMs + 60, 2, 0x1000, 10);
        Check("trigger: the file saved again", why && std::string(why).find("saved") != std::string::npos);
        Check("trigger: the file's dump once", tr.Update(100 + kSettleMs + 70, 2, 0x1000, 10) == nullptr);
        // A load: the array changes; it waits to settle again.
        Check("trigger: rebuilt graph settles", tr.Update(10000, 2, 0x2000, 12) == nullptr);
        why = tr.Update(10000 + kSettleMs, 2, 0x2000, 12);
        Check("trigger: rebuilt graph dumps", why && std::string(why).find("load") != std::string::npos);
        // Not ready, then ready: another load.
        Check("trigger: unready", tr.Update(20000, 0, 0x2000, 12) == nullptr);
        tr.fileDue = true;
        Check("trigger: a file request waits for ready", tr.Update(20001, 0, 0x2000, 12) == nullptr);
        Check("trigger: ready again settles", tr.Update(21000, 2, 0x2000, 12) == nullptr);
        why = tr.Update(21000 + kSettleMs, 2, 0x2000, 12);
        Check("trigger: the load wins over the file", why && std::string(why).find("load") != std::string::npos);
        Check("trigger: and covers the file", tr.Update(21000 + kSettleMs + 1, 2, 0x2000, 12) == nullptr);
        Check("trigger: a silly count is not ready", Trigger{}.Update(0, 2, 0x1000, kMaxTasks + 1) == nullptr &&
                                                     Trigger{}.Update(kSettleMs, 2, 0x1000, -3) == nullptr);
        Trigger t2;
        t2.Update(0, 2, 0, 10);
        Check("trigger: no array is not ready", t2.Update(kSettleMs * 2, 2, 0, 10) == nullptr);
    }

    // --- The state ---
    {
        uint8_t rec[kStateBytes] = {};
        uint32_t w = 0xFFFFFFF2u;
        std::memcpy(rec + kStateField, &w, 4);
        Check("state: low 4 bits", StateOf(rec) == 2);
        w = 0x0000000Fu;
        std::memcpy(rec + kStateField, &w, 4);
        Check("state: signed", StateOf(rec) == -1);
        Check("state: names", std::string(StateName(0)) == "unavailable" &&
                                  std::string(StateName(1)) == "available" &&
                                  std::string(StateName(2)) == "complete" &&
                                  std::string(StateName(-1)) == "other");
    }

    // --- The head ---
    Check("head: in the image", HeadText(0x141141298ull, 0x140000000ull, 0x3800000) == "+0x1141298");
    Check("head: an id", HeadText(0x12345ull, 0x140000000ull, 0x3800000) == "0x0000000000012345");

    // --- Format and read back ---
    {
        std::string text = "# task_dump 1: test\ngraph +0x33C9CF0 (32 bytes)\n";
        uint8_t graph[32];
        for (int i = 0; i < 32; ++i) graph[i] = static_cast<uint8_t>(0xF0 + i % 16);
        HexLines(&text, graph, 32);
        const TaskSnap a = Make(0, 0, 2), b = Make(1, 1, 1);
        TaskSnap bad;
        bad.slot = 2;
        bad.address = 0x10;
        TaskSnap part = Make(3, 3, 0);
        part.readable = 0x40;  // too short for the fields
        TaskSnap nostate = Make(4, 4, 0);
        nostate.stateReadable = 0;
        for (const TaskSnap* t : std::initializer_list<const TaskSnap*>{&a, &b, &bad, &part, &nostate}) text += FormatTask(*t, 0x140000000ull, 0x3800000);
        Check("format: the task line",
              text.find("task 0 at 0x20000000000 index 0 state 2 complete parent -1 children [3,7)") !=
                  std::string::npos);
        Check("format: available", text.find("index 1 state 1 available") != std::string::npos);
        Check("format: unreadable", text.find("task 2 at 0x10 unreadable (0 bytes)") != std::string::npos);
        Check("format: short is unreadable", text.find("task 3 at 0x20000000300 unreadable (64 bytes)") !=
                                                 std::string::npos);
        Check("format: no state read", text.find("index 4 state ? unread") != std::string::npos);
        Check("format: a state record", text.find("  state record\n  s00:") != std::string::npos);
        Check("format: a hex line", text.find("\n  0F0: ") != std::string::npos);

        const auto tasks = ParseDump(text);
        Check("parse: five tasks", tasks.size() == 5);
        if (tasks.size() == 5) {
            Check("parse: slots", tasks[0].slot == 0 && tasks[1].slot == 1 && tasks[2].slot == 2 &&
                                      tasks[3].slot == 3 && tasks[4].slot == 4);
            Check("parse: index", tasks[1].index == 1 && tasks[2].index == -1 && tasks[3].index == -1);
            Check("parse: states", tasks[0].state == 2 && tasks[1].state == 1 && tasks[4].state == -99);
            Check("parse: bytes back", tasks[0].bytes.size() == kTaskBytes &&
                                           std::memcmp(tasks[0].bytes.data(), a.bytes, kTaskBytes) == 0);
            Check("parse: state bytes back", tasks[1].stateBytes.size() == kStateBytes &&
                                                 std::memcmp(tasks[1].stateBytes.data(), b.state, kStateBytes) == 0);
            Check("parse: the graph's head is not a task's", tasks[0].bytes[0] == a.bytes[0]);
            Check("parse: a short task's bytes", tasks[3].bytes.size() == 0x40);
            Check("parse: no state record", tasks[4].stateBytes.empty());
        }
    }

    // --- The file number ---
    {
        std::set<int> taken = {1, 2, 4};
        Check("number: first free", NextNumber([&](int n) { return taken.count(n) > 0; }) == 3);
        Check("number: none taken", NextNumber([](int) { return false; }) == 1);
    }

    std::printf("task_dump_selftest: %d passed, %d failed\n", g_passed, g_failed);
    return g_failed ? 1 : 0;
}
