// CHECKS: update-negative-1 mu-held-0 update-0 mu-held-0-2 update-4 mu-held-0-3 mu-max-held
// CHECKS: mu-acquisitions
#include "../coverage-checks.h"
// δ s3 (#86): RAII: a scope guard that takes a resource in its constructor and gives it back in
// its destructor, through a reference member, on every path out of a function
// ([class.ctor], [class.dtor], [stmt.return], [dcl.ref]).
// EXIT: 0
struct Mutex {
  int held;
  int max_held;
  int acquisitions;
};

class Lock {
  Mutex& m_;

public:
  Lock(Mutex& m) : m_(m) {
    ++m_.held;
    ++m_.acquisitions;
    if (m_.held > m_.max_held) m_.max_held = m_.held;
  }
  ~Lock() { --m_.held; }
};

Mutex mu;
int shared_value = 0;

int update(int v) {
  Lock guard(mu);
  if (v < 0) return -1;
  {
    Lock nested(mu);
    if (v == 0) return 0;
    shared_value += v;
  }
  for (int i = 0; i < v; i++) {
    Lock step(mu);
    if (i == 2) break;
  }
  return shared_value;
}

using Coverage = ycxx_test::Checks<8>;

static int exercise(Coverage& checks) {
  checks.fail_if("update-negative-1", (update(-5) != -1) ? true : false);
  checks.fail_if("mu-held-0", (mu.held != 0) ? true : false);
  checks.fail_if("update-0", (update(0) != 0) ? true : false);
  checks.fail_if("mu-held-0-2", (mu.held != 0) ? true : false);
  checks.fail_if("update-4", (update(4) != 4) ? true : false);
  checks.fail_if("mu-held-0-3", (mu.held != 0) ? true : false);
  checks.fail_if("mu-max-held", (mu.max_held != 2) ? true : false);
  checks.fail_if("mu-acquisitions", (mu.acquisitions != 1 + 2 + 2 + 3) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
