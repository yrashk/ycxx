#include "api.h"

int imported(int x)
{
    return 3 * x;
}

int alternate(int x)
{
    return x - 13;
}

int check_slots(void)
{
    if (fixed[0] != imported || fixed[1] || fixed[0](3) != 9)
        return 6;
    if (hooks[0] != imported || hooks[4] != imported || hooks[7] != alternate)
        return 1;
    if (hooks[1] || hooks[2] || hooks[3] || hooks[6])
        return 2;
    if (!hooks[5] || hooks[5](8) != 25 || hooks[0](11) != 33 || hooks[4](-2) != -6 || hooks[7](7) != -6)
        return 3;
    if (vacant[0] || vacant[1] || vacant[2])
        return 4;
    vacant[2] = hooks[5];
    hooks[5] = nullptr;
    if (vacant[2](-1) != 16 || hooks[5] || hooks[4] != imported || hooks[6])
        return 5;
    return 0;
}
