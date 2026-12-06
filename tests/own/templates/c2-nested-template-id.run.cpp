// CHECKS: bb-v-v bb-ref bb-cref bbb-ref m-at bm-ref p-v-v
#include "../coverage-checks.h"
// ζ c2 (#88): a specialization as the argument of another: Box<Box<int>>, whose >> closes both
// argument lists ([temp.names]/4), nested three deep, and mixed with a non-type parameter; the
// inner object is reached through members and references, never copied ([temp.names],
// [temp.arg.type], [temp.class]).
// EXIT: 0
template<class T>
struct Box {
  T v;
  T& ref() { return v; }
  const T& cref() const { return v; }
};

template<class T, int N>
struct Many {
  T items[N];
  T& at(int i) { return items[i]; }
};

using Coverage = ycxx_test::Checks<7>;

static int exercise(Coverage& checks) {
  Box<Box<int>> bb{{5}};
  checks.fail_if("bb-v-v", (bb.v.v != 5) ? true : false);
  checks.fail_if("bb-ref", (bb.ref().ref() != 5) ? true : false);
  bb.ref().ref() = 6;
  checks.fail_if("bb-cref", (bb.cref().cref() != 6) ? true : false);
  Box<Box<Box<char>>> bbb{{{'q'}}};
  checks.fail_if("bbb-ref", (bbb.ref().ref().ref() != 'q') ? true : false);
  Many<Box<int>, 3> m{{{1}, {2}, {3}}};
  checks.fail_if("m-at", (m.at(2).v != 3) ? true : false);
  Box<Many<int, 2>> bm{{{7, 8}}};
  checks.fail_if("bm-ref", (bm.ref().at(1) != 8) ? true : false);
  Box<Box<int>>* p = &bb;
  checks.fail_if("p-v-v", (p->v.v != 6) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
