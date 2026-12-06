// CHECKS: exclusive-value read-hidden reading-value
#include "../../coverage-checks.h"
// #157 [class.dtor], [dcl.fct.def.default]: first-declaration defaulting permits trivial
// destruction and preserves the access of the declared destructor.
// EXIT: 0
struct Reading {
  int value;
  ~Reading() = default;
};

class Exclusive {
  int value_;
public:
  Exclusive(int value) : value_(value) {}
  Exclusive(const Exclusive&) = delete;
  Exclusive& operator=(const Exclusive&) = delete;
  ~Exclusive() = default;
  int value() const { return value_; }
};

class Hidden {
  int value_;
  ~Hidden() = default;

  friend int read_hidden(int value);

public:
  Hidden(int value) : value_(value) {}
  int value() const { return value_; }
};

int read_pointer(const Hidden* object) {
  return object->value();
}

int read_hidden(int value) {
  const Hidden object(value);
  return read_pointer(&object);
}

using Coverage = ycxx_test::Checks<3>;

static int exercise(Coverage& checks) {
  const Reading reading{8};
  {
    const Exclusive exclusive(13);
    checks.fail_if("exclusive-value", (exclusive.value() != 13) ? true : false);
  }
  checks.fail_if("read-hidden", (read_hidden(21) != 21) ? true : false);
  const int final_status = reading.value != 8;
  checks.check("reading-value", final_status == 0);
  return final_status;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
