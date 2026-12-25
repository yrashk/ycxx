// N3096 6.3.2.3p3 and 6.5.9p2. A typed null value retains its incompatible function type.
#include "hooks.h"
int wrong(View hooks) {
    return hooks->start == (Cleanup)0;
}
//! error[gcc]@4:25
//! error[clang]@4:25
//! error[ycxx]@4:29
