// The promise is constructed from the coroutine's parameters only when a constructor is viable;
// otherwise it is default-initialized ([dcl.fct.def.coroutine]/5). An aggregate promise has no
// such constructor, so its member without a default constructor cannot be initialized here (a
// reference member would show the same, once default-initialization checks one: #2652). GCC
// and Clang initialize the aggregate from the parameters with parentheses instead, which
// -fcompat=gcc and -fcompat=clang follow (docs/compatibility.toml, coroutine-aggregate-promise;
// #318).
// XFAIL: gcc GCC 16.2 initializes an aggregate promise from the coroutine's parameters
// XFAIL: clang Clang 23 initializes an aggregate promise from the coroutine's parameters
#include <coroutine>

struct Count {
  Count(int);
};
struct T {
  struct promise_type {
    Count count;
    T get_return_object() { return {}; }
    std::suspend_never initial_suspend() noexcept { return {}; }
    std::suspend_never final_suspend() noexcept { return {}; }
    void return_void() {}
    void unhandled_exception() {}
  };
};
T counted(int n) { co_return; }  //! error
