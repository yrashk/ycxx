#include "api.h"

static int bump(int x)
{
    return x + 17;
}

Hook hooks[8] = {
    imported, 0, [4] = bump, [2] = nullptr, [4] = &imported, &bump, [7] = alternate
};
Hook vacant[3];
Hook const fixed[2] = {&imported, nullptr};
