// CHECKS: m-v w-get size-of-sizeof size-of-3 arr-0-get
#include "../coverage-checks.h"
// Local classes (#117), spec-only: a local class may be a template argument: it is deduced for a
// function template and named explicitly for a class template ([temp.arg.type], [class.local]).
template <class T> T twice_value(T t) {
  t.v = t.v * 2;
  return t;
}

template <class T> struct Wrap {
  T inner;
  int get() const { return inner.v + 1; }
};

template <class T> constexpr int size_of() { return sizeof(T); }

using Coverage = ycxx_test::Checks<5>;

static int exercise(Coverage& checks) {
  struct Num { int v; };
  Num n{21};
  Num m = twice_value(n);
  checks.fail_if("m-v", (m.v != 42) ? true : false);
  Wrap<Num> w{{5}};
  checks.fail_if("w-get", (w.get() != 6) ? true : false);
  checks.fail_if("size-of-sizeof", (size_of<Num>() != sizeof(int)) ? true : false);
  struct Other { char c[3]; };
  checks.fail_if("size-of-3", (size_of<Other>() != 3) ? true : false);
  Wrap<Num> arr[2] = {{{1}}, {{2}}};
  checks.fail_if("arr-0-get", (arr[0].get() + arr[1].get() != 5) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
