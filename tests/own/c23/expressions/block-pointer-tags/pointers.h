#include "outer.h"

int complete_struct(void)
{
    struct Node *p = 0;
    struct Node { int key; int value; };
    if (p) return 0;
    return sizeof(struct Node);
}

int complete_union(void)
{
    union State *p = 0;
    union State { int first; int second; };
    if (p) return 0;
    return sizeof(union State);
}

int visible(struct Packet *item)
{
    struct Packet *p = item;
    return p->payload;
}

int siblings(int n)
{
    {
        struct Link *p = 0;
        if (p) return 0;
    }
    {
        union Link *p = 0;
        if (p) return 0;
    }
    return n;
}
