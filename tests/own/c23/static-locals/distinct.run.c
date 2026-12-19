// PEER: peer.cpp
// N3096 §§6.2.2p6, 6.2.4p3. Identical source locations in different units.
#define COUNTER local_counter
#include "counter.h"

int *peer_counter(void);

int main(void) {
    int *a = local_counter();
    int *b = peer_counter();
    if (a == b || *a != 8 || *b != 8) return 1;
    *a = 19;
    if (*peer_counter() != 8) return 2;
    *b = 31;
    if (*local_counter() != 19 || *peer_counter() != 31) return 3;
    return 0;
}
