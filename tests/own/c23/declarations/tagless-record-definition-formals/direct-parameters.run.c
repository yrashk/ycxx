// N3096 6.7.6.1p1–2, 6.7.6.3p14 and 6.9.1p9–11.
// REQUIRES: linux-x86_64
// PARITY: #3424 covers hosted peer linking for the other native targets.
// PEER: selection-observer.c
// EXIT: 0
#include "selection-types.h"

int select_missing(const ChosenCell *const first, const IntermediateCell *second)
{
    return first == nullptr || second == 0;
}

int reverse_selection(const ChosenCell *const first, const LedgerCell *second)
{
    return observe_selection(second, first);
}
