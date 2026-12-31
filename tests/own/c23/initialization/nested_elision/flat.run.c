// N3096 6.2.4, 6.5.2.5 and 6.7.10. Flat clauses enter and leave the named child.
// PEER: observer.cpp
// EXIT: 0
#include "api.h"

int local_frame(int n) {
    struct Frame local = {3, n, 7, 11};
    return check_local(&local);
}

int frame_array(int n) {
    struct Frame rows[] = {
        13, 17, n, 19,
        23, 29, 31, 37,
        41, 43
    };
    return check_rows(rows, sizeof rows);
}

int frame_literals(int n) {
    return check_literals(&(struct Frame){47, 53, 59, 61, .pair.right = n},
                          &(struct Frame){67, 71, .tail = 73});
}
