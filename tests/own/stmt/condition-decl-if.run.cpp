// CHECKS: both-branches-40 both-branches-negative-1 calls chain-1 chain-5 chain-100 p-value
// CHECKS: table-2 p-value-null b-value c-value braced
#include "../coverage-checks.h"
// #337 (ι): a condition that is a declaration ([stmt.pre]/4-/6, [stmt.if]): the declared name is
// in scope in both branches (and in an else-if), its value is contextually converted to bool, and
// a pointer condition is true when not null.
// EXIT: 0
int calls = 0;
int f(int v) { ++calls; return v; }

int table[4] = {3, 5, 7, 9};
int* find(int key) {
  for (int i = 0; i < 4; ++i)
    if (table[i] == key) return &table[i];
  return nullptr;
}

int both_branches(int v) {
  if (int x = f(v)) {
    return x * 10;
  } else {
    return x - 1;
  }
}

int chain(int v, int w) {
  if (int a = v) {
    return 1;
  } else if (int b = w) {
    return b + a;
  } else {
    return 100 + a + b;
  }
}

using Coverage = ycxx_test::Checks<12>;

static int exercise(Coverage& checks) {
  checks.fail_if("both-branches-40", (both_branches(4) != 40) ? true : false);
  checks.fail_if("both-branches-negative-1", (both_branches(0) != -1) ? true : false);
  checks.fail_if("calls", (calls != 2) ? true : false);
  checks.fail_if("chain-1", (chain(3, 0) != 1) ? true : false);
  checks.fail_if("chain-5", (chain(0, 5) != 5) ? true : false);
  checks.fail_if("chain-100", (chain(0, 0) != 100) ? true : false);
  if (int* p = find(7)) {
    checks.fail_if("p-value", (*p != 7) ? true : false);
    *p = 70;
  } else {
    return 8;
  }
  checks.fail_if("table-2", (table[2] != 70) ? true : false);
  if (int* p = find(4)) {
    return 10;
  } else {
    checks.fail_if("p-value-null", (p != nullptr) ? true : false);
  }
  if (bool b = calls == 2) {
    checks.fail_if("b-value", (!b) ? true : false);
  } else {
    return 13;
  }
  if (char c = 'q') {
    checks.fail_if("c-value", (c != 'q') ? true : false);
  } else {
    return 15;
  }
  if (int braced{0}) {
    return 16;
  } else {
    checks.fail_if("braced", (braced != 0) ? true : false);
  }
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
