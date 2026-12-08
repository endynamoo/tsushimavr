#pragma once

#include <cstdint>
#include <string>

// no_glints.txt and attack_tell.txt (NoGlints.h): one mid hook at the entry of the weapons'
// windup SetState (+0x87D2A0), made at the start whether the files are there or not, only if
// the game's bytes are as expected. Both are on without their files; `off` in a file turns it
// off.
namespace tsv::noglints {

// base: the game's image.
void Install(uintptr_t base);
void Remove();
// From the control thread: the files' state (and text).
void SetFiles(bool glintsExists, const std::string& glintsText, bool tellExists,
              const std::string& tellText);

}  // namespace tsv::noglints
