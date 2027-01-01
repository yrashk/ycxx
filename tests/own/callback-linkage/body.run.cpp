// [dcl.link]/5, [conv.func], [dcl.fct]. A C observer calls definitions with C names.
// PEER: body-observer.c
// EXIT: 0
extern "C" int imported(int);
extern "C" int single(int n)
{
    int (*op)(int) = imported;
    return op(n);
}

extern "C" {
    int read_value(int *);
    extern "C++" {
        int native(int n) { return 3 * n - 2; }

        int nested(int n)
        {
            int (*op)(int) = native;
            return op(n);
        }
    }

    int adjusted(int *p)
    {
        int (*op)(int a[3]) = read_value;
        return op(p) + nested(p[0]);
    }

    int inherited(int);
}

int inherited(int n)
{
    int (*op)(int) = native;
    return op(n);
}
