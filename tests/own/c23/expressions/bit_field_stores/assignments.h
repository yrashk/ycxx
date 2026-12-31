#include "api.h"

void write_pair(struct Sample *p, int n, int d) {
    p->bits = n;
    p->delta = d;
}

void chain_bits(struct Sample *p, int n) {
    p->mirror = p->bits = n;
}

void chain_delta(struct Sample *p, int n) {
    p->mirror = p->delta = n;
}

int set_bits(struct Sample *p, int n) {
    return p->bits = n;
}

int set_delta(struct Sample *p, int n) {
    return p->delta = n;
}

unsigned int set_whole(struct Sample *p, unsigned int n) {
    return p->whole = n;
}

int compare_bits(struct Sample *p, int n) {
    return (p->bits = n) < -1;
}

int compare_whole(struct Sample *p, int n) {
    return (p->whole = n) < -1;
}
