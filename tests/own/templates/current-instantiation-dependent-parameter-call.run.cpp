// CHECKS: w-grown w-emplace
#include "../coverage-checks.h"
// An unqualified call of a member of the current instantiation declared with a dependent type is
// type-dependent ([temp.dep.expr]/3, [class.mfct.non.static]/2): `grow_to(1)` for a parameter of
// type `typename A::size_type` or `A` is resolved by each instantiation, where the int argument
// converts. libycxx's `vector::emplace_back` calls `__grow_to(1)` so (#468). GCC 16.2 and Clang
// 23.1.5 agree.
// EXIT: 0
template <class T> struct Box { using type = T; };

template <class A>
struct W {
  using size_type = typename A::size_type;
  using alias = typename Box<A>::type;
  size_type held = 2;
  constexpr size_type grow_to(size_type extra) const { return held + extra; }
  constexpr int set(A a) const { return a.v; }
  constexpr int seta(alias a) const { return a.v + 1; }
  constexpr int pick(int) const { return 1; }
  constexpr int pick(A) const { return 2; }
  static constexpr size_type twice(size_type n) { return 2 * n; }

  constexpr size_type grown() const { return grow_to(1); }
  constexpr int converted() const { return set(5); }
  constexpr int aliased() const { return seta(5); }
  constexpr int chosen() const { return pick(7); }  // an exact match beats the conversion to A
  constexpr size_type doubled() const { return twice(4); }
  template <class... Args>
  constexpr size_type emplace(Args... args) {
    held = grow_to(1);
    return [&] { return held; }() + sizeof...(args);
  }
};

struct Al {
  using size_type = unsigned long;
  int v;
  constexpr Al(int x) : v(x) {}
};

static_assert(W<Al>().grown() == 3);
static_assert(W<Al>().converted() == 5);
static_assert(W<Al>().aliased() == 6);
static_assert(W<Al>().chosen() == 1);
static_assert(W<Al>().doubled() == 8);

using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
  W<Al> w;
  checks.fail_if("w-grown", (w.grown() != 3 || w.converted() != 5 || w.aliased() != 6 || w.chosen() != 1) ? true : false);
  checks.fail_if("w-emplace", (w.emplace(1, 2) != 5 || w.held != 3) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
