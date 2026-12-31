// N3096 6.5.2.2p2. A local copy retains the parameter's prototype.
#include "api.h"
int bad(Action fn) {
    Action saved = fn;
    return saved();
}
//! error[ycxx]@5:18
//! error[gcc]@5:12
//! error[clang]@5:18
