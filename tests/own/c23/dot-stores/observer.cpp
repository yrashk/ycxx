// [dcl.link]. Compare full pointer identities and read only fields initialized by the caller.
extern "C" {
#include "job.h"
}

extern "C" int observe(Job *root, const Job *item) {
    if (!root || !item || root == item) return 1;
    if (root->prev != root || root->next != item) return 2;
    if (item->prev != root || item->next != nullptr) return 3;
    if (root->id != -17 || item->id != 23) return 4;
    if (root->flags != 0x80000007U || item->flags != 7U) return 5;
    if (root->serial != 0x10000000BUL || item->serial != 31UL) return 6;
    return 0;
}
