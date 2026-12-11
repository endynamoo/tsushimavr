#pragma once

// The hub's one feature table (Features.cpp): every Feature, one row each, in run order. The
// hub (CameraProbe.cpp) calls Table()'s hooks and nothing of the features themselves.

#include "feature/Registry.h"

namespace tsv::feature {

// The table, built on the first call (before the threads start: Start()).
Registry& Table();

}  // namespace tsv::feature
