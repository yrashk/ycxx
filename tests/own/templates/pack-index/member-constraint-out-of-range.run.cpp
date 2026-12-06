// CHECKS: one-k values-f
#include "../../coverage-checks.h"
// #2106 [temp.inst]/17, [temp.constr.atomic]/3: a class template specialization keeps its
// members' requires-clauses unsubstituted. A pack index past the bound pack in one is a
// substitution failure when the member's satisfaction is checked, not an error of the class, and
// a conjunction whose left operand is false never forms it ([temp.constr.op]). One-element
// `std::tuple` has such a member: `operator=(const pair<U1, U2>&)` indexes `_Types...[1]`.
// EXIT: 0
template <class A, class B> constexpr bool assignable = __is_assignable(A, B);

template <class... T> struct Types {
  template <class U> requires assignable<T...[1]&, U> int f(U) { return 1; }
  template <class U> int g(U) requires assignable<T...[1]&, U> { return 2; }
  template <class U> requires (sizeof...(T) == 2) && assignable<T...[1]&, U> int h(U) { return 3; }
  template <class U> requires (sizeof...(T) == 1) || assignable<T...[1]&, U> int k(U) { return 4; }
  int m() requires (sizeof...(T) == 2) && assignable<T...[1]&, int> { return 5; }
  int x = 0;
};
template <class C> concept CanF = requires (C c) { c.f(1); };
template <class C> concept CanG = requires (C c) { c.g(1); };
template <class C> concept CanH = requires (C c) { c.h(1); };
template <class C> concept CanK = requires (C c) { c.k(1); };
template <class C> concept CanM = requires (C c) { c.m(); };
static_assert(!CanF<Types<int>> && !CanG<Types<int>> && !CanH<Types<int>> && !CanM<Types<int>>);
static_assert(CanK<Types<int>>);
static_assert(CanF<Types<int, long>> && CanH<Types<int, long>> && CanM<Types<int, long>>);

template <int... N> struct Values {
  template <class U> requires (sizeof...(N) == 2) && (N...[1] > 0) int f(U) { return 6; }
  int x = 0;
};
template <class C> concept CanValue = requires (C c) { c.f(1); };
static_assert(!CanValue<Values<1>>);
static_assert(CanValue<Values<1, 2>>);
static_assert(!CanValue<Values<1, -2>>);

// The class's records stay complete: the traits that read them answer.
template <class... T> struct Tuple {
  template <class U1, class U2>
    requires(sizeof...(T) == 2) && assignable<T...[1]&, const U2&>
  void assign(const U1&, const U2&) {}
  int x = 0;
};
static_assert(__is_nothrow_destructible(Tuple<int>));
static_assert(__is_trivially_destructible(Tuple<int>));

using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
  Types<int> one;
  Types<int, long> two;
  Values<1, 2> values;
  checks.fail_if("one-k", (one.k(1) != 4 || two.f(1) != 1 || two.g(1) != 2 || two.h(1) != 3 || two.m() != 5) ? true : false);
  checks.fail_if("values-f", (values.f(1) != 6) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
