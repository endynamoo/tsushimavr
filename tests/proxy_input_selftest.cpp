// Offline run of the ProxyInput self-test (no game, no headset).
//
// Links the production ProxyInput.cpp. The live XR and camera sources are
// stubbed as "absent" because the test feeds synthetic frames to the latch.
// Log lines go to stdout. Exit code 0 means every check passed.
//
//   build\bin\proxy_input_selftest.exe

#include <cstdarg>
#include <cstdio>

#include "common/Log.h"
#include "game/CameraProbe.h"
#include "game/ProxyInput.h"
#include "xr/HeadTracking.h"

namespace tsv {
void Log(const char* fmt, ...) {
    va_list args;
    va_start(args, fmt);
    std::vprintf(fmt, args);
    va_end(args);
    std::printf("\n");
}
}  // namespace tsv

namespace tsv::xr {
bool HeadPose(float[3], float[4]) { return false; }
bool HandPose(int, float[3], float[4]) { return false; }
uint64_t HeadPoseTickMs() { return 0; }
uint64_t HandPoseTickMs(int) { return 0; }
uint64_t SessionEpoch() { return 0; }
}  // namespace tsv::xr

namespace tsv::camera {
bool GetEyePose(EyePose*) { return false; }
bool GetSnapshot(Snapshot*) { return false; }
}  // namespace tsv::camera

int main() { return tsv::proxy::SelfTest() ? 0 : 1; }
