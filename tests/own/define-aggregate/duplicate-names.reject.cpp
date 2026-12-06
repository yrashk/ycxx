// [meta.reflection.define.aggregate]. Identical ordinary member names are ill-formed.
// FLAGS: -freflection
// XFAIL: clang Clang 23 does not implement C++26 reflection.
// XFAIL: ycxx does not implement reflection aggregate definition (#324).
#include <meta>

struct Duplicate;
consteval {
  const auto member = std::meta::data_member_spec(^^int, {.name = "item"});
  std::meta::define_aggregate(^^Duplicate, {member, member});  //! error
}
