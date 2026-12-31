// N3096 6.7.2.3. The visible tag denotes a union.
#include "api.h"
unsigned long bad(void) {
    return alignof(struct Overlay);
}
//! error[ycxx]@4:27
//! error[gcc]@4:27
//! error[clang]@4:20
//! error[gcc]@4:20
