int copy_pair(int n)
{
    struct { int x; int y; } a = {n, 3}, b = {7, 11};
    b = a;
    a.x = 13;
    return b.x + b.y;
}

int selected(int n)
{
    union { int x; int y; } item = {.y = n};
    return item.y;
}

int omitted(int n)
{
    struct { int x; int y; } item = {.y = n};
    return item.x + item.y;
}
