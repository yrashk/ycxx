// N3096 6.2.4, 6.5.2.3, 6.5.3.2 and 6.5.9. Compare addresses while both objects live.
// EXIT: 0
#include "node.h"

int main(void) {
    struct Node root, item;
    root.prev = &item;
    root.next = &root;
    item.prev = &item;
    item.next = &root;
    if (root.prev != &item || item.next != &root) return 1;
    if (&((item)) != (root.prev) || &root != item.next) return 2;
    if (root.prev == root.next || &root == &item) return 3;
    if (root.prev != item.prev || item.next != root.next) return 4;
    return !(root.next == &root && &item == item.prev);
}
