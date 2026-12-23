// [dcl.link]/5 and [dcl.ptr]. A forward declaration does not change the callback type.
struct Channel;
struct Methods;
extern "C" {
    typedef int (*Close)(Channel *);
    struct Methods {
        int (*close)(Channel *);
        int (*const fallback)(Channel *);
    };
}
static_assert(__is_same(decltype(Methods::close), Close));
static_assert(__is_same(decltype(Methods::fallback), Close const));
