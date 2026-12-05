// What cannot be a coroutine ([dcl.fct.def.coroutine]/1, [dcl.constexpr]/3,
// [class.ctor.general], [class.dtor], [basic.start.main], [dcl.spec.auto.general]/11) and the
// return statement in one ([stmt.return]/1, #318).
#include "task.h"

Task variadic(int, ...) { co_return 1; }  //! error
constexpr Task constant() { co_return 1; }  //! error
auto deduced() { co_await Ready{}; }  //! error
struct C {
  C() { co_await Ready{}; }  //! error
  ~C() { co_await Ready{}; }  //! error
};
// GCC reports the return statement at the function's name, Clang at the statement.
Task returns_before(bool b) { if (b) return Task{}; co_return 1; }  //! error
Task returns_after() { co_await Ready{}; return Task{}; }  //! error
int main() {
  co_await Ready{};  //! error
}
