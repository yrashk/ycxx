// CHECKS: bound element-type strings fixed-bound rvalue-over-lvalue member
#include "../coverage-checks.h"
// #3717: a braced-init-list argument for a parameter P'[N] (after removing the reference)
// deduces P' from each element, and a constant template parameter N from the list's length
// ([temp.deduct.call]/1). The reference then binds the array the list initializes
// ([over.ics.list]/6, /9, [dcl.init.list]/3.10), as `std::to_array({1, 2, 3})` needs.
// EXIT: 0
template <class T, unsigned long N> unsigned long count(const T (&)[N]) { return N; }
template <class T, int N> T last(const T (&a)[N]) { return a[N - 1]; }
template <class T> int third(const T (&a)[3]) { return int(a[2]); }
template <class T, unsigned long N> int kind(T (&)[N]) { return 1; }
template <class T, unsigned long N> int kind(T (&&a)[N]) { return 2 + int(N) * 10 + int(a[0]) * 0; }
int length(const char* s) {
  int n = 0;
  while (s[n]) ++n;
  return n;
}
template <class T, unsigned long N> int chars(const T (&a)[N]) {
  int n = 0;
  for (unsigned long i = 0; i < N; ++i) n += length(a[i]);
  return n;
}
// libycxx's <variant> tests a converting alternative for narrowing this way (variant.hpp):
// a list against an explicitly specialized `Ti (&&)[1]` ([over.ics.list]/6, [dcl.init.list]/3.9).
template <class Ti> void array_init(Ti (&&)[1]);
template <class Ti, class Tp>
concept no_narrowing_into = requires(Tp&& t) { array_init<Ti>({static_cast<Tp&&>(t)}); };
static_assert(no_narrowing_into<long, int> && no_narrowing_into<double, float>);
static_assert(!no_narrowing_into<int, double> && !no_narrowing_into<char, int>);
struct Box {
  template <class T, unsigned long N> unsigned long size(const T (&)[N]) const { return N; }
};

using Coverage = ycxx_test::Checks<6>;

static int exercise(Coverage& checks) {
  checks.fail_if("bound", count({1, 2, 3}) != 3 || count({4}) != 1);
  checks.fail_if("element-type", last({1.5, 2.5}) != 2.5 || last({'x', 'y', 'z'}) != 'z');
  checks.fail_if("strings", chars({"ab", "cde"}) != 5);
  checks.fail_if("fixed-bound", third({1, 2, 3}) != 3 || third({1L, 2L}) != 0);
  int lvalue[2] = {1, 2};
  checks.fail_if("rvalue-over-lvalue", kind({1, 2, 3}) != 32 || kind(lvalue) != 1);
  checks.fail_if("member", Box{}.size({1, 2, 3, 4}) != 4);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
