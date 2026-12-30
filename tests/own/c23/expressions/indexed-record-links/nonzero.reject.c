// N3096 6.3.2.3 and 6.5.9. An integer constant of value one is not a null pointer constant.
#include "api.h"
int bad(void) {
    struct Chain chain = {};
    return chain.entries[0].next != 1;
}
//! error[ycxx]@5:37
//! error[gcc]@5:34
//! error[clang]@5:34
