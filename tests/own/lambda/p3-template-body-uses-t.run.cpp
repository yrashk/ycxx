// CHECKS: copy-2 copy-b size-1 size-sizeof same-c wrap zero same-300-l narrow arr
#include "../coverage-checks.h"
// θ step 3 (#281), spec-only: the template parameters of a template lambda are usable in its body like
// those of any function template: to declare locals, in sizeof, in casts and as template arguments
// ([expr.prim.lambda.general], [expr.prim.lambda.closure], [temp.res]).
template<class A, class B> struct same { static constexpr bool value = false; };
template<class A> struct same<A, A> { static constexpr bool value = true; };
template<class T> struct holder { T value; };

using Coverage = ycxx_test::Checks<10>;

static int exercise(Coverage& checks) {
  auto copy = []<class T>(T x) { T y = x; y = y + 1; return y; };
  checks.fail_if("copy-2", (copy(1) != 2) ? true : false);
  checks.fail_if("copy-b", (copy('a') != 'b') ? true : false);
  auto size = []<class T>(T) { return sizeof(T); };
  checks.fail_if("size-1", (size('a') != 1) ? true : false);
  checks.fail_if("size-sizeof", (size(1L) != sizeof(long)) ? true : false);
  auto wrap = []<class T>(T x) { return holder<T>{x}; };
  checks.fail_if("same-c", (!same<decltype(wrap('c')), holder<char>>::value) ? true : false);
  checks.fail_if("wrap", (wrap(9).value != 9) ? true : false);
  auto zero = []<class T>(T) { T z{}; return z; };
  checks.fail_if("zero", (zero(5) != 0) ? true : false);
  auto narrow = []<class T>(long v, T) { return static_cast<T>(v); };
  checks.fail_if("same-300-l", (!same<decltype(narrow(300L, 'a')), char>::value) ? true : false);
  checks.fail_if("narrow", (narrow(65L, 'a') != 'A') ? true : false);
  auto arr = []<class T>(T x) { T a[3] = {x, x, x}; return a[0] + a[1] + a[2]; };
  checks.fail_if("arr", (arr(4) != 12) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
