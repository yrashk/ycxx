#include "api.h"

static int calls;

int compare(const int *left, const int *right) {
    ++calls;
    if (!left) return right ? *right + 20 : 99;
    if (!right) return -99;
    if (left == right) return 42;
    return *left - *right;
}

int change_value(int *value) {
    int saved = *value;
    ++calls;
    *value += 13;
    return saved;
}
