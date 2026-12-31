#include "api.h"

void refresh(struct Job *p) {
    p->status = compute(p);
}

int evaluate(struct Job *p) {
    return (p->status = compute(p));
}
