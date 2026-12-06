// CHECKS: a-result b-result c-result d e g-result k-result n-result
#include "../coverage-checks.h"
// ι (#313): explicit template arguments name a specialization; a non-template is preferred over
// a template specialization of the same type, and of two template specializations the more
// specialized template wins ([over.over], [temp.arg.explicit], [temp.func.order]).
// EXIT: 0
template <class T> int t(T) { return 10; }
template <class T> int t(T, T) { return 20; }

int h(int) { return 1; }
template <class T> int h(T) { return 2; }

template <class T> int m(T) { return 3; }
template <class T> int m(T*) { return 4; }

using Coverage = ycxx_test::Checks<8>;

static int exercise(Coverage& checks) {
  int (*a)(int) = &t<int>;
  checks.fail_if("a-result", (a(0) != 10) ? true : false);
  int (*b)(long, long) = t<long>;
  checks.fail_if("b-result", (b(0, 0) != 20) ? true : false);
  // The explicit argument fixes T; the target picks between the two templates.
  int (*c)(char) = &t<char>;
  checks.fail_if("c-result", (c('c') != 10) ? true : false);
  // [over.over]: the non-template h(int) beats the specialization h<int>.
  int (*d)(int) = h;
  checks.fail_if("d", (d(0) != 1) ? true : false);
  // Only the template matches a long target.
  int (*e)(long) = &h;
  checks.fail_if("e", (e(0) != 2) ? true : false);
  // Naming the specialization explicitly selects it.
  int (*g)(int) = h<int>;
  checks.fail_if("g-result", (g(0) != 2) ? true : false);
  // m<int*> from m(T) and m<int> from m(T*) both have type int(int*): the more specialized wins.
  int (*k)(int*) = m;
  int x = 0;
  checks.fail_if("k-result", (k(&x) != 4) ? true : false);
  int (*n)(int) = m;
  checks.fail_if("n-result", (n(0) != 3) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
