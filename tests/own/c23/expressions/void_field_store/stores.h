#include "api.h"

void assign_slots(struct Slots *p, void *out, const void *in) {
    p->target = out;
    p->source = in;
}

void share(struct Slots *p, void *buffer) {
    p->target = buffer;
    p->source = buffer;
}

void bind_ints(struct Slots *p, int *out, const int *in) {
    p->target = out;
    p->source = in;
}

void reset_slots(struct Slots *p) {
    p->target = 0;
    p->source = nullptr;
}
