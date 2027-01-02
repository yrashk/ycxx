// N3096 6.7.2.3 and [basic.scope.block]. Each tag owns a different child layout.
struct Panel { struct { int code; } child; int end; };

int main(void)
{
    struct Panel outer;
    outer.child.code = 11;
    outer.end = 23;
    {
        struct Panel;
        struct Panel { int start; struct { int code; } child; };
        struct Panel inner;
        inner.start = 37;
        inner.child.code = 41;
        if (inner.start != 37) return 1;
        if (inner.child.code != 41) return 2;
        if (outer.child.code != 11) return 3;
    }
    struct Panel restored;
    restored.child.code = 53;
    restored.end = 61;
    if (restored.child.code != 53) return 4;
    if (restored.end != 61) return 5;
    if (outer.end != 23) return 6;
    return outer.child.code != 11;
}
