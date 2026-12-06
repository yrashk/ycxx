// CHECKS: c-counter-5 c-bump c-counter-1 void d-int d-int-2 d-5 d-5-2 d-int-3
#include "../coverage-checks.h"
// #340: an `inline static` non-constexpr static data member template: each specialization is
// one object, odr-usable, addressable and writable; different specializations are distinct
// objects ([temp.mem], [class.static.data], [basic.def.odr], [temp.inst]/7).
// EXIT: 0
struct C {
  template <class T> inline static T counter = T(1);
  static int bump() { return ++counter<int>; }
};
template <class A> struct D {
  template <class T> inline static int slot = int(sizeof(A) + sizeof(T));
};
using Coverage = ycxx_test::Checks<9>;

static int exercise(Coverage& checks) {
  int* p = &C::counter<int>;
  *p = 5;
  checks.fail_if("c-counter-5", (C::counter<int> != 5) ? true : false);
  checks.fail_if("c-bump", (C::bump() != 6 || *p != 6) ? true : false);
  checks.fail_if("c-counter-1", (C::counter<long> != 1) ? true : false);
  checks.fail_if("void", ((void*)&C::counter<long> == (void*)&C::counter<int>) ? true : false);
  checks.fail_if("d-int", (&D<int>::slot<char> != &D<int>::slot<char>) ? true : false);
  checks.fail_if("d-int-2", (&D<int>::slot<char> == &D<char>::slot<int>) ? true : false);
  checks.fail_if("d-5", (D<int>::slot<char> != 5 || D<char>::slot<int> != 5) ? true : false);
  D<int>::slot<char> = 9;
  checks.fail_if("d-5-2", (D<char>::slot<int> != 5 || D<int>::slot<char> != 9) ? true : false);
  int& r = D<long>::slot<long>;
  r += 1;
  const int final_status = D<long>::slot<long> == int(2 * sizeof(long)) + 1 ? 0 : 9;
  checks.check("d-int-3", final_status == 0);
  return final_status;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
