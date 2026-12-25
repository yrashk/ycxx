#include "item.h"

int transfer(struct Item *a, int i, const struct Item *b, int j) {
    a[i] = b[j];
    return 0;
}

int advance(struct Item *a, int i, const struct Item *b, int j) {
    a[i++] = b[j++];
    return 10 * i + j;
}
