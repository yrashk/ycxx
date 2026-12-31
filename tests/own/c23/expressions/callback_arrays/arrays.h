#include "api.h"

int fixed(Action fn, int index, int n) {
    Action steps[3] = {raise_by_five, fn, lower_by_nine};
    return steps[index](n);
}

int inferred(Action fn, int index, int n) {
    Action const saved = fn;
    Action steps[] = {lower_by_nine, raise_by_five, saved};
    int result = steps[index++](n);
    return result + index;
}
