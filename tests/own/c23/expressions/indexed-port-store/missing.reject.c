// N3096 6.5.2.3p1. The indexed contact has no member named wire.
#include "circuit.h"
int connect(void) {
    *circuit.contacts[0].wire = 31;
    return 0;
}
//! error[ycxx]@4:26
//! error[gcc]@4:25
//! error[clang]@4:26
