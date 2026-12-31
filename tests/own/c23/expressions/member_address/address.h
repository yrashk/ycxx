#include "api.h"

int *outer_value(struct Panel *p) {
    return &p->value;
}

const int *inner_value(const struct Panel *p) {
    return &(p->inner.value);
}

int edit(struct Panel *p) {
    int *slot = &p->value;
    return adjust(p, slot, &p->inner.value, &(p->code));
}

int local(void) {
    struct Reading item;
    item.tag = 11;
    item.value = -13;
    if (reset(&item, &item.value)) return 1;
    return item.value != 29 || item.tag != 11;
}
