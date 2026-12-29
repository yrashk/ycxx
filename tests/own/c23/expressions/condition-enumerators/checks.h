#include "range.h"

void count(int start, int *out) {
    int sum = 0;
    if (start < Low) sum = 100;
    for (int i = start; i <= High; ++i) sum += 10;
    int j = start;
    while (j > Low) {
        sum += 2;
        --j;
    }
    do {
        ++sum;
        ++start;
    } while (start < High);
    *out = sum;
}

int compare(int start) {
    int sum = 0;
    if (start < Low) sum = 100;
    for (int i = start; i <= High; ++i) sum += 10;
    int j = start;
    while (j > Low) {
        sum += 2;
        --j;
    }
    do {
        ++sum;
        ++start;
    } while (start < High);
    return sum;
}

void shadow(int x, int *out) {
    int bits = 0;
    if (x == High) bits += 1;
    {
        int High = 9;
        if (x == High) bits += 2;
    }
    if (x == High) bits += 4;
    *out = bits;
}
