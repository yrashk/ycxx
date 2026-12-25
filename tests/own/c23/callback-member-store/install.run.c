// N3096 and N3220 6.3.2.1, compatible function types and simple assignment.
// PEER: provide.run.c
// PEER: observer.c
// EXIT: 0

#include "records.h"

int install_callback(SlotRef const slot)
{
    if (slot == 0)
        return 7;
    if (!slot->alloc)
        slot->alloc = default_alloc;
    return 11;
}
