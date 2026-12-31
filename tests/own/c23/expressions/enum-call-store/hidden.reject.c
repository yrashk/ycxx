// N3096 6.2.1 and 6.5.2.2p1. The visible sample_phase is an integer.
#include "api.h"
int bad(int sample_phase) {
    Phase result;
    result = sample_phase(11);
    return result;
}
//! error[ycxx]@5:14
//! error[gcc]@5:14
//! error[clang]@5:26
