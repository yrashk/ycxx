// CHECKS: i-value-1 i-value-2 right-0 p-value
#include "../coverage-checks.h"
// [dcl.struct.bind], [dcl.type.decltype]: the initializer runs once, and a named row is an lvalue.
template<class T, class U> struct same { static constexpr bool value = false; };
template<class T> struct same<T, T> { static constexpr bool value = true; };

using Row = int[2];

using Coverage = ycxx_test::Checks<4>;

static int exercise(Coverage& checks) {
  Row matrix[2] = {{2, 3}, {7, 11}};
  int i = 0;
  auto [x, y](matrix[i++]);
  x = 9;
  checks.fail_if("i-value-1", (i != 1 || matrix[0][0] != 2 || y != 3) ? true : false);

  auto&& [a, b]{matrix[i++]};
  b = 13;
  checks.fail_if("i-value-2", (i != 2 || &a != &matrix[1][0] || matrix[1][1] != 13) ? true : false);

  auto [first, second] = matrix;
  static_assert(same<decltype(second), Row>::value);
  static_assert(same<decltype((second)), Row&>::value);
  first[1] = 4;
  const auto& [left, right] = matrix;
  static_assert(same<decltype(left), const Row>::value);
  const int& original = matrix[1][0];
  checks.fail_if("right-0", (&right[0] != &original || first[1] != 4 || left[1] != 3) ? true : false);

  auto&& [p, q] = Row{17, 19};
  const auto& [r, s] = Row{23, 29};
  auto [u, v] = Row{31, 37};
  p += q;
  const int final_status = p != 36 || r + s != 52 || u + v != 68;
  checks.check("p-value", final_status == 0);
  return final_status;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
