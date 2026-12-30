// N3096 6.5.2.3. The outer structure's member is absent from the element.
#include "api.h"
int bad(const struct Chain *chain) {
    return chain->entries[1].prefix;
}
//! error[ycxx]@4:30
//! error[gcc]@4:29
//! error[clang]@4:30
