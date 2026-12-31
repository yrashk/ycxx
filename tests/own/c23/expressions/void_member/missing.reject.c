// N3096 6.5.2.3p2. The operand of the cast must designate an existing member.
#include "api.h"
unsigned char *bad(struct Buffer *p, unsigned long n) {
    return (unsigned char *)p->missing + n;
}
//! error[ycxx]@4:32
//! error[gcc]@4:30
//! error[clang]@4:32
