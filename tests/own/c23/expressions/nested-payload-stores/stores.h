#include "node.h"

int swap_links(struct Node *p, struct Node *a, struct Node *b) {
    p->data.links.right = a;
    p->data.links.left = b;
    return check_links(p, b, a);
}

int exercise(void) {
    struct Node root;
    struct Node a;
    struct Node b;
    root.prefix = 17;
    root.suffix = 61;
    root.data.links.guard = 43;
    root.data.links.left = &a;
    root.data.links.right = &b;
    if (check_links(&root, &a, &b)) return 1;
    if (swap_links(&root, &a, &b)) return 2;
    root.data.number = -29;
    return check_number(&root);
}
