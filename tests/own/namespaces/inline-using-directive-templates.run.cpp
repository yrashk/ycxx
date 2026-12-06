// CHECKS: import-and-increment facade-direct
#include "../coverage-checks.h"
// [namespace.qual], [namespace.def] (#2373).
// EXIT: 0
namespace library {
template<class T> struct Box { T value; };
struct Plain {};
template<class T> int increment(T value) { return static_cast<int>(value) + 1; }
template<class T> int direct(T) { return 0; }
}

namespace facade {
inline namespace v1 {
inline namespace edition {
using namespace library;
}
}

template<class T> int direct(T) { return 7; }
}

facade::Plain plain;
facade::Box<int> global{4};

template<class T> int import_and_increment(T value) {
  auto boxed = facade::Box<T>{value};
  return facade::increment(boxed.value);
}

using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
  checks.fail_if("import-and-increment", bool(import_and_increment(global.value) != 5));
  checks.fail_if("facade-direct", bool(facade::direct(0) != 7));
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
