// CHECKS: surviving-overload const-member static-member member-template
// CHECKS: specialization-member implicit-conversion rvalue-member
#include "../coverage-checks.h"
// #1716: any member function can have a deleted definition ([dcl.fct.def.delete]): ordinary,
// static, const- or ref-qualified, a member template, a conversion function, an assignment
// operator that is not a copy or move one, and members of a class template. A deleted overload
// still takes part in overload resolution. libycxx `basic_string::operator=(nullptr_t)`
// (`ycxx/core/basic_string.hpp`) is one.
struct A {
  int g(int) { return 1; }
  int g(double) = delete;
  int h(long) const { return 2; }
  int h(int) const = delete;
  A& operator=(decltype(nullptr)) = delete;
  A& operator=(int) { return *this; }
  explicit operator bool() const = delete;
  operator long() const { return 7; }
  static int s(int) { return 3; }
  static int s(char) = delete;
  template <class T> int t(T) { return 4; }
  template <class T> int t(T*) = delete;
  int r() & = delete;
  int r() && { return 6; }
  void why() = delete("C++26 gives a reason");
};
template <class T> struct B {
  int f(T) { return 5; }
  int f(const char*) = delete;
  B& operator=(decltype(nullptr)) = delete;
  B& operator=(T) { return *this; }
  void k() = delete;
  void k() const {}
};
struct D { operator int() const = delete; };
static_assert(!__is_convertible(D, int));
static_assert(__is_convertible(A, long));
template <class X> concept AssignNull = requires(X x) { x = nullptr; };
template <class X> concept CallsG = requires(X x) { x.g(1.0); };
static_assert(!AssignNull<A> && !AssignNull<B<int>> && !CallsG<A>);
int main() {
  A a;
  a = 3;
  B<int> b;
  b = 4;
  const B<int>& cb = b;
  cb.k();
  long l = a;
  ycxx_test::Checks<7> checks;
  checks.check("surviving-overload", a.g(1) == 1);
  checks.check("const-member", a.h(2L) == 2);
  checks.check("static-member", A::s(0) == 3);
  checks.check("member-template", a.t(0) == 4);
  checks.check("specialization-member", b.f(1) == 5);
  checks.check("implicit-conversion", int(l) == 7);
  checks.check("rvalue-member", A{}.r() == 6);
  checks.report();
  return checks.passed() ? 0 : 1;
}
