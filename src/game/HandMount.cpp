#include "game/HandMount.h"

#include <windows.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>

#include "common/Log.h"

namespace tsv::proxymount {
namespace {

constexpr int kHands = 2;
constexpr int kTargetSamples = 60;      // ~1 s at 60-90 Hz, per hand
constexpr int kMinSamples = 20;         // below this a hand is rejected
constexpr uint64_t kCaptureTimeoutMs = 5000;
constexpr uint64_t kFilePollMs = 1000;
constexpr float kMaxOffsetCm = 15.0f;
constexpr float kMinQuatLength = 0.5f;
constexpr float kEpsilon = 1.0e-6f;

const char* const kHandNames[kHands] = {"left", "right"};

// Directory of the game exe, matching ProxyInput.cpp's ExeDir() so both live
// calibration files sit next to the game binary.
const std::wstring& ExeDir() {
    static std::wstring dir;
    if (dir.empty()) {
        wchar_t buffer[32768]{};
        const DWORD length = GetModuleFileNameW(nullptr, buffer, ARRAYSIZE(buffer));
        if (length > 0 && length < ARRAYSIZE(buffer)) {
            dir.assign(buffer, length);
            const size_t slash = dir.find_last_of(L"\\/");
            if (slash != std::wstring::npos) {
                dir.resize(slash + 1);
            }
        }
    }
    return dir;
}

std::wstring MountPath() {
    return ExeDir() + L"hand_mount.txt";
}

std::wstring TriggerPath() {
    return ExeDir() + L"hand_mount_capture.txt";
}

bool FileExists(const std::wstring& path) {
    const DWORD attributes = GetFileAttributesW(path.c_str());
    return attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_DIRECTORY) == 0;
}

// ------------------------------------------------------------------- math

bool Finite3(const float v[3]) {
    return std::isfinite(v[0]) && std::isfinite(v[1]) && std::isfinite(v[2]);
}

bool Finite4(const float v[4]) {
    return std::isfinite(v[0]) && std::isfinite(v[1]) && std::isfinite(v[2]) &&
           std::isfinite(v[3]);
}

float Length3(const float v[3]) {
    return std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
}

float Length4(const float v[4]) {
    return std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2] + v[3] * v[3]);
}

bool NormalizeQuat(const float in[4], float out[4]) {
    const float length = Length4(in);
    if (!(length > kEpsilon) || !std::isfinite(length)) {
        out[0] = 0.0f;
        out[1] = 0.0f;
        out[2] = 0.0f;
        out[3] = 1.0f;
        return false;
    }
    out[0] = in[0] / length;
    out[1] = in[1] / length;
    out[2] = in[2] / length;
    out[3] = in[3] / length;
    return true;
}

void QuatConjugate(const float q[4], float out[4]) {
    out[0] = -q[0];
    out[1] = -q[1];
    out[2] = -q[2];
    out[3] = q[3];
}

void QuatMultiply(const float a[4], const float b[4], float out[4]) {
    const float x = a[3] * b[0] + a[0] * b[3] + a[1] * b[2] - a[2] * b[1];
    const float y = a[3] * b[1] - a[0] * b[2] + a[1] * b[3] + a[2] * b[0];
    const float z = a[3] * b[2] + a[0] * b[1] - a[1] * b[0] + a[2] * b[3];
    const float w = a[3] * b[3] - a[0] * b[0] - a[1] * b[1] - a[2] * b[2];
    out[0] = x;
    out[1] = y;
    out[2] = z;
    out[3] = w;
}

void QuatRotate(const float q[4], const float v[3], float out[3]) {
    const float tx = 2.0f * (q[1] * v[2] - q[2] * v[1]);
    const float ty = 2.0f * (q[2] * v[0] - q[0] * v[2]);
    const float tz = 2.0f * (q[0] * v[1] - q[1] * v[0]);
    out[0] = v[0] + q[3] * tx + (q[1] * tz - q[2] * ty);
    out[1] = v[1] + q[3] * ty + (q[2] * tx - q[0] * tz);
    out[2] = v[2] + q[3] * tz + (q[0] * ty - q[1] * tx);
}

float Median(float* values, int count) {
    std::sort(values, values + count);
    if (count % 2 == 1) {
        return values[count / 2];
    }
    return 0.5f * (values[count / 2 - 1] + values[count / 2]);
}

// ----------------------------------------------------------------- format

void FormatMount(const HandMount& mount, const char* invalid, char* out, size_t size) {
    if (!mount.valid) {
        std::snprintf(out, size, "%s", invalid);
        return;
    }
    std::snprintf(out, size, "(t=%.2f,%.2f,%.2f q=%.3f,%.3f,%.3f,%.3f)", mount.translation[0],
                  mount.translation[1], mount.translation[2], mount.rotation[0],
                  mount.rotation[1], mount.rotation[2], mount.rotation[3]);
}

bool ValidateMount(const float translation[3], const float rotation[4], const char* hand) {
    if (!Finite3(translation) || !Finite4(rotation)) {
        Log("proxyinput: hand mount %s rejected: non-finite value", hand);
        return false;
    }
    const float offset = Length3(translation);
    if (!std::isfinite(offset) || offset > kMaxOffsetCm) {
        Log("proxyinput: hand mount %s rejected: translation %.1fcm > %.1fcm", hand, offset,
            kMaxOffsetCm);
        return false;
    }
    const float quatLength = Length4(rotation);
    if (!std::isfinite(quatLength) || quatLength <= kMinQuatLength) {
        Log("proxyinput: hand mount %s rejected: quaternion length %.2f <= %.2f", hand,
            quatLength, kMinQuatLength);
        return false;
    }
    return true;
}

// ------------------------------------------------------------------- file

bool ReadText(const std::wstring& path, std::string* text) {
    HANDLE file = CreateFileW(path.c_str(), GENERIC_READ,
                              FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                              OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        return false;
    }
    char buffer[4096]{};
    DWORD read = 0;
    const BOOL ok = ReadFile(file, buffer, sizeof(buffer), &read, nullptr);
    CloseHandle(file);
    if (!ok) {
        return false;
    }
    text->assign(buffer, buffer + read);
    return true;
}

void ParseMountText(const std::string& text, HandMount out[kHands]) {
    bool seen[kHands] = {false, false};
    size_t start = 0;
    while (start < text.size()) {
        size_t end = text.find('\n', start);
        if (end == std::string::npos) {
            end = text.size();
        }
        std::string line = text.substr(start, end - start);
        start = end + 1;

        while (!line.empty() && std::isspace(static_cast<unsigned char>(line.back()))) {
            line.pop_back();
        }
        size_t first = 0;
        while (first < line.size() && std::isspace(static_cast<unsigned char>(line[first]))) {
            ++first;
        }
        line.erase(0, first);
        if (line.empty() || line[0] == '#') {
            continue;
        }

        char name[16]{};
        float t[3]{};
        float q[4]{};
        const int fields = std::sscanf(line.c_str(), "%15s %f %f %f %f %f %f %f", name, &t[0],
                                       &t[1], &t[2], &q[0], &q[1], &q[2], &q[3]);
        if (fields != 8) {
            Log("proxyinput: hand mount line ignored: %s", line.c_str());
            continue;
        }
        int hand = -1;
        if (_stricmp(name, "left") == 0 || _stricmp(name, "l") == 0) {
            hand = 0;
        } else if (_stricmp(name, "right") == 0 || _stricmp(name, "r") == 0) {
            hand = 1;
        }
        if (hand < 0) {
            Log("proxyinput: hand mount unknown hand '%s'", name);
            continue;
        }
        if (seen[hand]) {
            Log("proxyinput: hand mount duplicate %s line ignored", kHandNames[hand]);
            continue;
        }
        seen[hand] = true;
        if (!ValidateMount(t, q, kHandNames[hand])) {
            continue;
        }
        NormalizeQuat(q, out[hand].rotation);
        std::memcpy(out[hand].translation, t, sizeof(t));
        out[hand].valid = true;
        Log("proxyinput: hand mount %s loaded t=(%.2f,%.2f,%.2f) q=(%.3f,%.3f,%.3f,%.3f)",
            kHandNames[hand], t[0], t[1], t[2], out[hand].rotation[0],
            out[hand].rotation[1], out[hand].rotation[2], out[hand].rotation[3]);
    }
    for (int hand = 0; hand < kHands; ++hand) {
        if (!seen[hand]) {
            Log("proxyinput: hand mount %s absent, using raw grip", kHandNames[hand]);
        }
    }
}

bool WriteMountFile(const HandMount mounts[kHands]) {
    std::string text;
    for (int hand = 0; hand < kHands; ++hand) {
        if (!mounts[hand].valid) {
            continue;
        }
        char line[192]{};
        std::snprintf(line, sizeof(line), "%s %.4f %.4f %.4f %.6f %.6f %.6f %.6f\n",
                      kHandNames[hand], mounts[hand].translation[0], mounts[hand].translation[1],
                      mounts[hand].translation[2], mounts[hand].rotation[0],
                      mounts[hand].rotation[1], mounts[hand].rotation[2],
                      mounts[hand].rotation[3]);
        text += line;
    }
    if (text.empty()) {
        return false;
    }
    HANDLE file = CreateFileW(MountPath().c_str(), GENERIC_WRITE, FILE_SHARE_READ, nullptr,
                              CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        return false;
    }
    DWORD written = 0;
    const BOOL ok =
        WriteFile(file, text.data(), static_cast<DWORD>(text.size()), &written, nullptr);
    CloseHandle(file);
    return ok && written == text.size();
}

// ---------------------------------------------------------------- capture

struct Sample {
    // Per-frame mount estimate: offsetGrip and mountQ from that frame's grip
    // pose and the (constant) rest hand-bone pose.
    float translation[3] = {};
    float rotation[4] = {0.0f, 0.0f, 0.0f, 1.0f};
};

struct CaptureState {
    bool active = false;
    bool armed = true;  // false after a capture until the trigger is gone
    uint64_t startMs = 0;
    Sample samples[kHands][kTargetSamples];
    int count[kHands] = {0, 0};
};

HandMount g_mounts[kHands];
CaptureState g_capture;

bool g_fileKnown = false;
bool g_filePresent = false;
FILETIME g_fileWriteTime{};
uint64_t g_lastPollMs = 0;

void PollMountFile(uint64_t now) {
    if (g_fileKnown && now - g_lastPollMs < kFilePollMs) {
        return;
    }
    g_lastPollMs = now;

    WIN32_FILE_ATTRIBUTE_DATA data{};
    const std::wstring path = MountPath();
    const bool present =
        GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &data) != 0 &&
        (data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) == 0;
    if (!present) {
        if (g_filePresent) {
            g_mounts[0] = HandMount{};
            g_mounts[1] = HandMount{};
            Log("proxyinput: hand mount file removed, using raw grip");
        }
        g_filePresent = false;
        g_fileKnown = true;
        g_fileWriteTime = FILETIME{};
        return;
    }

    const bool changed = !g_filePresent ||
                         CompareFileTime(&data.ftLastWriteTime, &g_fileWriteTime) != 0;
    g_filePresent = true;
    g_fileKnown = true;
    if (!changed) {
        return;
    }

    std::string text;
    if (!ReadText(path, &text)) {
        // Leave the write time stale so the next poll retries the read.
        Log("proxyinput: hand mount read failed, using raw grip");
        return;
    }
    g_fileWriteTime = data.ftLastWriteTime;
    HandMount loaded[kHands];
    ParseMountText(text, loaded);
    g_mounts[0] = loaded[0];
    g_mounts[1] = loaded[1];

    char left[128]{};
    char right[128]{};
    FormatMount(g_mounts[0], "default", left, sizeof(left));
    FormatMount(g_mounts[1], "default", right, sizeof(right));
    Log("proxyinput: hand mount loaded L=%s R=%s", left, right);
}

bool MeanQuat(const Sample* samples, int count, float out[4]) {
    // Hemisphere alignment: flip every quaternion whose dot with the first
    // sample is negative, then average and normalize.
    const float* reference = samples[0].rotation;
    float sum[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    for (int i = 0; i < count; ++i) {
        const float* q = samples[i].rotation;
        const float dot = reference[0] * q[0] + reference[1] * q[1] + reference[2] * q[2] +
                          reference[3] * q[3];
        const float sign = dot < 0.0f ? -1.0f : 1.0f;
        for (int axis = 0; axis < 4; ++axis) {
            sum[axis] += sign * q[axis];
        }
    }
    return NormalizeQuat(sum, out);
}

void FinishCapture() {
    HandMount result[kHands];
    bool any = false;
    for (int hand = 0; hand < kHands; ++hand) {
        const int count = g_capture.count[hand];
        if (count < kMinSamples) {
            Log("proxyinput: hand mount %s rejected: only %d/%d samples", kHandNames[hand],
                count, kMinSamples);
            continue;
        }
        const Sample* samples = g_capture.samples[hand];

        HandMount mount;
        for (int axis = 0; axis < 3; ++axis) {
            float values[kTargetSamples]{};
            for (int i = 0; i < count; ++i) {
                values[i] = samples[i].translation[axis];
            }
            mount.translation[axis] = Median(values, count);
        }
        if (!MeanQuat(samples, count, mount.rotation)) {
            Log("proxyinput: hand mount %s rejected: quaternions degenerate", kHandNames[hand]);
            continue;
        }
        if (!ValidateMount(mount.translation, mount.rotation, kHandNames[hand])) {
            continue;
        }
        mount.valid = true;
        result[hand] = mount;
        any = true;
    }

    if (any) {
        if (WriteMountFile(result)) {
            g_mounts[0] = result[0];
            g_mounts[1] = result[1];
            // Force a re-read so the persisted values are what stays loaded.
            g_fileKnown = false;
            g_lastPollMs = 0;
        } else {
            Log("proxyinput: hand mount write failed");
        }
    }

    char left[128]{};
    char right[128]{};
    FormatMount(result[0], "rejected", left, sizeof(left));
    FormatMount(result[1], "rejected", right, sizeof(right));
    Log("proxyinput: hand mount captured L=%s R=%s", left, right);

    if (!DeleteFileW(TriggerPath().c_str())) {
        Log("proxyinput: hand mount could not delete the capture trigger");
    }
    g_capture = CaptureState{};
    g_capture.armed = false;
}

}  // namespace

void Update() {
    const uint64_t now = GetTickCount64();
    PollMountFile(now);

    const bool trigger = FileExists(TriggerPath());
    if (!trigger) {
        g_capture.active = false;
        g_capture.armed = true;
        return;
    }
    if (!g_capture.active && g_capture.armed) {
        g_capture = CaptureState{};
        g_capture.active = true;
        g_capture.startMs = now;
        Log("proxyinput: hand mount capture started: hold both controllers in the rest pose");
    }
    if (g_capture.active && now - g_capture.startMs >= kCaptureTimeoutMs) {
        Log("proxyinput: hand mount capture timed out, using the samples collected");
        FinishCapture();
    }
}

const HandMount& Current(int hand) {
    return g_mounts[hand == 1 ? 1 : 0];
}

bool CaptureActive() {
    return g_capture.active;
}

bool CaptureFeed(int hand, const float gripPosition[3], const float gripRotation[4],
                 const float handPosition[3], const float handRotation[4]) {
    if (!g_capture.active || hand < 0 || hand > 1) {
        return false;
    }
    if (g_capture.count[hand] >= kTargetSamples) {
        return false;
    }
    if (!Finite3(gripPosition) || !Finite4(gripRotation) || !Finite3(handPosition) ||
        !Finite4(handRotation)) {
        return false;
    }
    if (Length4(gripRotation) <= kMinQuatLength || Length4(handRotation) <= kMinQuatLength) {
        return false;
    }

    // Convert this frame into a mount estimate: the grip origin -> hand-bone
    // head offset in the grip frame, and the grip -> hand-bone rotation.
    float gripUnit[4]{};
    float handUnit[4]{};
    if (!NormalizeQuat(gripRotation, gripUnit) || !NormalizeQuat(handRotation, handUnit)) {
        return false;
    }
    float conjugate[4]{};
    QuatConjugate(gripUnit, conjugate);
    const float delta[3] = {handPosition[0] - gripPosition[0],
                            handPosition[1] - gripPosition[1],
                            handPosition[2] - gripPosition[2]};

    Sample& sample = g_capture.samples[hand][g_capture.count[hand]];
    QuatRotate(conjugate, delta, sample.translation);
    QuatMultiply(conjugate, handUnit, sample.rotation);
    if (!NormalizeQuat(sample.rotation, sample.rotation)) {
        return false;
    }
    ++g_capture.count[hand];

    if (g_capture.count[0] >= kTargetSamples && g_capture.count[1] >= kTargetSamples) {
        FinishCapture();
        return true;
    }
    return false;
}

}  // namespace tsv::proxymount
