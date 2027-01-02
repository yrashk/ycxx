// N3096 6.2.2p4-5, 6.7.3p11 and 6.9.2p2.
// PEER: observer.c
// EXIT: 0
#include "types.h"

const struct Meter fixed;
extern const Reading fixed;
volatile struct Meter live;
const volatile struct Meter guarded;
extern volatile const Reading guarded;
const union Sample locked;
volatile union Sample moving;
extern const volatile Choice sealed;
const volatile union Sample sealed;

int observe(void);
int main(void)
{
    if (observe()) return 1;
    if (live.value != 19) return 2;
    return moving.first != 31;
}
