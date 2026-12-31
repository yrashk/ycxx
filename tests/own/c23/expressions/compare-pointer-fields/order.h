#include "api.h"

int before(const struct Range *p) {
    if (p->cursor < p->end) return 1;
    return 0;
}

int after(const struct Range *p) {
    return p->cursor > p->end;
}

int at_most(const struct Range *p) {
    return p->cursor <= p->end;
}

int at_least(const struct Range *p) {
    return p->cursor >= p->end;
}

long span(const struct Range *p) {
    return p->end - p->cursor;
}

unsigned char has_room(const struct Range *p) {
    return p->cursor < p->end;
}
