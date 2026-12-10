#include "feature/Features.h"

// The table (docs/FEATURE-BASE.md "Registry"): one line per feature, in run order. A feature
// added later is one class plus one row here; the hub is not touched. `after` holds what an
// ordering comment in the hub used to say; Registry::Validate checks it at the start.

namespace tsv::feature {

namespace {

void Build(Registry& r) {
    (void)r;  // P0: the base only, nothing migrated yet
}

}  // namespace

Registry& Table() {
    static Registry table;
    static const bool built = (Build(table), true);
    (void)built;
    return table;
}

}  // namespace tsv::feature
