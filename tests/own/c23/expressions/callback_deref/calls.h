#include "api.h"

int apply(Test cb, int n) {
    return (*cb)(n);
}

int branch(Test cb, int n) {
    if (!(*cb)(n)) return 31;
    return 47;
}
