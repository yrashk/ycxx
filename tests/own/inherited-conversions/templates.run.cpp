// CHECKS: i-value n-value s-value s-value-2 l-value x-value
#include "../coverage-checks.h"
// [class.conv.fct]/9 with class templates: a class template specialization's conversion
// functions are inherited, by a class and by a class template whose base is dependent, and a
// base's conversion function template is a candidate too ([temp.deduct.conv]).
template <class T> struct Box {
  T v;
  explicit operator bool() const { return v != T(0); }
  operator T() const { return v; }
};
struct I : Box<int> {};

template <class T> struct Stream : Box<T> {};

struct Any {
  template <class T> operator T() const { return T(7); }
};
struct A : Any {};

using Coverage = ycxx_test::Checks<6>;

static int exercise(Coverage& checks) {
  I i{{3}};
  checks.fail_if("i-value", (!i) ? true : false);
  int n = i;
  checks.fail_if("n-value", (n != 3) ? true : false);
  Stream<long> s{{0}};
  checks.fail_if("s-value", (s) ? true : false);
  checks.fail_if("s-value-2", (!!s) ? true : false);
  long l = Stream<long>{{9}};
  checks.fail_if("l-value", (l != 9) ? true : false);
  int x = A{};
  double y = A{};
  checks.fail_if("x-value", (x != 7 || y != 7.0) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
