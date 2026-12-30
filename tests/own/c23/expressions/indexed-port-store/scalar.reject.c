// N3096 6.5.3.2p2. The code member has integer type.
#include "circuit.h"
int connect(void) {
    *circuit.contacts[1].code = 47;
    return 0;
}
//! error[ycxx]@4:26
//! error[gcc]@4:5
//! error[clang]@4:5
