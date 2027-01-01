#include "tags.h"

int restore_struct(int Packet)
{
    {
        union Packet;
        union Packet;
        Packet = Packet + 1;
    }
    return Packet + sizeof(struct Packet);
}

int restore_union(int Flag)
{
    {
        struct Flag;
        struct Flag;
        Flag = Flag + 2;
    }
    return Flag + sizeof(union Flag);
}

int opaque(int Node)
{
    struct Node;
    struct Node *p = 0;
    struct Node;
    if (p) return 0;
    return Node;
}
