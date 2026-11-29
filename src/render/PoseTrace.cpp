#include "render/PoseTrace.h"

#include <windows.h>

#include <atomic>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <string>

#include "common/Log.h"

namespace tsv::trace {
namespace {

constexpr uint64_t kDurationMs = 20000;

// File layout: a stream of Records; a Strip record is followed by its columns.
struct Record {
    uint32_t type = 0;  // 1 camera, 2 present, 3 strip
    uint32_t thread = 0;
    int64_t qpc = 0;
    uint64_t a = 0;
    uint64_t b = 0;
    float values[8] = {};
};
static_assert(sizeof(Record) == 64);

std::mutex g_mutex;
FILE* g_file = nullptr;
std::atomic<bool> g_enabled{false};
std::atomic<uint64_t> g_lastPoll{0};
std::atomic<uint64_t> g_endTick{0};

std::wstring ExeDir() {
    wchar_t path[MAX_PATH]{};
    GetModuleFileNameW(nullptr, path, MAX_PATH);
    std::wstring dir(path);
    const size_t slash = dir.find_last_of(L"\\/");
    return slash == std::wstring::npos ? std::wstring() : dir.substr(0, slash + 1);
}

Record Make(uint32_t type, uint64_t a, uint64_t b) {
    Record record;
    record.type = type;
    record.thread = GetCurrentThreadId();
    LARGE_INTEGER now{};
    QueryPerformanceCounter(&now);
    record.qpc = now.QuadPart;
    record.a = a;
    record.b = b;
    return record;
}

void Write(const Record& record, const uint16_t* columns = nullptr) {
    std::lock_guard lock(g_mutex);
    if (!g_file) {
        return;
    }
    std::fwrite(&record, sizeof(record), 1, g_file);
    if (columns) {
        std::fwrite(columns, sizeof(uint16_t), kStripWidth, g_file);
    }
}

void Begin() {
    const std::wstring dir = ExeDir();
    if (!DeleteFileW((dir + L"pose_trace.txt").c_str())) {
        return;  // cannot consume the trigger: do not record in a loop
    }
    std::lock_guard lock(g_mutex);
    if (g_file || _wfopen_s(&g_file, (dir + L"pose_trace.bin").c_str(), L"wb") != 0) {
        Log("trace: cannot open pose_trace.bin");
        return;
    }
    std::setvbuf(g_file, nullptr, _IOFBF, 1 << 20);
    LARGE_INTEGER frequency{};
    QueryPerformanceFrequency(&frequency);
    const char magic[8] = {'T', 'S', 'V', 'P', 'O', 'S', 'E', '1'};
    std::fwrite(magic, sizeof(magic), 1, g_file);
    std::fwrite(&frequency.QuadPart, sizeof(frequency.QuadPart), 1, g_file);
    g_endTick.store(GetTickCount64() + kDurationMs);
    g_enabled.store(true);
    Log("trace: recording for %llu s", static_cast<unsigned long long>(kDurationMs / 1000));
}

void End() {
    std::lock_guard lock(g_mutex);
    g_enabled.store(false);
    if (g_file) {
        std::fclose(g_file);
        g_file = nullptr;
        Log("trace: pose_trace.bin written");
    }
}

}  // namespace

bool Enabled() {
    const uint64_t now = GetTickCount64();
    uint64_t last = g_lastPoll.load(std::memory_order_relaxed);
    if (now - last >= 500 && g_lastPoll.compare_exchange_strong(last, now)) {
        if (g_enabled.load(std::memory_order_relaxed)) {
            if (now >= g_endTick.load(std::memory_order_relaxed)) {
                End();
            }
        } else if (GetFileAttributesW((ExeDir() + L"pose_trace.txt").c_str()) !=
                   INVALID_FILE_ATTRIBUTES) {
            Begin();
        }
    }
    return g_enabled.load(std::memory_order_relaxed);
}

void Camera(uint64_t count, uint64_t presented, const float pose[16]) {
    Record record = Make(1, count, presented);
    std::memcpy(record.values, pose, sizeof(float) * 3);          // forward
    std::memcpy(record.values + 3, pose + 12, sizeof(float) * 3);  // position
    Write(record);
}

void Present(uint64_t sequence, uint64_t frame, float tanH, uint32_t width,
             const float headOrientation[4]) {
    Record record = Make(2, sequence, frame);
    record.values[0] = tanH;
    record.values[1] = static_cast<float>(width);
    std::memcpy(record.values + 2, headOrientation, sizeof(float) * 4);
    Write(record);
}

void Strip(uint64_t sequence, const uint16_t columns[kStripWidth]) {
    Write(Make(3, sequence, 0), columns);
}

}  // namespace tsv::trace
