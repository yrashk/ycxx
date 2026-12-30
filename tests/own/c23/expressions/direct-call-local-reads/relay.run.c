// N3096 6.3.1.3, 6.3.2.1, and 6.5.2.2; N3220 6.3.1.3, 6.3.2.1, and 6.5.3.3.
// PEER: observer.cpp
// EXIT: 0

#include "bindings.h"

int relay_readonly(int code, int mode)
{
    const struct Record *selected;
    Flags comp_flags = 64U | make_flags(mode);
    selected = (const struct Record *)select_record(code);
    return consume_readonly(selected, comp_flags, code);
}

int relay_mutable(int code, int mode)
{
    struct Record *selected;
    Flags comp_flags = 64U | make_flags(mode);
    selected = (struct Record *)select_record(code);
    return consume_mutable(selected, comp_flags, code);
}
