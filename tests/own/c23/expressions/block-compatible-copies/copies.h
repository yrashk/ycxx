int initialize(int n)
{
    struct Pair { int x; int y; };
    typedef struct Pair Outer;
    struct Pair source = {n, 7};
    {
        struct Pair { int x; int y; };
        struct Pair local = source;
        source.x = 11;
        Outer copy = local;
        local.y = 13;
        n = copy.x + copy.y;
    }
    return n + source.x;
}

int assign(int n)
{
    struct Pair { int x; int y; };
    struct Pair source = {n, 17};
    {
        struct Pair { int x; int y; };
        struct Pair local = {19, 23};
        local = source;
        local.y = 29;
        source = local;
        local.x = 31;
    }
    return source.x + source.y;
}
