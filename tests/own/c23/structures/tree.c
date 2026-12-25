// WG14 N3096 6.5.2.2, 6.5.3.2. Recursive insertion updates the owning link.
#include "config.h"

struct Node {
    int key;
    struct Node *left;
    struct Node *right;
};

static int insert(struct Node **link, struct Node *item) {
    struct Node *node = *link;
    if (!node) {
        *link = item;
        return 1;
    }
    if (item->key < node->key)
        return insert(&node->left, item);
    if (item->key > node->key)
        return insert(&node->right, item);
    return 0;
}

static int walk(struct Node *node, int value) {
    if (!node)
        return value;
    int prefix = walk(node->left, value);
    return walk(node->right, prefix * 10 + node->key);
}

int main(void) {
    struct Node nodes[7] = {};
    int keys[7] = {4, 1, 8, 3, 7, 2, 3};
    struct Node *root = 0;
    if (walk(root, 9) != 9)
        return 101;
    for (int i = 0; i < 7; ++i) {
        nodes[i].key = keys[i];
        if (insert(&root, &nodes[i]) != (i < 6))
            return 102;
    }
    if (root->left->right != &nodes[3] || walk(root, 0) != 123478)
        return 103;
    return BONUS;
}
