// N3096 6.2.4, 6.3.2.1, 6.5.2.3 and 6.7.10. Preserve the pointer value across a later store.
// EXIT: 0
#include "node.h"

int main(void) {
    struct Node root, leaf;
    root.next = &leaf;
    leaf.next = &root;
    struct Node *saved = root.next;
    root.next = leaf.next;
    if (saved != &leaf || saved->next != &root) return 1;
    struct Node *start = &((root));
    if (start->next != start) return 2;
    return saved == start;
}
