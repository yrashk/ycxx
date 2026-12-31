extern "C" {
#include "unnamed.h"
}

// AMD64 and AAPCS64 agree on these offsets. Compare total sizes locally
// because the unnamed fields can affect the enclosing alignment differently.
static_assert(__builtin_offsetof(Boundary, next) == 4);
static_assert(__builtin_offsetof(Padding, next) == 2);
static_assert(__builtin_offsetof(Divided, next) == 5);

int main() {
    if (boundary_offset() != __builtin_offsetof(Boundary, next) ||
        boundary_size() != sizeof(Boundary))
        return 1;
    if (padding_offset() != __builtin_offsetof(Padding, next) ||
        padding_size() != sizeof(Padding))
        return 2;
    if (divided_offset() != __builtin_offsetof(Divided, next) ||
        divided_size() != sizeof(Divided))
        return 3;
    return 0;
}
