// [dcl.init.aggr] and [basic.stc.auto]. Show the final values with explicit nested braces.
// PEER: observer.cpp
// EXIT: 0
extern "C" {
#include "api.h"

int local_frame(int n) {
    Frame local{3, {n, 7}, 11};
    return check_local(&local);
}

int frame_array(int n) {
    Frame rows[] = {{13, {17, n}, 19}, {23, {29, 31}, 37}, {41, {43, 0}, 0}};
    return check_rows(rows, sizeof rows);
}

int frame_literals(int n) {
    Frame a{47, {53, n}, 61};
    Frame b{67, {71, 0}, 73};
    return check_literals(&a, &b);
}
}
