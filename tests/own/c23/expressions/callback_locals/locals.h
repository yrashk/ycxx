#include "api.h"

int from_function(int n) {
    Action fn = adjust;
    return fn(n);
}

int from_copy(Action fn, int n) {
    Action const saved = fn;
    Action next = saved;
    return next(n);
}

int shadow(Action fn, int n) {
    Action current = fn;
    int value = current(n);
    {
        Action const current = adjust;
        value = current(value);
    }
    return current(value);
}
