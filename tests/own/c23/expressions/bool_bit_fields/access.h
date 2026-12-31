#include "api.h"

unsigned long switches_size(void) {
    return sizeof(struct Switches);
}

int read_active(const struct Switches *p) {
    return p->active;
}

int promoted(const struct Switches *p) {
    return +p->active + 2 * +p->armed + 4 * +p->sticky;
}

void change(struct Switches *p, int active, int armed) {
    p->active = active;
    p->armed = armed;
}
