// CHECKS: sizeof-box pick
#include "../coverage-checks.h"
// EXIT: 0

template<class T> struct Box {};
template<class T> Box<T> make_box() { return {}; }

auto pick() { return [](int value) { return value + 1; }; }

using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
  auto box = make_box<int>();
  checks.check("sizeof-box", bool(sizeof(box) == 1));
  checks.check("pick", bool(pick()(41) == 42));
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
