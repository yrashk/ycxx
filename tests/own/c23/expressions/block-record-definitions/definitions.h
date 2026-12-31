#include "outer.h"

int recursive_size(void)
{
    struct Node;
    struct Node { int key; struct Node *next; };
    return sizeof(struct Node);
}

int pair_value(int n)
{
    struct Pair { int first; int second; } item = {n, 5};
    return item.first + item.second;
}

int union_value(int n)
{
    union Value { int number; unsigned int bits; } item = {n};
    return item.number;
}

int restored(int n)
{
    {
        union Packet { int code; int alias; };
        n = n + sizeof(union Packet);
    }
    return n + sizeof(struct Packet);
}

int local_size(void)
{
    enum { N = 3 };
    struct Row { int slots[N]; };
    return sizeof(struct Row);
}
