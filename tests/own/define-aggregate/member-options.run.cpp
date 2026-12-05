// [meta.reflection.define.aggregate]. Each member description supplies its own layout.
// FLAGS: -freflection
// XFAIL: clang Clang 23 does not implement C++26 reflection.
// XFAIL: ycxx does not implement reflection aggregate definition (#324).
#include <meta>

struct Frame;
consteval {
  std::meta::define_aggregate(^^Frame, {
      std::meta::data_member_spec(^^int, {.name = "payload", .alignment = 16}),
      std::meta::data_member_spec(^^unsigned, {.name = "flags", .bit_width = 3}),
  });
}

static_assert(alignof(Frame) >= 16);
static_assert(std::meta::bit_size_of(^^Frame::flags) == 3);

int main() {
  Frame frame{37, 2};
  frame.flags += 3;
  return frame.payload != 37 || frame.flags != 5;
}
