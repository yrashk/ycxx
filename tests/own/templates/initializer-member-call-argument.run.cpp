// CHECKS: s j-result
#include "../coverage-checks.h"
// A value-dependent template argument that has no dependent form of its own, such as a member
// call `value<T>.stop_possible()`, in an initializer each specialization reads again: a variable
// template's, a static member template's and a class template's static data member's, lambdas
// and pack expansions included (#2133, [temp.dep.constexpr], [temp.inst]/7). libycxx's <thread>
// writes the first form.
// EXIT: 0
template <class T> constexpr T value{};
struct N { constexpr bool stop_possible() const noexcept { return false; } constexpr int size() const { return 3; } };
struct Y { constexpr bool stop_possible() const noexcept { return true; } constexpr int size() const { return 5; } };
template <bool V> struct bc { static constexpr bool value = V; };
template <int I> struct ic { static constexpr int value = I; };

template <class T> constexpr bool j = bc<!value<T>.stop_possible()>::value;
template <class T> constexpr bool k = bc<(!value<T>.stop_possible())>::value;
template <class T> constexpr int n = ic<T{}.size() * 2>::value + ic<ic<value<T>.size()>::value>::value;
template <class T> struct S {
  static constexpr bool b = bc<(!T{}.stop_possible())>::value;
  static constexpr int s = ic<value<T>.size()>::value;
  inline static const int t = ic<T().size() + 1>::value;
  static const int u = ic<value<T>.size() - 1>::value;
};
template <class... Ts> constexpr bool all = bc<(value<Ts>.stop_possible() || ...)>::value;
template <class T> constexpr int lambda = [] { return ic<value<T>.size()>::value; }();
struct H { template <class T> static constexpr bool m = bc<(!value<T>.stop_possible())>::value; };

static_assert(j<N> && !j<Y> && k<N> && !k<Y>);
static_assert(n<N> == 9 && n<Y> == 15);
static_assert(S<N>::b && !S<Y>::b && S<N>::s == 3 && S<Y>::s == 5);
static_assert(H::m<N> && !H::m<Y>);
static_assert(S<N>::u == 2 && S<Y>::u == 4);
static_assert(!all<N, N> && all<N, Y> && !all<>);
static_assert(lambda<N> == 3 && lambda<Y> == 5);

using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
  checks.fail_if("s", (S<N>::t != 4 || S<Y>::t != 6) ? true : false);
  checks.fail_if("j-result", (!j<N> || j<Y>) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
