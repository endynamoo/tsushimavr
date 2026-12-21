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
// GetTickCount64 of the newest Log line (0: none yet), for the start-up watch (StartupWatch.h).
unsigned long long LogLastTick();
// For the crash handler: appends lines (each ending in "\n") through a handle of its own,
// without the log's lock or the C runtime's, which the crashed thread may hold.
void LogRaw(const char* text, size_t length);

}  // namespace tsv
