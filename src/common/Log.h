#pragma once

#include <sal.h>
#include <windows.h>

namespace tsv {

void LogInit(HMODULE self);
void LogClose();
// The format is checked against its arguments by /analyze (a %s given a number crashed
// the game after every finisher in bouts 23 and 25).
void Log(_Printf_format_string_ const char* fmt, ...);
void LogFlush();

}  // namespace tsv
