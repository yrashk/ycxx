// CHECKS: n-get n-size pair p-v p-get-static-cast p-get-9
#include "../coverage-checks.h"
// #356: the complete-class context of a default argument also holds in a nested class of a
// class template and in a partial specialization ([class.mem.general], [class.nest], [temp.spec.partial], [dcl.fct.default]).
// EXIT: 0
template<class T>
struct Outer {
  struct Nested {
    int get(int x = own + 100) { return x; }
    int size(int x = sizeof(Deep)) { return x; }
    static constexpr int own = 1;
    struct Deep { T c[2]; };
  };
};

template<class T, class U>
struct Pair {
  int get(int x = 1) { return x; }
};

template<class T>
struct Pair<T, T*> {
  Pair(int x = scale * 2) : v(x) {}
  int get(int x = scale + tail()) { return x; }
  int v;
  static constexpr int scale = sizeof(T);
  static int tail() { return 50; }
};

using Coverage = ycxx_test::Checks<6>;

static int exercise(Coverage& checks) {
  Outer<int>::Nested n;
  checks.fail_if("n-get", (n.get() != 101) ? true : false);
  checks.fail_if("n-size", (n.size() != 2 * static_cast<int>(sizeof(int))) ? true : false);
  checks.fail_if("pair", (Pair<char, int>{}.get() != 1) ? true : false);
  Pair<short, short*> p;
  checks.fail_if("p-v", (p.v != 2 * static_cast<int>(sizeof(short))) ? true : false);
  checks.fail_if("p-get-static-cast", (p.get() != static_cast<int>(sizeof(short)) + 50) ? true : false);
  checks.fail_if("p-get-9", (p.get(9) != 9) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
