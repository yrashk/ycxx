#include "tree.h"

static Entry *expected;
static int calls;

int observe(Entry *child, int value) {
    ++calls;
    if (!child) return -1;
    child->key += value;
    return child->key;
}

int matches(const Entry *child) {
    ++calls;
    return child == expected;
}
