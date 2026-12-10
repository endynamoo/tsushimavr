#include "feature/Features.h"

#include "game/TaskGraphGateGame.h"

// The table (docs/FEATURE-BASE.md "Registry"): one line per feature, in run order. A feature
// added later is one class plus one row here; the hub is not touched. `after` holds what an
// ordering comment in the hub used to say; Registry::Validate checks it at the start.

namespace tsv::feature {

namespace {

void Build(Registry& r) {
    // The story task graph's gate (TaskGraphGateGame.h): its health only; the writers call it.
    r.Add(&taskgate::TableRow());
}

}  // namespace

Registry& Table() {
    static Registry table;
    static const bool built = (Build(table), true);
    (void)built;
    return table;
}

}  // namespace tsv::feature
