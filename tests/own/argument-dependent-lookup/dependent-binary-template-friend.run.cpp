// CHECKS: n-compare n-differ
#include "../coverage-checks.h"
// #2186: a binary operator on a dependent operand finds, at the point of instantiation, the hidden
// friends of a class template specialization as it does a non-template class's
// ([temp.dep.candidate], [basic.lookup.argdep]/4). libycxx's `reverse_iterator` requires
// `__x != y` of `std::map`'s iterator, whose only comparison is a hidden friend `operator==`.
// EXIT: 0
namespace N {
template <class I> constexpr bool equal() { return requires(const I& x) { x == x; }; }
template <class I> constexpr bool unequal() { return requires(const I& x) { x != x; }; }
template <class I> constexpr bool less() { return requires(const I& x) { x < x; }; }
template <class I> constexpr bool same(const I& x, const I& y) { return x == y; }
template <class I> constexpr bool differ(const I& x, const I& y) { return x != y; }

template <class I> struct rev { I current; };
template <class I1, class I2>
  requires requires(const I1& x, const I2& y) { { x != y }; }
constexpr int compare(const rev<I1>&, const rev<I2>&) { return 1; }
template <class I1, class I2> constexpr int compare(const I1&, const I2&) { return 2; }
}

template <class T> struct It {
  int at;
  friend constexpr bool operator==(const It& a, const It& b) { return a.at == b.at; }
};
template <class T> struct Plain { int at; };

static_assert(N::equal<It<int>>() && N::unequal<It<int>>() && !N::less<It<int>>());
static_assert(!N::equal<Plain<int>>());
static_assert(N::same(It<int>{1}, It<int>{1}) && N::differ(It<int>{1}, It<int>{2}));

using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
  N::rev<It<int>> a{{1}}, b{{2}};
  N::rev<Plain<int>> c{{1}};
  checks.fail_if("n-compare", (N::compare(a, b) != 1 || N::compare(c, c) != 2) ? true : false);
  const int final_status = N::differ(It<long>{3}, It<long>{3}) ? 2 : 0;
  checks.check("n-differ", final_status == 0);
  return final_status;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
