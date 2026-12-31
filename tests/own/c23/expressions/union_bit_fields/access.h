#include "api.h"

unsigned long compact_size(void) { return sizeof(union Compact); }
unsigned long compact_align(void) { return alignof(union Compact); }
unsigned long large_size(void) { return sizeof(union Large); }
unsigned long large_align(void) { return alignof(union Large); }

int read_code(const union Compact *p) {
    return p->code;
}

int store_code(union Compact *p, int n) {
    return p->code = n;
}

int advance_code(union Compact *p) {
    return p->code++;
}

int read_delta(const union Compact *p) {
    return p->delta;
}

int read_bias(const union Large *p) {
    return p->bias;
}

int adjust_bias(union Large *p, int n) {
    return p->bias += n;
}

int advance_count(union Large *p) {
    return ++p->count;
}
