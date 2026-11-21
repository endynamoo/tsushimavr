#pragma once

#include <windows.h>

namespace tsv {

void LogInit(HMODULE self);
void LogClose();
void Log(const char* fmt, ...);
void LogFlush();

}  // namespace tsv
