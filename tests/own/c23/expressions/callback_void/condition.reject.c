// N3096 6.8.4.1p1. The callback result cannot control an if statement.
#include "api.h"
int bad(struct Subscription *s) {
    if (s->cb(s->ctx, s->record)) return 1;
    return 0;
}
//! error[ycxx]@4:12
//! error[gcc]@4:9
//! error[clang]@4:5
