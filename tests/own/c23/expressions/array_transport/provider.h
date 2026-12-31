#include "api.h"

struct Pair copy_pair(struct Pair value) {
    return value;
}

struct Triple copy_triple(struct Triple value) {
    return value;
}

int relay(struct Pair small, struct Triple wide) {
    return observe(small, wide);
}
