// CHECKS: m-f m-h n-g
#include "../coverage-checks.h"
// #2647: a call of a static member function of the current instantiation in a member's
// declaration, as a template argument (`span<T, rank()>` in libycxx's <mdspan>). The call is
// value-dependent ([temp.dep.constexpr]/2), and each specialization's member declaration has its
// value ([temp.inst]/3): `M<E2>::f` takes `arr<int, 2>`. The constexpr member is evaluated while
// the class's later members are declared, before the class is complete. GCC 16.2 and Clang 23
// agree.
// EXIT: 0
template <class T, int N> struct arr { T v[N]; };

template <class E> struct M {
  static constexpr int rank() noexcept { return E::r; }
  static constexpr int ext(int i) noexcept { return E::r + i; }
  int f(const arr<int, rank()>& a) const { return a.v[rank() - 1]; }
  template <class U> int g(const arr<U, rank()>& a) const { return int(a.v[0]) + rank(); }
  int h(const arr<char, M::rank()>&) const { return 1; }  // qualified by the injected-class-name
  int k(const arr<long, ext(1)>& a) const { return int(a.v[2]); }
  arr<short, rank()> make() const { return {}; }
};
struct E2 { static constexpr int r = 2; };
struct E3 { static constexpr int r = 3; };

using Coverage = ycxx_test::Checks<3>;

static int exercise(Coverage& checks) {
  M<E2> m;
  arr<int, 2> a{{4, 5}};
  checks.fail_if("m-f", (m.f(a) != 5 || m.g(a) != 6) ? true : false);
  arr<char, 2> c{};
  arr<long, 3> l{{0, 0, 7}};
  checks.fail_if("m-h", (m.h(c) != 1 || m.k(l) != 7) ? true : false);
  M<E3> n;
  arr<double, 3> d{{1.0, 2.0, 3.0}};
  checks.fail_if("n-g", (n.g(d) != 4 || sizeof(n.make()) != 3 * sizeof(short)) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
