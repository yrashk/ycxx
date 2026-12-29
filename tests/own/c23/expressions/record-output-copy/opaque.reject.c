// N3096 6.3.2.1 and 6.5.16. The definition comes too late for this store.
struct Packet;
int invalid(struct Packet *out) {
    *out = *out;
    return 0;
}
#include "packet.h"
//! error[ycxx]@4:5
//! error[gcc]@4:12
//! error[gcc]@4:10
//! error[clang]@4:10
