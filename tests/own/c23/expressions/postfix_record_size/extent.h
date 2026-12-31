#include "api.h"

unsigned long measure(struct Block *p) {
    unsigned long bytes = sizeof(p++->words);
    return observe(p, bytes);
}

unsigned long grouped(const struct Block *p) {
    unsigned long bytes = sizeof((p++)->words);
    return observe(p, bytes);
}
