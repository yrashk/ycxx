// N3096 6.5.2.2p2. Subscripting preserves the function prototype.
#include "api.h"
int bad(Action fn, int index) {
    Action steps[2] = {fn, raise_by_five};
    return steps[index]();
}
//! error[ycxx]@5:25
//! error[gcc]@5:12
//! error[clang]@5:25
