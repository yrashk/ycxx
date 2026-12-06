// CHECKS: a-f b-f
#include "../coverage-checks.h"
// #1417 [dcl.decl.general], [temp.mem.class], [over.match.viable]: a member function of a
// nested class of a class template is templated, so it may carry a trailing requires-clause
// that names the enclosing template's parameter.
template<class T> concept Small = sizeof(T) <= 2;

template<class T>
struct Outer {
  struct Inner {
    int f() const requires Small<T> { return 1; }
    int f() const requires (!Small<T>) { return 2; }
    Inner() requires Small<T> : made(10) {}
    Inner() requires (!Small<T>) : made(20) {}
    int made;
  };
};

using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
  Outer<char>::Inner a;
  Outer<int>::Inner b;
  checks.fail_if("a-f", (a.f() != 1 || a.made != 10) ? true : false);
  checks.fail_if("b-f", (b.f() != 2 || b.made != 20) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
