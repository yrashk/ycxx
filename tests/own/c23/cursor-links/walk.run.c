// N3096 6.2.4, 6.3.2.1, 6.5.2.3, 6.5.9, 6.5.16.1 and 6.8.5.3.
// EXIT: 0
#include "node.h"

int walk(struct Node *start, const struct Node *stop) {
    struct Node *p = start;
    int path = 0;
    for (int i = 0; i < 3; ++i) {
        if (p == stop) return path;
        if (p == 0 || p->prev == 0 || p->prev->next != p) return -1;
        path = path * 10 + p->id;
        p = p->prev;
    }
    return -2;
}

int main(void) {
    struct Node head, a, b;
    head.id = 0;
    head.prev = 0;
    head.next = &a;
    a.prev = &head;
    a.next = &b;
    b.prev = &a;
    a.id = 3;
    b.id = 7;
    if (walk(&b, &head) != 73) return 1;
    if (walk(&b, &a) != 7) return 2;
    if (walk(&head, &head) != 0) return 3;
    if (walk(0, &head) != -1) return 4;
    a.next = &head;
    if (walk(&b, &head) != -1) return 5;
    b.prev = 0;
    if (walk(&b, &head) != -1) return 6;
    b.prev = &b;
    b.next = &b;
    return walk(&b, &head) != -2;
}
