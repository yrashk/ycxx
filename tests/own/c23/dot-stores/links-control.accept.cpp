// [expr.ref], [expr.ass] and [conv.qual]. Use the same C-linkage observer declaration.
extern "C" {
#include "job.h"
}

int check() {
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
