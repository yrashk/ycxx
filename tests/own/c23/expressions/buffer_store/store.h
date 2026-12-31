#include "api.h"

void attach(struct Window *p, unsigned char *data, unsigned long n, int *words) {
    p->cursor = data;
    p->end = data + n;
    p->position = words + n;
}

void use_local(struct Window *p) {
    p->cursor = p->bytes;
    p->end = p->bytes + 5;
}

void clear_window(struct Window *p) {
    p->cursor = 0;
    p->end = nullptr;
    p->position = 0;
}
