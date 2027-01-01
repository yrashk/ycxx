#include "api.h"

extern "C" {
extern Reading *left;
extern struct Sample *right;
extern const Reading *view;
extern Reading *empty;
}

static bool matches(const Reading *p, int kind, int value, int tail)
{
    return p && p->kind == kind && p->value == value && p->tail == tail;
}

static int change()
{
    if (left == right || !matches(left, 7, -13, 19) || !matches(right, 7, -13, 19)) return 1;
    if (!matches(view, 29, 31, 0) || !matches(empty, 0, 0, 0)) return 2;
    left->value = 37;
    right->tail = 41;
    empty->kind = 43;
    return 0;
}

int main()
{
    Reading *saved = left;
    if (change()) return 1;
    if (saved != left || !matches(saved, 7, 37, 19)) return 2;
    if (!matches(right, 7, -13, 41)) return 3;
    return !matches(empty, 43, 0, 0) || !matches(view, 29, 31, 0);
}
