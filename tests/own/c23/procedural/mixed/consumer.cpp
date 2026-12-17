#include "range.h"

// C++26 [dcl.link], [conv.array], [expr.add].
int main() {
    const int samples[] = {4, -8, 3, 11, -8};
    if (range_minimum(samples, 5) != -8)
        return 1;
    if (range_maximum(samples, 5) != 11)
        return 2;
    if (range_minimum(samples + 2, 2) != 3)
        return 3;
    if (range_maximum(samples + 1, 1) != -8)
        return 4;
    return 0;
}
