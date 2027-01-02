// N3096 6.7.3 and 6.9.2. Each alias denotes its original tag.
// EXIT: 0
#include "types.h"

extern const struct Meter low;
const Reading low;
volatile Reading high;
const volatile Reading both;
const Choice left;
volatile Choice right;
volatile const Choice pair;
extern const volatile union Sample pair;

int main(void)
{
    if (low.value) return 1;
    if (high.value) return 2;
    if (both.value) return 3;
    if (left.first) return 4;
    if (right.first) return 5;
    return pair.first != 0;
}
