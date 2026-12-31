#include "api.h"

unsigned long frame_size(void) {
    return sizeof(struct Frame);
}

int read_header(const struct Frame *p) {
    return p->channel + p->level + p->group + p->full;
}

int read_body(const struct Frame *p) {
    return p->delta + p->offset + p->lanes[1] + p->last + p->end;
}

int matches(struct Frame *p, int *target) {
    return p->anchor == target;
}
