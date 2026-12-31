#include "api.h"

void set_first(struct Pair *p, int value) {
    (&p->first)->value = value;
}

void clear_second(struct Pair *p) {
    (&p->second)->value = 0;
}
