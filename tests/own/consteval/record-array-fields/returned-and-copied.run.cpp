// CHECKS: a-m-3 b-m-2 sum pp-p-0
#include "../../coverage-checks.h"
// [expr.const], [dcl.init.aggr], [class.copy.ctor]: a record with fixed scalar array fields is
// returned from a constant evaluation, copied, and stored as a constexpr variable (#1140).
// EXIT: 0
struct S { int m[4]; };
constexpr S assigned() { S t{}; t.m[3] = 6; return t; }
constexpr S braced() { return {{0, 0, 0, 6}}; }
constexpr int copied() { S t = {{0, 0, 0, 6}}; S u = t; u.m[0] = 1; return u.m[3] + u.m[0] + t.m[0]; }
constexpr S a = assigned();
constexpr S b = braced();
static_assert(a.m[3] == 6 && a.m[0] == 0 && b.m[3] == 6 && copied() == 7);

// The libycxx locale table's shape: a consteval local class filled in a loop (locale_base.hpp).
consteval auto masks() {
  struct table { unsigned short m[4]; } t{};
  for (int c = 0; c < 4; ++c) t.m[c] = static_cast<unsigned short>(c * 2);
  return t;
}
inline constexpr auto mask_table = masks();
static_assert(mask_table.m[3] == 6);

// Other element types, and a two-dimensional array.
constexpr int k = 3;
struct P { const int* p[2]; };
constexpr P pointers() { return {{&k, nullptr}}; }
constexpr P pp = pointers();
static_assert(*pp.p[0] == 3 && pp.p[1] == nullptr);
struct F { double d[2]; };
constexpr F floats() { F f{}; f.d[1] = 2.5; return f; }
static_assert(floats().d[1] == 2.5);
struct M { int m[2][2]; };
constexpr M matrix() { M r{}; r.m[1][0] = 7; return r; }
static_assert(matrix().m[1][0] == 7 && matrix().m[0][1] == 0);
enum class E : unsigned char { x, y };
struct R { E e[2]; int tail; };
constexpr R enums() { R r{{E::x, E::y}, 9}; return r; }
static_assert(enums().e[1] == E::y && enums().tail == 9);

using Coverage = ycxx_test::Checks<4>;

static int exercise(Coverage& checks) {
  int sum = 0;
  for (int v : mask_table.m) sum += v;
  checks.check("a-m-3", bool(a.m[3] == 6));
  checks.check("b-m-2", bool(b.m[2] == 0));
  checks.check("sum", bool(sum == 12));
  checks.check("pp-p-0", bool(*pp.p[0] == 3));
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
