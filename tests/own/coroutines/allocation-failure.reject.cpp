// [dcl.fct.def.coroutine]/10: a promise type that declares get_return_object_on_allocation_failure
// needs a non-throwing allocation function. Clang reports the operator new, GCC the coroutine:
// one line holds both.
#include <coroutine>
#include <cstddef>
#include <cstdlib>

struct Throwing {
  struct promise_type {
    static void operator delete(void* p) { std::free(p); }
    static Throwing get_return_object_on_allocation_failure() { return {}; }
    Throwing get_return_object() { return {}; }
    std::suspend_never initial_suspend() noexcept { return {}; }
    std::suspend_never final_suspend() noexcept { return {}; }
    void return_void() {}
    void unhandled_exception() {}
    static void* operator new(std::size_t n) { return std::malloc(n); } }; }; Throwing throwing() { co_return; }  //! error
