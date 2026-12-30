#include "block.h"
int inspect(struct Block *);

int local(int delta, int i) {
    struct Block block = {};
    block.before = 11;
    block.lane[0] = 13;
    block.lane[1] = 17;
    block.lane[2] = 19;
    block.after = 23;
    block.lane[i] += delta + i;
    return inspect(&block);
}

int advance(struct Block *p, int cursor, int delta, int i) {
    p->lane[cursor++] += delta + i;
    return cursor;
}
