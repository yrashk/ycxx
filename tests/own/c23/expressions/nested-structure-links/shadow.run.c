// N3220 6.2.1, 6.2.3, 6.7.7.2, 6.7.9, 6.7.11 and 6.8.3. Restore both names after the block.
// EXIT: 0
#include "node.h"

int check(struct Node *root, struct Node *saved) {
    {
        Node *Node = root->next;
        const struct Node *saved = Node;
        if (saved == 0 || saved->next != root) return 1;
    }
    Node *again = root->next;
    if (saved != root) return 2;
    return again == saved;
}

int main(void) {
    struct Node a, b;
    a.next = &b;
    b.next = &a;
    return check(&a, &a);
}
