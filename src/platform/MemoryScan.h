#pragma once

#include <string>

namespace tsv::scan {

// Watches <module dir>\scan.trigger. When the file appears, scans the process
// for 4x4 orthonormal matrices and writes scan_<tick>.txt next to the DLL.
void Start(const std::wstring& moduleDir);
void Stop();

}  // namespace tsv::scan
