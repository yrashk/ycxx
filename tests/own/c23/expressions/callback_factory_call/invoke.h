#include "api.h"

int apply(int n) {
    return pick()(n);
}

int select_apply(int index, int n) {
    int value = choose(index++)(n);
    return value + index;
}
