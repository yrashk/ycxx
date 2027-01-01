// [class.pre], [class.union] and [dcl.init.aggr]. Put the active member first.
// PEER: observer.cpp
// EXIT: 0
extern "C" int copy_pair(int n)
{
    struct { int x; int y; } a = {n, 3}, b = {7, 11};
    b = a;
    a.x = 13;
    return b.x + b.y;
}

extern "C" int selected(int n)
{
    union { int y; int x; } item = {n};
    return item.y;
}

extern "C" int omitted(int n)
{
    struct { int x; int y; } item = {0, n};
    return item.x + item.y;
}
