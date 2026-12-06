// CHECKS: i-value-a i-value-e get value f-result
#include "../coverage-checks.h"
// A friend function defined in a class nested in a non-template class ([class.friend]/6-7,
// [basic.lookup.argdep]/4, #1277): argument-dependent lookup finds it through the nested class.
struct E {
  struct It {
    int* p;
    friend constexpr It operator+(It i, long n) noexcept { return It{i.p + n}; }
    friend constexpr bool operator==(It a, It b) noexcept { return a.p == b.p; }
    friend int get(It i) { return *i.p; }
  };
  struct Outer {
    struct Inner {
      int v;
      friend int value(Inner x) { return x.v; }
    };
  };
};

namespace n {
struct R {
  struct It {
    int i;
    friend int f(It x) { return x.i; }
  };
};
}

using Coverage = ycxx_test::Checks<5>;

static int exercise(Coverage& checks) {
  int a[2] = {7, 8};
  E::It i{a};
  checks.fail_if("i-value-a", (!((i + 1).p == a + 1)) ? true : false);
  checks.fail_if("i-value-e", (!(i + 1 == E::It{a + 1})) ? true : false);
  checks.fail_if("get", (get(i + 1) != 8) ? true : false);
  checks.fail_if("value", (value(E::Outer::Inner{9}) != 9) ? true : false);
  checks.fail_if("f-result", (f(n::R::It{6}) != 6) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
