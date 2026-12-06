// CHECKS: b-unget b-unget-with o-twice l-unget
#include "../coverage-checks.h"
// #356: a member function defined earlier in a class template calls a member declared later
// and relies on its dependent default argument. The body is a complete-class context, and the
// default is instantiated at the call ([class.mem.general], [temp.inst], [dcl.fct.default]).
// EXIT: 0
struct Traits { static constexpr int eof() { return -1; } };
struct Other { static constexpr int eof() { return 7; } };

template<class T>
struct Buffer {
  int unget() { return pb(); }
  int unget_with(int c) { return pb(c); }
  int twice() { return pb() + pb(); }
  virtual int pb(int c = T::eof()) { return c; }
  virtual ~Buffer() = default;
};

template<class T>
struct Logged : Buffer<T> {
  int seen = 0;
  int pb(int c) override { seen = c; return c * 10; }
};

using Coverage = ycxx_test::Checks<4>;

static int exercise(Coverage& checks) {
  Buffer<Traits> b;
  checks.fail_if("b-unget", (b.unget() != -1) ? true : false);
  checks.fail_if("b-unget-with", (b.unget_with(5) != 5) ? true : false);
  Buffer<Other> o;
  checks.fail_if("o-twice", (o.twice() != 14) ? true : false);
  Logged<Other> l;
  checks.fail_if("l-unget", (l.unget() != 70 || l.seen != 7) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
