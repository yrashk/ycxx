// N3220 6.5.3.2, 6.5.3.5, 6.5.4.2, 6.5.7 and 6.5.10. The one-past address is never dereferenced.
// PEER: observer.cpp
// EXIT: 0
#include "compare.h"

// The comma operator sequences the increment before selecting the next element.
int next_index(const struct Node *p, int i, struct Node *q) {
    if (&p[i++, i] == q) return i;
    return -i;
}
