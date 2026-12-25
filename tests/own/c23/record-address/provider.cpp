// [dcl.link] and [expr.unary.op]. Check identity before accessing either object.
extern "C" {
#include "ticket.h"
}

extern "C" int inspect(Ticket *first, Ticket *second, const Ticket *again, const Ticket *last) {
    if (!first || !second || first == second) return 1;
    if (first != again || second != last) return 2;
    if (reinterpret_cast<__UINTPTR_TYPE__>(first) % alignof(Ticket) != 0) return 3;
    if (reinterpret_cast<__UINTPTR_TYPE__>(second) % alignof(Ticket) != 0) return 4;

    first->code = -17;
    first->stamp = 0x10000000BUL;
    second->code = 23;
    second->stamp = 0x20000000DUL;
    if (again->code != -17 || again->stamp != 0x10000000BUL) return 5;
    if (last->code != 23 || last->stamp != 0x20000000DUL) return 6;
    return 0;
}
