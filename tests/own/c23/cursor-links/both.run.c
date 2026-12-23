// N3096 6.5.2.3, 6.5.9 and 6.5.13–14. Guard both intermediate receivers.
// EXIT: 0
#include "node.h"

int joint(const struct Node *a, const struct Node *b) {
    return a != 0 && b != 0 && a->prev != 0 && b->next != 0 &&
           a->prev->next == b->next->prev;
}

int broken(const struct Node *p) {
    return p == 0 || p->next == 0 || p != p->next->prev;
}

int main(void) {
    struct Node a, b;
    a.prev = &b;
    b.next = &a;
    a.next = &b;
    b.prev = &a;
    if (joint(&a, &a) != 1 || joint(&a, &b) != 0) return 1;
    if (broken(&a) != 0 || broken(0) != 1) return 2;
    b.prev = 0;
    if (joint(&b, &a) != 0 || broken(&a) != 1) return 3;
    a.next = 0;
    return joint(&a, &a) != 0 || broken(&a) != 1;
}
