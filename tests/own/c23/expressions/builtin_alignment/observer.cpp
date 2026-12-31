extern "C" {
#include "api.h"
}

int main() {
    if (integer_alignment() != alignof(unsigned long long))
        return 1;
    if (float_alignment() != alignof(float) || double_alignment() != alignof(double))
        return 2;
    if (extended_alignment() != alignof(long double))
        return 3;
    return precedence() != 3 + 5 * alignof(short);
}
