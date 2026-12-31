// N3096 6.5.3.4. A valid subscript does not complete the member's array type.
#include "tape.h"
unsigned long bad(const struct Tape *p) {
    return sizeof(p->data);
}
//! error[ycxx]@4:22
//! error[gcc]@4:18
//! error[clang]@4:18
