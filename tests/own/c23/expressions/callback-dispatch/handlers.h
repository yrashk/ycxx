#include "meter.h"

static int calls;

int add(struct Meter *m, int input) {
    ++calls;
    if (m->step != add || m->guard != 17) return -1;
    m->step = subtract;
    m->total += input;
    return m->total;
}

int subtract(struct Meter *m, int input) {
    ++calls;
    if (m->step != subtract || m->guard != 17) return -1;
    m->step = add;
    m->total -= input;
    return m->total;
}
