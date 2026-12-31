#include "api.h"

int run_plan(int key) {
    struct Plan *p;
    p = lookup(key);
    int i = 0;
    do {
        if (p->enabled) {
            visit(i);
        }
        ++i;
    } while (i < p->limit);
    return p->enabled ? 31 : 47;
}

int plan_limit(int key) {
    struct Plan *p;
    p = lookup(key);
    return p->limit;
}
