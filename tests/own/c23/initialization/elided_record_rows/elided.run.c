// N3096 6.6, 6.7.6.2 and 6.7.10. Positional clauses resume after the selected field.
// PEER: observer.cpp
// EXIT: 0
#include "api.h"

int automatic_rows(int n) {
    struct Span rows[] = {
        11, 13, 17,
        [0].high = n,
        [1 + 1].high = 29, 31, 37,
        [1].step = 19
    };
    return observe(rows, sizeof rows);
}

int static_rows(void) {
    static struct Span rows[4] = {
        {41, 43, 47},
        [0].step = 53, 59, 61, 67,
        [1] = {71},
        [2].step = 73, 79, 83
    };
    return observe(rows, sizeof rows);
}
