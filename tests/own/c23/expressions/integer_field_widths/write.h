#include "api.h"

void stamp(struct Record *p, Tick access_time, long long debit, unsigned long long serial) {
    p->access = access_time;
    p->debt = debit;
    p->total = serial;
}

void advance(struct Record *p, int step) {
    p->access += step;
    p->debt -= step;
    p->total += step;
}
