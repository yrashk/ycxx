// N3220 6.5.3.4 and 6.5.4.4. Unevaluated operands still require a valid member.
#include "buffer.h"
unsigned long bad(struct Buffer *p)
{
    return sizeof(p->other);
}
//! error[ycxx]@5:22
//! error[gcc]@5:20
//! error[clang]@5:22
