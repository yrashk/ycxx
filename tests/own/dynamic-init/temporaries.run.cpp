// CHECKS: ptr ptr-2 from-temp from-temp2
#include "../coverage-checks.h"
// ι (#94), spec-only: a namespace-scope pointer bound by a non-constant initializer points to
// what the function chose; a temporary created in a dynamic initializer is destroyed at the end of
// that full-expression, before main ([basic.start.dynamic], [class.temporary]). The reference
// part is in references.run.cpp.
// STDOUT: tTuUM
// EXIT: 0
extern "C" int putchar(int);

int left = 1;
int right = 2;
int which;

int& pick() {
  ++which;
  return which == 1 ? right : left;
}

int* choose() { return &pick(); }

struct Temp {
  int v;
  Temp(int x) : v(x) { putchar(x == 5 ? 't' : 'u'); }
  ~Temp() { putchar(v == 5 ? 'T' : 'U'); }
  int get() const { return v * 2; }
};

int* ptr = choose();
int from_temp = Temp(5).get();
int from_temp2 = Temp(6).get() + from_temp;

using Coverage = ycxx_test::Checks<4>;

static int exercise(Coverage& checks) {
  putchar('M');
  putchar('\n');
  if (checks.fail_if("ptr", (ptr != &right) ? true : false))
    return 2;  // the first call picks `right`
  checks.fail_if("ptr-2", (*ptr != 2) ? true : false);
  checks.fail_if("from-temp", (from_temp != 10) ? true : false);
  checks.fail_if("from-temp2", (from_temp2 != 22) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
