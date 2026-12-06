// CHECKS: get get-ptr
#include "../coverage-checks.h"
// ζ s3 (#88), from the step's review: a variable template specialization has the type its
// explicit or partial specialization declares, not the primary template's
// ([temp.expl.spec], [temp.spec.partial]).
// EXIT: 0
template<class T> int v = 0;
template<> long long v<int> = 0x100000007LL;
template<class T> long long v<T*> = 0x100000009LL;
long long get() { return v<int>; }
long long get_ptr() { return v<char*>; }
using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
  checks.fail_if("get", (get() != 0x100000007LL) ? true : false);
  const int final_status = get_ptr() == 0x100000009LL ? 0 : 2;
  checks.check("get-ptr", final_status == 0);
  return final_status;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
