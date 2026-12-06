// CHECKS: read-constants-86 read-constants-87 read-receiver read-constexpr
#include "../../coverage-checks.h"
// [class.mem.general], [temp.res]: a non-dependent default keeps its completed-class lookup.
constexpr int seed = 5;

struct Record {
  int value = seed;
  static constexpr int seed = 42;
};

template<int Offset> int read_constants() {
  Record named{};
  return named.value + Record{}.value + Offset;
}

int next(int value) noexcept { return value + 1; }
struct Receiver {
  int first;
  int value = next(first);
};

template<int Input> int read_receiver() {
  Receiver named{Input};
  return named.value * 100 + Receiver{Input + 1}.value;
}

constexpr int constant_seed() { return 42; }
struct ConstantRecord { int value = constant_seed(); };

template<int Offset> int read_constexpr() {
  constexpr ConstantRecord named{};
  return named.value + Offset;
}

using Coverage = ycxx_test::Checks<4>;

static int exercise(Coverage& checks) {
  checks.fail_if("read-constants-86", bool(read_constants<2>() != 86));
  checks.fail_if("read-constants-87", bool(read_constants<3>() != 87));
  checks.fail_if("read-receiver", bool(read_receiver<5>() != 607));
  checks.fail_if("read-constexpr", bool(read_constexpr<2>() != 44));
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
