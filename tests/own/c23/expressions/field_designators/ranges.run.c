// N3096 6.5.2.5 and 6.7.10. A designation resets the next positional destination.
// PEER: observer.cpp
// EXIT: 0
#include "api.h"

int submit(int n) {
    struct Range local = {.limit = 53, .high = 11, .low = -7, n,};
    return inspect_ranges(&local, &(struct Range){.step = 31, .high = n, -19, .limit = {}});
}
