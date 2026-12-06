// CHECKS: count-if-result-0 count-if-result-2 sum a-5 stateful end
#include "../coverage-checks.h"
// θ step 2 (#280), spec-only: hand-written count_if, for_each and transform over arrays, taking the
// predicate or operation as a template parameter, called with capturing and captureless lambdas
// ([expr.prim.lambda.closure], [expr.prim.lambda.capture], [temp.deduct.call]).
template<class T, class P> int count_if(const T* first, const T* last, P pred) {
  int n = 0;
  for (; first != last; ++first)
    if (pred(*first)) ++n;
  return n;
}
template<class T, class F> F for_each(T* first, T* last, F f) {
  for (; first != last; ++first) f(*first);
  return f;
}
template<class T, class U, class F> U* transform(const T* first, const T* last, U* out, F op) {
  for (; first != last; ++first, ++out) *out = op(*first);
  return out;
}

using Coverage = ycxx_test::Checks<6>;

static int exercise(Coverage& checks) {
  int a[6] = {1, 2, 3, 4, 5, 6};
  checks.fail_if("count-if-result-0", (count_if(a, a + 6, [](int v) { return v % 2 == 0; }) != 3) ? true : false);
  int limit = 4;
  checks.fail_if("count-if-result-2", (count_if(a, a + 6, [limit](int v) { return v > limit; }) != 2) ? true : false);
  int sum = 0;
  for_each(a, a + 6, [&sum](int v) { sum += v; });
  checks.fail_if("sum", (sum != 21) ? true : false);
  for_each(a, a + 6, [](int& v) { v *= 10; });
  checks.fail_if("a-5", (a[5] != 60) ? true : false);
  auto stateful = for_each(a, a + 6, [n = 0](int) mutable { ++n; return n; });
  checks.fail_if("stateful", (stateful(0) != 7) ? true : false);
  long out[6];
  long* end = transform(a, a + 6, out, [](int v) -> long { return v + 1; });
  checks.fail_if("end", (end != out + 6 || out[0] != 11 || out[5] != 61) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
