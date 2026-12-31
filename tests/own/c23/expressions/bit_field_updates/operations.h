#include "api.h"

int add_count(struct Gauge *p, int n) {
    return p->count += n;
}

int divide_count(struct Gauge *p, int n) {
    return p->count /= n;
}

void mix_count(struct Gauge *p) {
    p->count -= 5;
    p->count *= 3;
    p->count %= 17;
    p->count <<= 7;
    p->count >>= 7;
    p->count ^= 85;
    p->count |= 2;
    p->count &= 15;
}

int adjust_bias(struct Gauge *p, int n) {
    return p->bias -= n;
}

int pre_inc(struct Gauge *p) {
    return ++p->count;
}

int pre_dec(struct Gauge *p) {
    return --p->count;
}

int post_inc(struct Gauge *p) {
    return p->count++;
}

int post_dec(struct Gauge *p) {
    return p->count--;
}

int old_bias(struct Gauge *p) {
    return p->bias--;
}

int new_bias(struct Gauge *p) {
    return ++p->bias;
}

int compare_add(struct Gauge *p) {
    return (p->count += 1) < -1;
}

int compare_pre(struct Gauge *p) {
    return ++p->count < -1;
}
