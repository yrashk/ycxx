// N3096 6.2.7 and 6.7.2.3. A fresh incomplete tag cannot prove member correspondence.
// FLAGS: -pedantic-errors
#include "api.h"
int incomplete(struct Pair *source)
{
    struct Pair;
    struct Pair *local = source;
    return 0;
}
//! error[ycxx]@7:26
//! error[gcc]@7:26
//! error[clang]@7:18
