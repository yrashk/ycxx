// CHECKS: deref-negative-1 deref-3 length-5 length-2 first target-7 target-8 target-3
#include "../coverage-checks.h"
// ι (#300): pointer parameters defaulted to nullptr, to a string literal, and to the address of
// a global ([dcl.fct.default]/1, [conv.ptr], [lex.string]).
// EXIT: 0
int value = 7;

int deref(const int* p = nullptr) { return p ? *p : -1; }
int length(const char* s = "hello") {
  int n = 0;
  while (s[n]) ++n;
  return n;
}
char first(const char* s = "xyz") { return s[0]; }
int target(int* p = &value) { return *p; }

using Coverage = ycxx_test::Checks<8>;

static int exercise(Coverage& checks) {
  checks.fail_if("deref-negative-1", (deref() != -1) ? true : false);
  int k = 3;
  checks.fail_if("deref-3", (deref(&k) != 3) ? true : false);
  checks.fail_if("length-5", (length() != 5) ? true : false);
  checks.fail_if("length-2", (length("ab") != 2) ? true : false);
  checks.fail_if("first", (first() != 'x' || first("q") != 'q') ? true : false);
  checks.fail_if("target-7", (target() != 7) ? true : false);
  value = 8;
  checks.fail_if("target-8", (target() != 8) ? true : false);
  checks.fail_if("target-3", (target(&k) != 3) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
