// CHECKS: s-g f-result c-g k-result-5 k-result-6
#include "../coverage-checks.h"
// [namespace.memdef]/3, [basic.lookup.argdep]/4: a function template first declared as a friend
// is not found by ordinary lookup, but argument-dependent lookup finds it through the class, even
// before the namespace declares it.
namespace n {
struct S {
    template <class T>
    friend int f(S, T);
    int g() { return f(*this, 1); }

private:
    int v = 5;
};

template <class T>
int f(S s, T t) { return s.v + t; }

template <class T>
class C {
    template <class U>
    friend int k(const C<U>&, int);
    T v = 5;

public:
    int g() const { return k(*this, 1); }
};

template <class U>
int k(const C<U>& c, int t) { return c.v + t; }
}

using Coverage = ycxx_test::Checks<5>;

static int exercise(Coverage& checks) {
    n::S s;
    n::C<int> c;
    n::C<long> l;
    checks.check("s-g", bool(s.g() == 6));
    checks.check("f-result", bool(f(s, 0) == 5));
    checks.check("c-g", bool(c.g() == 6));
    checks.check("k-result-5", bool(k(c, 0) == 5));
    checks.check("k-result-6", bool(k(l, 1) == 6));
    return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
