// CHECKS: static-cast-object trace-2 trace-293
#include "../coverage-checks.h"
// #2121, [class.dtor]/16 and [expr.call]: qualification suppresses virtual dispatch.
// EXIT: 0
using Size = decltype(sizeof(0));
void* operator new(Size, void* address) noexcept { return address; }

int trace;

namespace Objects {
struct Base {
  int value;
  virtual ~Base() { trace = trace * 10 + value; }
};
}

struct Leading {
  int padding;
  virtual ~Leading() {}
};

struct Derived : Leading, Objects::Base {
  ~Derived() override { trace = trace * 10 + 9; }
};

struct Storage {
  alignas(Derived) unsigned char bytes[sizeof(Derived)];
};

using Coverage = ycxx_test::Checks<3>;

static int exercise(Coverage& checks) {
  Storage storage{};
  auto* object = new (storage.bytes) Derived;
  object->value = 2;
  checks.fail_if("static-cast-object", (static_cast<void*>(object) == static_cast<void*>(static_cast<Objects::Base*>(object))) ? true : false);
  object->Objects::Base::~Base();
  checks.fail_if("trace-2", (trace != 2) ? true : false);

  // Reuse the storage without invoking the destructor of the previous complete object.
  Objects::Base* base = new (storage.bytes) Derived;
  base->value = 3;
  base->~Base();
  const int final_status = trace == 293 ? 0 : 2;
  checks.check("trace-293", final_status == 0);
  return final_status;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
