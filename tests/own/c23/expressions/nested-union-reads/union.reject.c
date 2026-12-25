// N3220 6.2.3 and 6.5.3.4. The inner base is not a member of Data.
#include "packet.h"
int invalid(const struct Packet *p) {
    return p->data.base;
}
//! error[ycxx]@4:20
//! error[gcc]@4:19
//! error[clang]@4:20
