// N3096 6.5.16p2. A const callback pointer may be initialized but cannot be reassigned.
#include "api.h"
void bad(Action fn) {
    Action const current = fn;
    current = adjust;
}
//! error[ycxx]@5:5
//! error[gcc]@5:13
//! error[clang]@5:13
