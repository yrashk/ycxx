// [class.union.anon]/1-2 and [expr.prim.id.general]/3
// CHECKS: shared-storage namespace-member-write wide-member-write bit-field-storage
// CHECKS: first-bit-field second-bit-field byte-member independent-storage
#include "../coverage-checks.h"

namespace layouts { using Bits = unsigned; }
namespace counters {
  using namespace layouts;
  static union { int count; long total; };
  union {
    // [class.bit], [class.union.anon]: this declaration also defines named members.
    Bits : 3, : 0, : 5, main, other;
    unsigned char byte;
  } static;
}

using counters::Bits;

namespace counters {
  void set_count(int value) { count = value; }
}

int main() {
  ycxx_test::Checks<8> checks;
  checks.fail_if("shared-storage", static_cast<void*>(&counters::count) != static_cast<void*>(&counters::total));

  counters::set_count(17);
  checks.fail_if("namespace-member-write", counters::count != 17);

  long* total = &counters::total;
  counters::total = 31;
  checks.fail_if("wide-member-write", *total != 31);

  void* storage = &counters::main;
  checks.fail_if("bit-field-storage", storage != static_cast<void*>(&counters::other) ||
                                       storage != static_cast<void*>(&counters::byte));
  counters::main = 47;
  checks.fail_if("first-bit-field", counters::main != 47);
  counters::other = 13;
  checks.fail_if("second-bit-field", counters::other != 13);
  counters::byte = 23;
  checks.fail_if("byte-member", counters::byte != 23);
  checks.fail_if("independent-storage", counters::total != 31);
  checks.report();
  return checks.passed() ? 0 : 1;
}
