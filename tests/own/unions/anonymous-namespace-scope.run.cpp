// [class.union.anon]/1-2 and [expr.prim.id.general]/3
namespace layouts { using Bits = unsigned; }
namespace counters {
  using namespace layouts;
  static union { int count; long total; };
  union { Bits : 3; int main; int other; } static;
}

using counters::Bits;

namespace counters {
  void set_count(int value) { count = value; }
}

int main() {
  if (static_cast<void*>(&counters::count) != static_cast<void*>(&counters::total)) return 1;

  counters::set_count(17);
  if (counters::count != 17) return 2;

  long* total = &counters::total;
  counters::total = 31;
  if (*total != 31) return 3;

  counters::main = 47;
  return counters::main != 47 || counters::total != 31;
}
