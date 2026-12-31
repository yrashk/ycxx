// N3096 6.6, 6.7.6.2 and 6.7.10. A whole-row replacement clears omitted members.
// PEER: observer.cpp
// EXIT: 0
#include "api.h"

int automatic_rows(int n) {
    struct Entry fixed[4] = {
        [1] = {7, 11}, {13, 17}, [1] = {n}
    };
    struct Entry inferred[] = {
        [1 + 2] = {19, n}, {23, 29}, [0] = {31}
    };
    return inspect(fixed, sizeof fixed, inferred, sizeof inferred);
}

int static_rows(void) {
    static struct Entry fixed[4] = {
        [1] = {37}, {13, 17}
    };
    static struct Entry inferred[] = {
        [4] = {43, 47}, [0] = {31}, [3] = {19, 37}, {23}
    };
    return inspect(fixed, sizeof fixed, inferred, sizeof inferred);
}
