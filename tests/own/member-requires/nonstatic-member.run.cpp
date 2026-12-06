// CHECKS: c-kind l-kind
#include "../coverage-checks.h"
// #1417 [dcl.decl.general], [class.mem.general], [over.match.viable]: a non-static member
// function of a class template with a trailing requires-clause is viable only when its
// constraints are satisfied; two overloads with complementary clauses select one each.
template<class T> concept Small = sizeof(T) <= 2;

template<class T>
struct Box {
  T value;
  int kind() requires Small<T> { return 1; }
  int kind() requires (!Small<T>) { return 2; }
};

using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
  Box<char> c{'a'};
  Box<long long> l{7};
  checks.fail_if("c-kind", (c.kind() != 1) ? true : false);
  checks.fail_if("l-kind", (l.kind() != 2) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
