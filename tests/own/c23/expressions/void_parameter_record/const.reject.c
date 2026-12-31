// N3096 6.7.10 and 6.5.16.1. Initialization drops the cast result's qualifier.
#include "api.h"
void bad(const void *ctx) {
    Cell *p = (const Cell *)ctx;
}
//! error[ycxx]@4:16
//! error[gcc]@4:15
//! error[clang]@4:11
