// N3096 6.5.2.3, 6.5.16.1 and 6.7.10. A const receiver supplies a mutable link value.
// EXIT: 0
#include "node.h"

int check(const struct Node *root, struct Node *target) {
    struct Node *cursor = root->next;
    const struct Node *expected = target;
    if (cursor != expected) return 1;
    if (cursor == 0) return 0;
    return cursor->next != root;
}

int main(void) {
    struct Node root, leaf;
    root.next = &leaf;
    leaf.next = &root;
    if (check(&root, &leaf) != 0) return 1;
    if (check(&root, &root) != 1) return 2;
    root.next = 0;
    return check(&root, 0);
}
