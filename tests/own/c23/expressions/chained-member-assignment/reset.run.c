// WG14 N3096 6.5, 6.5.16 and 6.5.16.1; N3220 6.5.1, 6.5.17.1 and 6.5.17.2.
// PEER: observer.cpp
// EXIT: 0

#include "tally.h"

int reset_tally(TallyRef const state)
{
    state->wide = state->small = 4294967297UL;
    return 73;
}
