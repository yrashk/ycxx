// CHECKS: s-total-2 s-total-3 s-total-23 s-total-26 s-total-negative-1 s-result i-value-5
// CHECKS: i-value-16 l-value d b-value p-value c-v
#include "../coverage-checks.h"
// #1178, [over.match.oper], [basic.lookup.argdep]: compound assignments whose operands have
// different types. The friend is found through either operand, also for an arithmetic left one.
// EXIT: 0
namespace lib {
struct Meters { int v; };
struct Feet { int v; };

struct Sum {
    double total = 0;
    friend Sum& operator+=(Sum& s, int i) { s.total += i; return s; }
    friend Sum& operator+=(Sum& s, double d) { s.total += d + 0.5; return s; }
    friend Sum& operator+=(Sum& s, const Meters& m) { s.total += m.v * 10; return s; }
    friend Sum& operator+=(Sum& s, Feet f) { s.total += f.v * 3; return s; }
    friend void operator-=(Sum& s, char) { s.total = -1; }
    friend const char* operator<<=(Sum&, const char* text) { return text; }
};

struct Delta {
    int v;
    friend int& operator+=(int& i, const Delta& d) { i += d.v; return i; }
    friend long operator-=(long& i, Delta d) { return i -= d.v; }
    friend double& operator*=(double& x, Delta&& d) { x *= d.v; return x; }
    friend bool operator&=(bool& b, Delta d) { return b = b && d.v; }
    friend int* operator>>=(int*& p, Delta d) { return p += d.v; }
};

struct From { int v; From(int i) : v(i) {} };
struct Conv {
    int v = 0;
    friend Conv& operator|=(Conv& c, const From& f) { c.v |= f.v; return c; }
};
}

using Coverage = ycxx_test::Checks<13>;

static int exercise(Coverage& checks) {
    lib::Sum s;
    s += 2;
    checks.fail_if("s-total-2", (s.total != 2) ? true : false);
    s += 1.0;
    checks.fail_if("s-total-3", (s.total != 3.5) ? true : false);
    s += lib::Meters{2};
    checks.fail_if("s-total-23", (s.total != 23.5) ? true : false);
    s += lib::Feet{1};
    checks.fail_if("s-total-26", (s.total != 26.5) ? true : false);
    s -= 'x';
    checks.fail_if("s-total-negative-1", (s.total != -1) ? true : false);
    checks.fail_if("s-result", ((s <<= "ok")[1] != 'k') ? true : false);
    static_assert(__is_same(decltype(s -= 'x'), void));

    int i = 1;
    checks.fail_if("i-value-5", (&(i += lib::Delta{4}) != &i || i != 5) ? true : false);
    (i += lib::Delta{1}) += 10;
    checks.fail_if("i-value-16", (i != 16) ? true : false);
    long l = 10;
    checks.fail_if("l-value", ((l -= lib::Delta{3}) != 7 || l != 7) ? true : false);
    double d = 1.5;
    checks.fail_if("d", ((d *= lib::Delta{2}) != 3.0) ? true : false);
    bool b = true;
    checks.fail_if("b-value", ((b &= lib::Delta{0}) || b) ? true : false);
    int arr[3] = {1, 2, 3};
    int* p = arr;
    p >>= lib::Delta{2};
    checks.fail_if("p-value", (*p != 3) ? true : false);

    lib::Conv c;
    c |= 5;
    c |= lib::From(8);
    const int final_status = c.v == 13 ? 0 : 13;
    checks.check("c-v", final_status == 0);
    return final_status;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
