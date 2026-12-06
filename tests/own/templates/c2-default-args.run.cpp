// CHECKS: default-count default-kind explicit-kind count-with-argument all-explicit-kind
// CHECKS: all-explicit-count default-specialization-match partial-argument-match
// CHECKS: explicit-argument-match both-defaults combined-arguments
#include "../coverage-checks.h"
// ζ c2 (#88): default template arguments of a class template: Box<> takes every default, a
// default may name an earlier parameter, an explicit argument replaces a default, and a
// specialization named with its defaults spelt out is the same type ([temp.param], [temp.arg],
// [temp.names], [temp.type]).
// EXIT: 0
int id(int*) { return 1; }
int id(long*) { return 2; }
int id(char*) { return 3; }

template<class T = long, int N = 2>
struct Store {
  T items[N];
  int count() const { return N; }
  int kind() { return id(&items[0]); }
};

template<class T, class U = T>
struct Pair {
  T first;
  U second;
  int kinds() { return id(&first) * 10 + id(&second); }
};

int which(Store<long, 2>&) { return 1; }
int which(Store<int, 2>&) { return 2; }
int which(Store<int, 5>&) { return 3; }

using Coverage = ycxx_test::Checks<11>;

static int exercise(Coverage& checks) {
  Store<> a{};
  checks.fail_if("default-count", (a.count() != 2) ? true : false);
  checks.fail_if("default-kind", (a.kind() != 2) ? true : false);
  Store<int> b{};
  checks.fail_if("explicit-kind", (b.kind() != 1) ? true : false);
  checks.fail_if("count-with-argument", (b.count() != 2) ? true : false);
  Store<char, 6> c{};
  checks.fail_if("all-explicit-kind", (c.kind() != 3) ? true : false);
  checks.fail_if("all-explicit-count", (c.count() != 6) ? true : false);
  checks.fail_if("default-specialization-match", (which(a) != 1) ? true : false);
  checks.fail_if("partial-argument-match", (which(b) != 2) ? true : false);
  Store<int, 5> d{};
  checks.fail_if("explicit-argument-match", (which(d) != 3) ? true : false);
  Pair<int> p{1, 2};
  checks.fail_if("both-defaults", (p.kinds() != 11) ? true : false);
  Pair<char, long> q{'a', 3L};
  checks.fail_if("combined-arguments", (q.kinds() != 32) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
