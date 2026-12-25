// N3096 6.5.16 and 6.8.5.3. The loop step cannot modify a const cursor.
#include "node.h"
int count(struct Node *start) {
    struct Node *const p = start;
    int n = 0;
    for (; p && p->prev; p = p->prev) {
        n = n + 1;
    }
    return n;
}
//! error[ycxx]@6:26
//! error[gcc]@6:28
//! error[clang]@6:28
