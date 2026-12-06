// CHECKS: sized-size runtime-twice six-get buffer-11
#include "../coverage-checks.h"
// ζ c2 (#88): constexpr constructors and member functions of a class template are usable in
// constant expressions (static_assert, an array bound, a template argument), and the same
// calls work at run time ([temp.class], [dcl.constexpr], [expr.const], [temp.arg.nontype]).
// EXIT: 0
template<class T>
struct Box {
  T v;
  constexpr Box(T x) : v(x) {}
  constexpr T get() const { return v; }
  constexpr T twice() const { return get() + get(); }
};

template<int N>
struct Arr {
  int data[N];
  constexpr int size() const { return N; }
};

static_assert(Box<int>(4).get() == 4);
static_assert(Box<long>(5L).twice() == 10L);
static_assert(Arr<3>{}.size() == 3);

constexpr Box<int> six(6);
int buffer[six.twice()];
Arr<six.get()> sized{};

using Coverage = ycxx_test::Checks<4>;

static int exercise(Coverage& checks) {
  checks.fail_if("sized-size", (sized.size() != 6) ? true : false);
  int n = 7;
  Box<int> runtime(n);
  checks.fail_if("runtime-twice", (runtime.twice() != 14) ? true : false);
  checks.fail_if("six-get", (six.get() != 6) ? true : false);
  buffer[11] = 1;
  checks.fail_if("buffer-11", (buffer[11] != 1) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
