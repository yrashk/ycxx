// CHECKS: e-a nested-on-value qualified templ m-f
#include "../coverage-checks.h"
// A using-enum-declaration at class scope: the enumerators are members of the class
// ([enum.udecl]/2, [namespace.udecl], #1816).
enum class id { a, b, c = 5 };
namespace ns {
enum class Color { red = 2, green };
enum Plain { one = 11 };
}

struct E {
  using enum id;
  int x = 1;
  // Later member declarations find the enumerators while the class is incomplete.
  static constexpr id y = b;
  int arr[static_cast<int>(c)];
};
static_assert(E::y == id::b && sizeof(E) == 6 * sizeof(int));

template <class T> struct Templ {
  using enum id;
  T v;
  int f() { return static_cast<int>(b); }
};

struct Nested {
  enum class mode { off, on = 3 };
  using enum mode;
  static int on_value() { return static_cast<int>(on); }
  mode m = mode::off;
};

struct Qualified {
  using enum ns::Color;
  using enum ns::Plain;
  int pick() const { return static_cast<int>(green) + one; }
};

// Followed by each kind of next member: a type, a function, a data member, a nested class.
struct Mixed {
  using enum id;
  using T = int;
  using enum ns::Color;
  int f() { return static_cast<int>(c); }
  using enum Nested::mode;
  int y = 2;
  struct In { int z; };
};

using Coverage = ycxx_test::Checks<5>;

static int exercise(Coverage& checks) {
  E e;
  checks.fail_if("e-a", (!(E::a == id::a) || !(e.b == id::b) || e.x != 1) ? true : false);
  checks.fail_if("nested-on-value", (Nested::on_value() != 3 || !(Nested::off == Nested::mode::off)) ? true : false);
  checks.fail_if("qualified", (Qualified{}.pick() != 14 || !(Qualified::red == ns::Color::red)) ? true : false);
  checks.fail_if("templ", (Templ<int>{}.f() != 1 || !(Templ<char>::a == id::a)) ? true : false);
  Mixed m;
  checks.fail_if("m-f", (m.f() != 5 || !(Mixed::green == ns::Color::green) || !(Mixed::on == Nested::mode::on) || m.y != 2) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
