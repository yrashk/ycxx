// CHECKS: k-a k-d m
#include "../../coverage-checks.h"
// #307, [class.bit]/2: unnamed bit-fields among the declarators of one member-declaration.
// EXIT: 0
struct K { int a : 3, : 5, b : 8, : 0; char c; unsigned : 4, d : 4; };
static_assert(sizeof(K) == 8 && __builtin_offsetof(K, c) == 4);
struct M { mutable int : 3; int x; };  // as GCC and Clang accept it
static_assert(sizeof(M) == 8 && __builtin_offsetof(M, x) == 4);
using Coverage = ycxx_test::Checks<3>;

static int exercise(Coverage& checks) {
  K k{1, 2, 'c', 3};
  checks.fail_if("k-a", (k.a != 1 || k.b != 2 || k.c != 'c' || k.d != 3) ? true : false);
  k.d = 15;
  k.a = -1;
  checks.fail_if("k-d", (k.d != 15 || k.a != -1 || k.b != 2) ? true : false);
  const int final_status = M{4}.x == 4 ? 0 : 3;
  checks.check("m", final_status == 0);
  return final_status;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
