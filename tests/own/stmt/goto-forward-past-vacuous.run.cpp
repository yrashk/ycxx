// CHECKS: forward-past-vacuous-5 forward-past-vacuous-7 switch-past-vacuous-1
// CHECKS: switch-past-vacuous-2 goto-join-14 goto-join-20 switch-join-26 switch-join-32
// CHECKS: scope-reentry nested-entry-43 nested-entry-84 nested-entry-47
#include "../coverage-checks.h"
// #337 (ι): jumping forward past a declaration with vacuous initialization is allowed
// ([stmt.dcl]/2, [basic.life]/2), by goto and by a switch.
// EXIT: 0
int forward_past_vacuous(int v) {
  if (v) goto skip;
  int x;
  x = 5;
  return x;
skip:
  x = 7;
  return x;
}

int switch_past_vacuous(int v) {
  switch (v) {
  case 1:
    int y;
    y = 1;
    return y;
  case 2:
    y = 2;
    return y;
  }
  return 0;
}

// The fallthrough edge leaves x active, so an earlier pointer still aliases x.
int goto_join(bool jump) {
  int* saved = nullptr;
  if (jump) goto join;
  int x;
  x = 11;
  saved = &x;
join:
  if (jump) {
    x = 17;
    saved = &x;
  }
  if (saved != &x) return -1;
  *saved += 3;
  return x;
}

// Both dispatch and ordinary execution can arrive at the second case.
int switch_join(int v) {
  int* saved = nullptr;
  switch (v) {
  case 1:
    int x;
    x = 23;
    saved = &x;
    [[fallthrough]];
  case 2:
    if (v == 2) {
      x = 29;
      saved = &x;
    }
    if (saved != &x) return -1;
    x += 3;
    return *saved;
  }
  return 0;
}

// The backward jump exits the inner scope. The second entry jumps past x
// while the outer local stays active across the entire sequence.
int scope_reentry() {
  int result = 0;
  int* outer = &result;
  int pass = 0;
again:
  {
    int* saved = nullptr;
    if (pass != 0) goto join;
    int x;
    x = 31;
    saved = &x;
  join:
    if (pass != 0) {
      x = 37;
      saved = &x;
    }
    if (saved != &x || saved == outer) return -1;
    *saved += 2;
    *outer += x;
    if (pass++ == 0) goto again;
  }
  return result;
}

// The jump skips the branch condition and enters the scope of x at the label.
int nested_entry(bool jump, bool take_branch) {
  int result = 0;
  if (jump) goto inside;
  if (take_branch) {
    int x;
    x = 41;
    result += x;
  inside:
    x = 43;
    result += x;
    goto outside;
  }
  result = 47;
outside:
  return result;
}

using Coverage = ycxx_test::Checks<12>;

static int exercise(Coverage& checks) {
  checks.fail_if("forward-past-vacuous-5", (forward_past_vacuous(0) != 5) ? true : false);
  checks.fail_if("forward-past-vacuous-7", (forward_past_vacuous(1) != 7) ? true : false);
  checks.fail_if("switch-past-vacuous-1", (switch_past_vacuous(1) != 1) ? true : false);
  checks.fail_if("switch-past-vacuous-2", (switch_past_vacuous(2) != 2) ? true : false);
  checks.fail_if("goto-join-14", (goto_join(false) != 14) ? true : false);
  checks.fail_if("goto-join-20", (goto_join(true) != 20) ? true : false);
  checks.fail_if("switch-join-26", (switch_join(1) != 26) ? true : false);
  checks.fail_if("switch-join-32", (switch_join(2) != 32) ? true : false);
  checks.fail_if("scope-reentry", (scope_reentry() != 72) ? true : false);
  checks.fail_if("nested-entry-43", (nested_entry(true, false) != 43) ? true : false);
  checks.fail_if("nested-entry-84", (nested_entry(false, true) != 84) ? true : false);
  checks.fail_if("nested-entry-47", (nested_entry(false, false) != 47) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
