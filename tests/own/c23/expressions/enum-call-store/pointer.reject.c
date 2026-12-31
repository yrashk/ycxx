// N3096 6.5.16.1. A pointer result cannot be assigned to an enum.
#include "api.h"
int *find_code(int);
int bad(int code) {
    Stage result;
    result = find_code(code);
    return 0;
}
//! error[ycxx]@6:14
//! error[gcc]@6:14
//! error[clang]@6:12
