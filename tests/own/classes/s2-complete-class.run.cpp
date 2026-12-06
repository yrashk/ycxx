// CHECKS: t-elapsed-7 t-doubled t-elapsed-0 t-elapsed-1
#include "../coverage-checks.h"
// δ s2 (#86): a member function body is a complete-class context: it uses data members and
// member functions declared later in the class, as do default member initializers
// ([class.mem.general] complete-class context, [basic.scope.class]).
// EXIT: 0
struct Timer {
  int elapsed() const { return now - start; }
  void tick() { advance(1); }
  void reset() { start = now; }
  int doubled() const { return twice(elapsed()); }

  int start = 0;
  int now = 0;

  void advance(int n) { now += n; }
  static int twice(int v) { return 2 * v; }
};

using Coverage = ycxx_test::Checks<4>;

static int exercise(Coverage& checks) {
  Timer t;
  t.tick();
  t.tick();
  t.advance(5);
  checks.fail_if("t-elapsed-7", (t.elapsed() != 7) ? true : false);
  checks.fail_if("t-doubled", (t.doubled() != 14) ? true : false);
  t.reset();
  checks.fail_if("t-elapsed-0", (t.elapsed() != 0) ? true : false);
  t.tick();
  checks.fail_if("t-elapsed-1", (t.elapsed() != 1 || t.now != 8) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
