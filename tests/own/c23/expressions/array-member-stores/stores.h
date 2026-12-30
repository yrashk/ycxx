#include "row.h"
int position(void);
int inspect(struct Row *);

int update(struct Row *p, short value) {
    p->values[position()] = value;
    return 0;
}

int local(int i) {
    struct Row r = {};
    r.before = 11;
    r.after = 19;
    r.values[0] = 7;
    r.values[i] = 13;
    r.values[2] = 17;
    return inspect(&r);
}
