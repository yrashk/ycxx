// CHECKS: frame-payload frame-flags
#include "../coverage-checks.h"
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

using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
  Frame frame{37, 2};
  frame.flags += 3;
  checks.fail_if("frame-payload", bool(frame.payload != 37));
  checks.fail_if("frame-flags", bool(frame.flags != 5));
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
