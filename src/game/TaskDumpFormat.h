#pragma once

// The task-graph dump's pure part (task_dump.txt, a dev probe; the game side in TaskDump.cpp,
// the design in docs/CRUNCH-START-RESEARCH.md, "The task dump"). No Windows here, so
// tests/task_dump_selftest.cpp checks it offline: when to dump, and the file's format, which
// tools/task_diff.py reads.

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace tsv::taskdump {

// [static] offsets from the image base (docs/CRUNCH-START-RESEARCH.md).
inline constexpr uint32_t kGraph = 0x33C9CF0;      // the global CTaskGraph
inline constexpr uint32_t kTaskArray = 0x33C9D18;  // graph+0x28: the task pointers
inline constexpr uint32_t kStates = 0x33C9D20;     // graph+0x30: the state records
inline constexpr uint32_t kTaskCount = 0x33C9D40;  // graph+0x50: int16, the tasks (+0x6BF975)
inline constexpr uint32_t kReady = 0x33C9DF0;      // graph+0x100: int, >= 2 is ready
// The graph's vtable (its constructor +0x6BADB0). Its slot 0, +0x6D9B30, is the graph's state
// query, a leaf that only reads: state = the low 4 bits, signed, of the dword at
// [graph+0x30] + index * 0x30 + 0x20 (index: the task's word at +8; also read so at +0x6D32A4).
// The probe reads the same dword itself; it calls nothing of the game's.
inline constexpr uint32_t kGraphVtable = 0x1141298;
inline constexpr uint32_t kStateBytes = 0x30;  // one state record
inline constexpr uint32_t kStateField = 0x20;
inline constexpr uint32_t kGraphBytes = 0x300;  // the graph's head, dumped raw
inline constexpr uint32_t kTaskBytes = 0x100;   // each task's head, dumped raw
inline constexpr int kMaxTasks = 16384;         // more is not a task count
inline constexpr int kReadyLevel = 2;
inline constexpr uint64_t kSettleMs = 2000;  // ready this long before a dump

// When to dump. Fed on the game's thread each camera update.
struct Trigger {
    bool wasReady = false;
    uint64_t array = 0;
    int count = 0;
    uint64_t readySince = 0;  // when the graph last became ready (or changed)
    bool loadDue = false;     // a load's dump is owed
    bool fileDue = false;     // task_dump.txt was saved again

    // Returns the reason to dump now, or nullptr.
    const char* Update(uint64_t nowMs, int ready, uint64_t taskArray, int taskCount) {
        const bool readyNow = ready >= kReadyLevel && taskArray != 0 && taskCount > 0 &&
                              taskCount <= kMaxTasks;
        if (readyNow && (!wasReady || taskArray != array || taskCount != count)) {
            loadDue = true;  // became ready, or the graph was rebuilt (a load)
            readySince = nowMs;
        }
        wasReady = readyNow;
        array = readyNow ? taskArray : 0;
        count = readyNow ? taskCount : 0;
        if (!readyNow || nowMs - readySince < kSettleMs) return nullptr;
        if (loadDue) {
            loadDue = false;
            fileDue = false;
            return "the graph became ready after a load";
        }
        if (fileDue) {
            fileDue = false;
            return "task_dump.txt was saved again";
        }
        return nullptr;
    }
};

// One task as read.
struct TaskSnap {
    int slot = 0;           // its place in the array
    uint64_t address = 0;   // the pointer in the array
    uint32_t readable = 0;  // bytes read from the start (0: none)
    uint8_t bytes[kTaskBytes] = {};
    uint32_t stateReadable = 0;  // its state record (0: not read)
    uint8_t state[kStateBytes] = {};
};

template <typename T>
inline T Field(const TaskSnap& t, uint32_t offset) {
    T v{};
    if (offset + sizeof(T) <= t.readable) std::memcpy(&v, t.bytes + offset, sizeof(T));
    return v;
}

// The state as the game's query +0x6D9B30 reads it from the record.
inline int StateOf(const uint8_t* record) {
    uint32_t v = 0;
    std::memcpy(&v, record + kStateField, sizeof(v));
    return static_cast<int32_t>(v << 28) >> 28;
}

inline const char* StateName(int state) {
    switch (state) {
        case 0: return "unavailable";
        case 1: return "available";
        case 2: return "complete";
        default: return "other";
    }
}

// The first qword: an image offset ("+0x..", a vtable) when it points into the image, else
// the raw value (the code at +0x4E7927 compares it with -1: likely a 64-bit id).
inline std::string HeadText(uint64_t head, uint64_t imageBase, uint64_t imageSize) {
    char text[40];
    if (head >= imageBase && head < imageBase + imageSize) {
        std::snprintf(text, sizeof(text), "+0x%llX",
                      static_cast<unsigned long long>(head - imageBase));
    } else {
        std::snprintf(text, sizeof(text), "0x%016llX", static_cast<unsigned long long>(head));
    }
    return text;
}

// "  <offset>: XX XX ..", 16 a line; the state record's offsets have the prefix 's' ("  s00:").
inline void HexLines(std::string* out, const uint8_t* bytes, uint32_t size, char prefix = 0) {
    char line[96];
    for (uint32_t row = 0; row < size; row += 16) {
        int n = prefix ? std::snprintf(line, sizeof(line), "  %c%02X:", prefix, row)
                       : std::snprintf(line, sizeof(line), "  %03X:", row);
        for (uint32_t i = row; i < row + 16 && i < size; ++i) {
            n += std::snprintf(line + n, sizeof(line) - n, " %02X", bytes[i]);
        }
        out->append(line);
        out->push_back('\n');
    }
}

// "task <slot> at 0x.. index <+8> state <n> <name> parent <+0x34> children [<+0x36>,<+0x38>)
// kids <+0x24>+<+0x22> flag54 <+0x54> head <+0>", then the bytes, then "  state record" and its
// 0x30 bytes. A task that could not be read: "task <slot> at 0x.. unreadable (<n> bytes)".
inline std::string FormatTask(const TaskSnap& t, uint64_t imageBase, uint64_t imageSize) {
    std::string out;
    char line[320];
    if (t.readable < 0x58) {
        std::snprintf(line, sizeof(line), "task %d at 0x%llX unreadable (%u bytes)\n", t.slot,
                      static_cast<unsigned long long>(t.address), t.readable);
        out = line;
        HexLines(&out, t.bytes, t.readable);
        return out;
    }
    char state[32] = "? unread";
    if (t.stateReadable >= kStateField + 4) {
        const int s = StateOf(t.state);
        std::snprintf(state, sizeof(state), "%d %s", s, StateName(s));
    }
    std::snprintf(line, sizeof(line),
                  "task %d at 0x%llX index %d state %s parent %d children [%d,%d) kids %u+%u "
                  "flag54 %u head %s\n",
                  t.slot, static_cast<unsigned long long>(t.address), Field<int16_t>(t, 0x8),
                  state, Field<int16_t>(t, 0x34), Field<int16_t>(t, 0x36),
                  Field<int16_t>(t, 0x38), Field<uint16_t>(t, 0x24), Field<uint16_t>(t, 0x22),
                  Field<uint8_t>(t, 0x54),
                  HeadText(Field<uint64_t>(t, 0), imageBase, imageSize).c_str());
    out = line;
    HexLines(&out, t.bytes, t.readable);
    if (t.stateReadable) {
        out += "  state record\n";
        HexLines(&out, t.state, t.stateReadable, 's');
    }
    return out;
}

// What tools/task_diff.py reads back: a task's line and its bytes.
struct ParsedTask {
    int slot = -1;
    int index = -1;   // -1 when unreadable
    int state = -99;  // -99 when not read
    std::vector<uint8_t> bytes;
    std::vector<uint8_t> stateBytes;
};

// Reads a dump's tasks (other lines are skipped). For the selftest; the diff tool has its own.
inline std::vector<ParsedTask> ParseDump(const std::string& text) {
    std::vector<ParsedTask> tasks;
    size_t at = 0;
    while (at < text.size()) {
        size_t end = text.find('\n', at);
        if (end == std::string::npos) end = text.size();
        const std::string line = text.substr(at, end - at);
        at = end + 1;
        int slot = 0, index = 0, state = 0;
        unsigned long long address = 0;
        if (sscanf_s(line.c_str(), "task %d at 0x%llX index %d", &slot, &address, &index) == 3) {
            ParsedTask t;
            t.slot = slot;
            t.index = index;
            const size_t s = line.find(" state ");
            if (s != std::string::npos && sscanf_s(line.c_str() + s, " state %d", &state) == 1) {
                t.state = state;
            }
            tasks.push_back(t);
        } else if (sscanf_s(line.c_str(), "task %d at 0x%llX unreadable", &slot, &address) ==
                   2) {
            ParsedTask t;
            t.slot = slot;
            tasks.push_back(t);
        } else if (!tasks.empty() && line.size() > 6 && line[0] == ' ' && line[1] == ' ' &&
                   line[5] == ':') {
            // The graph's head comes before the first task, so its bytes are skipped.
            std::vector<uint8_t>& to = line[2] == 's' ? tasks.back().stateBytes : tasks.back().bytes;
            for (size_t i = 6; i + 3 <= line.size(); i += 3) {
                unsigned v = 0;
                if (sscanf_s(line.c_str() + i, " %2X", &v) != 1) break;
                to.push_back(static_cast<uint8_t>(v));
            }
        }
    }
    return tasks;
}

// task_dump_<n>.txt: the first n from 1 for which exists(n) is false.
template <typename Exists>
inline int NextNumber(Exists exists) {
    for (int n = 1; n < 10000; ++n) {
        if (!exists(n)) return n;
    }
    return 0;
}

}  // namespace tsv::taskdump
