// N3096 6.3.1.2, 6.3.2.1, 6.5.3.3, 6.5.13–14 and 6.8.4.1.
// EXIT: 0
#include "node.h"

int depth(const struct Node *start) {
    const struct Node *p = start;
    if (!p) return 0;
    if (!p->next) return 1;
    if (p->next->next) return 3;
    return 2;
}

int ends(struct Node *start) {
    struct Node *p = start;
    return !p || !p->next || !p->next->next;
}

int reaches(struct Node *start) {
    struct Node *p = start;
    return p && p->next && p->next->next;
}

int linked(struct Node *start) {
    struct Node *p = start;
    return p && (p->next || p->prev);
}

int main(void) {
    struct Node a, b;
    a.next = 0;
    a.prev = 0;
    if (linked(0) || linked(&a)) return 5;
    a.prev = &b;
    if (linked(&a) != 1) return 6;
    if (depth(0) != 0 || ends(0) != 1 || reaches(0) != 0) return 1;
    if (depth(&a) != 1 || ends(&a) != 1 || reaches(&a) != 0) return 2;
    a.prev = 0;
    a.next = &b;
    if (linked(&a) != 1) return 7;
    b.next = 0;
    if (depth(&a) != 2 || ends(&a) != 1 || reaches(&a) != 0) return 3;
    b.next = &a;
    if (depth(&a) != 3 || ends(&a) != 0 || reaches(&a) != 1) return 4;
    return 0;
}
