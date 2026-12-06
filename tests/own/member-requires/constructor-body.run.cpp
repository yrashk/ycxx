// CHECKS: s-origin l-origin t-origin
#include "../coverage-checks.h"
// #1417 [class.mem.general], [dcl.decl.general], [class.base.init], [over.match.ctor],
// [over.match.viable]: constructors with trailing requires-clauses, a ctor-initializer and a
// compound-statement body; only the satisfied constructor initializes the object.
template<class T> concept Small = sizeof(T) <= 2;

template<class T>
struct Cell {
  int origin;
  int extra;
  Cell(int v) requires Small<T> : origin(1), extra(v) { extra += 10; }
  Cell(int v) requires (!Small<T>) : origin(2), extra(v) { extra *= 2; }
  Cell(int a, int b) requires Small<T> : origin(3), extra(a - b) {}
};

using Coverage = ycxx_test::Checks<3>;

static int exercise(Coverage& checks) {
  Cell<char> s(5);
  Cell<long long> l(5);
  Cell<short> t(9, 4);
  checks.fail_if("s-origin", (s.origin != 1 || s.extra != 15) ? true : false);
  checks.fail_if("l-origin", (l.origin != 2 || l.extra != 10) ? true : false);
  checks.fail_if("t-origin", (t.origin != 3 || t.extra != 5) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
