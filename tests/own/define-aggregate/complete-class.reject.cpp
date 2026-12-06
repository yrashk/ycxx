// [meta.reflection.define.aggregate]. The target must be an incomplete class.
// FLAGS: -freflection
// XFAIL: clang Clang 23 does not implement C++26 reflection.
// XFAIL: ycxx does not implement reflection aggregate definition (#324).
#include <meta>

struct Fixed { int original; };
consteval {
  const auto member = std::meta::data_member_spec(^^int, {.name = "added"});
  std::meta::define_aggregate(^^Fixed, {member});  //! error
}
