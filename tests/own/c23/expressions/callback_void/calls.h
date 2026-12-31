#include "api.h"

void release(Proc cb, void *ctx, struct Record *record) {
    cb(ctx, record);
}

void release_member(struct Subscription *s) {
    s->cb(s->ctx, s->record);
}
