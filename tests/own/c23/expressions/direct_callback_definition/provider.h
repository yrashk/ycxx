#include "api.h"

int apply(int (*fn)(int), int value) {
    return fn(value);
}

int reverse(Transform fn, int value) {
    return fn(value);
}

int shadow(int value, int (*fn)(int value)) {
    return fn(value);
}
