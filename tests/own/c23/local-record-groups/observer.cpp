extern "C" {
#include "jobs.h"
}

static bool aligned(Job *p) {
    return p && reinterpret_cast<__UINTPTR_TYPE__>(p) % alignof(Job) == 0;
}

extern "C" int inspect(Job *root, Job *a, Job *b, Job *c) {
    if (!aligned(root) || !aligned(a) || !aligned(b) || !aligned(c)) return 1;
    if (root == a || root == b || root == c || a == b || a == c || b == c) return 2;
    if (root->id != 17 || a->id != 23 || b->id != -31 || c->id != 47) return 3;
    if (root->prev != root || a->prev != root || b->prev != a || c->prev != b) return 4;
    return 0;
}
