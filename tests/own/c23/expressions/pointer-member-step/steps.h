#include "api.h"

void advance(struct Cursor *p, int n) {
    p->source += n;
    p->target += n;
}

void retreat(struct Cursor *p, int n) {
    p->source -= n;
    p->target -= n;
}

int stagger(struct Cursor *p, int n) {
    p->source += n++;
    p->target -= n;
    return n;
}
