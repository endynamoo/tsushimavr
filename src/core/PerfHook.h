#pragma once

// perf/game-thread (2026-12-14): a mid hook's body timed into the perf meter (core/PerfMeter.h).
// safetyhook::create_mid(at, TSV_PERF_MID(OnThing, "file: OnThing")) runs OnThing inside a scope
// named so; the hook itself is unchanged.

#include <safetyhook.hpp>

#include "core/PerfMeter.h"

namespace tsv::perf {

template <auto Fn, Name N>
void Mid(SafetyHookContext& ctx) {
    Scope scope(SlotOf<N>());
    Fn(ctx);
}

}  // namespace tsv::perf

#define TSV_PERF_MID(fn, name) (&::tsv::perf::Mid<&fn, ::tsv::perf::Name(name)>)
