// An await-expression appears only in a potentially-evaluated part of a function body, outside
// a handler ([expr.await]/2, #318). static-init.reject.cpp covers a static variable's initializer.
#include "task.h"

int size = sizeof(co_await Ready{});  //! error
Task in_handler() {
  try {
  } catch (...) {
    co_await Ready{};  //! error
  }
  co_return 0;
}
Task unevaluated() {
  using T = decltype(co_await Ready{});  //! error
  co_return 0;
}
