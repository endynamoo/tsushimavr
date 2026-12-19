#pragma once

#include <cstdint>
#include <string>

namespace tsv::feature {
class Feature;
}  // namespace tsv::feature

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

// 2026-12-18, the shield brace (ShieldBrace.h): the game's own "can Jin block it" for `gadget`'s
// current attack (+0x87AA70): -1 no guard stops it (a red one), 0 or 1 it may be guarded, 99 not
// known (the game's bytes not as expected, or it could not be asked). The thread of the hit.
int CanBlock(uintptr_t gadget, uintptr_t defender);

// The feature table's row (src/feature/Features.cpp, docs/FEATURE-BASE.md P3): its install and removal.
feature::Feature& TableRow();

}  // namespace tsv::noglints
