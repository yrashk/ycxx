// CHECKS: combine-11 combine-10 combine-5 sizes-11 sizes-static-cast returns-t-char
// CHECKS: returns-t-long
#include "../coverage-checks.h"
// θ step 3 (#281), spec-only: a generic lambda inside a function template uses the enclosing template's
// parameter alongside its own invented one; each instantiation of the enclosing template has its own
// closure type ([expr.prim.lambda.closure], [temp.inst], [temp.deduct.call]).
template<class A, class B> struct same { static constexpr bool value = false; };
template<class A> struct same<A, A> { static constexpr bool value = true; };

template<class T> long combine(T base, int n) {
  auto mix = [base](auto x) { return static_cast<T>(base + x); };
  long r = mix(n);
  r += mix('\1');
  r += mix(2L);
  return r;
}

template<class T> int sizes() {
  auto both = [](auto x) { return static_cast<int>(sizeof(T) * 10 + sizeof(x)); };
  return both('a');
}

template<class T> bool returnsT() {
  auto f = []<class U>(U u) { return T(u); };
  return same<decltype(f(1)), T>::value;
}

using Coverage = ycxx_test::Checks<7>;

static int exercise(Coverage& checks) {
  checks.fail_if("combine-11", (combine(10, 1) != 11 + 11 + 12) ? true : false);
  checks.fail_if("combine-10", (combine(10L, 0) != 10 + 11 + 12) ? true : false);
  checks.fail_if("combine-5", (combine('\0', 5) != 5 + 1 + 2) ? true : false);
  checks.fail_if("sizes-11", (sizes<char>() != 11) ? true : false);
  checks.fail_if("sizes-static-cast", (sizes<long>() != static_cast<int>(sizeof(long)) * 10 + 1) ? true : false);
  checks.fail_if("returns-t-char", (!returnsT<char>()) ? true : false);
  checks.fail_if("returns-t-long", (!returnsT<long>()) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
