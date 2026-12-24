// [dcl.link] and [dcl.fct]. The callback parameter type still distinguishes signatures.
extern "C" {
    typedef int (*Task)(int);
    struct Table { int (*run)(long); };
}
static_assert(__is_same(decltype(Table::run), Task)); //! error
