// Original typed callers. The suffix belongs only to the extended experiment.
#include "probe.h"
int send8(int offset, int expected, int base, int extended)
{
    struct First first = {};
    struct Last last = {};
    first.a[0] = base + 1;
    last.a[0] = base + 3;
    last.a[1] = base + 4;
    last.a[2] = base + 5;
    if (extended)
        return extended8(offset, expected, 3, 4, 5, 6, 7, 8, first, base + 2, last, base + 6,
                         -1, -2, -3, -4, -5, -6, -7, -8);
    return scan8(offset, expected, 3, 4, 5, 6, 7, 8, first, base + 2, last, base + 6);
}
int send9(int offset, int expected, int base, int extended)
{
    struct First first = {};
    struct Last last = {};
    first.a[0] = base + 1;
    last.a[0] = base + 3;
    last.a[1] = base + 4;
    last.a[2] = base + 5;
    if (extended)
        return extended9(offset, expected, 3, 4, 5, 6, 7, 8, base + 7, first, base + 2, last, base + 6,
                         -1, -2, -3, -4, -5, -6, -7, -8);
    return scan9(offset, expected, 3, 4, 5, 6, 7, 8, base + 7, first, base + 2, last, base + 6);
}

int send_last9(int offset, int expected, int base, int extended)
{
    struct Last last = {{base + 1, base + 2, base + 3}};
    if (extended)
        return extended_last9(offset, expected, 3, 4, 5, 6, 7, 8, base + 5, last, base + 4,
                              -1, -2, -3, -4, -5, -6, -7, -8, -9, -10, -11, -12);
    return scan_last9(offset, expected, 3, 4, 5, 6, 7, 8, base + 5, last, base + 4);
}

int send_last7(int offset, int expected, int base, int extended)
{
    struct Last last = {{base + 1, base + 2, base + 3}};
    if (extended)
        return extended_last7(offset, expected, 3, 4, 5, 6, 7, last, base + 4,
                              -1, -2, -3, -4, -5, -6, -7, -8, -9, -10, -11, -12);
    return scan_last7(offset, expected, 3, 4, 5, 6, 7, last, base + 4);
}

int send_pair8(int offset, int expected, int base, int extended)
{
    struct First first = {{base + 1}};
    struct First second = {{base + 2}};
    if (extended)
        return extended_pair8(offset, expected, 3, 4, 5, 6, 7, 8, first, second, base + 3,
                              -1, -2, -3, -4, -5, -6, -7, -8, -9, -10, -11, -12);
    return scan_pair8(offset, expected, 3, 4, 5, 6, 7, 8, first, second, base + 3);
}
