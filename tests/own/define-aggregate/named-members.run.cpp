// [meta.reflection.define.aggregate]. Complete a class with ordered public members.
// FLAGS: -freflection
// XFAIL: clang Clang 23 does not implement C++26 reflection.
// XFAIL: ycxx does not implement reflection aggregate definition (#324).
#include <meta>

struct Reading;
consteval {
  std::meta::define_aggregate(^^Reading, {
      std::meta::data_member_spec(^^int, {.name = "value"}),
      std::meta::data_member_spec(^^int, {.name = "offset"}),
  });
}

int main() {
  Reading reading{17, 4};
  const int initial = reading.value * 10 + reading.offset;
  ++reading.offset;
  return initial != 174 || reading.value != 17 || reading.offset != 5;
}
