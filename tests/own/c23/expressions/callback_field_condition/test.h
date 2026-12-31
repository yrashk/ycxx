#include "api.h"

#define CHECK_HANDLER(test) ((test) ? (void)0 : missing_handler())

int available(struct Route *p) {
    return p->handler ? 17 : 23;
}

void check_handler(struct Route *p) {
    CHECK_HANDLER(p->handler);
}

int dispatch(struct Route *p, int n) {
    return p->handler ? p->handler(n) : fallback(n);
}
