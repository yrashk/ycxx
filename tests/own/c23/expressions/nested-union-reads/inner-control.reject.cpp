// [expr.ref]. Member lookup uses Span.
#include "packet.h"
int invalid(const Packet *p) {
    return p->data.span.end; //! error
}
