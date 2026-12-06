// CHECKS: get get-ptr
#include "../coverage-checks.h"
// A reference or pointer to a base specialization can deduce its template arguments
// from a derived object ([temp.deduct.call]/4.3, #1144).
// EXIT: 0
template<class T> struct Box { T held; };

struct Padding { int pad; };
struct Derived : Padding, Box<int> {};

template<class T> T get(const Box<T>& box) { return box.held; }
template<class T> T get_ptr(const Box<T>* box) { return box->held; }

using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
  Derived object{};
  object.pad = 17;
  object.held = 41;
  checks.fail_if("get", (get(object) != 41) ? true : false);

  const Derived* pointer = &object;
  checks.fail_if("get-ptr", (get_ptr(pointer) != 41) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
