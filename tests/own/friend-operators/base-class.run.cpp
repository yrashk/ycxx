// CHECKS: l-result l-value r-value l-v l-value-1009 l-value-9 b-result int-m b-mid
#include "../coverage-checks.h"
// #1178, [basic.lookup.argdep]/3: a class's direct and indirect bases are associated with it, so
// a base's hidden friends apply to a derived operand.
// EXIT: 0
namespace a {
struct Base {
    int v = 1;
    friend int operator~(const Base& b) { return b.v + 10; }
    friend bool operator!(Base b) { return b.v == 0; }
    friend Base& operator++(Base& b) { ++b.v; return b; }
    friend Base& operator+=(Base& b, int i) { b.v += i; return b; }
    enum class Bits { x = 1, y = 2 };
    friend Bits operator|(Bits p, Bits q) { return Bits(int(p) | int(q)); }
    friend Bits& operator|=(Bits& p, Bits q) { return p = p | q; }
};
}
namespace b {
struct Mid : private a::Base {
    int through() { return ~static_cast<a::Base&>(*this) + ~*this; }
};
struct Derived : a::Base {
    friend int operator+(const Derived& d) { return d.v + 1000; }
    friend int operator&=(Derived& d, const a::Base& o) { return d.v & o.v; }
};
struct Leaf : Derived {};
}

using Coverage = ycxx_test::Checks<9>;

static int exercise(Coverage& checks) {
    b::Leaf l;
    checks.fail_if("l-result", (~l != 11) ? true : false);
    checks.fail_if("l-value", (!l) ? true : false);
    a::Base& r = ++l;
    checks.fail_if("r-value", (&r != &l || l.v != 2) ? true : false);
    (l += 3) += 4;
    checks.fail_if("l-v", (l.v != 9) ? true : false);
    checks.fail_if("l-value-1009", (+l != 1009) ? true : false);
    checks.fail_if("l-value-9", ((l &= l) != 9) ? true : false);
    checks.fail_if("b-result", (~b::Leaf{} != 11) ? true : false);
    b::Leaf::Bits m = b::Leaf::Bits::x;
    m |= b::Derived::Bits::y;
    checks.fail_if("int-m", (int(m) != 3) ? true : false);
    const int final_status = b::Mid{}.through() == 22 ? 0 : 9;
    checks.check("b-mid", final_status == 0);
    return final_status;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
