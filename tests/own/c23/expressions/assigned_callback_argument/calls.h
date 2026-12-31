#include "api.h"

int forward(Transform cb, int input) {
    int value;
    value = input;
    return cb(value);
}

int replace(Transform cb, int first, int second) {
    int value;
    value = first;
    int saved = cb(value);
    value = second;
    return saved - cb(value);
}

int skipped(Transform cb) {
    int value;
    return 0 ? cb(value) : 43;
}
