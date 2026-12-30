// N3096 6.3.2.1, 6.5.2.3 and 6.5.16. Const reaches the nested field.
#include "api.h"
int bad(const struct Chain *chain) {
    chain->entries[1].delta = 3;
    return 0;
}
//! error[ycxx]@4:23
//! error[gcc]@4:29
//! error[clang]@4:29
