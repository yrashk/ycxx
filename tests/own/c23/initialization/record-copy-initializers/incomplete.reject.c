// N3220 6.5.3.2. The subscript requires a complete element type.
#include "row.h"
struct Other;
int invalid(const struct Other *p) {
    struct Row row = p[1];
    return row.key;
}
//! error[ycxx]@5:23
//! error[gcc]@5:23
//! error[gcc]@5:22
//! error[clang]@5:23
