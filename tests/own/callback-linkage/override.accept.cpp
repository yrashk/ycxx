// [dcl.link]. The innermost linkage specification applies until its closing brace.
typedef int (*Native)(int);
extern "C" {
    typedef int (*Foreign)(int);
    extern "C++" {
        struct Local { int (*call)(int); };
    }
    struct Remote { int (*call)(int); };
}
struct Ordinary { int (*call)(int); };
static_assert(__is_same(decltype(Local::call), Native));
static_assert(__is_same(decltype(Remote::call), Foreign));
static_assert(__is_same(decltype(Ordinary::call), Native));
