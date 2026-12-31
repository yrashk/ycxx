#include "api.h"

void *raw(struct Buffer *p) {
    return p->data;
}

unsigned char *offset(struct Buffer *p, unsigned long n) {
    return (unsigned char *)p->data + n;
}

unsigned char *select_bytes(struct Buffer *p, unsigned long n, int external) {
    unsigned char *selected = external ? (unsigned char *)p->data + n : p->bytes;
    return selected;
}
