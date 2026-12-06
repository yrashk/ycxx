// CHECKS: destroying-calls ordinary-calls destructions saw-live-object
#include "../coverage-checks.h"
// [expr.delete], [basic.stc.dynamic.deallocation]. A destroying member wins
// overload selection and is responsible for invoking the destructor.
// XFAIL: ycxx does not support class destroying deallocation (#293).
#include <new>

int destructions;
int destroying_calls;
int ordinary_calls;
bool saw_live_object;

struct Payload {
  int value = 31;
  ~Payload() { ++destructions; }

  static void operator delete(Payload* p, std::destroying_delete_t) noexcept {
    ++destroying_calls;
    saw_live_object = destructions == 0 && p->value == 31;
    p->~Payload();
    ::operator delete(static_cast<void*>(p));
  }

  static void operator delete(void* p) noexcept {
    ++ordinary_calls;
    ::operator delete(p);
  }
};

using Coverage = ycxx_test::Checks<4>;

static int exercise(Coverage& checks) {
  auto* payload = ::new Payload;
  delete payload;
  checks.fail_if("destroying-calls", bool(destroying_calls != 1));
  checks.fail_if("ordinary-calls", bool(ordinary_calls != 0));
  checks.fail_if("destructions", bool(destructions != 1));
  checks.fail_if("saw-live-object", bool(!saw_live_object));
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
