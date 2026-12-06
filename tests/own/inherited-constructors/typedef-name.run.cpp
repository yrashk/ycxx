// CHECKS: typedef-name dependent-typedef-name template-id
#include "../coverage-checks.h"
// #308: a using-declarator whose name repeats the last component of its nested-name-specifier
// names the constructors of the class it nominates, also when that component is a typedef-name
// for the base ([class.qual]/2, [namespace.udecl]/3). libycxx's `__adaptor_closure` has
// `using __wrapper = __partial_wrapper<...>; using __wrapper::__wrapper;`
// (`ycxx/core/ranges_adaptor.hpp`).
struct NB {
  int v;
  constexpr NB(int t) : v(t) {}
};
struct ND : NB {
  using base = NB;
  using base::base;
};

template <class T> struct B {
  int v;
  constexpr B(T t) : v(int(t)) {}
};
template <class T> struct D : B<T> {
  using base = B<T>;
  using base::base;
};
// The template-id form names them too.
template <class T> struct E : B<T> {
  using B<T>::B;
  int extra = 7;
};

static_assert(ND(4).v == 4);
static_assert(D<int>(3).v == 3);

using Coverage = ycxx_test::Checks<3>;

static int exercise(Coverage& checks) {
  ND a(1);
  checks.fail_if("typedef-name", a.v != 1);
  D<long> b(2L);
  checks.fail_if("dependent-typedef-name", b.v != 2);
  E<short> c(short(3));
  checks.fail_if("template-id", c.v != 3 || c.extra != 7);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
