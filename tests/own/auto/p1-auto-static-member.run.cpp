// CHECKS: s-size s-tag s-big s-counter
#include "../coverage-checks.h"
// θ step 1 (#279), spec-only: a `static constexpr auto` data member deduces its type from its initializer
// ([dcl.spec.auto.general], [class.static.data], [dcl.constexpr]).
template<class A, class B> struct same { static constexpr bool value = false; };
template<class A> struct same<A, A> { static constexpr bool value = true; };

struct S {
  static constexpr auto size = 4;
  static constexpr auto tag = 'S';
  static constexpr auto big = 10L;
  static inline auto counter = 0;
  int data[size];
};

static_assert(same<decltype(S::size), const int>::value);
static_assert(same<decltype(S::tag), const char>::value);
static_assert(same<decltype(S::big), const long>::value);
static_assert(same<decltype(S::counter), int>::value);
static_assert(sizeof(S) == 4 * sizeof(int));

using Coverage = ycxx_test::Checks<4>;

static int exercise(Coverage& checks) {
  S::counter += 3;
  checks.fail_if("s-size", (S::size != 4) ? true : false);
  checks.fail_if("s-tag", (S::tag != 'S') ? true : false);
  checks.fail_if("s-big", (S::big != 10) ? true : false);
  checks.fail_if("s-counter", (S::counter != 3) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
