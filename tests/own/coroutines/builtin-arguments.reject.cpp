// __builtin_coro_promise takes its alignment and direction as constants, as GCC and Clang require,
// and no __builtin_coro_* call is a constant expression: it reads a frame's header as by
// reinterpret_cast (docs/EXTENSIONS.md, #318).
#if !__has_builtin(__builtin_coro_done) || !__has_builtin(__builtin_coro_resume) || \
    !__has_builtin(__builtin_coro_destroy) || !__has_builtin(__builtin_coro_promise)
#error "the coroutine handle builtins are advertised"
#endif

void* by_variable(void* p, unsigned long a) { return __builtin_coro_promise(p, a, false); }  //! error
void* by_direction(void* p, bool b) { return __builtin_coro_promise(p, 8, b); }  //! error
void* constant_ok(void* p) { return __builtin_coro_promise(p, alignof(long double), true); }

constexpr bool done = [] { return __builtin_coro_done(nullptr); }();  //! error
