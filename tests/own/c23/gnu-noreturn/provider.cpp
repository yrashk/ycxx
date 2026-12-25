// [dcl.link]. The arguments cross the C ABI to a provider that never returns.
extern "C" void _Exit(int) noexcept __attribute__((noreturn));
extern "C" int terminate_int(int status) { _Exit(status); }
extern "C" void terminate_void(int status) { _Exit(status); }
