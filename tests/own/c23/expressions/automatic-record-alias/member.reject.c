// N3096 6.5.2.3p1. The alias has exactly the members of the tagged type.
#include "api.h"
int bad(int input) {
    Reading current;
    current.missing = input;
    return 0;
}
//! error[ycxx]@5:13
//! error[gcc]@5:12
//! error[clang]@5:13
