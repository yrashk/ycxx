// N3096 6.3.2.1, 6.3.2.3, 6.5.9, 6.5.13 and 6.5.14. Null receivers skip the member read.
// EXIT: 0
#include "node.h"

int follows(const struct Node *p, struct Node *target) {
    return p != 0 && p->next == target;
}

int separate(const struct Node *p, struct Node *target) {
    return p == 0 || target != p->prev;
}

int same(const struct Node *p, struct Node *q) {
    return p == q;
}

int main(void) {
    struct Node a, b;
    a.prev = &a;
    a.next = &b;
    b.prev = &a;
    b.next = 0;
    if (b.next != nullptr || 0 != b.next) return 5;
    if (follows(0, &a) != 0 || separate(0, &b) != 1) return 1;
    if (follows(&a, &b) != 1 || follows(&a, &a) != 0) return 2;
    if (separate(&a, &a) != 0 || separate(&a, &b) != 1) return 3;
    if (same(&a, &b) != 0 || same(&a, &a) != 1) return 4;
    return follows(&b, 0) != 1;
}
