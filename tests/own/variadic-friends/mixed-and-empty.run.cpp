// CHECKS: empty-offset inspector-read
#include "../coverage-checks.h"
// [class.friend]/3, [temp.variadic]. Non-class entries are ignored and an empty
// pack adds no declarations. A cv-qualified class still becomes a friend.
// XFAIL: ycxx does not support variadic friend declarations (#259).
struct Inspector;
enum class Category { internal };

template<class... Friends>
class Meter {
  friend Friends...;
  int reading = 27;

public:
  int offset() const { return reading + 1; }
};

using MixedMeter = Meter<int, int*, Category, const Inspector>;
struct Inspector {
  static int read(const MixedMeter& meter) { return meter.reading; }
};

using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
  Meter<> empty;
  MixedMeter mixed;
  checks.fail_if("empty-offset", bool(empty.offset() != 28));
  checks.fail_if("inspector-read", bool(Inspector::read(mixed) != 27));
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
