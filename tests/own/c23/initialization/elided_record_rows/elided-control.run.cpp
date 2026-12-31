// [dcl.init.aggr], [dcl.array] and [basic.stc.static]. Give the final rows explicitly.
// PEER: observer.cpp
// EXIT: 0
extern "C" {
#include "api.h"

int automatic_rows(int n) {
    Span rows[] = {{11, n, 17}, {0, 0, 19}, {0, 29, 31}, {37, 0, 0}};
    return observe(rows, sizeof rows);
}

int static_rows(void) {
    static Span rows[4] = {{41, 43, 53}, {71, 0, 0}, {0, 0, 73}, {79, 83, 0}};
    return observe(rows, sizeof rows);
}
}
