#include "api.h"

unsigned long reading_size(void) {
    return sizeof(struct Reading);
}

int read_first(const struct Reading *p) {
    return p->channel + p->offset;
}

int read_second(const struct Reading *p) {
    return p->scale + p->sample + p->end;
}
