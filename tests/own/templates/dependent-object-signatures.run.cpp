// CHECKS: select-1 select-2
#include "../coverage-checks.h"
// Object and function types select distinct pointer overloads (#209).
// EXIT: 0
template<bool> struct Tag {};
template<class T> using Signature = Tag<__is_object(T)>;

struct Incomplete;
using Function = int(short) noexcept;

int select(Signature<Incomplete>*) { return 1; }
int select(Signature<Function>*) { return 2; }

using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
    Tag<true>* object = nullptr;
    Tag<false>* nonobject = nullptr;
    checks.fail_if("select-1", (select(object) != 1) ? true : false);
    checks.fail_if("select-2", (select(nonobject) != 2) ? true : false);
    return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
