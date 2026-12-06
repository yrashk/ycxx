// CHECKS: a-value destroyed
#include "../coverage-checks.h"
// ι (#94), from the review: members of a class template specialization that only a
// namespace-scope variable's initialization or destruction uses are instantiated ([temp.inst]/4).
// EXIT: 0
int destroyed = 0;
template <class T> struct D {
  T v;
  D() : v(7) {}
  ~D() { ++destroyed; }
  T get() const { return v; }
};
D<int> d;
int a = d.get();
using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) { checks.check("a-value", bool(a == 7));
  checks.check("destroyed", bool(destroyed == 0));
  return 0; }

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
