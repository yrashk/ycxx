// CHECKS: s-write z-write m-u
#include "../../coverage-checks.h"
// #2535 regression: a member class of a class template defined outside it, under the class
// template's head (`template<class C, class T> class S<C, T>::sentry { … }`, [temp.mem.class]),
// as <ostream> defines `basic_ostream<C, T>::sentry`. The head belongs to the enclosing class
// template; the definition is no member class template ([temp.mem]/1).
template <class C, class T>
struct S {
  class sentry;
  C value;
  T scale;
  int write() const;
};

template <class C, class T>
class S<C, T>::sentry {
  const S& owner_;

public:
  explicit sentry(const S& owner) : owner_(owner) {}
  explicit operator bool() const { return owner_.value != C(); }
  int scaled() const { return int(owner_.value) * int(owner_.scale); }
};

template <class C, class T>
int S<C, T>::write() const {
  sentry s(*this);
  return s ? s.scaled() : -1;
}

// A class that is not a template can also have a member class template beside it (#340).
struct Plain {
  template <class U>
  struct M {
    U u;
  };
};

using Coverage = ycxx_test::Checks<3>;

static int exercise(Coverage& checks) {
  S<char, int> s{'\x03', 4};
  checks.fail_if("s-write", (s.write() != 12) ? true : false);
  S<long, short> z{0, 2};
  checks.fail_if("z-write", (z.write() != -1) ? true : false);
  Plain::M<int> m{5};
  const int final_status = m.u == 5 ? 0 : 3;
  checks.check("m-u", final_status == 0);
  return final_status;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
