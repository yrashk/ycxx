// Lambdas and templates follow the rules of every coroutine (#318): a lambda without a trailing
// return type has a deduced one and cannot be a coroutine ([dcl.spec.auto.general]/11), and a
// template's coroutine is checked at each instantiation, with the promise type its signature
// gives ([temp.res], [dcl.fct.def.coroutine]/3).
#include "task.h"

void deduced() {
  auto l = [] { co_return; };  //! error
  auto g = [](auto) { co_return; };  //! error
  g(1);
}

template <class T> T no_promise() { co_return; }  //! error
int use = (no_promise<int>(), 0);

template <class T>
Task not_awaitable(T t) {
  co_await t;  //! error
  co_return 0;
}
Task use_await = not_awaitable(3);
