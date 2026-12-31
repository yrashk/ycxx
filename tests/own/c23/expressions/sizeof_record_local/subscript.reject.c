// N3096 6.5.2.1p1 and 6.5.3.4. The subscript belongs to the sizeof operand.
// With p as the pointer, the parenthesized structure would need integer type.
#include "api.h"
unsigned long bad(int *p) {
    struct Packet local;
    return sizeof (local)[p];
}
//! error[ycxx]@6:20
//! error[gcc]@6:26
//! error[clang]@6:26
