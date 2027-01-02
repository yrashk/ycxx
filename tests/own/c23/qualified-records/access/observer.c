#include "types.h"

extern const Reading fixed;
extern volatile Reading live;
extern const volatile Reading guarded;
extern const Choice locked;
extern volatile Choice moving;
extern volatile const Choice sealed;

int observe(void)
{
    if (fixed.value) return 1;
    if (live.value) return 2;
    if (guarded.value) return 3;
    if (locked.first) return 4;
    if (moving.first) return 5;
    if (sealed.first) return 6;
    live.value = 19;
    moving.first = 31;
    return 0;
}
