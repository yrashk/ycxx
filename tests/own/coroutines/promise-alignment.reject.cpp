// Every alignment is a power of two ([basic.align]/4), and ycxx requires __builtin_coro_promise's
// to be one. GCC and Clang accept any constant and compute different promise offsets from the
// others: 24 gives 32 in GCC and 16 in Clang (docs/compatibility.toml, coroutine-handle-builtins,
// #318).
// XFAIL: gcc GCC 16.2 accepts an alignment that is not a power of two
// XFAIL: clang Clang 23 accepts an alignment that is not a power of two
void* not_power_of_two(void* p) { return __builtin_coro_promise(p, 24, false); }  //! error
void* three(void* p) { return __builtin_coro_promise(p, 3, true); }  //! error
void* zero(void* p) { return __builtin_coro_promise(p, 0, false); }  //! error
void* power_of_two(void* p) { return __builtin_coro_promise(p, 64, false); }
