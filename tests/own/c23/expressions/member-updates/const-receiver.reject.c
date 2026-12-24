// N3096 6.5.2.3 and 6.5.2.4. The receiver makes the member read-only.
#include "machine.h"
int bad(const struct Machine *m) {
    return m->runs++;
}
//! error[ycxx]@4:15
//! error[gcc]@4:19
//! error[clang]@4:19
