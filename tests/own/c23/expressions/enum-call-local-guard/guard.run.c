// N3096 6.3.1.3, 6.3.2.1, 6.3.2.3, 6.5.2.2, 6.5.9, and 6.8.4.1.
// PEER: observer.cpp
// EXIT: 0

#include "contracts.h"

int guard_record(int code, int mode)
{
    const struct Record *selected;
    Flags comp_flags = 64U | provision_flags(mode);
    selected = (const struct Record *)acquire_record(code);
    if (initialize_record(selected, ((void *)0), ((void *)0), comp_flags) != ExpectedReply) {
        release_record(code);
        return -17;
    }
    return 41;
}
