// N3096 6.7.3 and 6.9.2. Compatible declarations in either order.
// EXIT: 0
#include "types.h"

extern const Reading fixed;
const struct Meter fixed;
volatile Reading live;
extern volatile struct Meter live;
extern volatile const struct Meter guarded;
const volatile Reading guarded;

const Choice first;
extern const union Sample first;
extern volatile Choice moving;
volatile union Sample moving;
const volatile union Sample sealed;
extern volatile const Choice sealed;

int main(void)
{
    if (fixed.value != 0) return 1;
    return first.first != 0;
}
