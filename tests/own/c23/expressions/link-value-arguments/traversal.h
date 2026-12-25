#include "tree.h"

int walk(const struct Node *node, int value) {
    if (!node) return value;
    int prefix = walk(node->left, value);
    return walk(node->right, prefix * 10 + node->key);
}

int select_left(const Entry *node, int value) {
    return observe(node->left, value);
}

int select_right(const Entry *node) {
    return matches(node->right);
}

int local(int value) {
    struct Node obj;
    struct Node leaf;
    leaf.key = 19;
    obj.left = &leaf;
    return observe(obj.left, value);
}
