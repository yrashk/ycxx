#include "links.h"

int put(Entry **slot, Entry *item) {
    *slot = item;
    return *slot == item;
}

int attach(Entry **slot, Entry *owner, Entry *item) {
    if (slot != &owner->left) return 0;
    *slot = item;
    return owner->left == item;
}

int check(Entry *const *slot, Entry *item) {
    return *slot == item;
}
