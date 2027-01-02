// [basic.start.static], [dcl.init.aggr]. Explicitly initialize const objects.
// EXIT: 0
#include "types.h"

extern const Reading low;
const struct Meter low = { 0 };
volatile Reading high;
const volatile Reading both = { 0 };
const Choice left = { 0 };
volatile Choice right = { 0 };
const volatile union Sample pair = { 0 };
extern volatile const Choice pair;

int main()
{
    if (low.value) return 1;
    if (high.value) return 2;
    if (both.value) return 3;
    if (left.first) return 4;
    if (right.first) return 5;
    return pair.first != 0;
}
