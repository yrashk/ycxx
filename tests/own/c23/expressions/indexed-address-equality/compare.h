#include "node.h"

int linked(struct Node *root, struct Node *p, int i) {
    return root->next->next != &p[i];
}

int once(const struct Node *p, int i, struct Node *q) {
    if (&p[i++] == q) return i;
    return -i;
}

int local(int i) {
    struct Node a[3] = {};
    struct Node *selected = &a[2];
    if (&a[i] != selected) return 0;
    return selected == &a[i];
}
