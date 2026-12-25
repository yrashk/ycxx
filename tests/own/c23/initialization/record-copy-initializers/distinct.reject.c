// N3220 6.2.7 and 6.7.11. Identical layouts do not imply compatible tags.
#include "row.h"
struct Other { unsigned char code[3]; int key; };
int invalid(const struct Other *p) {
    struct Row row = p[1];
    return row.key;
}
//! error[ycxx]@5:22
//! error[gcc]@5:22
//! error[clang]@5:16
