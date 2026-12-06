// CHECKS: ordinary hidden
#include "../coverage-checks.h"
// REQUIRES: run linux
// PARITY: by design: .hidden sets ELF symbol visibility
// [dcl.asm]/1, [stmt.if]/5, [expr.const.core]
namespace {
struct AssemblyView {
  const char* text;
  unsigned count;

  constexpr const char* data() const noexcept { return text; }
  constexpr unsigned size() const noexcept { return count; }
};
}

namespace consteval_array_spec {
class Table {
  static inline constexpr int dormant_table_entry(int seed) {
    int length = 2 + (seed & 3);
    int* entries = new int[length];
    entries[length - 1] = seed * 2;
    int result = entries[length - 1];
    delete[] entries;
    return result;
  }

public:
  static constexpr int value(int seed) {
    if consteval {
      return dormant_table_entry(seed);
    } else {
      return seed + 5;
    }
  }
};
}

asm((AssemblyView{".hidden separate_target", sizeof(".hidden separate_target") - 1}));

extern "C" int separate_target(int input) {
  return input + 19;
}

int runtime_value(int input) {
  return consteval_array_spec::Table::value(input);
}

using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks, int argc, char**) {
  int input = argc > 1 ? 6 : 3;
  int ordinary = runtime_value(input);
  int hidden = separate_target(input);
  checks.fail_if("ordinary", (ordinary != input + 5) ? true : false);
  checks.fail_if("hidden", (hidden != input + 19) ? true : false);
  return 0;
}

int main(int argc, char** argument_values) {
  Coverage checks;
  const int status = exercise(checks, argc, argument_values);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
