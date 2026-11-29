// [meta.rel], [conv.func]: a function converts to a pointer to it.
void f();
static_assert(__is_convertible(void(), void(*)()));
static_assert(__is_convertible(void(&)(), void(*)()));
static_assert(__is_nothrow_convertible(void(), void(*)()));
static_assert(!__is_convertible(void(), int(*)()));
static_assert(!__is_convertible(void(*)(), void()));
