// CHECKS: view array at
#include "../coverage-checks.h"
// #296: a subscript's expression-list ([expr.sub]/1) is the argument list of a class object's
// `operator[]` ([over.sub]/1): several arguments, none, and pack expansions.
// STDOUT: ok
#include <cstdio>

struct Grid {
  int cells[2][3]{{1, 2, 3}, {4, 5, 6}};
  int& operator[](int row, int column) { return cells[row][column]; }
  const int& operator[](int row, int column) const { return cells[row][column]; }
  int operator[]() const { return 7; }
  int operator[](int row) const { return row * 100; }
};

struct Plane {
  constexpr int operator[](int x, int y) const { return x * 10 + y; }
  constexpr int operator[]() const { return 7; }
};

// Overload resolution over the `operator[]` members ([over.match.oper]/3, [over.sub]).
struct Ranked {
  constexpr int operator[](int, long) const { return 1; }
  constexpr int operator[](long, int) const { return 2; }
  constexpr int operator[](int, int, int = 0) const { return 3; }
  template <class T> constexpr int operator[](T, T, T) const { return 4; }
};

struct Base { constexpr int operator[](int a, int b) const { return a - b; } };
struct Derived : Base {};

template <class T, class... Args> constexpr int at(const T& t, Args... args) { return t[args...]; }
template <class T, class... Args> constexpr bool safe() { return noexcept(T{}[Args{}...]); }
template <class T, class... Args> using result = decltype(T{}[Args{}...]);
template <class T, class... Args>
  requires requires { T{}[Args{}...]; }
constexpr bool indexable(int) { return true; }
template <class T, class... Args> constexpr bool indexable(long) { return false; }

int array[3]{10, 20, 30};
template <class... Args> int element(Args... args) { return array[args...]; }

static_assert(Plane{}[1, 2] == 12 && Plane{}[] == 7);
static_assert(Ranked{}[1, 2L] == 1 && Ranked{}[1L, 2] == 2 && Ranked{}[1, 2] == 3);
static_assert(Ranked{}[1, 2, 3] == 3 && Ranked{}['a', 'b', 'c'] == 4);
static_assert(at(Plane{}, 3, 4) == 34 && at(Plane{}) == 7);
static_assert(!safe<Plane, int, int>());
static_assert(__is_same(result<Grid, int, int>, int&) && __is_same(result<Grid>, int));
static_assert(indexable<Plane, int, int>(0) && !indexable<Plane, int, int, int>(0));

using Coverage = ycxx_test::Checks<3>;

static int exercise(Coverage& checks) {
  Grid g;
  g[0, 0] = 9;
  const Grid& view = g;
  // A parenthesized comma expression is one argument ([expr.comma]/3).
  checks.fail_if("view", (view[0, 0] != 9 || view[(5, 1), 1] != 5 || g[(0, 1)] != 100 || g[] != 7) ? true : false);
  checks.fail_if("array", (array[(0, 2)] != 30 || element(1) != 20) ? true : false);
  // A base's operator is called on the base subobject of a materialized prvalue.
  checks.fail_if("at", (at(g, 1, 2) != 6 || at(g, 1) != 100 || Derived{}[5, 3] != 2) ? true : false);
  std::puts("ok");
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
