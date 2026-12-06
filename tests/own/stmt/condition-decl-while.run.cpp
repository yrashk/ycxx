// CHECKS: sum iterations live-1 constructed-destroyed seen constructed-4 destroyed-4 max-live
// CHECKS: visited constructed-4-2 destroyed-4-2 live-0
#include "../coverage-checks.h"
// #337 (ι): a declaration in a while condition is initialized on every iteration and destroyed
// at the end of each iteration, before the next test ([stmt.while]/2, [stmt.pre]/5); break and
// continue destroy it too.
// EXIT: 0
int remaining = 5;
int next() { return remaining--; }

int constructed = 0;
int destroyed = 0;
int live = 0;
int max_live = 0;

struct Token {
  int v;
  Token(int x) : v(x) {
    ++constructed;
    ++live;
    if (live > max_live) max_live = live;
  }
  ~Token() {
    ++destroyed;
    --live;
  }
  explicit operator bool() const { return v != 0; }
};

int source = 3;
int take() { return source--; }

using Coverage = ycxx_test::Checks<12>;

static int exercise(Coverage& checks) {
  int sum = 0;
  int iterations = 0;
  while (int n = next()) {
    sum += n;
    ++iterations;
  }
  checks.fail_if("sum", (sum != 15) ? true : false);
  checks.fail_if("iterations", (iterations != 5) ? true : false);

  int seen = 0;
  while (Token t = Token(take())) {
    checks.fail_if("live-1", (live != 1) ? true : false);
    checks.fail_if("constructed-destroyed", (constructed != destroyed + 1) ? true : false);
    seen += t.v;
  }
  // Three true tokens and the final false one were created; each was destroyed.
  checks.fail_if("seen", (seen != 6) ? true : false);
  checks.fail_if("constructed-4", (constructed != 4) ? true : false);
  checks.fail_if("destroyed-4", (destroyed != 4) ? true : false);
  checks.fail_if("max-live", (max_live != 1) ? true : false);

  source = 5;
  constructed = destroyed = 0;
  int visited = 0;
  while (Token t = Token(take())) {
    if (t.v == 4) continue;
    if (t.v == 2) break;
    ++visited;
  }
  checks.fail_if("visited", (visited != 2) ? true : false);
  checks.fail_if("constructed-4-2", (constructed != 4) ? true : false);
  checks.fail_if("destroyed-4-2", (destroyed != 4) ? true : false);
  checks.fail_if("live-0", (live != 0) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
