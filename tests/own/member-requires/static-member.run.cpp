// CHECKS: meta-10 meta-20 meta-30 m-id
#include "../coverage-checks.h"
// #1417 [class.mem.general], [over.match.viable], [over.match.best.general]: a static member
// function may carry a trailing requires-clause; calls through the class name and through an
// object both consider only satisfied candidates and prefer the more constrained one.
template<class T> concept HasSize4 = sizeof(T) == 4;
template<class T> concept HasSize4AndSigned = HasSize4<T> && (T(-1) < T(0));

template<class T>
struct Meta {
  static int id() { return 10; }
  static int id() requires HasSize4<T> { return 20; }
  static int id() requires HasSize4AndSigned<T> { return 30; }
};

using Coverage = ycxx_test::Checks<4>;

static int exercise(Coverage& checks) {
  checks.fail_if("meta-10", (Meta<char>::id() != 10) ? true : false);
  checks.fail_if("meta-20", (Meta<unsigned>::id() != 20) ? true : false);
  checks.fail_if("meta-30", (Meta<int>::id() != 30) ? true : false);
  Meta<int> m;
  checks.fail_if("m-id", (m.id() != 30) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
