#include "node.h"

int check_links(struct Node *p, struct Node *a, struct Node *b) {
    if (p->prefix != 17 || p->suffix != 61 || p->data.links.guard != 43) return 1;
    return a == b || p->data.links.left != a || p->data.links.right != b;
}

int check_number(struct Node *p) {
    return p->prefix != 17 || p->suffix != 61 || p->data.number != -29;
}
