#pragma once

#include <string>

// The task-graph dump (task_dump.txt in the game folder, a dev probe, off unless the file is
// there when the game starts; the pure part in TaskDumpFormat.h, the design in
// docs/CRUNCH-START-RESEARCH.md, "The task dump"). Read-only: it copies the game's task graph
// with reads that tolerate bad pointers, calls nothing of the game's and writes nothing to it.
namespace tsv::taskdump {

// Control thread: the switch (latched the first time), task_dump.txt saved again asks for a
// dump, and a dump copied on the game's thread is written to task_dump_<n>.txt here.
void ReadSwitch(const std::wstring& dir);

// Game thread (the camera hook): watches the graph's readiness and copies it when a dump is due.
void Tick();

}  // namespace tsv::taskdump
