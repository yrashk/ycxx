#include "api.h"

int invoke(struct Route *p, int n) {
    return (*p->handler)(n);
}

int guarded(struct Route *p, int n) {
    if (!(*p->handler)(n)) return 17;
    return 31;
}
