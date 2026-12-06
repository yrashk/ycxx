// CHECKS: br-f-2001 bp-f d-f br-f-2005 b-f ip-f
#include "../coverage-checks.h"
// #356: a virtual call uses the default arguments of the declaration found through the static
// type of the object expression, while the overrider's body runs ([dcl.fct.default]: "a virtual
// function call uses the default arguments in the declaration of the virtual function
// determined by the static type"; [class.virtual]). Base and derived are class templates whose
// defaults depend on their parameters.
// EXIT: 0
template<class T>
struct Base {
  virtual int f(int x = sizeof(T)) { return 1000 + x; }
  virtual ~Base() = default;
};

template<class T, int N>
struct Derived : Base<T> {
  int f(int x = N) override { return 2000 + x; }
};

using Coverage = ycxx_test::Checks<6>;

static int exercise(Coverage& checks) {
  Derived<char, 40> d;
  Base<char>& br = d;
  Base<char>* bp = &d;
  checks.fail_if("br-f-2001", (br.f() != 2001) ? true : false);
  checks.fail_if("bp-f", (bp->f() != 2001) ? true : false);
  checks.fail_if("d-f", (d.f() != 2040) ? true : false);
  checks.fail_if("br-f-2005", (br.f(5) != 2005) ? true : false);
  Base<int> b;
  checks.fail_if("b-f", (b.f() != 1000 + static_cast<int>(sizeof(int))) ? true : false);
  Derived<int, 9> object;
  Derived<int, 9>* dp = &object;
  Base<int>* ip = dp;
  checks.fail_if("ip-f", (ip->f() != 2000 + static_cast<int>(sizeof(int)) || dp->f() != 2009) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
