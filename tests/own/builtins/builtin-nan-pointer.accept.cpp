// __builtin_nan with a payload that is not a string literal calls the C library's nan, nanf or
// nanl at run time, as GCC and Clang do (#1625); libycxx's std::nan passes its parameter on.
static_assert(__is_same(decltype(__builtin_nan((const char*)nullptr)), double));
static_assert(__is_same(decltype(__builtin_nanf((const char*)nullptr)), float));
static_assert(__is_same(decltype(__builtin_nanl((const char*)nullptr)), long double));

template <class = void> double nan_of(const char* tag) noexcept { return __builtin_nan(tag); }
double use(const char* tag) { return nan_of(tag) + __builtin_nanl(tag); }
