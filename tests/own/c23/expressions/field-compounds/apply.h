#include "api.h"

void adjust(struct Values *p, int n) {
    p->word += n;
    p->wide += n;
    p->small += n;
}

void reduce(struct Values *p, int n) {
    p->word -= n;
    p->wide -= n;
    p->small -= n;
}

void multiply(struct Values *p, int n) {
    p->word *= n;
    p->wide *= n;
    p->small *= n;
}

void divide(struct Values *p, int n) {
    p->word /= n;
    p->wide /= n;
    p->small /= n;
}

void take_remainder(struct Values *p, int n) {
    p->word %= n;
    p->wide %= n;
    p->small %= n;
}

void left(struct Values *p, int n) {
    p->word <<= n;
    p->wide <<= n;
    p->small <<= n;
}

void right(struct Values *p, unsigned long n) {
    p->word >>= n;
    p->wide >>= n;
    p->small >>= n;
}

void mask(struct Values *p, int n) {
    p->word &= n;
    p->wide &= n;
    p->small &= n;
}

void combine(struct Values *p, int n) {
    p->word |= n;
    p->wide |= n;
    p->small |= n;
}

void toggle(struct Values *p, int n) {
    p->word ^= n;
    p->wide ^= n;
    p->small ^= n;
}
