// N3220 6.5.3.4 and 6.5.17.1. The indexed destination retains const.
#include "row.h"
int invalid(const struct Row *p) {
    p[1].key += p[0].key;
    return 0;
}
//! error[ycxx]@4:10
//! error[gcc]@4:14
//! error[clang]@4:14
