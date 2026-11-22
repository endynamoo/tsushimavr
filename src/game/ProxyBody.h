#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace tsv::proxy {

// Parses assets\proxy_body.bin produced by tools/ik_prototype/skinned_proxy.py.
// Read-only: the game's animation/palette is not touched.
bool Load(const std::wstring& path);
void Stop();

}  // namespace tsv::proxy
