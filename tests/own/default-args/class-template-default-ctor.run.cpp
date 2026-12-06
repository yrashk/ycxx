// CHECKS: a-v e-v pv h-c-v copy-v copy2-v value-w
#include "../coverage-checks.h"
// #356: a constructor of a class template whose parameters all have dependent defaults is a
// default constructor: it initializes plain objects, array elements, new-expressions and a
// member through another class's implicit default constructor. A copy constructor may have
// further defaulted parameters ([class.default.ctor], [class.copy.ctor], [dcl.fct.default],
// [dcl.init.general], [expr.new]).
// EXIT: 0
template<class T>
struct Count {
  int v, w;
  Count(int x = sizeof(T), int y = T(3)) : v(x), w(y) {}
  Count(const Count& o, int extra = T(100)) : v(o.v + extra), w(o.w) {}
};

struct Holder { Count<short> c; int k = 0; };

using Coverage = ycxx_test::Checks<7>;

static int exercise(Coverage& checks) {
  Count<int> a;
  checks.fail_if("a-v", (a.v != static_cast<int>(sizeof(int)) || a.w != 3) ? true : false);
  Count<char> arr[3];
  for (auto& e : arr)
    checks.fail_if("e-v", (e.v != 1 || e.w != 3) ? true : false);
  Count<long>* p = new Count<long>;
  int pv = p->v;
  delete p;
  checks.fail_if("pv", (pv != static_cast<int>(sizeof(long))) ? true : false);
  Holder h;
  checks.fail_if("h-c-v", (h.c.v != static_cast<int>(sizeof(short)) || h.c.w != 3) ? true : false);
  Count<int> copy = a;
  checks.fail_if("copy-v", (copy.v != a.v + 100 || copy.w != 3) ? true : false);
  Count<int> copy2(a, 1);
  checks.fail_if("copy2-v", (copy2.v != a.v + 1) ? true : false);
  Count<int> value{};
  checks.fail_if("value-w", (value.w != 3) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
