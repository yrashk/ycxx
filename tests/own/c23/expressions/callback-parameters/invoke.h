#include "api.h"

int step(int x) {
    return x - 3;
}

int invoke(const Transform step, int x) {
    return step(x);
}

void send(Transform fn) {
    fn(5);
}

int named(int x) {
    return invoke(step, x);
}

int pass_null(void) {
    return is_null(0);
}
