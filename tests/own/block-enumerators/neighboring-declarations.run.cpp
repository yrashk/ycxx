// CHECKS: next-delta counter-value delta
#include "../coverage-checks.h"
enum Step { initial_step = 3 };
constexpr int following_step = initial_step + 2;

struct Counter {
  enum { stored_step = following_step + 2 };
  int value;
};

using Coverage = ycxx_test::Checks<3>;

static int exercise(Coverage& checks) {
  Counter counter{Counter::stored_step};
  constexpr int delta = following_step + 3;
  {
    enum {
      delta = delta + 2,
      next_delta = delta + 3,
    };
    checks.fail_if("next-delta", bool(next_delta != 13));
  }
  checks.check("counter-value", bool(counter.value == 7));
  checks.check("delta", bool(delta == 8));
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
