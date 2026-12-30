// N3096 6.5.2.1. The array requires an integer index.
#include "api.h"
int bad(const struct Chain *chain) {
    return chain->entries[chain].delta;
}
//! error[ycxx]@4:27
//! error[gcc]@4:26
//! error[clang]@4:26
