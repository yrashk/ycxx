#include "node.h"

int difference(const struct Node *node) {
    if (node->leaf) return node->payload.number;
    int a = difference(node->payload.edges.first);
    int b = difference(node->payload.edges.second);
    return a - b;
}

int change_first(const struct Node *node) {
    return change(node->payload.edges.first);
}
