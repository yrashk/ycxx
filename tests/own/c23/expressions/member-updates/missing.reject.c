// N3096 6.5.2.3. Only members of the receiver can be selected.
#include "machine.h"
int bad(struct Machine *m) {
    return m->other++;
}
//! error[ycxx]@4:15
//! error[gcc]@4:13
//! error[clang]@4:15
