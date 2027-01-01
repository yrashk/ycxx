#include "bounds.h"

int row(int n)
{
    enum { N = 16 };
    struct Row { int a; alignas(N) int b; int c; };
    struct Row item = {3, n, 7};
    if (alignof(struct Row) != N) return -1;
    if (sizeof(struct Row) != 2 * N) return -2;
    if (__builtin_offsetof(struct Row, b) != N) return -3;
    if (__builtin_offsetof(struct Row, c) != N + sizeof(int)) return -4;
    return item.a + item.b + item.c;
}

int slot(int n)
{
    union Slot { int value; alignas(16) int other; } item = {n};
    if (sizeof(union Slot) != 16) return -1;
    if (alignof(union Slot) != 16) return -2;
    if (__builtin_offsetof(union Slot, other) != 0) return -3;
    return item.value;
}

int tagless(int n)
{
    struct { int prefix; alignas(8) int value; } item = {11, n};
    if (sizeof item != 16) return -1;
    return item.value - item.prefix;
}

int cell(int n)
{
    union { alignas(8) int data; int other; } item = {n};
    if (sizeof item != 8) return -1;
    return item.data;
}
