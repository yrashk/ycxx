// CHECKS: count-if-2 count-if-2-2 count-if-3 sum ints-4 out-0 codes-0
#include "../coverage-checks.h"
// θ step 3 (#281), spec-only: one generic lambda passed to hand-written for_each, count_if and transform
// templates over arrays of different element types; each algorithm instantiation calls its own
// specialization of the function call operator ([expr.prim.lambda.closure], [temp.deduct.call],
// [expr.call]).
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

using Coverage = ycxx_test::Checks<7>;

static int exercise(Coverage& checks) {
  int ints[5] = {1, 2, 3, 4, 5};
  char chars[4] = {'a', 'B', 'c', 'D'};
  long longs[3] = {10, 20, 30};
  auto even = [](auto v) { return v % 2 == 0; };
  checks.fail_if("count-if-2", (count_if(ints, ints + 5, even) != 2) ? true : false);
  checks.fail_if("count-if-2-2", (count_if(chars, chars + 4, even) != 2) ? true : false);
  checks.fail_if("count-if-3", (count_if(longs, longs + 3, even) != 3) ? true : false);
  long sum = 0;
  auto add = [&sum](auto v) { sum += v; };
  for_each(ints, ints + 5, add);
  for_each(longs, longs + 3, add);
  checks.fail_if("sum", (sum != 75) ? true : false);
  for_each(ints, ints + 5, [](auto& v) { v *= 2; });
  for_each(chars, chars + 4, [](auto& v) { v = v + 1; });
  checks.fail_if("ints-4", (ints[4] != 10 || chars[0] != 'b') ? true : false);
  long out[5] = {};
  transform(ints, ints + 5, out, [](auto v) { return v + 1000L; });
  checks.fail_if("out-0", (out[0] != 1002 || out[4] != 1010) ? true : false);
  int codes[4] = {};
  transform(chars, chars + 4, codes, [](auto v) { return v - 'a'; });
  checks.fail_if("codes-0", (codes[0] != 1 || codes[2] != 3) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
