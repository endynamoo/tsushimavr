// Deterministic self-test for the proxy CPU pose/skinning/IK core.
//
// Links the production ProxyPose and ProxyBody code, loads the JINPROXY asset
// (LOD2310 by default), and prints the same "proxypose: selftest ..." lines the
// Probe writes to tsushimavr.log. Exit code 0 means every check passed.
//
//   build\bin\proxy_pose_selftest.exe [path\to\proxy_body.bin]

#include <cstdio>
#include <string>

#include "game/ProxyBody.h"
#include "game/ProxyPose.h"

int main(int argc, char** argv) {
    std::string narrowPath = TSUSHIMAVR_DEFAULT_PROXY_ASSET;
    if (argc > 1) {
        narrowPath = argv[1];
    }
    const std::wstring path(narrowPath.begin(), narrowPath.end());

    const bool loaded = tsv::proxy::Load(path);
    const tsv::proxypose::SelfTestReport report = tsv::proxy::PoseSelfTest();

    std::printf("proxy_pose_selftest asset=%s loaded=%d asset_tested=%d\n",
                narrowPath.c_str(), loaded ? 1 : 0, report.assetTested ? 1 : 0);
    for (const std::string& line : report.lines) {
        std::printf("proxypose: selftest %s\n", line.c_str());
    }
    std::printf("%s checks=%u failures=%u\n", report.passed ? "PASS" : "FAIL",
                report.checks, report.failures);
    return report.passed ? 0 : 1;
}
