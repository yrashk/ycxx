// CHECKS: observed-size observed-value destructions
#include "../coverage-checks.h"
// [expr.delete], [basic.stc.dynamic.deallocation]. The size argument to a
// sized destroying deallocation function is the size of the deleted object.
// XFAIL: ycxx does not support class destroying deallocation (#293).
#include <new>

std::size_t observed_size;
int observed_value;
int destructions;

struct Message {
  int value = 57;
  char extra[7] = {};
  ~Message() { ++destructions; }

  static void operator delete(Message* p, std::destroying_delete_t, std::size_t size) noexcept {
    observed_size = size;
    if (destructions == 0) observed_value = p->value;
    p->~Message();
    ::operator delete(static_cast<void*>(p));
  }
};

using Coverage = ycxx_test::Checks<3>;

static int exercise(Coverage& checks) {
  auto* message = ::new Message;
  delete message;
  checks.fail_if("observed-size", bool(observed_size != sizeof(Message)));
  checks.fail_if("observed-value", bool(observed_value != 57));
  checks.fail_if("destructions", bool(destructions != 1));
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
