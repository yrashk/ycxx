// N3096 6.2.7 and 6.5.2.2. The header supplies data, not the record definition.
#include "api.h"

struct Pair { int x; int y; };
struct Pair exchange(struct Pair);

int difference(struct Pair value)
{
    return value.x - value.y;
}

int main(void)
{
    struct Pair input = {41, -7};
    struct Pair result = exchange(input);
    if (result.x != 48 || result.y != BIAS) return 1;
    return input.x != 41 || input.y != -7;
}
