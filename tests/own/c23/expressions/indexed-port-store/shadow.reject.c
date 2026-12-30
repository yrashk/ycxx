// N3096 6.2.1 and 6.5.2.3p1. The parameter hides the file-scope circuit.
#include "circuit.h"
int connect(int circuit) {
    *circuit.contacts[0].line = 43;
    return 0;
}
//! error[ycxx]@4:6
//! error[gcc]@4:13
//! error[clang]@4:13
