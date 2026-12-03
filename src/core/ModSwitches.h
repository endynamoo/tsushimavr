#pragma once

// What the mod and the launcher (TsushimaVR.exe) both need to know. No game code here, so
// it can be tested on its own (launcher_selftest).

#include <cstdint>
#include <string>

namespace tsv::modswitch {

// The game build that the mod was checked against (see docs/BUILDS.md).
// Steam build 26564530 (2026-12-03). Ported from v1053.9.0623.1807 with
// docs/port/offsets-0623.1807-to-1110.1020.tsv (tools/port_offsets.py, port_bytes.py).
inline constexpr const char* kPinnedLabel = "v1053.9.1110.1020";
inline constexpr const char* kPinnedSha256 =
    "4181189da80a4761c1c07614f3f0a3b5b2545f93e9557fec6bb086e6465b9680";
inline constexpr uint64_t kPinnedSize = 29413840;

// In the game folder. While it is there, the mod does nothing at all, and the game is
// played flat, as if the mod were not installed. Read when the game starts.
inline constexpr const wchar_t* kFlatFile = L"flat_mode.txt";

// In the game folder: the path of an OpenXR runtime's manifest (.json), in UTF-8. The mod
// uses that runtime instead of the one Windows has as active. Read when the game starts.
inline constexpr const wchar_t* kRuntimeFile = L"xr_runtime.txt";

// The path in such a file: its first line, without a UTF-8 mark, spaces or quotes round it.
// Empty if there is none, or if it does not end in .json.
inline std::string RuntimePath(const std::string& text) {
    std::string line = text;
    if (line.size() >= 3 && static_cast<unsigned char>(line[0]) == 0xEF &&
        static_cast<unsigned char>(line[1]) == 0xBB && static_cast<unsigned char>(line[2]) == 0xBF) {
        line.erase(0, 3);
    }
    const size_t end = line.find_first_of("\r\n");
    if (end != std::string::npos) {
        line.resize(end);
    }
    const auto space = [](char c) { return c == ' ' || c == '\t' || c == '"'; };
    while (!line.empty() && space(line.back())) {
        line.pop_back();
    }
    size_t first = 0;
    while (first < line.size() && space(line[first])) {
        ++first;
    }
    line.erase(0, first);
    if (line.size() < 6) {
        return {};
    }
    std::string ending = line.substr(line.size() - 5);
    for (char& c : ending) {
        c = static_cast<char>(c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c);
    }
    return ending == ".json" ? line : std::string{};
}

}  // namespace tsv::modswitch
