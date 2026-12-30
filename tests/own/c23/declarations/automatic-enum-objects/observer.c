#include "api.h"

// The compatible types differ on the supported targets.
static_assert(_Generic(initial(), int: 1, default: 0));
static_assert(_Generic((Level)0, unsigned int: 1, default: 0));

int main(void) {
    if (initial() != -13 || classify(-9) != -9 || classify(17) != 17) return 1;
    if (literal() != 37) return 2;
    if (!compare(23) || compare(-13)) return 3;
    return shadow(7) || shadow(-11);
}
