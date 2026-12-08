// CHECKS: code-of-result kind-of-result make events
#include "../../coverage-checks.h"
// #2360: a lambda that returns a polymorphic class, called through a forwarding reference in a
// function template, as libycxx's error factories are, and from both arms of `if consteval`
// ([stmt.return], [dcl.init.general], [stmt.if]).
int events = 0;

struct Fault {
  int code;
  explicit Fault(int c) : code(c) { events += 1; }
  Fault(const Fault&) = delete;
  virtual ~Fault() { events += 10; }
  virtual int kind() const { return 1; }
};

struct Overrun : Fault {
  explicit Overrun(int c) : Fault(c) {}
  int kind() const override { return 2; }
};

template <class Make>
int code_of(Make&& make) {
  return static_cast<Make&&>(make)().code;
}

template <class Make>
int kind_of(Make&& make) {
  if consteval {
    return 0;
  } else {
    const auto& made = static_cast<Make&&>(make)();
    return made.kind();
  }
}

using Coverage = ycxx_test::Checks<4>;

static int exercise(Coverage& checks) {
  const int code = 7;
  checks.fail_if("code-of-result", (code_of([code] { return Fault(code); }) != 7 || events != 11) ? true : false);
  checks.fail_if("kind-of-result", (kind_of([code] { return Overrun(code); }) != 2 || events != 22) ? true : false);
  auto make = [](int c) { return Overrun(c); };
  checks.fail_if("make", (make(3).kind() != 2 || events != 23) ? true : false);  // destroyed at the end of the condition
  checks.fail_if("events", (events != 33) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
