// CHECKS: calls-0 get-41 calls-1 calls-1-2 get-52 counter-1 counter-2 last
#include "../coverage-checks.h"
// ι (#291): a block variable with static storage duration and a dynamic initializer is
// initialized the first time control passes through its declaration, and never again
// ([stmt.dcl]/3); its value survives between calls ([basic.stc.static]/1).
// EXIT: 0
int calls = 0;

int init() {
  ++calls;
  return 40;
}

int get() {
  static int v = init();
  return ++v;
}

int counter() {
  static int n = 0;
  return ++n;
}

using Coverage = ycxx_test::Checks<8>;

static int exercise(Coverage& checks) {
  checks.fail_if("calls-0", (calls != 0) ? true : false);
  checks.fail_if("get-41", (get() != 41) ? true : false);
  checks.fail_if("calls-1", (calls != 1) ? true : false);
  for (int i = 0; i < 10; i++) get();
  checks.fail_if("calls-1-2", (calls != 1) ? true : false);
  checks.fail_if("get-52", (get() != 52) ? true : false);

  checks.fail_if("counter-1", (counter() != 1) ? true : false);
  checks.fail_if("counter-2", (counter() != 2) ? true : false);
  int last = 0;
  for (int i = 0; i < 5; i++) last = counter();
  checks.fail_if("last", (last != 7) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
