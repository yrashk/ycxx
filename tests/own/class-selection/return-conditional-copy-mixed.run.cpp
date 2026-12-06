// CHECKS: copied-payload made-payload
#include "../coverage-checks.h"
// [stmt.return]/2, [expr.cond]/6,7.1, [class.copy.ctor]/1
int copies;

struct Counted {
  int payload;

  explicit Counted(int value) noexcept : payload(value) {}
  Counted(const Counted& other) noexcept : payload(other.payload) { ++copies; }
  Counted(Counted&&) = delete;
};

Counted choose_counted(bool copy_existing, Counted& existing, int replacement) noexcept {
  return copy_existing ? existing : Counted{replacement};
}

using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
  Counted existing{13};
  Counted copied = choose_counted(true, existing, 29);
  int after_copy = copies;
  Counted made = choose_counted(false, existing, 29);
  checks.fail_if("copied-payload", (copied.payload != 13 || after_copy != 1) ? true : false);
  checks.fail_if("made-payload", (made.payload != 29 || copies != 1) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
