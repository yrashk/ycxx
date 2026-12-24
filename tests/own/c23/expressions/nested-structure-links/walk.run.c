// N3220 6.2.1, 6.2.4, 6.5.17.2, 6.8.6.4 and 6.8.7.3–4. Re-enter the block after continue.
// EXIT: 0
#include "node.h"

int walk(struct Node *start) {
    struct Node *p = start;
    struct Node *cursor = start;
    int path = 0;
    for (int i = 0; i < 4; ++i) {
        struct Node *p = cursor->next;
        if (p == 0) break;
        cursor = cursor->next;
        if (p->id == 0) continue;
        path = path * 10 + p->id;
    }
    if (p != start) return -1;
    return path;
}

int main(void) {
    struct Node head, a, b, c;
    head.next = &a;
    a.id = 3;
    a.next = &b;
    b.id = 0;
    b.next = &c;
    c.id = 7;
    c.next = 0;
    if (walk(&head) != 37) return 1;
    if (walk(&c) != 0) return 2;
    c.next = &a;
    return walk(&head) != 373;
}
