// CHECKS: a-get b-get c-get d-get o-use e-g hidden-make
#include "../coverage-checks.h"
// #340 item 1: a member class template of a non-template class ([temp.mem]/1), defined in its
// class, named as `O::M<T>` and as `M<T>` in the class, instantiated per argument list.
struct O {
  template <class U>
  struct M {
    U u;
    int get() const { return int(u) + 1; }
    int twice() const;
  };

  template <class U, int N = 2>
  struct Scaled {
    U u;
    int get() const { return int(u) * N; }
  };

  // In the class: a default member initializer, a member's body, a nested class's base.
  M<long> held{4};
  int use() const { return held.get(); }
  int local() const {
    M<short> s{6};
    return s.get();
  }
  struct Derived : M<int> {
    int g() const { return u * 3; }
  };
};
template <class U> int O::M<U>::twice() const { return int(u) * 2; }

// Only the class's members can name a private member template ([class.access]).
class Hidden {
  template <class U> struct M { U u; };

public:
  static int make() {
    M<int> m{9};
    return m.u;
  }
};

template <class T> int deduce(O::M<T> m) { return int(m.u) + 10; }

using Coverage = ycxx_test::Checks<7>;

static int exercise(Coverage& checks) {
  O::M<int> a{2};
  checks.fail_if("a-get", (a.get() != 3 || a.twice() != 4) ? true : false);
  O::M<char> b{'\x05'};
  checks.fail_if("b-get", (b.get() != 6) ? true : false);
  O::Scaled<int> c{3};
  checks.fail_if("c-get", (c.get() != 6) ? true : false);
  O::Scaled<int, 5> d{3};
  checks.fail_if("d-get", (d.get() != 15) ? true : false);
  O o;
  checks.fail_if("o-use", (o.use() != 5 || o.local() != 7) ? true : false);
  O::Derived e{{2}};
  checks.fail_if("e-g", (e.g() != 6 || e.get() != 3) ? true : false);
  checks.fail_if("hidden-make", (Hidden::make() != 9 || deduce(O::M<long>{1}) != 11) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
