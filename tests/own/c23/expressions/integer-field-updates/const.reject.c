// N3096 6.5.2.3 and 6.5.2.4. The receiver's const reaches the unsigned member.
#include "api.h"
int bad(const struct Counters *p) {
    p->type--;
    return 0;
}
//! error[ycxx]@4:8
//! error[gcc]@4:12
//! error[clang]@4:12
