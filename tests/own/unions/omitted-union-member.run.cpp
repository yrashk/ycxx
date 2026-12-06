// CHECKS: constructors holder-storage-first-value
#include "../coverage-checks.h"
// #203 [dcl.init.aggr]: a union element implicitly initialized from {} initializes
// its first variant when no variant has a default member initializer.
// XFAIL: gcc GCC 16.2 leaves the first variant uninitialized under the pinned C++26 rule.
// EXIT: 0
int constructors;
struct Resource {
  int value;
  Resource() noexcept : value(7) { ++constructors; }
  Resource(const Resource&) = delete;
  ~Resource() noexcept {}
};
union Storage {
  Resource first;
  int fallback;
  ~Storage() noexcept {}
};
struct Holder { Storage storage; };
using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
  Holder holder{};
  checks.fail_if("constructors", bool(constructors != 1));
  checks.fail_if("holder-storage-first-value", bool(holder.storage.first.value != 7));
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
