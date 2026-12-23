// N3096 6.2.4, 6.7.6 and 6.8.2. The four object lifetimes overlap at the call.
// PEER: observer.cpp
// EXIT: 0
#include "jobs.h"

int main(void) {
    struct Job root;
    root.id = 17;
    root.prev = &root;
    struct Job a, b, c;
    a.id = 23;
    a.prev = &root;
    b.id = -31;
    b.prev = &a;
    c.id = 47;
    c.prev = &b;
    return inspect(&root, &a, &b, &c);
}
