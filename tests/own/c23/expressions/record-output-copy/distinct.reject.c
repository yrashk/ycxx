// N3096 6.2.7 and 6.5.16.1. Equal fields do not make these types compatible.
#include "packet.h"
struct Other { int sequence; int weight; };
int invalid(struct Packet *out, const struct Other *source) {
    *out = source[0];
    return 0;
}
//! error[ycxx]@5:12
//! error[gcc]@5:12
//! error[clang]@5:10
