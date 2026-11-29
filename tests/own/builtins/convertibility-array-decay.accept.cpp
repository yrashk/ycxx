// [meta.rel], [conv.array]: an array converts to a pointer to its first element.
static_assert(__is_convertible(int[3], const int*));
static_assert(__is_convertible(int(&)[3], int*));
static_assert(!__is_convertible(const int(&)[3], int*));
static_assert(__is_convertible(const char(&)[64], const char*));
static_assert(__is_nothrow_convertible(const char(&)[64], const char*));
static_assert(!__is_convertible(int[3], long*));
// A function cannot return an array.
static_assert(!__is_convertible(int*, int[3]));
