// [dcl.link]/5 and [dcl.fct]. A local declarator uses its lexical linkage specification.
typedef int (*Native)(int);
extern "C" typedef int (*Foreign)(int);
extern "C" typedef int (*Read)(int *);

extern "C" int single(int n)
{
    int (*op)(int) = nullptr;
    static_assert(__is_same(decltype(op), Foreign));
    return n;
}

extern "C" {
    extern "C++" {
        int nested(int n)
        {
            int (*op)(int) = nullptr;
            static_assert(__is_same(decltype(op), Native));
            return n;
        }
    }

    int adjusted(int n)
    {
        int (*op)(int a[3]) = nullptr;
        static_assert(__is_same(decltype(op), Read));
        return n;
    }

    int inherited(int);
}

// The name retains C linkage. The definition is outside the specification.
int inherited(int n)
{
    int (*op)(int) = nullptr;
    static_assert(__is_same(decltype(op), Native));
    return n;
}
