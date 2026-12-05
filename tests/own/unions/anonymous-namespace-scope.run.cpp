// [class.union.anon]/1-2 and [expr.prim.id.general]/3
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
  if (static_cast<void*>(&counters::count) != static_cast<void*>(&counters::total)) return 1;

  counters::set_count(17);
  if (counters::count != 17) return 2;

  long* total = &counters::total;
  counters::total = 31;
  if (*total != 31) return 3;

  void* storage = &counters::main;
  if (storage != static_cast<void*>(&counters::other) || storage != static_cast<void*>(&counters::byte)) return 4;
  counters::main = 47;
  if (counters::main != 47) return 5;
  counters::other = 13;
  if (counters::other != 13) return 6;
  counters::byte = 23;
  return counters::byte != 23 || counters::total != 31;
}
