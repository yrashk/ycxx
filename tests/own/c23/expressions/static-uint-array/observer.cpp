extern "C" {
unsigned long lookup_first(unsigned long);
unsigned long lookup_second(unsigned long, unsigned long);
unsigned long lookup_loop(unsigned long, unsigned long, unsigned long);
unsigned long lookup_other(unsigned long);
}

#define lookup_first cxx_lookup_first
#define lookup_second cxx_lookup_second
#define lookup_loop cxx_lookup_loop
#include "lookups.h"
#undef lookup_first
#undef lookup_second
#undef lookup_loop

int main()
{
    static_assert(sizeof(unsigned int) == 4 && sizeof(unsigned long) == 8);
    if (lookup_first(0UL) != 0x89ABCDEFUL || cxx_lookup_first(0UL) != 0x89ABCDEFUL)
        return 1;
    if (lookup_first(1UL) != 0x80000000UL || cxx_lookup_first(1UL) != 0x80000000UL)
        return 2;
    if (lookup_first(2UL) != 7UL || cxx_lookup_first(2UL) != 7UL ||
        lookup_first(3UL) != 0UL || lookup_first(4UL) != 0UL ||
        cxx_lookup_first(3UL) != 0UL || cxx_lookup_first(4UL) != 0UL)
        return 3;
    if (lookup_second(0UL, 0x100000001UL) != 0x10FEDCBA8UL ||
        cxx_lookup_second(0UL, 0x100000001UL) != 0x10FEDCBA8UL)
        return 4;
    if (lookup_second(1UL, 19UL) != 19UL || lookup_second(2UL, 11UL) != 11UL ||
        cxx_lookup_second(1UL, 19UL) != 19UL || cxx_lookup_second(2UL, 11UL) != 11UL)
        return 5;
    if (lookup_other(0UL) != 0xFFFFFFFFUL || lookup_other(1UL) != 8UL || lookup_other(4UL) != 0UL)
        return 6;
    if (lookup_loop(~0UL, 0UL, 23UL) != 23UL || cxx_lookup_loop(~0UL, 0UL, 23UL) != 23UL)
        return 7;
    if (lookup_loop(1UL, 3UL, 0x100000009UL) != 0x1000000F8UL ||
        cxx_lookup_loop(1UL, 3UL, 0x100000009UL) != 0x1000000F8UL)
        return 8;
    return 0;
}
