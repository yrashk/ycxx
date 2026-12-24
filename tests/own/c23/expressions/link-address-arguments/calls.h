#include "links.h"

int append(struct Node **link, struct Node *item) {
    struct Node *node = *link;
    if (!node) {
        *link = item;
        return 1;
    }
    return append(&node->left, item);
}

int start(Entry *item) {
    struct Node *root = 0;
    if (append(&root, item) != 1) return 0;
    return root == item;
}

int fresh(Entry *item) {
    struct Node *local;
    return put(&local, item);
}

int member(Entry *item) {
    struct Node obj;
    return attach(&obj.left, &obj, item);
}

int inspect(const Entry *node, Entry *item) {
    return check(&node->left, item);
}
