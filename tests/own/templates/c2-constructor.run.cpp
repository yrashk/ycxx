// CHECKS: a-v b-v c-v d-v e-v f-at
#include "../coverage-checks.h"
// ζ c2 (#88): constructors of a class template, defined in the class with the injected-class-name
// and outside it as Box<T>::Box, with mem-initializers of dependent type, overloaded on the
// number of parameters, and a default constructor; locals are constructed directly
// ([temp.class], [temp.local], [class.ctor], [class.base.init]).
// EXIT: 0
template<class T>
struct Box {
  T v;
  int which;
  Box() : v(0), which(1) {}
  Box(T x) : v(x), which(2) {}
  Box(T x, T y);
};

template<class T>
Box<T>::Box(T x, T y) : v(x + y), which(3) {}

template<class T, int N>
struct Filled {
  T data[N];
  Filled(T x) {
    for (int i = 0; i < N; ++i) data[i] = x;
  }
  T at(int i) const { return data[i]; }
};

using Coverage = ycxx_test::Checks<6>;

static int exercise(Coverage& checks) {
  Box<int> a;
  checks.fail_if("a-v", (a.v != 0 || a.which != 1) ? true : false);
  Box<int> b(5);
  checks.fail_if("b-v", (b.v != 5 || b.which != 2) ? true : false);
  Box<int> c(2, 3);
  checks.fail_if("c-v", (c.v != 5 || c.which != 3) ? true : false);
  Box<long> d{7L};
  checks.fail_if("d-v", (d.v != 7L || d.which != 2) ? true : false);
  Box<char> e('a', 1);
  checks.fail_if("e-v", (e.v != 'b' || e.which != 3) ? true : false);
  Filled<int, 4> f(6);
  checks.fail_if("f-at", (f.at(0) != 6 || f.at(3) != 6) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
