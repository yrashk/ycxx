// CHECKS: i-v cp p-b
#include "../../coverage-checks.h"
// #2140, #367: a namespace-scope reference to a class object that is not usable in constant
// expressions has a constant initializer: the object's address, which naming the object of
// unknown value gives without reading it ([expr.const], [basic.start.static]).
// EXIT: 0
template <class T> struct Box { T v; };
Box<int> i{1};
Box<int>& ok = i;
struct P { int a; int b; };
P p{3, 4};
const P& cp = p;
int* pb = &p.b;
using Coverage = ycxx_test::Checks<3>;

static int exercise(Coverage& checks) {
  ok.v = 7;
  checks.fail_if("i-v", (i.v != 7) ? true : false);
  checks.fail_if("cp", (&cp != &p || cp.b != 4) ? true : false);
  *pb = 9;
  checks.fail_if("p-b", (p.b != 9) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
