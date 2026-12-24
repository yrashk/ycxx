// [dcl.link]/5. The outer function pointer and its callback parameter are both C types.
extern "C" {
    typedef int (*Task)(int);
    typedef int (*Dispatch)(Task);
    struct Table {
        int (*run)(int (*callback)(int));
    };
}
static_assert(__is_same(decltype(Table::run), Dispatch));
