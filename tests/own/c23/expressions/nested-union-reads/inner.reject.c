// N3220 6.2.3 and 6.5.3.4. Only the enclosing Packet has an end.
#include "packet.h"
int invalid(const struct Packet *p) {
    return p->data.span.end;
}
//! error[ycxx]@4:25
//! error[gcc]@4:24
//! error[clang]@4:25
