// CHECKS: c-value-1 c-value-red red i-value weight created gone all perms c-value-3 d counts-1
// CHECKS: l-value
#include "../coverage-checks.h"
// δ s4 (#86): unscoped enumerations: implicit values counting up from 0 or from the previous
// enumerator, explicit values, an enumerator used in a later enumerator's value, conversion to
// int by integral promotion, comparison, enumerators in constant expressions
// ([dcl.enum], [conv.prom], [expr.const]).
// EXIT: 0
enum Color { red, green, blue };
enum Http { ok = 200, created, accepted, not_found = 404, gone = not_found + 6 };
enum Flags { none = 0, read = 1, write = 2, exec = 4, all = read | write | exec };

static_assert(blue == 2);
static_assert(accepted == 202);

int weight(int v) { return v * 10; }

using Coverage = ycxx_test::Checks<13>;

static int exercise(Coverage& checks) {
  Color c = green;
  checks.fail_if("c-value-1", (c != 1) ? true : false);
  checks.fail_if("c-value-red", (c == red || c == blue) ? true : false);
  checks.fail_if("red", (!(red < green && green < blue)) ? true : false);
  int i = blue;
  checks.fail_if("i-value", (i != 2) ? true : false);
  checks.fail_if("weight", (weight(c) != 10) ? true : false);
  checks.fail_if("created", (created != 201) ? true : false);
  checks.fail_if("gone", (gone != 410) ? true : false);
  checks.fail_if("all", (all != 7) ? true : false);
  int perms = read | exec;
  checks.fail_if("perms", ((perms & write) != 0 || (perms & exec) == 0) ? true : false);
  c = blue;
  checks.fail_if("c-value-3", (c + 1 != 3) ? true : false);
  Color d = c;
  checks.fail_if("d", (d != blue) ? true : false);
  int counts[3] = {};
  counts[green] = 5;
  checks.fail_if("counts-1", (counts[1] != 5) ? true : false);
  long l = not_found;
  checks.fail_if("l-value", (l != 404) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
