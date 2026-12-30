// N3096 6.5.16.1. A pointer cannot be assigned to an enum object.
#include "api.h"
int bad(int *input) {
    Outcome value;
    value = input;
    return 0;
}
//! error[ycxx]@5:13
//! error[gcc]@5:13
//! error[clang]@5:11
