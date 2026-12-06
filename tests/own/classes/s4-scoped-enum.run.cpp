// CHECKS: enum-member-initialization scoped-enumerator scoped-enum-switch enum-order
// CHECKS: unsigned-underlying-order enum-from-integer enum-inequality unnamed-scope-enumerator
// CHECKS: unscoped-enum-result
#include "../coverage-checks.h"
// δ s4 (#86): scoped enumerations: `enum class` and `enum struct`, qualified enumerators,
// a fixed underlying type, comparison of enumerators with each other, scoped enumerators in
// different enumerations with the same name, as members and parameters, initialization from a
// value of the underlying type by list-initialization, `using enum`
// ([dcl.enum], [enum.udecl], [dcl.init.list]).
// EXIT: 0
enum class Dir : unsigned char { north, east, south, west };
enum struct Axis { horizontal, vertical };
enum class Size { small = 1, medium = 4, large = 16 };
enum class Unit { small, large };  // no clash with Size::small

Dir turn_right(Dir d) {
  if (d == Dir::north) return Dir::east;
  if (d == Dir::east) return Dir::south;
  if (d == Dir::south) return Dir::west;
  return Dir::north;
}

Axis axis_of(Dir d) {
  return d == Dir::north || d == Dir::south ? Axis::vertical : Axis::horizontal;
}

struct Robot {
  Dir facing;
  int x, y;
  void forward() {
    if (facing == Dir::north) ++y;
    else if (facing == Dir::south) --y;
    else if (facing == Dir::east) ++x;
    else --x;
  }
};

using Coverage = ycxx_test::Checks<9>;

int exercise(Coverage& checks) {
  Robot r = {Dir::north, 0, 0};
  r.forward();
  r.facing = turn_right(r.facing);
  r.forward();
  r.forward();
  r.facing = turn_right(turn_right(r.facing));
  r.forward();
  checks.check("enum-member-initialization", !(r.x != 1 || r.y != 1));
  checks.check("scoped-enumerator", !(r.facing != Dir::west));
  checks.check("scoped-enum-switch", !(axis_of(r.facing) != Axis::horizontal));
  checks.check("enum-order", !(!(Dir::north < Dir::west)));
  checks.check("unsigned-underlying-order", !(Size::medium <= Size::small));
  Dir d{2};  // list-initialization from the underlying type
  checks.check("enum-from-integer", !(d != Dir::south));
  Size s = Size::large;
  checks.check("enum-inequality", !(s == Size::small));
  Unit u = Unit::large;
  checks.check("unnamed-scope-enumerator", !(u != Unit::large));
  using enum Axis;
  checks.check("unscoped-enum-result", !(axis_of(Dir::east) != horizontal));
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
