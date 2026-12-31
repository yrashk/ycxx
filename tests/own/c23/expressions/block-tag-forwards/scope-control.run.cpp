// [basic.scope.block] and [dcl.type.elab]. Use distinct parameter names in C++.
// PEER: observer.cpp
// EXIT: 0
#include "tags.h"

extern "C" int restore_struct(int n)
{
    {
        union Packet;
        union Packet;
        n = n + 1;
    }
    return n + sizeof(struct Packet);
}

extern "C" int restore_union(int n)
{
    {
        struct Flag;
        struct Flag;
        n = n + 2;
    }
    return n + sizeof(union Flag);
}

extern "C" int opaque(int n)
{
    struct Node;
    struct Node *p = nullptr;
    struct Node;
    if (p) return 0;
    return n;
}
