#pragma once

#include <string>

namespace tsv::guard {

// Watches <module dir>\guard.trigger. The file contains one hex address.
// Arms PAGE_GUARD on the 4 KB page containing it and logs the first faulting
// RIP and access type via a vectored exception handler.
void Start(const std::wstring& moduleDir);
void Stop();

}  // namespace tsv::guard
