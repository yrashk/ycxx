// [expr.unary.op], [conv.qual] and [dcl.link]. The grouped operands remain lvalues.
extern "C" {
#include "ticket.h"
}

int check() {
    struct Ticket first;
    struct Ticket second;
    return inspect(&first, &second, &((first)), &(second));
}
