// N3096 6.2.4, 6.3.2.1, 6.5.2.3, 6.5.3.2 and 6.5.16.1.
// PEER: observer.cpp
// EXIT: 0
#include "job.h"

int main(void) {
    struct Job root;
    struct Job item;
    root.prev = &root;
    root.next = &item;
    root.id = -17;
    root.flags = 0x80000007U;
    root.serial = 0x10000000BUL;
    item.prev = &((root));
    item.next = 0;
    item.id = 23;
    item.flags = 7;
    item.serial = 31UL;
    return observe(&root, &item);
}
