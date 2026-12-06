// An await-expression cannot appear in the initializer of a block variable with static or
// thread storage duration ([expr.await]/2, #318). GCC and Clang accept one
// (docs/compatibility.toml, coroutine-await-static-init). The thread-local case waits for
// block-scope thread_local variables (#292).
// XFAIL: gcc GCC 16.2 accepts co_await in a static variable's initializer
// XFAIL: clang Clang 23 accepts co_await in a static variable's initializer
#include "task.h"

Task static_init() {
  static int i = co_await Ready{};  //! error
  co_return i;
}
// A lambda's own awaits, its initial and final ones included, are not the initializer's.
Task after_lambda() {
  static int i = ([]() -> Task { co_return 1; }, co_await Ready{});  //! error
  co_return i;
}
Task automatic() {
  int i = co_await Ready{};
  co_return i;
}
