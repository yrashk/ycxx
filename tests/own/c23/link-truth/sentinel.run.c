// N3096 6.5.2.3, 6.5.9, 6.5.13 and 6.8.5.3. Stop at a null link or the sentinel.
// EXIT: 0
#include "node.h"

int trace_path(struct Node *root) {
    struct Node *p = root->prev;
    int path = 0;
    for (; p && p != root; p = p->prev) {
        if (p->prev && p->prev->next != p) return -1;
        if (p->next && p->next->prev != p) return -2;
        path = path * 10 + p->id;
    }
    if (p) return path + 100;
    return path;
}

int main(void) {
    struct Node root, a, b;
    root.prev = 0;
    if (trace_path(&root) != 0) return 1;
    root.prev = &root;
    if (trace_path(&root) != 100) return 2;
    a.id = 2;
    b.id = 5;
    root.prev = &b;
    root.next = &a;
    a.prev = &root;
    a.next = &b;
    b.prev = &a;
    b.next = &root;
    if (trace_path(&root) != 152) return 3;
    a.prev = 0;
    if (trace_path(&root) != 52) return 4;
    a.next = &root;
    if (trace_path(&root) != -1) return 5;
    a.next = &b;
    b.next = &a;
    return trace_path(&root) != -2;
}
