// CHECKS: c-get-6 c-get-8 cr-doubled counter-add c-add
#include "../coverage-checks.h"
// Local classes (#117), spec-only: a local class's member functions are defined in the class
// definition: non-static, const and static member functions, calling each other
// ([class.local], [class.mfct], [class.static.mfct], [class.this]).
using Coverage = ycxx_test::Checks<5>;

static int exercise(Coverage& checks) {
  struct Counter {
    int n;
    void bump() { n = add(n, 1); }
    void bump_twice() {
      bump();
      this->bump();
    }
    int get() const { return n; }
    int doubled() const { return get() * 2; }
    static int add(int a, int b) { return a + b; }
  };
  Counter c{5};
  c.bump();
  checks.fail_if("c-get-6", (c.get() != 6) ? true : false);
  c.bump_twice();
  checks.fail_if("c-get-8", (c.get() != 8) ? true : false);
  const Counter& cr = c;
  checks.fail_if("cr-doubled", (cr.doubled() != 16) ? true : false);
  checks.fail_if("counter-add", (Counter::add(2, 3) != 5) ? true : false);
  checks.fail_if("c-add", (c.add(4, 4) != 8) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
