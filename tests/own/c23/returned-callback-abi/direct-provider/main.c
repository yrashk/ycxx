// N3096 6.2.7 and 6.5.2.2. The outer argument increments once, independently of the callback argument.
#include "api.h"

int apply(int index, int n)
{
    int value = choose(index++)(n);
    return value + index;
}

int main(void)
{
    if (apply(0, 11) != 9) return 1;
    return apply(1, 11) != 16;
}
