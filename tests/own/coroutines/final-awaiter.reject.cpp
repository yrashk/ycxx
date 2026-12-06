// No part of the final await expression is potentially-throwing
// ([dcl.fct.def.coroutine]/15): await_ready, await_suspend, await_resume, nor the awaiter's
// destructor, which both GCC and Clang count (#318). final-suspend-call.reject.cpp covers the
// call to final_suspend() itself.
// XFAIL: gcc GCC 16.2 reports only the first case, at the member's declaration
#include <coroutine>

template <int N>
struct Awaiter {
  bool await_ready() noexcept(N != 0) { return false; }
  void await_suspend(std::coroutine_handle<>) noexcept(N != 1) {}
  void await_resume() noexcept(N != 2) {}
};
// A non-template class: a class template's destructor with a noexcept condition waits for
// #1268.
struct ThrowingDestructor : Awaiter<4> {
  ~ThrowingDestructor() noexcept(false) {}
};
template <class A>
struct T {
  struct promise_type {
    T get_return_object() { return {}; }
    std::suspend_never initial_suspend() noexcept { return {}; }
    A final_suspend() noexcept { return {}; }
    void return_void() {}
    void unhandled_exception() {}
  };
};
T<Awaiter<0>> ready() { co_return; }  //! error
T<Awaiter<1>> suspend() { co_return; }  //! error
T<Awaiter<2>> resume() { co_return; }  //! error
T<ThrowingDestructor> destroy() { co_return; }  //! error
T<Awaiter<4>> fine() { co_return; }
