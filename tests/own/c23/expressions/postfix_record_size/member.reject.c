// N3096 6.5.2.3. Unevaluated member access still requires a declared member.
#include "api.h"
unsigned long bad(struct Block *p) {
    return sizeof(p++->missing);
}
//! error[ycxx]@4:24
//! error[gcc]@4:22
//! error[clang]@4:24
