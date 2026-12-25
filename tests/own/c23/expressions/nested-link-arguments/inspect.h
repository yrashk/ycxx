#include "node.h"

static int calls;
int change(struct Node *child) {
    ++calls;
    if (!child) return -1;
    return ++child->payload.number;
}
