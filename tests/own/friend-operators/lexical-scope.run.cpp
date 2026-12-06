// CHECKS: s-result s-value-6 s-value-10 s-value-32 n-s-count s-value-21
#include "../coverage-checks.h"
// #1178, [class.friend]/2, [class.friend]/7: a friend defined in a class is in the class's lexical
// scope and has access to its private members, also inherited and nested ones.
// EXIT: 0
namespace n {
class Base {
protected:
    static constexpr int mask = 15;
    int prot = 4;
};
class S : Base {
    enum class Hidden { h = 6 };
    using Int = long;
    static int calls;
    struct Priv { int p = 8; } priv;
    int v = 1;
    static int helper(int i) { return i * 2; }

public:
    friend Int operator~(const S& s) { Int i = mask; return i + s.prot; }
    friend int operator!(const S&) { ++calls; return int(Hidden::h); }
    friend S& operator++(S& s) { s.v = helper(s.v); ++calls; return s; }
    friend S& operator<<=(S& s, int n) { Priv q{n}; s.priv = q; return s; }
    friend int operator*(const S& s) { return s.priv.p + s.v; }
    friend int operator+(const S& s);
    static int count() { return calls; }
};
int S::calls = 0;
int operator+(const S& s) { return s.v + S::calls + S::mask + S::helper(1); }
}

using Coverage = ycxx_test::Checks<6>;

static int exercise(Coverage& checks) {
    n::S s;
    static_assert(__is_same(decltype(~s), long));
    checks.fail_if("s-result", (~s != 19) ? true : false);
    checks.fail_if("s-value-6", (!s != 6) ? true : false);
    checks.fail_if("s-value-10", (*++s != 10) ? true : false);
    s <<= 30;
    checks.fail_if("s-value-32", (*s != 32) ? true : false);
    checks.fail_if("n-s-count", (n::S::count() != 2) ? true : false);
    checks.fail_if("s-value-21", (+s != 21) ? true : false);
    return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
