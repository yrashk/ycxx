// CHECKS: grouped-3 grouped-0 plain-7 plain-8
#include "../coverage-checks.h"
// #1879 [expr.cond]/7.1, [dcl.init.general]/16.6.1, [class.temporary]/4, [except.terminate]
// A selected class initializer that calls a potentially throwing function in a frame without
// unwind cleanups: an exception would terminate there, so no exceptional cleanup is needed.
// locale_num.hpp's num_put: `const string g = c ? np.grouping() : string();`.
int destroyed;

struct Text {
  int length;
  explicit Text(int n) noexcept : length(n) {}
  Text() noexcept : length(0) {}
  Text(const Text& other) noexcept : length(other.length) {}
  ~Text() { ++destroyed; }
};

struct Punct {
  int size;
  Text grouping() const { return Text(size); }  // potentially throwing
};

Text make(int n);
Text make(int n) { return Text(n); }

template <class C>
int grouped(const Punct& p, C begin, C end) {
  const Text grouping = end > begin ? p.grouping() : Text();
  return grouping.length;
}

int plain(bool b, int n) {
  Text t = b ? make(n) : Text(n + 1);
  return t.length;
}

using Coverage = ycxx_test::Checks<4>;

static int exercise(Coverage& checks) {
  checks.fail_if("grouped-3", (grouped(Punct{3}, 1, 2) != 3 || destroyed != 1) ? true : false);
  checks.fail_if("grouped-0", (grouped(Punct{3}, 2, 1) != 0 || destroyed != 2) ? true : false);
  checks.fail_if("plain-7", (plain(true, 7) != 7 || destroyed != 3) ? true : false);
  checks.fail_if("plain-8", (plain(false, 7) != 8 || destroyed != 4) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
