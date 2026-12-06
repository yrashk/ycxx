// CHECKS: s-2 s-1 s-4 s-1-2
#include "../coverage-checks.h"
// ζ s7 (#88), from the step's review: inline static members, constant or not, have one object per specialization
// ([class.static.data]/4).
// EXIT: 0
template<class T> struct S {
  inline static int counter = 0;
  inline static int init = sizeof(T);
  static int bump() { return ++counter; }
};
using Coverage = ycxx_test::Checks<4>;

static int exercise(Coverage& checks) { S<int>::bump(); S<int>::bump(); S<char>::bump();
  checks.check("s-2", bool(S<int>::counter == 2));
  checks.check("s-1", bool(S<char>::counter == 1));
  checks.check("s-4", bool(S<int>::init == 4));
  checks.check("s-1-2", bool(S<char>::init == 1));
  return 0; }

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
