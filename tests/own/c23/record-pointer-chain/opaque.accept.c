// N3220 6.7.3.2, 6.7.3.4 and 6.7.7.2. No member requires a complete Segment.
#include "index.h"

union Handle {
    struct Segment **slot;
    const struct Segment *const *volatile view;
};
