// N3096 6.3.2.1, 6.5.2.3, 6.5.16 and 6.5.16.1.
// PEER: observer.c
// EXIT: 0

#include "links.h"

void reset(struct Link *p) {
    p->prev = p;
    p->next = p;
}

void insert_after(struct Link *at, struct Link *item) {
    item->next = at->next;
    item->prev = at;
    at->next->prev = item;
    at->next = item;
}

void detach(struct Link *item) {
    item->prev->next = item->next;
    item->next->prev = item->prev;
    item->next = nullptr;
    item->prev = 0;
}

// Reading the pointer removes the const imposed by the containing object.
void save_cursor(struct Cursor *out, const struct Link *p) {
    out->current = p->next;
    out->origin = p->prev;
}
