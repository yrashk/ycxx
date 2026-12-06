// CHECKS: r-v r-get-21 r-get-3 m-get
#include "../coverage-checks.h"
// #356: an unqualified call with a dependent argument in a member's default argument is looked
// up again at the point of instantiation: argument-dependent lookup finds a function declared
// after the class template but before the use ([temp.dep.candidate], [basic.lookup.argdep],
// [temp.point], [temp.inst]).
// EXIT: 0
template<class T>
struct Reader {
  int get(int x = read(T{})) { return x; }
  Reader(int x = read(T{}) * 2) : v(x) {}
  int v;
};

namespace lib {
struct Tag {};
}

namespace lib {
int read(Tag) { return 21; }
}

namespace other {
struct Mark {};
int read(Mark) { return 4; }
}

using Coverage = ycxx_test::Checks<4>;

static int exercise(Coverage& checks) {
  Reader<lib::Tag> r;
  checks.fail_if("r-v", (r.v != 42) ? true : false);
  checks.fail_if("r-get-21", (r.get() != 21) ? true : false);
  checks.fail_if("r-get-3", (r.get(3) != 3) ? true : false);
  Reader<other::Mark> m;
  checks.fail_if("m-get", (m.get() != 4 || m.v != 8) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
