// N3096 6.2.4, 6.6 and 6.7.10. Each brace pair starts a new member sequence.
// PEER: observer.cpp
// EXIT: 0
#include "api.h"

enum { Limit = 43 };

int expose_rows(void) {
    static struct Row rows[5] = {
        {.step = -3, .start = 29, 11},
        {.stop = 7, .stop = Limit, 5},
        {13, .step = 17},
        {19, 31, 2}
    };
    return inspect_rows(rows);
}
