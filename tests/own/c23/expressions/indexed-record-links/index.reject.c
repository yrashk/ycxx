// N3096 6.5.2.1. The subscript must be an integer before the link can be compared.
#include "api.h"
int bad(int *index) {
    struct Chain chain = {};
    return chain.entries[index].next == 0;
}
//! error[ycxx]@5:26
//! error[gcc]@5:25
//! error[clang]@5:25
