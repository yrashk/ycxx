// CHECKS: pick-1 pick-2 pick-3 pick-4 pick-5 pick-6 pick-7 pick-8 pick-9 pick-10 pick-11 pick-4-2
// CHECKS: pick-13 pick-0 pick-0-2
#include "../coverage-checks.h"
// #337 (ι): case values are converted constant expressions ([stmt.switch]/2): negative values,
// constexpr variables, enumerators, arithmetic, character literals, constexpr function calls.
// EXIT: 0
constexpr int Base = 40;
const int Other = 7;
enum Code { Low = -20, High = 20 };
enum class Mode { A = 3, B = 4 };
constexpr int twice(int x) { return x * 2; }

int pick(int v) {
  switch (v) {
    case -1: return 1;
    case -2147483647 - 1: return 2;
    case Base: return 3;
    case Base + 1: return 4;
    case Other: return 5;
    case Low: return 6;
    case High: return 7;
    case 1 + 2: return 8;
    case twice(50): return 9;
    case 'A': return 10;
    case static_cast<int>(Mode::B): return 11;
    case sizeof(int) == 4 ? 1000 : 1001: return 12;
    case (5 << 4) | 1: return 13;
  }
  return 0;
}

using Coverage = ycxx_test::Checks<15>;

static int exercise(Coverage& checks) {
  checks.fail_if("pick-1", (pick(-1) != 1) ? true : false);
  checks.fail_if("pick-2", (pick(-2147483647 - 1) != 2) ? true : false);
  checks.fail_if("pick-3", (pick(40) != 3) ? true : false);
  checks.fail_if("pick-4", (pick(41) != 4) ? true : false);
  checks.fail_if("pick-5", (pick(7) != 5) ? true : false);
  checks.fail_if("pick-6", (pick(-20) != 6) ? true : false);
  checks.fail_if("pick-7", (pick(20) != 7) ? true : false);
  checks.fail_if("pick-8", (pick(3) != 8) ? true : false);
  checks.fail_if("pick-9", (pick(100) != 9) ? true : false);
  checks.fail_if("pick-10", (pick(65) != 10) ? true : false);
  checks.fail_if("pick-11", (pick(4) != 11) ? true : false);
  checks.fail_if("pick-4-2", (pick(sizeof(int) == 4 ? 1000 : 1001) != 12) ? true : false);
  checks.fail_if("pick-13", (pick(81) != 13) ? true : false);
  checks.fail_if("pick-0", (pick(0) != 0) ? true : false);
  checks.fail_if("pick-0-2", (pick(-3) != 0) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
