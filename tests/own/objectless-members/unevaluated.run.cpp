// CHECKS: x-a-2 b-a-2
#include "../coverage-checks.h"
// #1299 [expr.prim.id.general]/4, [expr.sizeof], [dcl.type.decltype]
// In a class's member-specification, an unevaluated operand can name a non-static data member
// declared earlier without an object, though the class is not complete: in a static data member's
// initializer, a member function's leading `decltype`, an alias, an array bound and a static
// member function's default argument. The type of `decltype(v)` is the member's declared type.
template <class, class> constexpr bool same = false;
template <class T> constexpr bool same<T, T> = true;

struct A {
  int v;
  long a[3];
  static constexpr int n = sizeof(v);
  static constexpr int q = sizeof(A::v);
  static constexpr int sum = sizeof(v + A::v);
  using T = decltype(v);
  char w[sizeof(v)];
  decltype(a)& get() { return a; }
  static int s(int (*p)[sizeof(v)] = nullptr) { return p ? 1 : 0; }
};
static_assert(A::n == sizeof(int) && A::q == sizeof(int) && A::sum == sizeof(int));
static_assert(same<A::T, int>);
static_assert(sizeof(A::w) == sizeof(int));
static_assert(same<decltype(A{}.get()), long (&)[3]>);

template <class C> struct B {
  C a[3];
  static constexpr int n = sizeof(a);
  decltype(a)& get() { return a; }
};
static_assert(B<short>::n == 3 * sizeof(short));

using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
  A x{};
  x.get()[2] = 5;
  checks.fail_if("x-a-2", (x.a[2] != 5 || A::s() != 0) ? true : false);
  B<int> b{};
  b.get()[2] = 7;
  const int final_status = b.a[2] == 7 ? 0 : 2;
  checks.check("b-a-2", final_status == 0);
  return final_status;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
