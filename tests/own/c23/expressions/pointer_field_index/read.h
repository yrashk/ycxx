#include "api.h"

int word_at(const struct View *p, int index) {
    return p->words[index];
}

int byte_at(struct View *p, int index) {
    int value = p->bytes[index++];
    return value + index;
}

const int *word_address(const struct View *p, int index) {
    return &p->words[index];
}
