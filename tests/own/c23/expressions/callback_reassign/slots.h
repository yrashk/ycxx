#include "api.h"

int use_local(Action fn, const struct Hooks *p, int n) {
    Action current = adjust;
    Action const saved = current;
    current = 0;
    if (current != nullptr) return -1;
    current = fn;
    int first = current(n);
    current = p->step;
    int second = current(first);
    current = saved;
    return current(second);
}

int use_parameter(Action fn, const struct Hooks *p, int n) {
    Action saved = fn;
    fn = nullptr;
    if (fn != 0) return -1;
    fn = adjust;
    int first = fn(n);
    fn = p->step;
    int second = fn(first);
    fn = saved;
    return fn(second);
}
