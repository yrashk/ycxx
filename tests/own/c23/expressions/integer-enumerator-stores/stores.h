#include "action.h"

int apply(const struct Step *p, int left, int right, int *out) {
    *out = p->action == Add ? left + right : left - right;
    return 1;
}

int chain(void) {
    int first = 0;
    int second = 0;
    first = second = Subtract;
    return first + second;
}

int shadow(int value, int *out) {
    int Add = value;
    *out = Add;
    value = Add + Subtract;
    return value;
}
